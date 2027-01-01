#pragma once
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <string>

struct Document {
    std::filesystem::path path;
    std::string text, saved;
    static constexpr size_t limit = 4 * 1024 * 1024;

    bool dirty() const { return text != saved; }

    static bool valid(const std::string& data) {
        return data.size() <= limit && data.find('\0') == std::string::npos &&
            (data.empty() || MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, data.data(), (int)data.size(), nullptr, 0) > 0);
    }

    static bool read(const std::filesystem::path& file, std::string& data) {
        std::ifstream in(file, std::ios::binary | std::ios::ate);
        const std::streamoff size = in.tellg();
        if (size < 0 || size > (std::streamoff)limit) return false;
        data.resize((size_t)size);
        in.seekg(0);
        if (!in.read(data.data(), size)) return false;
        return in.peek() == EOF && !in.bad() && valid(data);
    }

    bool open(const std::filesystem::path& file) {
        std::string data;
        if (!read(file, data)) return false;
        path = file;
        saved = text = std::move(data);
        return true;
    }

    bool matchesDisk() const {
        std::string data;
        return !path.empty() && read(path, data) && data == saved;
    }

    bool save() {
        if (!valid(text) || !matchesDisk()) return false;
        if (!dirty()) return true;
        // Write next to the original so replacement never crosses volumes.
        wchar_t tmp[MAX_PATH];
        if (!GetTempFileNameW(path.parent_path().c_str(), L"vbx", 0, tmp)) return false;
        std::ofstream out(std::filesystem::path(tmp), std::ios::binary);
        out.write(text.data(), text.size());
        out.close();
        if (!out || !matchesDisk() || !ReplaceFileW(path.c_str(), tmp, nullptr, 0, nullptr, nullptr)) {
            DeleteFileW(tmp);
            return false;
        }
        saved = text;
        return true;
    }
};
