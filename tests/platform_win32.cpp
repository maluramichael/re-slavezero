#include "platform.h"

#include <windows.h>

#include <algorithm>

#include "platform/system.h"

namespace {

bool foreground_of(DWORD process) {
    DWORD owner = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &owner);
    return owner == process;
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

}  // namespace

std::string temp_dir() {
    wchar_t dir[MAX_PATH] = {};
    GetTempPathW(MAX_PATH, dir);
    return sz::narrow(dir);
}

std::vector<std::string> zips_in(const std::string& folder) {
    std::vector<std::string> out;
    WIN32_FIND_DATAA found = {};
    const HANDLE search = FindFirstFileA((folder + "/*.zip").c_str(), &found);
    if (search == INVALID_HANDLE_VALUE) return out;
    do {
        out.emplace_back(found.cFileName);
    } while (FindNextFileA(search, &found));
    FindClose(search);
    std::sort(out.begin(), out.end());
    return out;
}

void make_folder(const std::string& folder) {
    CreateDirectoryW(sz::widen(folder).c_str(), nullptr);
}

void remove_folder(const std::string& folder) {
    RemoveDirectoryW(sz::widen(folder).c_str());
}

void link_file(const std::string& from, const std::string& to) {
    const std::wstring source = sz::widen(from), target = sz::widen(to);
    DeleteFileW(target.c_str());
    if (!CreateHardLinkW(target.c_str(), source.c_str(), nullptr)) CopyFileW(source.c_str(), target.c_str(), FALSE);
}

bool on_screen(const sz::Window& window) {
    return MonitorFromWindow(window.handle(), MONITOR_DEFAULTTONULL) != nullptr;
}

bool in_foreground() {
    return foreground_of(GetCurrentProcessId());
}

void click(const sz::Window& window, int x, int y) {
    SendMessageW(window.handle(), WM_LBUTTONDOWN, 0, MAKELPARAM(x, y));
}

void close(const sz::Window& window) {
    PostMessageW(window.handle(), WM_CLOSE, 0, 0);
}

int run_program(const std::string& path, const std::string& arguments) {
    std::string command = "\"" + path + "\" " + arguments;
    STARTUPINFOA start = {};
    start.cb = sizeof(start);
    PROCESS_INFORMATION process = {};
    if (!CreateProcessA(nullptr, &command[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &start, &process))
        return -1;
    if (WaitForSingleObject(process.hProcess, 320000) != WAIT_OBJECT_0) TerminateProcess(process.hProcess, 2);
    DWORD code = static_cast<DWORD>(-1);
    GetExitCodeProcess(process.hProcess, &code);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return static_cast<int>(code);
}

struct Program::Process {
    PROCESS_INFORMATION info = {};
    HWND window = nullptr;
};

Program::Program(const std::string& arguments) : process_(std::make_unique<Process>()) {
    // The game is DPI aware: without this, on a scaled desktop Windows scales the pointer positions posted to it.
    // Loaded by name, as the game does: it does not exist on XP.
    using SetAware = BOOL(WINAPI*)();
    if (const auto aware =
            reinterpret_cast<SetAware>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetProcessDPIAware")))
        aware();
    std::string command = "\"" + sz::exe_folder() + "slavezero.exe\" " + arguments;
    STARTUPINFOA start = {};
    start.cb = sizeof(start);
    CreateProcessA(nullptr, &command[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &start, &process_->info);
}

Program::~Program() = default;

bool Program::find_window() {
    Search search = {process_->info.dwProcessId, nullptr};
    EnumWindows(of_process, reinterpret_cast<LPARAM>(&search));
    process_->window = search.window;
    return has_window();
}

bool Program::has_window() const {
    return process_->window != nullptr;
}

// Windows sends F10 as a system key.
void Program::key(int code) {
    PostMessageW(process_->window, code == VK_F10 ? WM_SYSKEYDOWN : WM_KEYDOWN, static_cast<WPARAM>(code), 0);
}

void Program::key_up(int code) {
    PostMessageW(process_->window, code == VK_F10 ? WM_SYSKEYUP : WM_KEYUP, static_cast<WPARAM>(code), 0);
}

void Program::move(int x, int y) {
    PostMessageW(process_->window, WM_MOUSEMOVE, 0, MAKELPARAM(x, y));
}

int Program::finish(int& foreground_samples) {
    const PROCESS_INFORMATION& process = process_->info;
    if (!process.hProcess) return -1;
    const DWORD begin = GetTickCount();
    DWORD waited = WAIT_TIMEOUT;
    while ((waited = WaitForSingleObject(process.hProcess, 10)) == WAIT_TIMEOUT && GetTickCount() - begin < 60000)
        foreground_samples += foreground_of(process.dwProcessId);
    if (waited != WAIT_OBJECT_0) TerminateProcess(process.hProcess, 2);
    DWORD code = static_cast<DWORD>(-1);
    GetExitCodeProcess(process.hProcess, &code);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    process_->info = {};
    return static_cast<int>(code);
}
