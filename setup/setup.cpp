// re-slavezero-setup.exe: installs the engine and the launcher for the signed-in user (docs/installer.md).
//   re-slavezero-setup.exe                       window: choose the folders, Install, Uninstall
//   re-slavezero-setup.exe /S [/game <folder>] [/dir <folder>] [/desktop]      install without a window
//       /game may be the CD or its mounted image: the game is then copied to <install folder>\game, with the speech of
//       /lang english|german|french|italian|spanish (else the language of Windows, else the first of the disc).
//   re-slavezero-setup.exe /S /uninstall                                        uninstall without a window
//   /testroot <folder>   everything goes below this folder and the Apps entry to HKCU\Software\re-slavezero-test
//   /shot <file.bmp>     writes a picture of the window, shows nothing and ends
// Exit codes: 0 ok, 1 failed, 3 no game data in the game folder and no disc. Log: %TEMP%\re-slavezero-setup.log.
// Nothing needs admin rights. The folder of the game (or the disc) is only read, it may lie under Program Files.
#include <windows.h>

#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>

#include <algorithm>
#include <cstdio>
#include <string>

#include "game_dir.h"
#include "platform/bmp.h"
#include "resource.h"

using namespace sz::setup;

namespace {

const wchar_t kExeName[] = L"slavezero.exe";
const wchar_t kLauncherName[] = L"re-slavezero-launcher.exe";
const wchar_t kSetupName[] = L"re-slavezero-setup.exe";
const wchar_t kTitle[] = L"re-slavezero Setup";
// Below the install folder: the copy of the disc's game.
const wchar_t kCopyName[] = L"\\game";

struct Options {
    std::wstring game, dir, testroot, shot, lang;
    bool quiet = false, remove = false, desktop = false;
};

Options g;
bool g_copying = false, g_cancelled = false;  // the window while it copies from a disc

void note(const std::wstring& line) {
    wchar_t temp[MAX_PATH] = {};
    if (!GetTempPathW(MAX_PATH, temp)) return;
    FILE* file = _wfopen((std::wstring(temp) + L"re-slavezero-setup.log").c_str(), L"a, ccs=UTF-8");
    if (!file) return;
    SYSTEMTIME now;
    GetLocalTime(&now);
    fwprintf(file, L"%04u-%02u-%02u %02u:%02u:%02u %ls\n", now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute,
             now.wSecond, line.c_str());
    fclose(file);
}

std::wstring special(int csidl) {
    wchar_t path[MAX_PATH] = {};
    if (FAILED(SHGetFolderPathW(nullptr, csidl | CSIDL_FLAG_CREATE, nullptr, SHGFP_TYPE_CURRENT, path))) return {};
    return path;
}

std::wstring default_dir() {
    if (!g.testroot.empty()) return g.testroot + L"\\Program";
    const std::wstring base = special(CSIDL_LOCAL_APPDATA);
    // Empty rather than a path at the root of the current drive.
    return base.empty() ? std::wstring() : base + L"\\Programs\\re-slavezero";
}

std::wstring start_menu_dir() {
    return (g.testroot.empty() ? special(CSIDL_PROGRAMS) : g.testroot + L"\\StartMenu") + L"\\re-slavezero";
}

std::wstring desktop_link() {
    return (g.testroot.empty() ? special(CSIDL_DESKTOPDIRECTORY) : g.testroot + L"\\Desktop") + L"\\re-slavezero.lnk";
}

const wchar_t* uninstall_key() {
    return g.testroot.empty() ? L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\re-slavezero"
                              : L"Software\\re-slavezero-test";
}

std::wstring self_path() {
    wchar_t path[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    return path;
}

bool exists(const std::wstring& path) {
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

// Without the quotes and the backslash that people and Explorer leave around a folder, with backslashes only: the
// uninstaller compares its own path with the installed one.
std::wstring trimmed(std::wstring s) {
    std::replace(s.begin(), s.end(), L'/', L'\\');
    while (!s.empty() && (s.back() == L' ' || s.back() == L'"')) s.pop_back();
    while (!s.empty() && (s.front() == L' ' || s.front() == L'"')) s.erase(0, 1);
    while (s.size() > 3 && s.back() == L'\\') s.pop_back();
    return s;
}

// Where the last installation lies (its Apps entry), else the default folder.
std::wstring installed_dir() {
    wchar_t value[MAX_PATH] = {};
    DWORD size = sizeof(value) - sizeof(wchar_t), type = 0;
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, uninstall_key(), 0, KEY_READ, &key) == ERROR_SUCCESS) {
        if (RegQueryValueExW(key, L"InstallLocation", nullptr, &type, reinterpret_cast<BYTE*>(value), &size) !=
                ERROR_SUCCESS ||
            type != REG_SZ)
            value[0] = 0;
        RegCloseKey(key);
    }
    return value[0] ? std::wstring(value) : default_dir();
}

// The game folder to start with: the one the launcher uses now, else the first installed game.
std::wstring proposed_game() {
    wchar_t chosen[MAX_PATH] = {};
    GetPrivateProfileStringW(L"launcher", L"data", L"", chosen, MAX_PATH,
                             (installed_dir() + L"\\launcher.ini").c_str());
    if (missing_file(chosen).empty()) return chosen;
    for (const std::wstring& dir : likely_game_dirs())
        if (missing_file(dir).empty() || !disc_data(dir).empty()) return dir;
    return {};
}

// The language of `offered` (indexes of kLanguages) to start with: /lang, else that of Windows, else the first. -1:
// what /lang names is not there.
int preferred_language(const std::vector<int>& offered) {
    const unsigned short windows = PRIMARYLANGID(GetUserDefaultUILanguage());
    for (const int i : offered)
        if (g.lang.empty() ? kLanguages[i].windows == windows : lstrcmpiW(g.lang.c_str(), kLanguages[i].key) == 0)
            return i;
    return g.lang.empty() && !offered.empty() ? offered.front() : -1;
}

bool write_resource(const std::wstring& path, int id) {
    const HRSRC resource = FindResourceW(nullptr, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(10));  // RT_RCDATA
    const HGLOBAL loaded = resource ? LoadResource(nullptr, resource) : nullptr;
    const void* data = loaded ? LockResource(loaded) : nullptr;
    const DWORD size = resource ? SizeofResource(nullptr, resource) : 0;
    if (!data || !size) return false;
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    const bool ok = WriteFile(file, data, size, &written, nullptr) && written == size;
    CloseHandle(file);
    return ok;
}

bool make_link(const std::wstring& link, const std::wstring& target, const std::wstring& workdir) {
    IShellLinkW* shortcut = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW,
                                reinterpret_cast<void**>(&shortcut))))
        return false;
    shortcut->SetPath(target.c_str());
    shortcut->SetWorkingDirectory(workdir.c_str());
    shortcut->SetDescription(L"Slave Zero with the re-slavezero engine");
    IPersistFile* file = nullptr;
    const bool ok = SUCCEEDED(shortcut->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&file))) &&
                    SUCCEEDED(file->Save(link.c_str(), TRUE));
    if (file) file->Release();
    shortcut->Release();
    return ok;
}

void set_text(HKEY key, const wchar_t* name, const std::wstring& value) {
    RegSetValueExW(key, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()),
                   // NOLINTNEXTLINE(bugprone-misplaced-widening-cast): size_t and DWORD are both 32 bit here.
                   static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
}

void set_number(HKEY key, const wchar_t* name, DWORD value) {
    RegSetValueExW(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value));
}

// Empty: installed. Else what stood in the way. `language` and `progress` count for a disc only.
std::wstring install(const std::wstring& source, const std::wstring& dir, bool desktop, int language,
                     const Progress& progress) {
    note(L"install to " + dir + L", game " + source);
    // Also here, not only in the window: Enter reaches a disabled button, and /game takes anything.
    const std::wstring disc = is_full_path(source) ? disc_data(source) : std::wstring();
    if (!is_full_path(source) || (disc.empty() && !missing_file(source).empty()))
        return L"Choose the folder of your game first.";
    if (!is_full_path(dir)) return L"Choose a full folder path for the installation, such as C:\\Games\\re-slavezero.";
    if (holds_a_game(dir))
        return L"That folder holds the game itself: its SlaveZero.exe would be overwritten. Choose another folder.";
    if (!disc.empty() && language < 0) return L"The disc has no speech in the language " + g.lang + L".";
    if (SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr) != ERROR_SUCCESS && !exists(dir))
        return L"Cannot create " + dir + L".";
    std::wstring game = source;
    if (!disc.empty()) {
        game = dir + kCopyName;
        if (!may_copy_to(game))
            return game + L" holds a game this setup did not copy there. Choose another folder to install to.";
        const bool fresh = !holds_a_game(game);
        note(std::wstring(L"copy the disc, speech ") + kLanguages[language].key);
        const std::wstring problem = copy_disc(disc, language, game, progress);
        if (!problem.empty()) {
            if (fresh) remove_disc_copy(game);
            RemoveDirectoryW(dir.c_str());  // only if nothing else is in it
            return problem;
        }
    }
    const std::pair<const wchar_t*, int> files[] = {{kExeName, IDR_ENGINE},
                                                    {kLauncherName, IDR_LAUNCHER},
                                                    {L"LICENSE.txt", IDR_LICENSE},
                                                    {L"NOTICE.txt", IDR_NOTICE}};
    for (const auto& file : files)
        if (!write_resource(dir + L"\\" + file.first, file.second))
            return L"Cannot write " + dir + L"\\" + file.first + L". Is re-slavezero still running?";
    const std::wstring setup = dir + L"\\" + kSetupName;  // a copy of this program, to uninstall
    if (lstrcmpiW(self_path().c_str(), setup.c_str()) != 0 && !CopyFileW(self_path().c_str(), setup.c_str(), FALSE))
        return L"Cannot write " + setup + L".";
    if (!WritePrivateProfileStringW(L"launcher", L"data", game.c_str(), (dir + L"\\launcher.ini").c_str()))
        return L"Cannot write " + dir + L"\\launcher.ini.";

    const std::wstring launcher = dir + L"\\" + kLauncherName;
    const std::wstring menu = start_menu_dir();
    SHCreateDirectoryExW(nullptr, menu.c_str(), nullptr);
    if (!make_link(menu + L"\\re-slavezero.lnk", launcher, dir)) return L"Cannot create the Start menu shortcut.";
    if (desktop) {
        const std::wstring link = desktop_link();
        SHCreateDirectoryExW(nullptr, link.substr(0, link.find_last_of(L'\\')).c_str(), nullptr);
        if (!make_link(link, launcher, dir)) return L"Cannot create the desktop shortcut.";
    }

    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, uninstall_key(), 0, nullptr, 0, KEY_WRITE, nullptr, &key, nullptr) !=
        ERROR_SUCCESS)
        return L"Cannot write the entry for Apps and features.";
    const std::wstring remove =
        L"\"" + setup + L"\" /uninstall" + (g.testroot.empty() ? L"" : L" /testroot \"" + g.testroot + L"\"");
    set_text(key, L"DisplayName", L"re-slavezero");
    set_text(key, L"DisplayVersion", L"" SLAVEZERO_VERSION);
    set_text(key, L"Publisher", L"re-slavezero");
    set_text(key, L"DisplayIcon", dir + L"\\" + kExeName);
    set_text(key, L"InstallLocation", dir);
    set_text(key, L"UninstallString", remove);
    set_text(key, L"QuietUninstallString", remove + L" /S");
    set_number(key, L"NoModify", 1);
    set_number(key, L"NoRepair", 1);
    RegCloseKey(key);
    note(L"installed");
    return {};
}

// A running exe cannot delete itself: a hidden cmd tries until this program has ended (at most about 10 minutes) and
// then removes the folder, which fails while anything of the player lies in it.
void delete_after_exit(const std::wstring& file, const std::wstring& dir) {
    wchar_t system[MAX_PATH] = {};
    GetSystemDirectoryW(system, MAX_PATH);
    std::wstring command = L"cmd.exe /c for /l %i in (1,1,600) do (ping -n 2 127.0.0.1 >nul & del /f /q \"" + file +
                           L"\" >nul 2>&1 & if not exist \"" + file + L"\" (rd \"" + dir + L"\" >nul 2>&1 & exit))";
    STARTUPINFOW startup = {};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process = {};
    // In the system folder: a cmd standing in the install folder would keep it.
    if (!CreateProcessW((std::wstring(system) + L"\\cmd.exe").c_str(), &command[0], nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW, nullptr, system, &startup, &process))
        return;
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
}

// Removes the programs, the shortcuts and the Apps entry. Saves and slavezero.ini stay.
std::wstring uninstall() {
    const std::wstring dir = installed_dir();
    note(L"uninstall from " + dir);
    if (!is_full_path(dir)) return L"The install folder is unknown.";
    for (const wchar_t* name : {kExeName, kLauncherName}) {
        const std::wstring file = dir + L"\\" + name;
        // Never in a game folder: a slavezero.exe there is the original.
        if (!holds_a_game(dir) && exists(file) && !DeleteFileW(file.c_str()))
            return L"Cannot remove " + file + L". Is re-slavezero still running? Close it and try again.";
    }
    for (const wchar_t* name : {L"LICENSE.txt", L"NOTICE.txt", L"slavezero.log", L"launcher.ini"})
        DeleteFileW((dir + L"\\" + name).c_str());
    remove_disc_copy(dir + kCopyName);
    DeleteFileW((start_menu_dir() + L"\\re-slavezero.lnk").c_str());
    RemoveDirectoryW(start_menu_dir().c_str());
    DeleteFileW(desktop_link().c_str());
    RegDeleteKeyW(HKEY_CURRENT_USER, uninstall_key());
    const std::wstring setup = dir + L"\\" + kSetupName;
    if (lstrcmpiW(self_path().c_str(), setup.c_str()) == 0) {
        delete_after_exit(setup, dir);
    } else {
        DeleteFileW(setup.c_str());
        RemoveDirectoryW(dir.c_str());
    }
    note(L"uninstalled");
    return {};
}

std::wstring text_of(HWND dialog, int id) {
    wchar_t text[MAX_PATH] = {};
    GetDlgItemTextW(dialog, id, text, MAX_PATH);
    return trimmed(text);
}

int ask(HWND dialog, const std::wstring& text, UINT type) {
    return MessageBoxW(dialog, text.c_str(), kTitle, type);
}

// The language chosen in the window, as an index of kLanguages; -1: none.
int chosen_language(HWND dialog) {
    const HWND list = GetDlgItem(dialog, IDC_LANGUAGE);
    const LRESULT at = SendMessageW(list, CB_GETCURSEL, 0, 0);
    return at == CB_ERR ? -1 : static_cast<int>(SendMessageW(list, CB_GETITEMDATA, static_cast<WPARAM>(at), 0));
}

void offer_languages(HWND dialog, const std::vector<int>& offered) {
    const HWND list = GetDlgItem(dialog, IDC_LANGUAGE);
    int keep = chosen_language(dialog);
    if (std::find(offered.begin(), offered.end(), keep) == offered.end()) keep = preferred_language(offered);
    SendMessageW(list, CB_RESETCONTENT, 0, 0);
    for (const int i : offered) {
        const LRESULT at = SendMessageW(list, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(kLanguages[i].name));
        SendMessageW(list, CB_SETITEMDATA, static_cast<WPARAM>(at), i);
        if (i == keep) SendMessageW(list, CB_SETCURSEL, static_cast<WPARAM>(at), 0);
    }
    EnableWindow(list, !offered.empty());
}

void refresh(HWND dialog) {
    const std::wstring game = text_of(dialog, IDC_GAME);
    const std::wstring missing = missing_file(game), silent = missing_sound(game), disc = disc_data(game);
    offer_languages(dialog, disc.empty() ? std::vector<int>() : disc_languages(disc));
    std::wstring status = L"Found the game. Ready to install.";
    if (game.empty())
        status = L"Choose your installed Slave Zero (the folder with Data and Missions) or the drive of its CD.";
    else if (!disc.empty())
        status =
            L"Found the disc. Install copies the game, about 250 MB, into the folder \"game\" of the installation.";
    else if (!missing.empty())
        status = L"No game in this folder: " + missing + L" is missing. Choose the folder with Data and Missions.";
    else if (!silent.empty())
        status = L"Found the game, but without " + silent +
                 L": no music or speech. A full installation of the game has them.";
    SetDlgItemTextW(dialog, IDC_STATUS, status.c_str());
    EnableWindow(GetDlgItem(dialog, IDOK), missing.empty() || !disc.empty());
    EnableWindow(GetDlgItem(dialog, IDC_UNINSTALL), exists(installed_dir() + L"\\" + kExeName));
}

void browse(HWND dialog, int field, const wchar_t* title) {
    BROWSEINFOW info = {};
    info.hwndOwner = dialog;
    info.lpszTitle = title;
    info.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    PIDLIST_ABSOLUTE chosen = SHBrowseForFolderW(&info);
    if (!chosen) return;
    wchar_t path[MAX_PATH] = {};
    if (SHGetPathFromIDListW(chosen, path)) SetDlgItemTextW(dialog, field, path);
    CoTaskMemFree(chosen);
}

// While the setup copies from a disc only "Cancel" answers; the window lives on between the pieces of the copy.
void busy(HWND dialog, bool copying) {
    g_copying = copying;
    for (const int id : {IDC_GAME, IDC_BROWSE, IDC_LANGUAGE, IDC_DIR, IDC_DIRBROWSE, IDC_DESKTOP, IDC_UNINSTALL, IDOK})
        EnableWindow(GetDlgItem(dialog, id), !copying);
    SetDlgItemTextW(dialog, IDCANCEL, copying ? L"Cancel" : L"Close");
    if (copying) SetFocus(GetDlgItem(dialog, IDCANCEL));
}

void on_install(HWND dialog) {
    const std::wstring source = text_of(dialog, IDC_GAME), dir = text_of(dialog, IDC_DIR);
    const bool desktop = IsDlgButtonChecked(dialog, IDC_DESKTOP) == BST_CHECKED;
    const int language = chosen_language(dialog);
    g_cancelled = false;
    int shown = -1;
    const Progress progress = [&](unsigned long long done, unsigned long long total) {
        if (!g_copying) busy(dialog, true);
        const int percent = total ? static_cast<int>(done * 100 / total) : 0;
        if (percent != shown) {
            shown = percent;
            SetDlgItemTextW(dialog, IDC_STATUS,
                            (L"Copying the game from the disc: " + std::to_wstring(percent) + L" %").c_str());
        }
        MSG message;
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
            if (!IsDialogMessageW(dialog, &message)) {
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
        return !g_cancelled;
    };
    const std::wstring problem = install(source, dir, desktop, language, progress);
    if (g_copying) busy(dialog, false);
    if (!problem.empty()) {
        note(L"error: " + problem);
        refresh(dialog);
        ask(dialog, problem, MB_OK | MB_ICONERROR);
        return;
    }
    refresh(dialog);
    if (ask(dialog, L"re-slavezero " SLAVEZERO_VERSION L" is installed and in the Start menu.\n\nStart it now?",
            MB_YESNO | MB_ICONINFORMATION) == IDYES) {
        const std::wstring installed = installed_dir();
        ShellExecuteW(dialog, nullptr, (installed + L"\\" + kLauncherName).c_str(), nullptr, installed.c_str(),
                      SW_SHOWNORMAL);
        EndDialog(dialog, 0);
    }
}

void on_uninstall(HWND dialog) {
    if (ask(dialog,
            L"Remove re-slavezero? Saved games and settings stay in " + installed_dir() +
                L". The game itself is not touched.",
            MB_YESNO | MB_ICONQUESTION) != IDYES)
        return;
    const std::wstring problem = uninstall();
    ask(dialog, problem.empty() ? L"re-slavezero has been removed." : problem,
        MB_OK | (problem.empty() ? MB_ICONINFORMATION : MB_ICONERROR));
    if (problem.empty() && dialog) EndDialog(dialog, 0);
}

INT_PTR CALLBACK procedure(HWND dialog, UINT message, WPARAM wparam, LPARAM) {
    if (message == WM_INITDIALOG) {
        SendMessageW(dialog, WM_SETICON, ICON_BIG,
                     reinterpret_cast<LPARAM>(LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1))));
        SetWindowTextW(dialog, L"re-slavezero " SLAVEZERO_VERSION L" Setup");
        SetDlgItemTextW(dialog, IDC_DIR, installed_dir().c_str());
        CheckDlgButton(dialog, IDC_DESKTOP, BST_CHECKED);
        SetDlgItemTextW(dialog, IDC_GAME, g.game.empty() ? proposed_game().c_str() : g.game.c_str());
        refresh(dialog);
        return TRUE;
    }
    if (message != WM_COMMAND) return FALSE;
    switch (LOWORD(wparam)) {
        case IDC_GAME:
            if (HIWORD(wparam) == EN_CHANGE) refresh(dialog);
            return TRUE;
        case IDC_BROWSE:
            browse(dialog, IDC_GAME, L"The folder of Slave Zero (with Data and Missions) or the drive of its CD");
            return TRUE;
        case IDC_DIRBROWSE:
            browse(dialog, IDC_DIR, L"The folder to install re-slavezero to");
            return TRUE;
        case IDOK:
            on_install(dialog);
            return TRUE;
        case IDC_UNINSTALL:
            on_uninstall(dialog);
            return TRUE;
        case IDCANCEL:
            if (g_copying)
                g_cancelled = true;
            else
                EndDialog(dialog, 0);
            return TRUE;
        default:
            return FALSE;
    }
}

// The window off every screen and never in the foreground, for a picture of it.
bool picture(HINSTANCE instance) {
    const HWND dialog = CreateDialogParamW(instance, MAKEINTRESOURCEW(IDD_SETUP), nullptr, procedure, 0);
    if (!dialog) return false;
    SetWindowPos(dialog, HWND_BOTTOM, -32000, -32000, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    UpdateWindow(dialog);
    const bool written = sz::window_picture(dialog, g.shot);
    DestroyWindow(dialog);
    return written;
}

int run_quiet() {
    if (g.remove) {
        const std::wstring problem = uninstall();
        if (!problem.empty()) note(L"error: " + problem);
        return problem.empty() ? 0 : 1;
    }
    const std::wstring game = g.game.empty() ? proposed_game() : g.game;
    const std::wstring missing = missing_file(game), disc = disc_data(game);
    if (disc.empty() && !missing.empty()) {
        note(L"no game in \"" + game + L"\": " + missing + L" is missing");
        return 3;
    }
    if (disc.empty() && !missing_sound(game).empty()) note(L"without " + missing_sound(game) + L": no music or speech");
    const int language = disc.empty() ? -1 : preferred_language(disc_languages(disc));
    const std::wstring problem = install(game, g.dir.empty() ? installed_dir() : g.dir, g.desktop, language,
                                         [](unsigned long long, unsigned long long) { return true; });
    if (!problem.empty()) note(L"error: " + problem);
    return problem.empty() ? 0 : 1;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, LPWSTR, int) {
    SetErrorMode(SEM_FAILCRITICALERRORS);  // an empty CD drive must not ask for a disc
    CoInitialize(nullptr);
    InitCommonControls();
    int count = 0;
    wchar_t** argument = CommandLineToArgvW(GetCommandLineW(), &count);
    for (int i = 1; i < count; ++i) {
        const std::wstring name = argument[i];
        const auto is = [&](const wchar_t* what) { return lstrcmpiW(name.c_str(), what) == 0; };
        const bool value = i + 1 < count;
        if (is(L"/S")) g.quiet = true;
        if (is(L"/uninstall")) g.remove = true;
        if (is(L"/desktop")) g.desktop = true;
        if (is(L"/game") && value) g.game = trimmed(argument[++i]);
        if (is(L"/lang") && value) g.lang = argument[++i];
        if (is(L"/dir") && value) g.dir = trimmed(argument[++i]);
        if (is(L"/testroot") && value) g.testroot = trimmed(argument[++i]);
        if (is(L"/shot") && value) g.shot = argument[++i];
    }
    LocalFree(static_cast<void*>(argument));
    note(L"re-slavezero-setup " SLAVEZERO_VERSION);
    int code = 0;
    if (g.quiet)
        code = run_quiet();
    else if (!g.shot.empty())
        code = picture(instance) ? 0 : 1;
    else if (g.remove)
        on_uninstall(nullptr);
    else
        DialogBoxParamW(instance, MAKEINTRESOURCEW(IDD_SETUP), nullptr, procedure, 0);
    note(L"end, code " + std::to_wstring(code));
    CoUninitialize();
    return code;
}
