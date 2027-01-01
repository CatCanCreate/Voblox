#include "compiler.h"
#include "signer.h"
#include <windows.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "Luau/Compiler.h"
#include "Luau/BytecodeBuilder.h"
#include "Luau/BytecodeUtils.h"

namespace fs = std::filesystem;

class Enc227 final : public Luau::BytecodeEncoder {
    inline void encode(uint32_t* data, size_t count) override {
        for (size_t i = 0; i < count;) {
            auto& opcode = *reinterpret_cast<uint8_t*>(data + i);
            i += Luau::getOpLength(LuauOpcode(opcode));
            opcode *= 227;
        }
    }
};
static Enc227 g_enc;

static std::string compileLuauOpts(const std::string& source, bool encoded, int optLevel, int debugLevel, std::string* err) {
    Luau::CompileOptions opts;
    opts.optimizationLevel = optLevel;
    opts.debugLevel = debugLevel;
    std::string bc = Luau::compile(source, opts, {}, encoded ? &g_enc : nullptr);
    if (bc.empty() || bc[0] == '\0') {
        std::string msg = bc;
        msg.erase(std::remove(msg.begin(), msg.end(), '\0'), msg.end());
        if (msg.empty()) msg = "compile error";
        if (err) *err = msg;
        return {};
    }
    return bc;
}

std::string compileLuau(const std::string& source, bool encoded, std::string* err) {
    return compileLuauOpts(source, encoded, 1, 2, err);
}

static std::string wrapWithInsertGate(const std::string& script) {
    std::string body;
    size_t p = 0;
    while (p <= script.size()) {
        size_t e = script.find('\n', p);
        std::string line = (e == std::string::npos) ? script.substr(p) : script.substr(p, e - p);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        body += " ";
        body += line;
        body += "\n";
        if (e == std::string::npos) break;
        p = e + 1;
    }
    return
        "local __voblox_started = false\n"
        "local function __voblox_run()\n" + body + "end\n"
        "local __voblox_uis = game:GetService(\"UserInputService\")\n"
        "local function __voblox_trigger()\n"
        " if __voblox_started then return end\n"
        " __voblox_started = true\n"
        " print(\"[Voblox] Insert pressed -> start\")\n"
        " task.spawn(__voblox_run)\n"
        "end\n"
        "__voblox_uis.InputBegan:Connect(function(input, processed)\n"
        " if input.KeyCode == Enum.KeyCode.Insert then __voblox_trigger() end\n"
        "end)\n"
        "task.spawn(function()\n"
        " while not __voblox_started do\n"
        "  if __voblox_uis:IsKeyDown(Enum.KeyCode.Insert) then __voblox_trigger() break end\n"
        "  task.wait(0.05)\n"
        " end\n"
        "end)\n"
        "print(\"[Voblox] gate ready: press Insert\")\n"
        "wait(9e9)\n";
}

static bool writeFile(const fs::path& p, const std::string& data) {
    std::ofstream o(p, std::ios::binary | std::ios::trunc);
    if (!o) return false;
    o.write(data.data(), (std::streamsize)data.size());
    return (bool)o;
}

BuildResult buildScript(const std::string& scriptPath, const std::string& outDir,
                        const std::string& tablesDir, const LogFn& log) {
    BuildResult R;
    auto L = [&](const std::string& s) { if (log) log(s); };
    if (!fs::is_regular_file(scriptPath)) {
        R.message = "script not found: " + scriptPath;
        return R;
    }
    std::ifstream ifs(scriptPath, std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(ifs)), {});
    if (text.size() >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF)
        text.erase(0, 3);
    if (text.empty()) {
        R.message = "empty script";
        return R;
    }

    std::string gateSrc = wrapWithInsertGate(text);
    std::string err;
    std::string raw = compileLuauOpts(gateSrc, true, 1, 2, &err);
    if (raw.empty()) {
        R.message = "compile failed: " + err;
        return R;
    }
    L("compiled payload " + std::to_string(raw.size()) + " bytes");

    // Generic one-shot trigger: creates a placeholder m for the signed gate and
    // clones the original module instance to o so the game still gets the real result.
    std::string trigSrc =
        "local m=Instance.new(\"ModuleScript\",workspace)\n"
        "local o=script:Clone()\n"
        "o.Parent=workspace\n"
        "task.delay(2,require,m)\n"
        "wait(0.5)\n"
        "return require(o)\n";
    std::string trigRaw = compileLuauOpts(trigSrc, true, 2, 0, &err);
    if (trigRaw.empty()) { R.message = "trigger compile failed: " + err; return R; }
    std::string emptyRaw = compileLuauOpts("return true", true, 2, 0, &err);
    if (emptyRaw.empty()) { R.message = "empty compile failed: " + err; return R; }
    L("compiled trigger " + std::to_string(trigRaw.size()) + " bytes, empty " + std::to_string(emptyRaw.size()) + " bytes");

    std::string signedPayload, signedTrigger;
    try {
        Testing::Signer signer(tablesDir);
        auto signOne = [&](const std::string& input, std::string& outBuf, const char* what) -> bool {
            auto vec = signer.Sign(std::span<const uint8_t>(
                reinterpret_cast<const uint8_t*>(input.data()), input.size()));
            outBuf.assign(reinterpret_cast<const char*>(vec.data()), vec.size());
            if (!signer.Verify(std::span<const uint8_t>(vec.data(), vec.size()))) {
                R.message = std::string("local signature verification failed for ") + what;
                return false;
            }
            return true;
        };
        if (!signOne(raw, signedPayload, "payload")) return R;
        if (!signOne(trigRaw, signedTrigger, "trigger")) return R;
    } catch (const std::exception& e) {
        R.message = std::string("signer failed: ") + e.what();
        return R;
    }
    L("signed payload " + std::to_string(signedPayload.size()) + " bytes, signed trigger " + std::to_string(signedTrigger.size()) + " bytes");

    std::error_code ec;
    fs::path out(outDir);
    fs::create_directories(out, ec);
    // Remove legacy chunk-loader artifacts.
    fs::remove_all(out / "chunks", ec);
    for (const char* legacy : {"bootA.bin", "bootA.lua", "bootB.bin", "bootB.lua", "prefix.txt", "empty.lua", "payload_canon.bin"}) {
        fs::remove(out / legacy, ec);
    }
    if (!writeFile(out / "payload.bin", signedPayload)) { R.message = "failed writing payload.bin"; return R; }
    if (!writeFile(out / "payload.lua", gateSrc)) { R.message = "failed writing payload.lua"; return R; }
    if (!writeFile(out / "vw_trig.bin", signedTrigger)) { R.message = "failed writing vw_trig.bin"; return R; }
    if (!writeFile(out / "vw_trig.lua", trigSrc)) { R.message = "failed writing vw_trig.lua"; return R; }
    if (!writeFile(out / "empty.bin", emptyRaw)) { R.message = "failed writing empty.bin"; return R; }
    writeFile(out / "SOURCE.txt", fs::absolute(scriptPath).string() + "\n");

    R.ok = true;
    R.chunks = 1;
    R.message = "OK signed payload " + std::to_string(signedPayload.size()) + " bytes";
    L(R.message);
    return R;
}
