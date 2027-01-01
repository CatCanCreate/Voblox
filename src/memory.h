#pragma once
#include <windows.h>
#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>
#include <unordered_map>
#include <unordered_set>

struct Offsets {
    std::string profile = "version-dad5a61e875c45b3";
    uint64_t base = 0x7FF677540000ULL;
    uint64_t fakeDm = 0x940F410;
    uint64_t dmOffset = 0x1F8;
    uint64_t name = 0x68;
    uint64_t children = 0x70;
    uint64_t parent = 0x60;
    uint64_t classDesc = 0x18;
    uint64_t className = 0x08;
    uint64_t localPlayer = 0x118;
    uint64_t character = 0x2D0;
    uint64_t team = 0x310;
    uint64_t sourceNode = 0x120;
    uint64_t sbData = 0x18;
    uint64_t sbSize = 0x28;
    uint64_t sbCap = 0x30;
    uint64_t sbFlag = 0x40;
    uint64_t sbTag = 0x10;
    uint64_t sbId = 0x38;
    uint64_t coreBits[3] = {0x130, 0x2B0, 0x430};
};

Offsets defaultOffsets();
bool autoDetectOffsets(DWORD pid, Offsets& out, std::string& message);
bool probeGame(DWORD pid, std::string* status = nullptr);
uintptr_t mainModuleBase(HANDLE h);

class ProcessMem {
public:
    HANDLE h = nullptr;
    DWORD pid = 0;
    Offsets O;
    const char* lastError = nullptr;
    bool open(DWORD pid);
    void close();
    bool read(uintptr_t addr, void* out, size_t n) const;
    bool write(uintptr_t addr, const void* data, size_t n) const;
    uintptr_t alloc(size_t n) const;
    uint64_t q(uintptr_t addr) const;
    uint64_t qa(uintptr_t addr, size_t n) const; // reads 8 bytes if possible
    std::string rstr(uintptr_t addr) const;
    std::string procPath() const;
    std::string detectProfile() const;
};

class InstanceTree {
public:
    const ProcessMem& m;
    InstanceTree(const ProcessMem& mm) : m(mm) {}
    std::string name(uintptr_t inst) const;
    std::string className(uintptr_t inst) const;
    std::vector<uintptr_t> kids(uintptr_t inst) const;
    uintptr_t child(uintptr_t inst, const std::string& n) const;
    struct DmParts { uintptr_t dm=0, ws=0, sps=0, live=0, lp=0, character=0; };
    DmParts dmParts() const;
};

struct LoaderOptions {
    DWORD pid = 0;
    std::string buildDir;
    std::string logFile;
    int settleSeconds = 15;
    bool forceGeneric = false;
};

class Loader {
public:
    using LogFn = std::function<void(const std::string&)>;
    std::atomic<bool> running{false};
    std::atomic<bool> stopRequested{false};
    void start(const LoaderOptions& opt, LogFn log);
    void stop();
private:
    void run(LoaderOptions opt, LogFn log);
};
