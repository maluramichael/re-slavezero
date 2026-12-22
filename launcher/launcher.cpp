// re-slavezero-launcher.exe [-data <game folder>] [-set <id>=<value>]... [-save] [-play] [-tab <0..3>]
//                           [-shot <file.bmp>] [-background] [-quit]
// A window with every setting and start switch of slavezero.exe as a control (model.h). Play writes what was changed
// to slavezero.ini next to the program and starts it. The launcher remembers the game folder and the renderer in
// launcher.ini. -set (the id of a control: "Music On=0", "-res=800x600"), -save, -play, -tab, -shot (a picture of the
// window) and -quit drive it without a mouse; in background mode -play waits for the game and ends with its code.
#include <windows.h>

#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>

#include <string>
#include <vector>

#include "model.h"
#include "platform/bmp.h"
#include "platform/window.h"

#pragma comment(linker,                                                                        \
                "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' " \
                "version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

namespace {

using namespace sz::launcher;

// Layout in pixels at 96 dpi.
constexpr int kWidth = 720, kColumn = kWidth / 2, kLabel = 180, kMargin = 12, kRow = 26, kTop = 40;
constexpr int kColumnRows = 10;  // a tab with more rows takes two columns
constexpr int kRows = kTop + kColumnRows * kRow;
constexpr int kHeight = kRows + 96;
constexpr int kPlay = IDOK, kQuit = IDCANCEL, kSave = 3, kBrowse = 4, kTabsId = 5, kFirstRow = 100;
// Kept in launcher.ini; every other switch is for one start.
constexpr const char* kRemembered[] = {"-data", "-renderer"};

struct Launcher {
    std::string folder;                  // of the launcher, with its backslash
    std::string game;                    // the game folder the values were read from
    Values before;                       // what slavezero.ini and szOptions.ini say
    Values values;                       // what the window shows
    std::vector<HWND> controls, labels;  // one per row, labels may be nullptr
    HWND window = nullptr, tabs = nullptr, status = nullptr, browse = nullptr;
    HFONT font = nullptr;
    int dpi = 96;
    bool filling = false;  // the controls are being set by the program
};

Launcher g;

int scaled(int pixels) {
    return MulDiv(pixels, g.dpi, 96);
}

std::string own_ini() {
    return g.folder + "slavezero.ini";
}

std::string launcher_ini() {
    return g.folder + "launcher.ini";
}

std::string text_of(HWND control) {
    std::string text(static_cast<size_t>(GetWindowTextLengthA(control)) + 1, '\0');
    text.resize(static_cast<size_t>(GetWindowTextA(control, &text[0], static_cast<int>(text.size()))));
    return text;
}

// ponytail: ANSI window and file functions, as the game takes its folder; wide ones when a path ever fails.
// The value the control shows.
std::string read(size_t i) {
    const Row& row = rows()[i];
    const HWND control = g.controls[i];
    if (row.kind == Kind::Check) {
        if (SendMessageA(control, BM_GETCHECK, 0, 0) != BST_CHECKED) return "0";
        return row.extra ? row.extra : "1";
    }
    if (row.kind != Kind::Choice) return text_of(control);
    const LRESULT chosen = SendMessageA(control, CB_GETCURSEL, 0, 0);
    const auto all = choices(row);
    if (chosen >= 0 && chosen < static_cast<LRESULT>(all.size())) return all[static_cast<size_t>(chosen)].first;
    return g.values[row.id];  // one the list lacks
}

void show(size_t i) {
    const Row& row = rows()[i];
    const HWND control = g.controls[i];
    const std::string value = g.values[row.id];
    g.filling = true;
    if (row.kind == Kind::Check) {
        SendMessageA(control, BM_SETCHECK, value.empty() || value == "0" ? BST_UNCHECKED : BST_CHECKED, 0);
    } else if (row.kind == Kind::Choice) {
        const auto all = choices(row);
        WPARAM chosen = static_cast<WPARAM>(-1);
        for (size_t c = 0; c < all.size(); ++c)
            if (all[c].first == value) chosen = c;
        SendMessageA(control, CB_SETCURSEL, chosen, 0);
    } else {
        SetWindowTextA(control, value.c_str());
    }
    g.filling = false;
}

void say_problem() {
    const std::string problem = ::sz::launcher::problem(g.game, g.values);
    SetWindowTextA(g.status, problem.c_str());
    EnableWindow(GetDlgItem(g.window, kPlay), problem.empty());
}

// Settings and keys of another game folder; what was changed in the window stays.
void take_folder(const std::string& game) {
    g.game = game;
    const Values now = game_values(game, own_ini());
    for (size_t i = 0; i < rows().size(); ++i) {
        const Row& row = rows()[i];
        const auto found = now.find(row.id);
        if (found == now.end() || g.values[row.id] != g.before[row.id]) continue;
        g.values[row.id] = found->second;
        show(i);
    }
    g.before = now;
}

bool save() {
    const sz::IniValues lines = changed_lines(g.before, g.values);
    bool written = true;
    if (!lines.empty()) {
        const std::string text = sz::with_values(sz::file_text(own_ini()), lines);
        const HANDLE file = CreateFileA(own_ini().c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
        DWORD done = 0;
        written = file != INVALID_HANDLE_VALUE &&
                  WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &done, nullptr) && done == text.size();
        if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
    }
    for (const char* id : kRemembered)
        written &= WritePrivateProfileStringA("launcher", id + 1, g.values[id].c_str(), launcher_ini().c_str()) != 0;
    if (written)
        g.before = g.values;
    else
        SetWindowTextA(g.status, "Cannot write the settings: is the folder of the program write protected?");
    return written;
}

// Starts the game; `code` gets what it ended with, in background mode only.
bool play(int& code) {
    if (!::sz::launcher::problem(g.game, g.values).empty() || !save()) return false;
    const std::string program = g.folder + "slavezero.exe";
    std::string command = quoted(program) + " " + arguments(g.values);
    STARTUPINFOA startup = {};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process = {};
    if (!CreateProcessA(program.c_str(), &command[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup,
                        &process)) {
        SetWindowTextA(g.status, "slavezero.exe next to the launcher does not start.");
        return false;
    }
    if (sz::background_mode()) {  // a test: it waits for the game and tells how that went
        DWORD ended = 1;
        if (WaitForSingleObject(process.hProcess, 300000) != WAIT_OBJECT_0) TerminateProcess(process.hProcess, 2);
        GetExitCodeProcess(process.hProcess, &ended);
        code = static_cast<int>(ended);
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return true;
}

void browse() {
    BROWSEINFOA info = {};
    info.hwndOwner = g.window;
    info.lpszTitle = "The folder of Slave Zero (with Data and Missions)";
    info.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    PIDLIST_ABSOLUTE chosen = SHBrowseForFolderA(&info);
    if (!chosen) return;
    char path[MAX_PATH] = {};
    if (SHGetPathFromIDListA(chosen, path))
        for (size_t i = 0; i < rows().size(); ++i)
            if (rows()[i].kind == Kind::Folder) SetWindowTextA(g.controls[i], path);
    CoTaskMemFree(chosen);
}

void show_tab(int tab) {
    TabCtrl_SetCurSel(g.tabs, tab);
    for (size_t i = 0; i < rows().size(); ++i) {
        const int how = static_cast<int>(rows()[i].tab) == tab ? SW_SHOW : SW_HIDE;
        ShowWindow(g.controls[i], how);
        if (g.labels[i]) ShowWindow(g.labels[i], how);
        if (rows()[i].kind == Kind::Folder) ShowWindow(g.browse, how);
    }
}

HWND control(const char* kind, const char* text, DWORD style, int x, int y, int w, int h, int id = 0) {
    const HWND handle =
        CreateWindowExA(std::string(kind) == "EDIT" ? WS_EX_CLIENTEDGE : 0, kind, text, WS_CHILD | WS_VISIBLE | style,
                        scaled(x), scaled(y), scaled(w), scaled(h), g.window,
                        reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), GetModuleHandleA(nullptr), nullptr);
    SendMessageA(handle, WM_SETFONT, reinterpret_cast<WPARAM>(g.font), TRUE);
    return handle;
}

void build() {
    g.tabs = control(WC_TABCONTROLA, "", WS_TABSTOP, kMargin, 8, kWidth - 2 * kMargin, 24, kTabsId);
    for (int i = 0; i < 4; ++i) {
        TCITEMA item = {};
        item.mask = TCIF_TEXT;
        item.pszText = const_cast<char*>(kTabs[i]);
        SendMessageA(g.tabs, TCM_INSERTITEMA, static_cast<WPARAM>(i), reinterpret_cast<LPARAM>(&item));
    }
    int in_tab[4] = {}, used[4] = {};
    for (const Row& row : rows()) ++in_tab[static_cast<int>(row.tab)];
    for (size_t i = 0; i < rows().size(); ++i) {
        const Row& row = rows()[i];
        const int tab = static_cast<int>(row.tab), at = used[tab]++, id = kFirstRow + static_cast<int>(i);
        const bool two = in_tab[tab] > kColumnRows;
        const int half = (in_tab[tab] + 1) / 2, x = two && at >= half ? kColumn : 0;
        const int y = kTop + 8 + (two ? at % half : at) * kRow;
        const int w = (two ? kColumn : kWidth * 3 / 4) - kLabel - 2 * kMargin;
        if (row.kind == Kind::Check) {
            g.labels.push_back(nullptr);
            g.controls.push_back(
                control("BUTTON", row.label, BS_AUTOCHECKBOX | WS_TABSTOP, x + kMargin, y, kLabel + w, 20, id));
            continue;
        }
        g.labels.push_back(control("STATIC", row.label, 0, x + kMargin, y + 3, kLabel, 18));
        if (row.kind == Kind::Choice) {
            const HWND box = control("COMBOBOX", "", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL, x + kMargin + kLabel,
                                     y, w, 200, id);
            for (const auto& choice : choices(row))
                SendMessageA(box, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(choice.second.c_str()));
            g.controls.push_back(box);
        } else {
            const bool folder = row.kind == Kind::Folder;
            const int width = folder ? kWidth - kLabel - 2 * kMargin - 90 : w;
            g.controls.push_back(
                control("EDIT", "", ES_AUTOHSCROLL | WS_TABSTOP, x + kMargin + kLabel, y, width, 21, id));
            if (folder)
                g.browse = control("BUTTON", "Browse...", WS_TABSTOP, x + kMargin + kLabel + width + 8, y - 1, 82, 23,
                                   kBrowse);
        }
    }
    control("STATIC",
            "Up to three keys each: W, 1, UP, SPACE, LEFT_MOUSE. Modern controls add Space (jump) and V (view).", 0,
            kMargin, kRows + 10, kWidth - 2 * kMargin, 18, 6);
    g.status = control("STATIC", "", 0, kMargin, kRows + 30, kWidth - 2 * kMargin, 18);
    control("STATIC", "version " SLAVEZERO_VERSION, 0, kMargin, kHeight - 34, 160, 18);
    control("BUTTON", "Play", BS_DEFPUSHBUTTON | WS_TABSTOP, kWidth - kMargin - 312, kHeight - 40, 100, 28, kPlay);
    control("BUTTON", "Save", WS_TABSTOP, kWidth - kMargin - 206, kHeight - 40, 100, 28, kSave);
    control("BUTTON", "Exit", WS_TABSTOP, kWidth - kMargin - 100, kHeight - 40, 100, 28, kQuit);
}

// The line about the key names belongs to the tab with the keys.
void select_tab(int tab) {
    show_tab(tab);
    ShowWindow(GetDlgItem(g.window, 6), tab == static_cast<int>(Tab::Controls) ? SW_SHOW : SW_HIDE);
}

LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_NOTIFY && reinterpret_cast<const NMHDR*>(lparam)->code == TCN_SELCHANGE) {
        select_tab(TabCtrl_GetCurSel(g.tabs));
        return 0;
    }
    if (message == WM_COMMAND) {
        const int id = LOWORD(wparam), note = HIWORD(wparam);
        const size_t row = static_cast<size_t>(id - kFirstRow);
        if (id >= kFirstRow && row < g.controls.size()) {
            if (!g.filling && (note == BN_CLICKED || note == EN_CHANGE || note == CBN_SELCHANGE)) {
                g.values[rows()[row].id] = read(row);
                if (rows()[row].kind == Kind::Folder) take_folder(g.values["-data"]);
                say_problem();
            }
        } else if (id == kBrowse) {
            browse();
        } else if (id == kSave) {
            if (save()) SetWindowTextA(g.status, "Saved.");
        } else if (id == kPlay) {
            int code = 0;
            if (play(code)) DestroyWindow(window);
        } else if (id == kQuit) {
            DestroyWindow(window);
        }
        return 0;
    }
    if (message == WM_DESTROY) PostQuitMessage(0);
    return DefWindowProcA(window, message, wparam, lparam);
}

bool picture(const std::string& path) {
    RECT area = {};
    GetWindowRect(g.window, &area);
    const int width = area.right - area.left, height = area.bottom - area.top;
    const HDC screen = GetDC(nullptr);
    const HDC context = CreateCompatibleDC(screen);
    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    const HBITMAP bitmap = CreateDIBSection(context, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    bool written = false;
    if (bitmap) {
        const HGDIOBJ old = SelectObject(context, bitmap);
        // 2: PW_RENDERFULLCONTENT, for the themed controls of Windows 8.1 and later; older ones ignore it.
        if (PrintWindow(g.window, context, 2) || PrintWindow(g.window, context, 0)) {
            GdiFlush();
            wchar_t wide[MAX_PATH] = {};
            MultiByteToWideChar(CP_ACP, 0, path.c_str(), -1, wide, MAX_PATH);
            written = sz::write_bmp(wide, width, height, static_cast<const uint32_t*>(bits));
        }
        SelectObject(context, old);
        DeleteObject(bitmap);
    }
    DeleteDC(context);
    ReleaseDC(nullptr, screen);
    return written;
}

struct Command {
    std::string data, shot;
    std::vector<std::string> sets;  // id=value
    int tab = 0;
    bool save = false, play = false, quit = false;
};

Command read_command() {
    Command command;
    for (int i = 1; i < __argc; ++i) {
        const std::string name = __argv[i];
        const bool value = i + 1 < __argc;
        if (name == "-background") _putenv_s("SLAVEZERO_BACKGROUND", "1");  // the game inherits it
        if (name == "-save") command.save = true;
        if (name == "-play") command.play = true;
        if (name == "-quit") command.quit = true;
        if (name == "-data" && value) command.data = __argv[++i];
        if (name == "-shot" && value) command.shot = __argv[++i];
        if (name == "-tab" && value) command.tab = atoi(__argv[++i]) & 3;
        if (name == "-set" && value) command.sets.emplace_back(__argv[++i]);
    }
    return command;
}

// false: no control of that name.
bool set(const std::string& assignment) {
    const size_t equals = assignment.find('=');
    for (size_t i = 0; equals != std::string::npos && i < rows().size(); ++i) {
        if (assignment.compare(0, equals, rows()[i].id) != 0) continue;
        g.values[rows()[i].id] = assignment.substr(equals + 1);
        show(i);
        if (rows()[i].kind == Kind::Folder) take_folder(g.values["-data"]);
        return true;
    }
    return false;
}

void open_window(HINSTANCE instance) {
    // Without this a scaled desktop stretches the window. Loaded by name: it does not exist on XP.
    using SetAware = BOOL(WINAPI*)();
    if (const auto aware =
            reinterpret_cast<SetAware>(GetProcAddress(GetModuleHandleA("user32.dll"), "SetProcessDPIAware")))
        aware();
    const HDC screen = GetDC(nullptr);
    g.dpi = GetDeviceCaps(screen, LOGPIXELSY);
    ReleaseDC(nullptr, screen);
    NONCLIENTMETRICSA metrics = {};
    metrics.cbSize = sizeof(metrics);
    SystemParametersInfoA(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0);
    g.font = CreateFontIndirectA(&metrics.lfMessageFont);
    INITCOMMONCONTROLSEX common = {sizeof(common), ICC_STANDARD_CLASSES | ICC_TAB_CLASSES};
    InitCommonControlsEx(&common);

    WNDCLASSA kind = {};
    kind.lpfnWndProc = procedure;
    kind.hInstance = instance;
    kind.hIcon = LoadIconA(instance, MAKEINTRESOURCEA(1));  // launcher.rc
    kind.hCursor = LoadCursorA(nullptr, MAKEINTRESOURCEA(32512));
    kind.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    kind.lpszClassName = "re-slavezero-launcher";
    RegisterClassA(&kind);
    constexpr DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT area = {0, 0, scaled(kWidth), scaled(kHeight)};
    AdjustWindowRect(&area, style, FALSE);
    const bool background = sz::background_mode();
    // Off every screen in background mode, as the game's window.
    const int at = background ? -32000 : CW_USEDEFAULT;
    g.window = CreateWindowExA(WS_EX_CONTROLPARENT, kind.lpszClassName, "re-slavezero " SLAVEZERO_VERSION, style, at,
                               at, area.right - area.left, area.bottom - area.top, nullptr, nullptr, instance, nullptr);
    build();
}

}  // namespace

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int) {
    const Command command = read_command();
    char path[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, path, MAX_PATH);
    g.folder = path;
    g.folder.erase(g.folder.find_last_of('\\') + 1);
    CoInitialize(nullptr);  // for the folder dialog
    open_window(instance);

    for (const char* id : kRemembered) {
        char stored[MAX_PATH] = {};
        GetPrivateProfileStringA("launcher", id + 1, "", stored, MAX_PATH, launcher_ini().c_str());
        g.values[id] = stored;
    }
    if (!command.data.empty()) g.values["-data"] = command.data;
    // Without a choice the game lies with the program.
    if (g.values["-data"].empty()) g.values["-data"] = g.folder.substr(0, g.folder.size() - 1);
    take_folder(g.values["-data"]);
    for (size_t i = 0; i < rows().size(); ++i) show(i);

    int code = 0;
    for (const std::string& assignment : command.sets)
        if (!set(assignment)) code = 1;
    say_problem();
    select_tab(command.tab);
    ShowWindow(g.window, sz::background_mode() ? SW_SHOWNOACTIVATE : SW_SHOW);
    UpdateWindow(g.window);

    if (command.save && !save()) code = 1;
    if (!command.shot.empty() && !picture(command.shot)) code = 1;
    if (command.play && !play(code)) code = 1;
    if (command.quit || command.play) return code;

    MSG message;
    while (GetMessageA(&message, nullptr, 0, 0) > 0) {
        if (IsDialogMessageA(g.window, &message)) continue;
        TranslateMessage(&message);
        DispatchMessageA(&message);
    }
    return code;
}
