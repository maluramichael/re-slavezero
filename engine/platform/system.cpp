#include "platform/system.h"

#include <windows.h>

#include <cstdlib>

namespace sz {

std::string exe_folder() {
    wchar_t path[MAX_PATH] = {};
    const DWORD length = GetModuleFileNameW(nullptr, path, MAX_PATH);
    const std::string exe = narrow(std::wstring(path, length));
    return exe.substr(0, exe.find_last_of("\\/") + 1);
}

bool file_exists(const std::string& path) {
    return GetFileAttributesW(widen(path).c_str()) != INVALID_FILE_ATTRIBUTES;
}

void delete_file(const std::string& path) {
    DeleteFileW(widen(path).c_str());
}

bool replace_file(const std::string& fresh, const std::string& path) {
    return MoveFileExW(widen(fresh).c_str(), widen(path).c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
}

bool modified_at(const std::string& path, std::tm& when) {
    WIN32_FILE_ATTRIBUTE_DATA file = {};
    SYSTEMTIME utc = {}, at = {};
    if (!GetFileAttributesExW(widen(path).c_str(), GetFileExInfoStandard, &file) ||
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

std::string narrow(const std::wstring& text) {
    const int length = static_cast<int>(text.size());
    std::string out(
        static_cast<size_t>(WideCharToMultiByte(CP_UTF8, 0, text.data(), length, nullptr, 0, nullptr, nullptr)), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), length, &out[0], static_cast<int>(out.size()), nullptr, nullptr);
    return out;
}

std::wstring widen(const std::string& text) {
    const int length = static_cast<int>(text.size());
    std::wstring out(static_cast<size_t>(MultiByteToWideChar(CP_UTF8, 0, text.data(), length, nullptr, 0)), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), length, &out[0], static_cast<int>(out.size()));
    return out;
}

std::string narrow_fopen_name(const std::string& path) {
    const std::wstring wide = widen(path);
    char out[MAX_PATH] = {};
    // A path that does not fit leaves the name empty: then there is no log.
    WideCharToMultiByte(CP_ACP, 0, wide.c_str(), -1, out, MAX_PATH, nullptr, nullptr);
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
