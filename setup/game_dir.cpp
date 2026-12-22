#include "game_dir.h"

#include <windows.h>

#include <shlobj.h>

namespace sz::setup {
namespace {

std::wstring join(std::wstring dir, const std::wstring& name) {
    if (!dir.empty() && dir.back() != L'\\' && dir.back() != L'/') dir += L'\\';
    return dir + name;
}

bool filled_file(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA data = {};
    return GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data) != 0 &&
           !(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && (data.nFileSizeHigh || data.nFileSizeLow);
}

// A value of HKEY_LOCAL_MACHINE, `view` being KEY_WOW64_32KEY or KEY_WOW64_64KEY.
std::wstring machine_value(const wchar_t* key_name, const wchar_t* name, REGSAM view) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, key_name, 0, KEY_READ | view, &key) != ERROR_SUCCESS) return {};
    wchar_t value[MAX_PATH] = {};
    DWORD size = sizeof(value) - sizeof(wchar_t), type = 0;
    const LONG result = RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<BYTE*>(value), &size);
    RegCloseKey(key);
    return result == ERROR_SUCCESS && type == REG_SZ ? value : L"";
}

}  // namespace

// ponytail: presence only, no hashes: the engine reads data, not the exe, and the other releases are not measured.
std::wstring missing_file(const std::wstring& dir) {
    for (const wchar_t* file :
         {L"Data\\dat.zip", L"Data\\textures.zip", L"Data\\Gallery.zip", L"Data\\audio.zip", L"Data\\i_font_menu.txt",
          L"Missions\\m00_startup.zip", L"Missions\\m01_a.zip", L"Missions\\m01_b.zip"})
        if (dir.empty() || !filled_file(join(dir, file))) return file;
    return {};
}

std::wstring missing_sound(const std::wstring& dir) {
    std::wstring missing;
    for (const wchar_t* file : {L"Data\\music.zip", L"Data\\vo.zip"})
        if (!filled_file(join(dir, file))) missing += (missing.empty() ? L"" : L", ") + std::wstring(file);
    return missing;
}

std::vector<std::wstring> likely_game_dirs() {
    std::vector<std::wstring> dirs;
    const auto add = [&](const std::wstring& dir) {
        if (!dir.empty()) dirs.push_back(dir);
    };
    // GOG writes into the 32 bit view, Steam into the 64 bit one (XP ignores the flag).
    add(machine_value(L"SOFTWARE\\GOG.com\\Games\\1207662553", L"path", KEY_WOW64_32KEY));
    add(machine_value(L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Steam App 328470", L"InstallLocation",
                      KEY_WOW64_64KEY));
    wchar_t programs[MAX_PATH] = {};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_PROGRAM_FILES, nullptr, SHGFP_TYPE_CURRENT, programs)))
        add(join(programs, L"Infogrames\\Slave Zero"));  // install.ini of the CD
    return dirs;
}

bool is_full_path(const std::wstring& path) {
    return path.size() >= 3 &&
           ((path[1] == L':' && (path[2] == L'\\' || path[2] == L'/')) || (path[0] == L'\\' && path[1] == L'\\'));
}

bool holds_a_game(const std::wstring& dir) {
    return filled_file(join(dir, L"Data\\dat.zip"));
}

}  // namespace sz::setup
