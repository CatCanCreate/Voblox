#pragma once
#include <windows.h>
#include <string>

DWORD findLatestRobloxPid();
std::wstring utf8ToWide(const std::string& s);
std::string wideToUtf8(const std::wstring& s);
