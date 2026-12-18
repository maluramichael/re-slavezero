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

// Runs slavezero.exe and samples whether it ever held the foreground.
DWORD run_game(const std::string& arguments, int& foreground_samples) {
    std::string command = "\"" + exe_dir() + "slavezero.exe\" " + arguments;
    STARTUPINFOA start = {};
    start.cb = sizeof(start);
    PROCESS_INFORMATION process = {};
    if (!CreateProcessA(nullptr, &command[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &start, &process))
        return static_cast<DWORD>(-1);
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

}  // namespace

RE_TEST(app_background_window_stays_invisible) {
    sz::Window window(L"test", 640, 480);
    check(window.pump(), "window open");
    check(MonitorFromWindow(window.handle(), MONITOR_DEFAULTTONULL) == nullptr, "window on no screen");
    check(!in_foreground(GetCurrentProcessId()), "not in the foreground");
    PostMessageW(window.handle(), WM_CLOSE, 0, 0);
    check(!window.pump(), "closing ends the loop");
}

RE_TEST(app_shot_same_picture_from_both_renderers) {
    std::string pictures[2];
    const char* renderers[2] = {"d3d9", "gdi"};
    for (int i = 0; i < 2; ++i) {
        const std::string shot = exe_dir() + "shot-" + renderers[i] + ".bmp";
        DeleteFileA(shot.c_str());
        int foreground = 0;
        const DWORD code = run_game("-renderer " + std::string(renderers[i]) + " -shot \"" + shot + "\"", foreground);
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
