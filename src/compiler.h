#pragma once
#include <string>
#include <vector>
#include <functional>

struct BuildResult {
    bool ok = false;
    int chunks = 0;
    std::string message;
};

using LogFn = std::function<void(const std::string&)>;

BuildResult buildScript(const std::string& scriptPath, const std::string& outDir,
                        const std::string& tablesDir, const LogFn& log);
std::string compileLuau(const std::string& source, bool encoded = true, std::string* err = nullptr);
