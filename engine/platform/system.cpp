#include "platform/system.h"

#include <windows.h>

#include <cstdlib>
#include <stdexcept>

namespace sz {

std::string exe_folder() {
    char path[MAX_PATH] = {};
    const DWORD length = GetModuleFileNameA(nullptr, path, MAX_PATH);
    const std::string exe(path, length);
    return exe.substr(0, exe.find_last_of("\\/") + 1);
}

bool file_exists(const std::string& path) {
    return GetFileAttributesA(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

void delete_file(const std::string& path) {
    DeleteFileA(path.c_str());
}

bool replace_file(const std::string& fresh, const std::string& path) {
    return MoveFileExA(fresh.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
}

bool modified_at(const std::string& path, std::tm& when) {
    WIN32_FILE_ATTRIBUTE_DATA file = {};
    SYSTEMTIME utc = {}, at = {};
    if (!GetFileAttributesExA(path.c_str(), GetFileExInfoStandard, &file) ||
        !FileTimeToSystemTime(&file.ftLastWriteTime, &utc) || !SystemTimeToTzSpecificLocalTime(nullptr, &utc, &at))
        return false;
    when = {};
    when.tm_year = at.wYear - 1900;
    when.tm_mon = at.wMonth - 1;
    when.tm_mday = at.wDay;
    when.tm_hour = at.wHour;
    when.tm_min = at.wMinute;
    when.tm_sec = at.wSecond;
    return true;
}

std::FILE* create_file(const std::wstring& path) {
    std::FILE* out = nullptr;
    return _wfopen_s(&out, path.c_str(), L"wb") == 0 ? out : nullptr;
}

std::string narrow(const std::wstring& text, const char* what) {
    // ponytail: folder in the ANSI code page, as the file functions take it; wide paths if one ever fails.
    char out[MAX_PATH] = {};
    if (!WideCharToMultiByte(CP_ACP, 0, text.c_str(), -1, out, MAX_PATH, nullptr, nullptr))
        throw std::runtime_error(std::string(what) + ": name too long");
    return out;
}

uint32_t ticks() {
    return GetTickCount();
}

void sleep_ms(int milliseconds) {
    Sleep(static_cast<DWORD>(milliseconds));
}

void enter_background_mode() {
    _putenv_s("SLAVEZERO_BACKGROUND", "1");
}

void show_error(const char* text) {
    MessageBoxA(nullptr, text, "re-slavezero", MB_ICONERROR);
}

}  // namespace sz
