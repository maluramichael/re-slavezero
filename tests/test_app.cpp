// Window and program run invisibly: off all screens, never in the foreground.
#include <windows.h>

#include <fstream>
#include <iterator>
#include <string>

#include "platform/window.h"
#include "re/test.h"

using re::test::check;

namespace {

std::string exe_dir() {
    char path[MAX_PATH] = {};
    const DWORD length = GetModuleFileNameA(nullptr, path, MAX_PATH);
    const std::string exe(path, length);
    return exe.substr(0, exe.find_last_of('\\') + 1);
}

std::string content(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

bool in_foreground(DWORD process) {
    DWORD owner = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &owner);
    return owner == process;
}

PROCESS_INFORMATION start_game(const std::string& arguments) {
    std::string command = "\"" + exe_dir() + "slavezero.exe\" " + arguments;
    STARTUPINFOA start = {};
    start.cb = sizeof(start);
    PROCESS_INFORMATION process = {};
    CreateProcessA(nullptr, &command[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &start, &process);
    return process;
}

// Waits for the end, at most a minute, and samples whether the program ever held the foreground.
DWORD finish_game(const PROCESS_INFORMATION& process, int& foreground_samples) {
    if (!process.hProcess) return static_cast<DWORD>(-1);
    const ULONGLONG begin = GetTickCount();
    DWORD waited = WAIT_TIMEOUT;
    while ((waited = WaitForSingleObject(process.hProcess, 10)) == WAIT_TIMEOUT && GetTickCount() - begin < 60000)
        foreground_samples += in_foreground(process.dwProcessId);
    if (waited != WAIT_OBJECT_0) TerminateProcess(process.hProcess, 2);
    DWORD code = static_cast<DWORD>(-1);
    GetExitCodeProcess(process.hProcess, &code);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return code;
}

DWORD run_game(const std::string& arguments, int& foreground_samples) {
    return finish_game(start_game(arguments), foreground_samples);
}

struct Search {
    DWORD process;
    HWND window;
};

BOOL CALLBACK of_process(HWND window, LPARAM to) {
    auto* search = reinterpret_cast<Search*>(to);
    DWORD owner = 0;
    GetWindowThreadProcessId(window, &owner);
    char name[32] = {};
    GetClassNameA(window, name, sizeof(name));
    if (owner != search->process || std::string(name) != "re-slavezero") return TRUE;
    search->window = window;
    return FALSE;
}

// The game reports every screen and selection in its log.
bool logged(const std::string& line) {
    const ULONGLONG begin = GetTickCount();
    while (content(exe_dir() + "slavezero.log").find(line) == std::string::npos) {
        if (GetTickCount() - begin > 30000) return false;
        Sleep(20);
    }
    return true;
}

}  // namespace

RE_TEST(app_background_window_stays_invisible) {
    sz::Window window(L"test", 640, 480);
    check(window.pump(), "window open");
    check(MonitorFromWindow(window.handle(), MONITOR_DEFAULTTONULL) == nullptr, "window on no screen");
    check(!in_foreground(GetCurrentProcessId()), "not in the foreground");
    PostMessageW(window.handle(), WM_CLOSE, 0, 0);
    check(!window.pump(), "closing ends the loop");
}

RE_TEST_DATA(app_shot_same_picture_from_both_renderers) {
    std::string pictures[2];
    const char* renderers[2] = {"d3d9", "gdi"};
    for (int i = 0; i < 2; ++i) {
        const std::string shot = exe_dir() + "shot-" + renderers[i] + ".bmp";
        DeleteFileA(shot.c_str());
        int foreground = 0;
        const DWORD code =
            run_game("-data \"" + game_dir + "\" -renderer " + renderers[i] + " -shot \"" + shot + "\"", foreground);
        check(code == 0, std::string(renderers[i]) + ": exit code " + std::to_string(code));
        check(foreground == 0, std::string(renderers[i]) + ": never in the foreground");
        // Without this a silent fall back to GDI would compare GDI with itself.
        check(content(exe_dir() + "slavezero.log").find(std::string("renderer: ") + renderers[i]) != std::string::npos,
              std::string(renderers[i]) + ": really used");
        pictures[i] = content(shot);
    }
    check(pictures[0].size() == 54 + 640 * 480 * 4, "640x480 picture");
    check(pictures[0] == pictures[1], "both files are identical");
}

// Started without anything but the game folder, the program shows the menu; mouse moves and keys go to its window as
// messages, the way Windows delivers real input.
RE_TEST_DATA(app_autopilot_new_game_and_quit) {
    DeleteFileA((exe_dir() + "slavezero.log").c_str());
    const PROCESS_INFORMATION process = start_game("-data \"" + game_dir + "\" -background");
    check(logged("screen: main New Game"), "starts in the main menu");
    Search search = {process.dwProcessId, nullptr};
    EnumWindows(of_process, reinterpret_cast<LPARAM>(&search));
    check(search.window != nullptr, "game window found");

    const auto move = [&](int x, int y) { PostMessageW(search.window, WM_MOUSEMOVE, 0, MAKELPARAM(x, y)); };
    const auto key = [&](int code) { PostMessageW(search.window, WM_KEYDOWN, static_cast<WPARAM>(code), 0); };
    if (search.window) {
        key(VK_RETURN);
        check(logged("screen: difficulty Easy"), "new game asks for the difficulty");
        key(VK_RETURN);
        check(logged("screen: mission"), "the mission screen");
        key(VK_ESCAPE);
        move(320, 335);
        check(logged("screen: main Quit"), "the pointer selects quit");
        key(VK_RETURN);
        check(logged("screen: confirm NO"), "quit asks first");
        move(282, 262);
        check(logged("screen: confirm YES"), "the pointer selects yes");
        key(VK_RETURN);
    }
    int foreground = 0;
    const DWORD code = finish_game(process, foreground);
    check(code == 0, "exit code " + std::to_string(code));
    check(foreground == 0, "never in the foreground");
    check(logged("quit from the menu"), "ended by the menu");
}
