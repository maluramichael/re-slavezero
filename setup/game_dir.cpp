#include "game_dir.h"

#include <windows.h>

#include <shlobj.h>

#include <algorithm>
#include <fstream>
#include <string>
#include <utility>

#include "game_files.h"

namespace sz::setup {

const Language kLanguages[5] = {
    {L"english", L"English", L"ENGLISH", L"vo.zip", L"prologue.txt", L"credits.txt", LANG_ENGLISH},
    {L"german", L"Deutsch", L"GERMAN", L"vo_gr.zip", L"GermanPrologue.txt", L"GermanCredits.txt", LANG_GERMAN},
    {L"french", L"Fran\u00e7ais", L"FRENCH", L"vo_fr.zip", L"FrenchPrologue.txt", L"FrenchCredits.txt", LANG_FRENCH},
    {L"italian", L"Italiano", L"ITALIAN", L"vo_it.zip", L"ItalianPrologue.txt", L"ItalianCredits.txt", LANG_ITALIAN},
    {L"spanish", L"Espa\u00f1ol", L"SPANISH", L"vo_sp.zip", L"SpanishPrologue.txt", L"SpanishCredits.txt",
     LANG_SPANISH},
};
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

// The list of the files of a copy, one relative path per line.
const wchar_t kList[] = L"copied-files.txt";

std::wstring speech_of(const std::wstring& data, const Language& language) {
    return join(join(join(data, language.folder), L"data"), language.speech);
}

// The files of `folder` as (path, path below the copy).
void add_folder(const std::wstring& folder, const std::wstring& below,
                std::vector<std::pair<std::wstring, std::wstring>>& files) {
    WIN32_FIND_DATAW found;
    const HANDLE find = FindFirstFileW(join(folder, L"*").c_str(), &found);
    if (find == INVALID_HANDLE_VALUE) return;
    do {
        if (!(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
            files.emplace_back(join(folder, found.cFileName), join(below, found.cFileName));
    } while (FindNextFileW(find, &found));
    FindClose(find);
}

unsigned long long size_of(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA data = {};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data)) return 0;
    return (static_cast<unsigned long long>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
}

// What the list of a copy names: only what lies below the copy, whatever the file says.
std::vector<std::wstring> listed(const std::wstring& target) {
    std::vector<std::wstring> files;
    std::ifstream list(join(target, kList).c_str());
    for (std::string line; std::getline(list, line);)
        if (!line.empty() && line.find("..") == std::string::npos && line.find(':') == std::string::npos)
            files.emplace_back(line.begin(), line.end());
    return files;
}

void delete_copied(const std::wstring& file) {
    // A setup that was ended in the middle of a copy leaves a file as read-only as on the CD.
    SetFileAttributesW(file.c_str(), FILE_ATTRIBUTE_NORMAL);
    DeleteFileW(file.c_str());
}

struct Copying {
    const Progress* progress;
    unsigned long long done, total;
};

DWORD CALLBACK copied(LARGE_INTEGER, LARGE_INTEGER bytes, LARGE_INTEGER, LARGE_INTEGER, DWORD, DWORD, HANDLE, HANDLE,
                      LPVOID data) {
    const Copying& copying = *static_cast<Copying*>(data);
    return (*copying.progress)(copying.done + static_cast<unsigned long long>(bytes.QuadPart), copying.total)
               ? PROGRESS_CONTINUE
               : PROGRESS_CANCEL;
}

}  // namespace

std::wstring disc_data(const std::wstring& dir) {
    if (dir.empty()) return {};
    for (const wchar_t* below : {L"SETUP\\InstData\\GameData", L".."}) {
        const std::wstring data = join(dir, below);
        if (filled_file(join(data, L"COMMON\\Data\\dat.zip")) && !disc_languages(data).empty()) return data;
    }
    return {};
}

std::vector<int> disc_languages(const std::wstring& data) {
    std::vector<int> found;
    for (int i = 0; i < 5; ++i)
        if (filled_file(speech_of(data, kLanguages[i]))) found.push_back(i);
    return found;
}

bool may_copy_to(const std::wstring& target) {
    return filled_file(join(target, kList)) || !holds_a_game(target);
}

std::wstring copy_disc(const std::wstring& data, int language, const std::wstring& target, const Progress& progress) {
    const std::wstring common = join(data, L"COMMON");
    std::vector<std::pair<std::wstring, std::wstring>> files;
    add_folder(join(common, L"Data"), L"Data", files);
    add_folder(join(common, L"Missions"), L"Missions", files);
    files.emplace_back(join(data, L"MUSIC\\data\\music.zip"), L"Data\\music.zip");
    files.emplace_back(speech_of(data, kLanguages[language]), std::wstring(L"Data\\") + kLanguages[language].speech);
    for (const wchar_t* text : {kLanguages[language].prologue, kLanguages[language].credits})
        files.emplace_back(join(common, text), text);
    files.emplace_back(join(common, L"szOptions.ini"), L"szOptions.ini");

    for (const wchar_t* folder : {L"", L"Data", L"Missions"}) CreateDirectoryW(join(target, folder).c_str(), nullptr);
    Copying copying{&progress, 0, 0};
    // What an older copy had and this one has not (another language) goes first, the new list would forget it.
    for (const std::wstring& old : listed(target))
        if (std::none_of(files.begin(), files.end(), [&](const auto& file) { return file.second == old; }))
            delete_copied(join(target, old));
    // The list first: whatever a broken copy leaves can then be taken away again. The names of the disc are ASCII.
    std::ofstream list(join(target, kList).c_str(), std::ios::trunc);
    for (const auto& file : files) {
        for (const wchar_t c : file.second) list.put(static_cast<char>(c));
        list.put('\n');
        copying.total += size_of(file.first);
    }
    list.close();
    if (!list) return L"Cannot write to " + target + L".";

    for (const auto& file : files) {
        const std::wstring to = join(target, file.second);
        SetFileAttributesW(to.c_str(), FILE_ATTRIBUTE_NORMAL);  // CopyFile does not write over a read-only file
        if (!CopyFileExW(file.first.c_str(), to.c_str(), copied, &copying, nullptr, 0))
            return GetLastError() == ERROR_REQUEST_ABORTED
                       ? std::wstring(L"Copying the game was cancelled.")
                       : L"Cannot copy " + file.first + L" to " + to +
                             L". Is re-slavezero still running, the disc unreadable or the drive full?";
        SetFileAttributesW(to.c_str(), FILE_ATTRIBUTE_NORMAL);  // files from a CD are read-only
        copying.done += size_of(to);
    }
    // As the original, the engine takes its language from here.
    const std::wstring options = join(target, L"szOptions.ini");
    if (!WritePrivateProfileStringW(L"Localization", L"Version", std::to_wstring(language).c_str(), options.c_str()))
        return L"Cannot write " + options + L".";
    return {};
}

void remove_disc_copy(const std::wstring& target) {
    if (!filled_file(join(target, kList))) return;
    for (const std::wstring& file : listed(target)) delete_copied(join(target, file));
    DeleteFileW(join(target, kList).c_str());
    for (const wchar_t* folder : {L"Data", L"Missions", L""}) RemoveDirectoryW(join(target, folder).c_str());
}

// ponytail: presence only, no hashes: the engine reads data, not the exe, and the other releases are not measured.
std::wstring missing_file(const std::wstring& dir) {
    for (const char* name : kGameFiles) {
        std::wstring file(name, name + std::char_traits<char>::length(name));
        std::replace(file.begin(), file.end(), L'/', L'\\');
        if (dir.empty() || !filled_file(join(dir, file))) return file;
    }
    return {};
}

std::wstring missing_sound(const std::wstring& dir) {
    std::wstring missing = filled_file(join(dir, L"Data\\music.zip")) ? L"" : L"Data\\music.zip";
    // The speech of any language will do: the engine takes what there is.
    for (const Language& language : kLanguages)
        if (filled_file(join(join(dir, L"Data"), language.speech))) return missing;
    return missing + (missing.empty() ? L"" : L", ") + L"Data\\vo.zip";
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
    // Last the disc or a mounted image. Only CD drives: an installed game comes first, and other drives may be slow.
    const DWORD drives = GetLogicalDrives();
    for (int i = 0; i < 26; ++i) {
        const std::wstring root{static_cast<wchar_t>(L'A' + i), L':', L'\\'};
        if ((drives >> i & 1) && GetDriveTypeW(root.c_str()) == DRIVE_CDROM && !disc_data(root).empty())
            dirs.push_back(root);
    }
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
