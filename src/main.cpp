#include <algorithm>
#include <windows.h>
#include <commdlg.h>
#include <d3d11.h>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"

#include "document.h"
#include "compiler.h"
#include "memory.h"
#include "launcher.h"

namespace fs = std::filesystem;
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

static ID3D11Device* g_pd3dDevice = nullptr;
static ID3D11DeviceContext* g_pd3dDeviceContext = nullptr;
static IDXGISwapChain* g_pSwapChain = nullptr;
static UINT g_ResizeWidth = 0, g_ResizeHeight = 0;
static ID3D11RenderTargetView* g_mainRenderTargetView = nullptr;

static void CreateRenderTarget() {
    ID3D11Texture2D* bb = nullptr;
    g_pSwapChain->GetBuffer(0, IID_PPV_ARGS(&bb));
    if (bb) { g_pd3dDevice->CreateRenderTargetView(bb, nullptr, &g_mainRenderTargetView); bb->Release(); }
}
static void CleanupRenderTarget() { if (g_mainRenderTargetView) { g_mainRenderTargetView->Release(); g_mainRenderTargetView = nullptr; } }
static bool CreateDeviceD3D(HWND hWnd) {
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2; sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 60; sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hWnd; sd.SampleDesc.Count = 1; sd.Windowed = TRUE; sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    D3D_FEATURE_LEVEL fl; const D3D_FEATURE_LEVEL fls[2] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0 };
    HRESULT res = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, fls, 2, D3D11_SDK_VERSION, &sd, &g_pSwapChain, &g_pd3dDevice, &fl, &g_pd3dDeviceContext);
    if (res == DXGI_ERROR_UNSUPPORTED)
        res = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, fls, 2, D3D11_SDK_VERSION, &sd, &g_pSwapChain, &g_pd3dDevice, &fl, &g_pd3dDeviceContext);
    if (FAILED(res)) return false;
    CreateRenderTarget();
    return true;
}
static void CleanupDeviceD3D() {
    CleanupRenderTarget();
    if (g_pSwapChain) { g_pSwapChain->Release(); g_pSwapChain = nullptr; }
    if (g_pd3dDeviceContext) { g_pd3dDeviceContext->Release(); g_pd3dDeviceContext = nullptr; }
    if (g_pd3dDevice) { g_pd3dDevice->Release(); g_pd3dDevice = nullptr; }
}
static bool closeRequested = false;
static LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam)) return true;
    switch (msg) {
    case WM_SIZE:
        if (wParam == SIZE_MINIMIZED) return 0;
        g_ResizeWidth = (UINT)LOWORD(lParam); g_ResizeHeight = (UINT)HIWORD(lParam);
        return 0;
    case WM_SYSCOMMAND:
        if ((wParam & 0xfff0) == SC_KEYMENU) return 0;
        break;
    case WM_CLOSE: closeRequested = true; return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

struct AppState {
    HWND hwnd = nullptr;
    std::string rootDir, scriptsDir, buildDir;
    fs::path scriptPath;
    std::string scriptName = "не выбран";
    std::string scriptText;
    std::atomic<bool> busy{false};
    Loader loader;
    std::mutex mtx;
    std::vector<std::string> logs;
    std::string status = "Выбери Lua-скрипт и нажми «Внедрить»";
    DWORD gamePid = 0;
    bool gameRunning = false;
    bool gameReady = false;
    std::string gameStatus = "Roblox не запущен";
    bool autoScroll = true;
};

static void addLog(AppState& app, const std::string& s) {
    std::lock_guard<std::mutex> lk(app.mtx);
    SYSTEMTIME st; GetLocalTime(&st);
    char ts[32]; snprintf(ts, sizeof(ts), "[%02d:%02d:%02d] ", st.wHour, st.wMinute, st.wSecond);
    app.logs.push_back(ts + s);
    if (app.logs.size() > 500) app.logs.erase(app.logs.begin(), app.logs.begin() + 200);
}
static void setStatus(AppState& app, const std::string& s) { std::lock_guard<std::mutex> lk(app.mtx); app.status = s; }
static std::string getStatus(AppState& app) { std::lock_guard<std::mutex> lk(app.mtx); return app.status; }
static std::string getExeDir() {
    wchar_t buf[MAX_PATH]; DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    return wideToUtf8(fs::path(std::wstring(buf, n)).parent_path().wstring());
}
static std::string shortPath(const AppState& app, const fs::path& p) {
    std::error_code ec;
    auto rel = fs::relative(p, fs::path(utf8ToWide(app.scriptsDir)), ec);
    if (!ec && !rel.empty()) {
        std::wstring w = rel.wstring();
        if (w.rfind(L"..", 0) != 0) return "scripts\\" + wideToUtf8(w);
    }
    return wideToUtf8(p.filename().wstring());
}
static std::string pickLuaFile(HWND hwnd, const std::string& scriptsDir) {
    wchar_t buf[MAX_PATH] = L"";
    std::wstring initial = utf8ToWide(scriptsDir);
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn); ofn.hwndOwner = hwnd; ofn.lpstrFile = buf; ofn.nMaxFile = MAX_PATH;
    ofn.lpstrInitialDir = initial.c_str();
    ofn.lpstrFilter = L"Lua / Luau (*.lua; *.luau)\0*.lua;*.luau\0";
    ofn.lpstrTitle = L"Выберите Lua-скрипт";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&ofn)) return "";
    return wideToUtf8(buf);
}
static bool selectScript(AppState& app, const fs::path& path) {
    std::string data;
    if (!Document::read(path, data)) {
        setStatus(app, "Не удалось прочитать файл: нужен UTF-8 до 4 МиБ");
        addLog(app, "open failed: " + wideToUtf8(path.wstring()));
        return false;
    }
    app.scriptPath = path;
    app.scriptName = wideToUtf8(path.filename().wstring());
    app.scriptText = std::move(data);
    setStatus(app, "Файл выбран: " + app.scriptName);
    addLog(app, "script: " + shortPath(app, path));
    return true;
}
static void injectScript(AppState& app) {
    if (app.busy.exchange(true)) return;
    if (!app.gameReady) {
        setStatus(app, app.gameStatus);
        addLog(app, "inject blocked: " + app.gameStatus);
        app.busy = false; return;
    }
    if (app.scriptPath.empty()) {
        setStatus(app, "Сначала выбери Lua-скрипт");
        app.busy = false; return;
    }
    setStatus(app, "Сборка скрипта...");
    std::string buildLog;
    const std::string tablesDir = (fs::path(app.rootDir) / "tables").string();
    BuildResult r = buildScript(app.scriptPath.string(), app.buildDir, tablesDir, [&](const std::string& s) {
        addLog(app, s);
        buildLog += s + "\n";
    });
    if (!r.ok) {
        setStatus(app, "Ошибка сборки: " + r.message);
        app.busy = false; return;
    }
    DWORD pid = app.gamePid;
    std::string msg; Offsets o;
    if (!autoDetectOffsets(pid, o, msg)) {
        setStatus(app, "Ошибка оффсетов: " + msg);
        addLog(app, "offsets: " + msg);
        app.busy = false; return;
    }
    app.loader.stopRequested = false;
    setStatus(app, "Внедрение в Roblox...");
    addLog(app, "inject into PID " + std::to_string(pid) + " (" + msg + ")");
    LoaderOptions opt;
    opt.pid = pid; opt.buildDir = app.buildDir; opt.settleSeconds = 3;
    opt.logFile = (fs::path(app.buildDir) / "loader.log").string();
    app.loader.start(opt, [&app](const std::string& s) {
        addLog(app, s);
        if (s.find("patched target modules") != std::string::npos) setStatus(app, "Цель пропатчена — ждём загрузки gate (старт матча / действие)");
        else if (s.find("patched candidate modules") != std::string::npos) setStatus(app, "Кандидаты пропатчены — ждём загрузки любого модуля игрой");
        else if (s.find("trigger appeared") != std::string::npos) setStatus(app, "Триггер сработал — загрузка подписанного payload...");
        else if (s.find("restored target modules after gate ready") != std::string::npos) setStatus(app, "Gate готов — нажми Insert в игре");
        else if (s.find("trigger patched") != std::string::npos) setStatus(app, "Payload загружается — дождись gate ready и нажми Insert");
        else if (s.find("bytecode rejected") != std::string::npos) setStatus(app, "Валидатор отклонил байткод");
        else if (s.find("target module not found") != std::string::npos) setStatus(app, "Цель не найдена — зайди в VoxelWars-лобби до старта матча");
        else if (s.find("timeout") != std::string::npos) setStatus(app, "Таймаут — зайди в лобби до старта матча и попробуй снова");
        else if (s.find("FAILED") != std::string::npos) setStatus(app, "Ошибка загрузчика");
    });
    app.busy = false;
}

static void applyStyle() {
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 10; s.ChildRounding = 10; s.FrameRounding = 8; s.PopupRounding = 8; s.GrabRounding = 8;
    s.WindowPadding = ImVec2(22, 18); s.FramePadding = ImVec2(12, 8); s.ItemSpacing = ImVec2(10, 10);
    s.Colors[ImGuiCol_WindowBg] = ImVec4(0.055f, 0.062f, 0.078f, 1.0f);
    s.Colors[ImGuiCol_ChildBg] = ImVec4(0.085f, 0.094f, 0.115f, 1.0f);
    s.Colors[ImGuiCol_FrameBg] = ImVec4(0.12f, 0.132f, 0.16f, 1.0f);
    s.Colors[ImGuiCol_Button] = ImVec4(0.16f, 0.42f, 0.85f, 1.0f);
    s.Colors[ImGuiCol_ButtonHovered] = ImVec4(0.25f, 0.52f, 0.95f, 1.0f);
    s.Colors[ImGuiCol_ButtonActive] = ImVec4(0.12f, 0.33f, 0.72f, 1.0f);
    s.Colors[ImGuiCol_Text] = ImVec4(0.93f, 0.95f, 0.98f, 1.0f);
    s.Colors[ImGuiCol_TextDisabled] = ImVec4(0.52f, 0.56f, 0.63f, 1.0f);
    s.Colors[ImGuiCol_Separator] = ImVec4(0.20f, 0.22f, 0.27f, 1.0f);
}
static bool BigButton(const char* label, ImVec2 size, ImVec4 col, ImVec4 hover) {
    ImGui::PushStyleColor(ImGuiCol_Button, col);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, hover);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(col.x * 0.8f, col.y * 0.8f, col.z * 0.8f, 1.0f));
    bool r = ImGui::Button(label, size);
    ImGui::PopStyleColor(3);
    return r;
}

static int runGui(AppState& app) {
    WNDCLASSEXW wc{ sizeof(wc) };
    wc.style = CS_CLASSDC; wc.lpfnWndProc = WndProc; wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"VobloxWindow";
    RegisterClassExW(&wc);
    HWND hwnd = CreateWindowW(wc.lpszClassName, L"Voblox — Lua Injector", WS_OVERLAPPEDWINDOW,
        200, 140, 720, 610, nullptr, nullptr, wc.hInstance, nullptr);
    app.hwnd = hwnd;
    if (!CreateDeviceD3D(hwnd)) { CleanupDeviceD3D(); UnregisterClassW(wc.lpszClassName, wc.hInstance); return 1; }
    ShowWindow(hwnd, SW_SHOWDEFAULT); UpdateWindow(hwnd);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    if (fs::exists("C:/Windows/Fonts/segoeui.ttf"))
        io.Fonts->AddFontFromFileTTF("C:/Windows/Fonts/segoeui.ttf", 17.0f, nullptr, io.Fonts->GetGlyphRangesCyrillic());
    applyStyle();
    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX11_Init(g_pd3dDevice, g_pd3dDeviceContext);

    bool done = false;
    auto lastCheck = std::chrono::steady_clock::now() - std::chrono::seconds(2);
    while (!done) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
            TranslateMessage(&msg); DispatchMessageW(&msg);
            if (msg.message == WM_QUIT) done = true;
        }
        if (closeRequested) {
            closeRequested = false;
            if (app.busy.load() || app.loader.running.load())
                MessageBoxW(hwnd, L"Идёт внедрение. Нажми «Остановить» перед выходом.", L"Voblox", MB_ICONWARNING);
            else done = true;
        }
        if (done) break;

        auto nowT = std::chrono::steady_clock::now();
        if (std::chrono::duration_cast<std::chrono::milliseconds>(nowT - lastCheck).count() > 500) {
            lastCheck = nowT;
            DWORD p = findLatestRobloxPid();
            app.gamePid = p; app.gameRunning = (p != 0);
            if (!app.gameRunning) {
                app.gameReady = false;
                app.gameStatus = "Roblox не запущен — запусти игру и зайди на сервер";
            } else {
                std::string why;
                app.gameReady = probeGame(p, &why);
                app.gameStatus = app.gameReady
                    ? ("Roblox в игре · PID " + std::to_string(p))
                    : ("Roblox открыт, но игра не готова: " + why);
            }
        }

        if (g_ResizeWidth != 0 && g_ResizeHeight != 0) {
            CleanupRenderTarget();
            g_pSwapChain->ResizeBuffers(0, g_ResizeWidth, g_ResizeHeight, DXGI_FORMAT_UNKNOWN, 0);
            g_ResizeWidth = g_ResizeHeight = 0;
            CreateRenderTarget();
        }
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(io.DisplaySize);
        ImGui::Begin("Voblox", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);

        ImGui::TextColored(ImVec4(0.98f, 0.62f, 0.16f, 1.0f), "VOBLOX");
        ImGui::SameLine();
        ImGui::TextDisabled("— Lua injector");
        ImGui::Separator();

        // Game status
        if (app.gameReady) ImGui::TextColored(ImVec4(0.35f, 0.85f, 0.45f, 1.0f), "● %s", app.gameStatus.c_str());
        else if (app.gameRunning) ImGui::TextColored(ImVec4(0.95f, 0.72f, 0.30f, 1.0f), "● %s", app.gameStatus.c_str());
        else ImGui::TextColored(ImVec4(0.85f, 0.38f, 0.38f, 1.0f), "● %s", app.gameStatus.c_str());

        ImGui::Dummy(ImVec2(0, 10));
        ImGui::TextUnformatted("1. Выбери Lua-скрипт");
        ImGui::BeginChild("filebox", ImVec2(0, 146), true);
        ImGui::TextColored(ImVec4(0.93f, 0.95f, 0.98f, 1.0f), "%s", app.scriptName.c_str());
        if (!app.scriptPath.empty()) ImGui::TextDisabled("%s", shortPath(app, app.scriptPath).c_str());
        else ImGui::TextDisabled("файл не выбран");
        if (BigButton("Выбрать .lua файл...", ImVec2(230, 36), ImVec4(0.16f, 0.42f, 0.85f, 1), ImVec4(0.25f, 0.52f, 0.95f, 1))) {
            std::string p = pickLuaFile(app.hwnd, app.scriptsDir);
            if (!p.empty()) selectScript(app, utf8ToWide(p));
        }
        ImGui::EndChild();

        ImGui::Dummy(ImVec2(0, 4));
        ImGui::TextUnformatted("2. Внедри в запущенную игру (после gate ready нажми Insert)");
        bool running = app.loader.running.load();
        if (running || app.busy.load()) {
            if (BigButton("Остановить", ImVec2(-1, 52), ImVec4(0.65f, 0.22f, 0.22f, 1), ImVec4(0.82f, 0.30f, 0.30f, 1))) {
                app.loader.stop(); setStatus(app, "Остановка...");
            }
        } else {
            bool canInject = app.gameReady && !app.scriptPath.empty();
            ImGui::BeginDisabled(!canInject);
            if (BigButton("Внедрить", ImVec2(-1, 52), ImVec4(0.16f, 0.58f, 0.32f, 1), ImVec4(0.22f, 0.72f, 0.40f, 1))) injectScript(app);
            ImGui::EndDisabled();
        }

        ImGui::Spacing();
        ImGui::TextWrapped("%s", getStatus(app).c_str());

        ImGui::Dummy(ImVec2(0, 4));
        ImGui::TextDisabled("Журнал");
        ImGui::BeginChild("log", ImVec2(0, 96), true, ImGuiWindowFlags_HorizontalScrollbar);
        {
            std::lock_guard<std::mutex> lk(app.mtx);
            for (auto& l : app.logs) ImGui::TextUnformatted(l.c_str());
            if (app.autoScroll && ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 30.0f) ImGui::SetScrollHereY(1.0f);
        }
        ImGui::EndChild();

        ImGui::End();
        ImGui::Render();
        const float clear_color[4] = { 0.04f, 0.045f, 0.055f, 1.0f };
        g_pd3dDeviceContext->OMSetRenderTargets(1, &g_mainRenderTargetView, nullptr);
        g_pd3dDeviceContext->ClearRenderTargetView(g_mainRenderTargetView, clear_color);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        g_pSwapChain->Present(1, 0);
    }

    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    CleanupDeviceD3D();
    DestroyWindow(hwnd);
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
    return 0;
}

int main(int argc, char** argv) {
    const std::string exeDir = getExeDir();
    const std::string tablesDir = (fs::path(exeDir) / "tables").string();
    if (argc >= 3 && std::string(argv[1]) == "--build") {
        std::string out = (argc >= 5 && std::string(argv[3]) == "--out") ? argv[4] : "";
        if (out.empty()) out = (fs::path(exeDir) / "out").string();
        BuildResult r = buildScript(argv[2], out, tablesDir, [](const std::string& s) { printf("%s\n", s.c_str()); });
        printf("%s\n", r.message.c_str());
        return r.ok ? 0 : 1;
    }
    if (argc >= 3 && std::string(argv[1]) == "--inject") {
        DWORD pid = 0; bool forceGeneric = false;
        for (int i = 3; i < argc; ++i) {
            if (std::string(argv[i]) == "--generic") forceGeneric = true;
            if (i + 1 < argc && std::string(argv[i]) == "--pid") pid = (DWORD)std::strtoul(argv[i + 1], nullptr, 10);
        }
        if (!pid) pid = findLatestRobloxPid();
        if (!pid) { fprintf(stderr, "no Roblox process found\n"); return 1; }
        std::string why;
        if (!probeGame(pid, &why)) { fprintf(stderr, "game not ready: %s\n", why.c_str()); return 1; }
        std::string out = (fs::path(exeDir) / "out").string();
        BuildResult r = buildScript(argv[2], out, tablesDir, [](const std::string& s) { printf("%s\n", s.c_str()); fflush(stdout); });
        if (!r.ok) { fprintf(stderr, "build failed: %s\n", r.message.c_str()); return 1; }
        Loader loader;
        LoaderOptions opt;
        opt.pid = pid; opt.buildDir = out; opt.settleSeconds = 3; opt.forceGeneric = forceGeneric;
        opt.logFile = (fs::path(out) / "loader.log").string();
        loader.start(opt, [](const std::string& s) { printf("%s\n", s.c_str()); fflush(stdout); });
        while (loader.running.load()) Sleep(50);
        return 0;
    }
    if (GetConsoleWindow()) ShowWindow(GetConsoleWindow(), SW_HIDE);
    AppState app;
    app.rootDir = getExeDir();
    app.scriptsDir = (fs::path(app.rootDir) / "scripts").string();
    app.buildDir = (fs::path(app.rootDir) / "out").string();
    fs::path initial;
    std::vector<fs::path> found;
    std::error_code ec;
    for (auto& e : fs::directory_iterator(app.scriptsDir, ec)) {
        if (!e.is_regular_file(ec)) continue;
        auto ext = e.path().extension().string();
        if (ext == ".lua" || ext == ".luau") found.push_back(e.path());
    }
    std::sort(found.begin(), found.end(), [&](const fs::path& a, const fs::path& b) {
        std::error_code e1, e2;
        auto ta = fs::last_write_time(a, e1), tb = fs::last_write_time(b, e2);
        if (e1 || e2 || ta == tb) return a.filename().string() < b.filename().string();
        return ta > tb;
    });
    if (!found.empty()) initial = found.front();
    if (!initial.empty()) selectScript(app, initial);
    else { setStatus(app, "Выбери Lua-скрипт и нажми «Внедрить»"); }
    if (argc >= 2 && std::string(argv[1]) != "--build") {
        fs::path argPath = fs::u8path(argv[1]);
        if (fs::is_regular_file(argPath)) selectScript(app, argPath);
    }
    addLog(app, "Voblox ready");
    return runGui(app);
}
