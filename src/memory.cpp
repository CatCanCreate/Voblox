#include "memory.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <thread>
#include <regex>
#include <psapi.h>

namespace fs = std::filesystem;
using namespace std::chrono_literals;

Offsets defaultOffsets() { return Offsets{}; }

static const Offsets* findProfileByVersion(const std::string& ver, bool& exact) {
    static const Offsets cur{};
    exact = (ver == cur.profile);
    return &cur;
}

uintptr_t mainModuleBase(HANDLE h) {
    if (!h) return 0;
    HMODULE mods[8]{};
    DWORD needed = 0;
    if (!EnumProcessModulesEx(h, mods, sizeof(mods), &needed, LIST_MODULES_ALL) || needed == 0) return 0;
    MODULEINFO mi{};
    if (!GetModuleInformation(h, mods[0], &mi, sizeof(mi))) return 0;
    return (uintptr_t)mi.lpBaseOfDll;
}

bool ProcessMem::open(DWORD p) {
    close();
    pid = p;
    h = OpenProcess(0x0438, FALSE, pid);
    if (!h) { lastError = "OpenProcess failed"; return false; }
    std::string ver = detectProfile();
    bool exact = false;
    O = *findProfileByVersion(ver, exact);
    uintptr_t b = mainModuleBase(h);
    if (b) O.base = b;
    return true;
}
void ProcessMem::close() { if (h) { CloseHandle(h); h = nullptr; } }

bool ProcessMem::read(uintptr_t addr, void* out, size_t n) const {
    if (!h || !addr) return false;
    SIZE_T got = 0;
    return ReadProcessMemory(h, (LPCVOID)addr, out, n, &got) && got == n;
}
bool ProcessMem::write(uintptr_t addr, const void* data, size_t n) const {
    if (!h || !addr) return false;
    SIZE_T got = 0;
    if (WriteProcessMemory(h, (LPVOID)addr, data, n, &got) && got == n) return true;
    DWORD old = 0;
    if (!VirtualProtectEx(h, (LPVOID)addr, n, PAGE_READWRITE, &old)) return false;
    bool ok = WriteProcessMemory(h, (LPVOID)addr, data, n, &got) && got == n;
    VirtualProtectEx(h, (LPVOID)addr, n, old, &old);
    return ok;
}
uintptr_t ProcessMem::alloc(size_t n) const {
    if (!h) return 0;
    return (uintptr_t)VirtualAllocEx(h, nullptr, n, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
}
uint64_t ProcessMem::q(uintptr_t addr) const {
    uint64_t v = 0; read(addr, &v, 8); return v;
}
uint64_t ProcessMem::qa(uintptr_t addr, size_t n) const {
    if (n != 8) return 0; return q(addr);
}
std::string ProcessMem::rstr(uintptr_t addr) const {
    if (!addr) return "";
    uint8_t d[0x30]{};
    if (!read(addr, d, 0x18)) return "";
    uint32_t len = 0; memcpy(&len, d + 0x10, 4);
    if (len == 0 || len > 100000) return "";
    std::string s;
    s.resize((size_t)len);
    if (len >= 16) {
        uint64_t ptr = 0; memcpy(&ptr, d, 8);
        if (!read((uintptr_t)ptr, s.data(), (size_t)len)) return "";
    } else {
        if (!read(addr, s.data(), (size_t)len)) return "";
    }
    size_t z = s.find('\0'); if (z != std::string::npos) s.resize(z);
    return s;
}
std::string ProcessMem::procPath() const {
    wchar_t buf[1024]; DWORD sz = 1024;
    if (!h || !QueryFullProcessImageNameW(h, 0, buf, &sz)) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, buf, -1, nullptr, 0, nullptr, nullptr);
    std::string out(n > 0 ? n - 1 : 0, '\0');
    if (n > 1) WideCharToMultiByte(CP_UTF8, 0, buf, -1, out.data(), n, nullptr, nullptr);
    return out;
}
std::string ProcessMem::detectProfile() const {
    std::string p = procPath();
    std::smatch mt;
    std::regex re("version-[0-9a-f]+", std::regex::icase);
    if (std::regex_search(p, mt, re)) return mt.str();
    return "";
}

std::string InstanceTree::name(uintptr_t inst) const {
    if (!inst) return "";
    return m.rstr((uintptr_t)m.q(inst + m.O.name));
}
std::string InstanceTree::className(uintptr_t inst) const {
    if (!inst) return "?";
    uintptr_t cd = (uintptr_t)m.q(inst + m.O.classDesc);
    if (!cd) return "?";
    return m.rstr((uintptr_t)m.q(cd + m.O.className));
}
std::vector<uintptr_t> InstanceTree::kids(uintptr_t inst) const {
    std::vector<uintptr_t> res;
    if (!inst) return res;
    uintptr_t lp = (uintptr_t)m.q(inst + m.O.children);
    if (!lp) return res;
    uintptr_t s = (uintptr_t)m.q(lp), e = (uintptr_t)m.q(lp + 8);
    if (!s || !e || e < s || e - s > 0x1000000) return res;
    uint64_t n = std::min<uint64_t>((e - s) / 0x10, 5000);
    for (uint64_t j = 0; j < n; ++j) {
        uintptr_t c = (uintptr_t)m.q(s + j * 0x10);
        if (c) res.push_back(c);
    }
    return res;
}
uintptr_t InstanceTree::child(uintptr_t inst, const std::string& n) const {
    for (auto c : kids(inst)) if (name(c) == n) return c;
    return 0;
}
InstanceTree::DmParts InstanceTree::dmParts() const {
    DmParts p;
    uintptr_t fake = (uintptr_t)m.q((uintptr_t)m.O.base + m.O.fakeDm);
    if (!fake) return p;
    p.dm = (uintptr_t)m.q(fake + m.O.dmOffset);
    if (!p.dm) return p;
    p.ws = child(p.dm, "Workspace");
    uintptr_t sp = child(p.dm, "StarterPlayer");
    p.sps = sp ? child(sp, "StarterPlayerScripts") : 0;
    uintptr_t pl = child(p.dm, "Players");
    p.lp = pl ? (uintptr_t)m.q(pl + m.O.localPlayer) : 0;
    p.live = p.lp ? child(p.lp, "PlayerScripts") : 0;
    p.character = p.lp ? (uintptr_t)m.q(p.lp + m.O.character) : 0;
    return p;
}

// ---------------- compression (RSB1 + XXH32 + ZSTD) ----------------
struct Codec {
    using FnXXH32 = unsigned (*)(const void*, size_t, unsigned);
    using FnBound = size_t (*)(size_t);
    using FnCompress = size_t (*)(void*, size_t, const void*, size_t, int);
    FnXXH32 xxh32 = nullptr;
    FnBound bound = nullptr;
    FnCompress compress = nullptr;
    bool loaded = false;
    bool load() {
        if (loaded) return xxh32 && bound && compress;
        loaded = true;
        wchar_t exeBuf[MAX_PATH]; DWORD n = GetModuleFileNameW(nullptr, exeBuf, MAX_PATH);
        fs::path exeDir = fs::path(std::wstring(exeBuf, n)).parent_path();
        auto loadDll = [&](const wchar_t* name) -> HMODULE {
            std::wstring p = (exeDir / "lib" / name).wstring();
            HMODULE h = LoadLibraryW(p.c_str());
            if (!h) h = LoadLibraryW(name);
            return h;
        };
        HMODULE hx = loadDll(L"xxhash.dll");
        HMODULE hz = loadDll(L"zstd.dll");
        if (hx) xxh32 = (FnXXH32)GetProcAddress(hx, "XXH32");
        if (hz) {
            bound = (FnBound)GetProcAddress(hz, "ZSTD_compressBound");
            compress = (FnCompress)GetProcAddress(hz, "ZSTD_compress");
        }
        return xxh32 && bound && compress;
    }
};
static Codec g_codec;

static std::string compressRSB1(const std::string& raw) {
    if (!g_codec.load()) return "";
    size_t boundLen = g_codec.bound(raw.size());
    std::vector<uint8_t> buf(boundLen + 8);
    memcpy(buf.data(), "RSB1", 4);
    uint32_t sz = (uint32_t)raw.size();
    memcpy(buf.data() + 4, &sz, 4);
    size_t cs = g_codec.compress(buf.data() + 8, boundLen, raw.data(), raw.size(), 22);
    size_t total = cs + 8;
    if (cs == 0 || cs > boundLen) return "";
    buf.resize(total);
    uint32_t key = g_codec.xxh32(buf.data(), total, 42);
    uint8_t kb[4]; memcpy(kb, &key, 4);
    for (size_t i = 0; i < total; ++i) buf[i] ^= (uint8_t)(kb[i % 4] + i * 41);
    return std::string((char*)buf.data(), total);
}

// ---------------- Loader ----------------
struct Backup {
    uintptr_t node = 0;
    uintptr_t inst = 0;
    uintptr_t parent = 0;
    uint8_t data[8]{}, size[8]{}, cap[8]{}, flag[4]{};
    std::string modName;
    std::vector<uint8_t> origNode;
};

static uint64_t splitmix64(uint64_t& x) {
    uint64_t z = (x += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

void Loader::start(const LoaderOptions& opt, LogFn log) {
    if (running.exchange(true)) return;
    stopRequested = false;
    std::thread([this, opt, log]() { run(opt, log); running = false; }).detach();
}
void Loader::stop() { stopRequested = true; }

void Loader::run(LoaderOptions opt, LogFn rawLog) {
    std::mutex logMtx;
    std::ofstream logFile;
    if (!opt.logFile.empty()) logFile.open(opt.logFile, std::ios::binary | std::ios::trunc);
    auto log = [&](const std::string& s) {
        std::lock_guard<std::mutex> lk(logMtx);
        if (logFile) { logFile << s << "\n"; logFile.flush(); }
        if (rawLog) rawLog(s);
    };
    auto stop = [&]() { return stopRequested.load(); };
    ProcessMem m;
    if (!m.open(opt.pid)) { log(std::string("OpenProcess failed: ") + std::to_string(GetLastError())); return; }
    InstanceTree tree(m);
    log("profile " + m.O.profile + " (detected " + m.detectProfile() + ")");
    log("pid " + std::to_string(opt.pid));
    fs::path build = fs::absolute(opt.buildDir);
    auto readBin = [&](const fs::path& p) -> std::string {
        std::ifstream f(p, std::ios::binary);
        if (!f) return "";
        return std::string((std::istreambuf_iterator<char>(f)), {});
    };
    std::string payloadRaw = readBin(build / "payload.bin");
    if (payloadRaw.empty()) { log("missing " + (build / "payload.bin").string()); return; }
    std::string payloadBlob = compressRSB1(payloadRaw);
    if (payloadBlob.empty()) { log("compression failed (check lib/xxhash.dll, lib/zstd.dll)"); return; }
    std::string trigRaw = opt.forceGeneric ? readBin(build / "vw_trig.bin") : "";
    std::string emptyRaw = opt.forceGeneric ? readBin(build / "empty.bin") : "";
    std::string trigBlob = trigRaw.empty() ? "" : compressRSB1(trigRaw);
    std::string emptyBlob = emptyRaw.empty() ? "" : compressRSB1(emptyRaw);

    auto waitParts = [&](int secs, InstanceTree::DmParts& out) {
        auto t0 = std::chrono::steady_clock::now();
        while (!stop() && std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - t0).count() < secs) {
            out = tree.dmParts();
            if (out.ws && out.sps && out.live && out.character) return true;
            std::this_thread::sleep_for(20ms);
        }
        out = tree.dmParts();
        return out.ws && out.sps && out.live && out.character;
    };
    InstanceTree::DmParts parts;
    if (!waitParts(45, parts)) { log("timeout waiting DataModel/character"); return; }
    log("waiting settle " + std::to_string(opt.settleSeconds) + "s");
    for (int i = 0; i < opt.settleSeconds * 10 && !stop(); ++i) std::this_thread::sleep_for(100ms);
    parts = tree.dmParts();
    if (!parts.ws || !parts.dm) { log("DataModel lost"); return; }

    auto findNewestLog = [&]() -> fs::path {
        std::error_code ec;
        wchar_t buf[1024]; DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, 1024);
        if (!n) return {};
        fs::path dir = fs::path(std::wstring(buf, n)) / "Roblox" / "logs";
        fs::path best; fs::file_time_type bestT{};
        for (auto& e : fs::directory_iterator(dir, ec)) {
            if (!e.is_regular_file(ec)) continue;
            std::string fn = e.path().filename().string();
            if (fn.find("_Player_") == std::string::npos || fn.size() < 10 || fn.substr(fn.size() - 9) != "_last.log") continue;
            auto t = e.last_write_time(ec);
            if (ec) continue;
            if (best.empty() || t > bestT) { best = e.path(); bestT = t; }
        }
        return best;
    };

    // Fast path: VoxelWars-specific safe module (does not break UI/shop).
    std::vector<std::pair<uintptr_t, std::string>> targets;
    if (!opt.forceGeneric) {
        std::unordered_set<uintptr_t> seenNodes;
        auto collectTarget = [&](const std::string& wanted) {
            targets.clear(); seenNodes.clear();
            std::function<void(uintptr_t, const std::string&, int)> walk = [&](uintptr_t i, const std::string& path, int depth) {
                if (!i || depth > 10) return;
                for (auto c : tree.kids(i)) {
                    std::string nm = tree.name(c);
                    if (nm == "PlayerModule" || nm == "Voxel" || nm == "GameUI") continue;
                    std::string p = path.empty() ? nm : (path + "/" + nm);
                    if (tree.className(c) == "ModuleScript" && nm == wanted) {
                        uintptr_t nd = (uintptr_t)m.q(c + m.O.sourceNode);
                        if (nd && seenNodes.insert(nd).second) targets.emplace_back(c, p);
                    }
                    walk(c, p, depth + 1);
                }
            };
            walk(parts.sps, "", 0);
            walk(parts.live, "", 0);
        };
        collectTarget("HeliWreck");
        if (targets.empty()) collectTarget("BomberWreck");
    }
    if (!targets.empty()) {
        // Snapshot source-header region (+0x10..+0x47) so patch/restore is a single write.
        struct Saved { uintptr_t inst = 0, node = 0; uint8_t hdr[0x38]{}; };
        std::vector<Saved> saved;
        for (auto& t : targets) {
            uintptr_t inst = t.first;
            uintptr_t nd = (uintptr_t)m.q(inst + m.O.sourceNode);
            if (!nd) continue;
            uint8_t orig[0x38]{};
            if (!m.read(nd + m.O.sbTag, orig, sizeof(orig))) continue;
            uint32_t tag = 0; uint64_t size = 0, cap = 0;
            memcpy(&tag, orig, 4);
            memcpy(&size, orig + (m.O.sbSize - m.O.sbTag), 8);
            memcpy(&cap, orig + (m.O.sbCap - m.O.sbTag), 8);
            if (tag != 0 || size == 0 || size > cap || cap > 0x100000) continue;
            uintptr_t mem = m.alloc(payloadBlob.size());
            if (!mem) continue;
            m.write(mem, payloadBlob.data(), payloadBlob.size());
            uint64_t ptr = mem, sz = payloadBlob.size(), cp = payloadBlob.size();
            uint32_t fl = 4;
            uint8_t hdr[0x38]; memcpy(hdr, orig, sizeof(hdr));
            memcpy(hdr + (m.O.sbData - m.O.sbTag), &ptr, 8);
            memcpy(hdr + (m.O.sbSize - m.O.sbTag), &sz, 8);
            memcpy(hdr + (m.O.sbCap - m.O.sbTag), &cp, 8);
            memcpy(hdr + (m.O.sbFlag - m.O.sbTag), &fl, 4);
            if (!m.write(nd + m.O.sbTag, hdr, sizeof(hdr))) continue;
            Saved s; s.inst = inst; s.node = nd; memcpy(s.hdr, orig, sizeof(orig));
            saved.push_back(s);
            log("patched target module " + t.second + " inst " + std::to_string((uint64_t)inst));
        }
        if (saved.empty()) { log("failed to patch target modules"); return; }
        log("patched target modules " + std::to_string(saved.size()));
        auto restore = [&]() {
            for (auto& s : saved)
                m.write(s.node + m.O.sbTag, s.hdr, sizeof(s.hdr));
        };
        fs::path logPath = findNewestLog();
        uint64_t logOff = 0;
        if (!logPath.empty()) {
            std::error_code ec; auto sz = fs::file_size(logPath, ec); if (!ec) logOff = sz;
        }
        log("watching log " + logPath.string());
        auto t0 = std::chrono::steady_clock::now();
        bool gateReady = false;
        while (!stop()) {
            auto dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            if (dt > 300.0) break;
            fs::path cur = findNewestLog();
            if (!cur.empty() && cur != logPath) { logPath = cur; logOff = 0; }
            if (!logPath.empty()) {
                std::error_code ec; auto sz = fs::file_size(logPath, ec);
                if (!ec && sz > logOff) {
                    std::ifstream f(logPath, std::ios::binary);
                    if (f) {
                        f.seekg((std::streamoff)logOff);
                        std::string data((std::istreambuf_iterator<char>(f)), {});
                        logOff = sz;
                        if (data.find("bytecode corrupted") != std::string::npos || data.find("bytecode version mismatch") != std::string::npos) {
                            log("bytecode rejected by validator"); break;
                        }
                        if (data.find("[Voblox] gate ready") != std::string::npos) { gateReady = true; break; }
                    }
                }
            }
            std::this_thread::sleep_for(100ms);
        }
        restore();
        if (gateReady) {
            log("restored target modules after gate ready");
            log("payload ready: press Insert in game");
        } else {
            log(stop() ? "stopped" : "timeout waiting gate ready");
        }
        return;
    }

    // Generic path: patch a pool of game ModuleScripts with a signed one-shot trigger.
    if (!opt.forceGeneric) {
        // No known fast-path target in this game: load trigger artifacts and continue.
        trigRaw = readBin(build / "vw_trig.bin");
        emptyRaw = readBin(build / "empty.bin");
        trigBlob = trigRaw.empty() ? "" : compressRSB1(trigRaw);
        emptyBlob = emptyRaw.empty() ? "" : compressRSB1(emptyRaw);
    }
    if (trigBlob.empty()) { log("missing " + (build / "vw_trig.bin").string()); return; }

    struct Backup {
        uintptr_t inst = 0, node = 0, parent = 0;
        uint8_t hdr[0x38]{};
        std::vector<uint8_t> origNode;
        std::string modName;
    };
    std::vector<Backup> backups;
    std::unordered_set<uintptr_t> seenNodes, knownInst;
    std::vector<uint8_t> templateNode;
    int patched = 0;
    const int MAX_PATCH = 180;
    auto patchInst = [&](uintptr_t inst, const std::string& path) -> bool {
        if (patched >= MAX_PATCH) return false;
        std::string nm = tree.name(inst);
        if (nm.empty() || nm == "ModuleScript" || nm == "PlayerModule") return false;
        if (knownInst.count(inst)) return false;
        uintptr_t nd = (uintptr_t)m.q(inst + m.O.sourceNode);
        if (!nd || seenNodes.count(nd)) return false;
        knownInst.insert(inst);
        uint8_t orig[0x38]{};
        if (!m.read(nd + m.O.sbTag, orig, sizeof(orig))) return false;
        uint32_t tag = 0; uint64_t size = 0, cap = 0;
        memcpy(&tag, orig, 4);
        memcpy(&size, orig + (m.O.sbSize - m.O.sbTag), 8);
        memcpy(&cap, orig + (m.O.sbCap - m.O.sbTag), 8);
        if (tag != 0 || size == 0 || size > cap || cap > 0x100000) return false;
        Backup b; b.inst = inst; b.node = nd; b.parent = (uintptr_t)m.q(inst + m.O.parent); b.modName = nm;
        memcpy(b.hdr, orig, sizeof(orig));
        b.origNode.resize(0x100);
        if (!m.read(nd, b.origNode.data(), 0x100)) return false;
        uintptr_t mem = m.alloc(trigBlob.size());
        if (!mem) return false;
        m.write(mem, trigBlob.data(), trigBlob.size());
        uint8_t hdr[0x38]; memcpy(hdr, orig, sizeof(hdr));
        uint64_t ptr = mem, sz = trigBlob.size(), cp = trigBlob.size(); uint32_t fl = 4;
        memcpy(hdr + (m.O.sbData - m.O.sbTag), &ptr, 8);
        memcpy(hdr + (m.O.sbSize - m.O.sbTag), &sz, 8);
        memcpy(hdr + (m.O.sbCap - m.O.sbTag), &cp, 8);
        memcpy(hdr + (m.O.sbFlag - m.O.sbTag), &fl, 4);
        if (!m.write(nd + m.O.sbTag, hdr, sizeof(hdr))) return false;
        if (templateNode.empty()) templateNode = b.origNode;
        backups.push_back(std::move(b));
        seenNodes.insert(nd);
        ++patched;
        return true;
    };
    std::unordered_map<std::string, int> groupCounts;
    auto scanRoot = [&](uintptr_t root, int maxDepth) {
        if (!root) return;
        std::function<void(uintptr_t, const std::string&, int, const std::string&)> walk =
            [&](uintptr_t i, const std::string& path, int depth, const std::string& group) {
            if (!i || depth > maxDepth || patched >= MAX_PATCH) return;
            for (auto c : tree.kids(i)) {
                std::string nm = tree.name(c);
                if (nm == "PlayerModule" || nm == "CoreGui" || nm == "Packages" || nm == "CmdrClient" ||
                    nm == "ShowcaseDancers" || nm == "Resources" || nm == "Voxel") continue;
                std::string p = path.empty() ? nm : (path + "/" + nm);
                std::string g = depth == 0 ? nm : group;
                if (depth == 0) groupCounts[g] = 0;
                if (groupCounts[g] >= 30) continue;
                if (tree.className(c) == "ModuleScript" && patchInst(c, p)) ++groupCounts[g];
                walk(c, p, depth + 1, g);
            }
        };
        walk(root, "", 0, "");
    };
    scanRoot(parts.sps, 10);
    scanRoot(parts.live, 10);
    // Do not patch Character/Backpack modules: they can be destroyed/recreated on
    // death/respawn and a patched node would be freed by the engine while armed.
    scanRoot(tree.child(parts.dm, "StarterPack"), 8);
    scanRoot(tree.child(parts.dm, "StarterGui"), 10);
    scanRoot(tree.child(parts.dm, "ReplicatedFirst"), 6);
    if (patched < MAX_PATCH) scanRoot(tree.child(parts.dm, "ReplicatedStorage"), 8);
    if (backups.empty()) { log("no candidate modules"); return; }
    log("patched candidate modules " + std::to_string(backups.size()));

    auto restoreAll = [&]() {
        for (auto& b : backups) {
            uintptr_t curNode = (uintptr_t)m.q(b.inst + m.O.sourceNode);
            if (curNode != b.node) continue;
            m.write(b.node + m.O.sbTag, b.hdr, sizeof(b.hdr));
        }
    };
    auto clearCore = [&](uintptr_t inst) {
        for (int k = 0; k < 3; ++k) {
            uint8_t x = 0;
            if (m.read(inst + m.O.coreBits[k], &x, 1)) { x &= 0xfe; m.write(inst + m.O.coreBits[k], &x, 1); }
        }
    };
    auto writeNodeFor = [&](uintptr_t inst, const std::vector<uint8_t>& baseNode, const std::string& blob, uint64_t idx) -> bool {
        std::vector<uint8_t> src = baseNode;
        if (src.size() < 0x100) src.resize(0x100, 0);
        uint64_t seed = 0x12345678ULL + idx * 0x9e3779b97f4a7c15ULL;
        uint64_t a = splitmix64(seed), b = splitmix64(seed);
        memcpy(src.data(), &a, 8); memcpy(src.data() + 8, &b, 8);
        uint32_t z = 0; memcpy(src.data() + m.O.sbTag, &z, 4);
        uint64_t c = splitmix64(seed); memcpy(src.data() + 0x14, &c, 4);
        uint64_t id = 0x7300 + idx; memcpy(src.data() + m.O.sbId, &id, 8);
        if (!blob.empty()) {
            uintptr_t mem = m.alloc(blob.size());
            if (!mem) return false;
            m.write(mem, blob.data(), blob.size());
            uint64_t ptr = mem, sz = blob.size(), cp = blob.size(); uint32_t fl = 4;
            memcpy(src.data() + m.O.sbData, &ptr, 8);
            memcpy(src.data() + m.O.sbSize, &sz, 8);
            memcpy(src.data() + m.O.sbCap, &cp, 8);
            memcpy(src.data() + m.O.sbFlag, &fl, 4);
        }
        uintptr_t node = m.alloc(0x100);
        if (!node) return false;
        m.write(node, src.data(), src.size());
        m.write(inst + m.O.sourceNode, &node, 8);
        clearCore(inst);
        return true;
    };
    auto backupByName = [&](const std::string& nm) -> int {
        for (size_t i = 0; i < backups.size(); ++i) if (backups[i].modName == nm) return (int)i;
        return -1;
    };
    std::unordered_set<uintptr_t> initWs;
    for (auto c : tree.kids(parts.ws)) initWs.insert(c);
    std::unordered_set<uintptr_t> handledO, handledM;
    struct PendingNode { uintptr_t inst = 0, oldNode = 0; std::chrono::steady_clock::time_point due{}; };
    std::vector<PendingNode> pendingO, pendingM;
    auto restorePendingO = [&](bool force) {
        auto now = std::chrono::steady_clock::now();
        for (size_t i = 0; i < pendingO.size();) {
            if (force || now >= pendingO[i].due) {
                if (pendingO[i].oldNode) m.write(pendingO[i].inst + m.O.sourceNode, &pendingO[i].oldNode, 8);
                pendingO.erase(pendingO.begin() + (ptrdiff_t)i);
            } else ++i;
        }
    };
    auto restorePendingM = [&]() {
        for (auto& p : pendingM)
            if (p.oldNode) m.write(p.inst + m.O.sourceNode, &p.oldNode, 8);
        pendingM.clear();
    };
    int origIdx = 1;
    auto takePlaceholders = [&]() -> bool {
        std::vector<std::pair<uintptr_t, int>> origs;
        std::vector<uintptr_t> loaders;
        for (auto c : tree.kids(parts.ws)) {
            if (initWs.count(c) || handledO.count(c) || handledM.count(c)) continue;
            if (tree.className(c) != "ModuleScript") continue;
            std::string nm = tree.name(c);
            if (nm == "ModuleScript") loaders.push_back(c);
            else {
                int bi = backupByName(nm);
                if (bi >= 0) origs.emplace_back(c, bi);
            }
        }
        return !origs.empty() && !loaders.empty();
    };
    auto handlePlaceholders = [&](bool first) -> bool {
        std::vector<std::pair<uintptr_t, int>> origs;
        std::vector<uintptr_t> loaders;
        for (auto c : tree.kids(parts.ws)) {
            if (initWs.count(c) || handledO.count(c) || handledM.count(c)) continue;
            if (tree.className(c) != "ModuleScript") continue;
            std::string nm = tree.name(c);
            if (nm == "ModuleScript") loaders.push_back(c);
            else {
                int bi = backupByName(nm);
                if (bi >= 0) origs.emplace_back(c, bi);
            }
        }
        if (origs.empty() || loaders.empty()) return false;
        if (first) restoreAll();
        auto now = std::chrono::steady_clock::now();
        for (auto& pr : origs) {
            uintptr_t o = pr.first; int bi = pr.second;
            handledO.insert(o);
            uintptr_t oldNode = (uintptr_t)m.q(o + m.O.sourceNode);
            bool ok = writeNodeFor(o, backups[bi].origNode, "", (uint64_t)origIdx++);
            if (ok && oldNode) pendingO.push_back({o, oldNode, now + 2s});
            log(std::string(ok ? "patched orig placeholder " : "failed orig placeholder ") + backups[bi].modName + " inst " + std::to_string((uint64_t)o));
        }
        for (size_t i = 0; i < loaders.size(); ++i) {
            uintptr_t mm = loaders[i];
            handledM.insert(mm);
            uintptr_t oldNode = (uintptr_t)m.q(mm + m.O.sourceNode);
            if (i == 0) {
                bool ok = writeNodeFor(mm, templateNode, payloadBlob, 9000);
                if (ok && oldNode) pendingM.push_back({mm, oldNode, {}});
                log(std::string(ok ? "patched payload (signed)" : "failed patching payload") + " inst " + std::to_string((uint64_t)mm));
            } else if (!emptyBlob.empty()) {
                bool ok = writeNodeFor(mm, templateNode, emptyBlob, 9500 + i);
                if (ok && oldNode) pendingM.push_back({mm, oldNode, {}});
                if (ok) log("neutralized extra loader");
            }
        }
        return true;
    };

    fs::path logPath = findNewestLog();
    uint64_t logOff = 0;
    if (!logPath.empty()) {
        std::error_code ec; auto sz = fs::file_size(logPath, ec); if (!ec) logOff = sz;
    }
    auto checkLog = [&]() -> int {
        fs::path cur = findNewestLog();
        if (!cur.empty() && cur != logPath) { logPath = cur; logOff = 0; }
        if (logPath.empty()) return 0;
        std::error_code ec; auto sz = fs::file_size(logPath, ec);
        if (ec || sz <= logOff) return 0;
        std::ifstream f(logPath, std::ios::binary);
        if (!f) return 0;
        f.seekg((std::streamoff)logOff);
        std::string data((std::istreambuf_iterator<char>(f)), {});
        logOff = sz;
        if (data.find("bytecode corrupted") != std::string::npos || data.find("bytecode version mismatch") != std::string::npos) return -1;
        if (data.find("[Voblox] gate ready") != std::string::npos) return 1;
        return 0;
    };

    auto t0 = std::chrono::steady_clock::now();
    bool triggered = false; double dt = 0;
    while (!stop()) {
        auto now = std::chrono::steady_clock::now();
        dt = std::chrono::duration<double>(now - t0).count();
        if (dt > 240.0) break;
        if (takePlaceholders()) { triggered = handlePlaceholders(true); if (triggered) break; }
        std::this_thread::sleep_for(2ms);
    }
    if (!triggered) {
        restoreAll();
        log(stop() ? "stopped" : "timeout waiting trigger");
        return;
    }
    log("trigger appeared " + std::to_string(dt) + " (generic path)");
    bool gateReady = false; bool rejected = false;
    auto t1 = std::chrono::steady_clock::now();
    while (!stop()) {
        handlePlaceholders(false);
        restorePendingO(false);
        int st = checkLog();
        if (st == 1) { gateReady = true; break; }
        if (st == -1) { rejected = true; break; }
        auto el = std::chrono::duration<double>(std::chrono::steady_clock::now() - t1).count();
        if (el > 20.0) break;
        std::this_thread::sleep_for(10ms);
    }
    handlePlaceholders(false);
    restorePendingO(true);
    restorePendingM();
    if (rejected) { log("bytecode rejected by validator"); return; }
    if (gateReady) {
        log("restored target modules after gate ready");
        log("payload ready: press Insert in game");
    } else {
        log("trigger patched; waiting for [Voblox] gate ready in game log");
    }
}

static bool gameState(const ProcessMem& m, const InstanceTree& tree, std::string* why) {
    auto parts = tree.dmParts();
    if (!parts.dm || !parts.ws) {
        if (why) *why = "игра ещё не загружена (DataModel/Workspace недоступны)";
        return false;
    }
    std::string dmName = tree.name(parts.dm);
    std::string dmClass = tree.className(parts.dm);
    std::string wsName = tree.name(parts.ws);
    if (dmClass != "DataModel" || wsName != "Workspace") {
        if (why) *why = "игра ещё не загружена (нет DataModel/Workspace)";
        return false;
    }
    if (dmName == "App") {
        if (why) *why = "Roblox открыт, но вход в игру не выполнен (меню Roblox)";
        return false;
    }
    if (!parts.lp || !parts.character) {
        if (why) *why = "игра загружается: ждём LocalPlayer/персонажа";
        return false;
    }
    return true;
}

bool probeGame(DWORD pid, std::string* status) {
    ProcessMem m;
    if (!m.open(pid)) {
        if (status) *status = "нет доступа к процессу Roblox";
        return false;
    }
    InstanceTree tree(m);
    return gameState(m, tree, status);
}

bool autoDetectOffsets(DWORD pid, Offsets& out, std::string& message) {
    ProcessMem m;
    if (!m.open(pid)) { message = "OpenProcess failed"; return false; }
    std::string ver = m.detectProfile();
    InstanceTree tree(m);
    if (!gameState(m, tree, &message)) return false;
    out = m.O;
    message = std::string("profile ") + out.profile + " OK" + (ver.empty() ? "" : (", client " + ver));
    return true;
}
