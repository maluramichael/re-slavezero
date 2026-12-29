#include "platform.h"

#ifdef __APPLE__
#include <CoreGraphics/CoreGraphics.h>
#endif
#include <SDL.h>
#include <dirent.h>
#include <signal.h>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cstdlib>
#include <fstream>

#include "platform/system.h"

extern char** environ;

namespace {

// Windows of the process on any screen, as the window server has them. Linux has no call for it that works on X11 and
// Wayland, there it is always 0.
#ifdef __APPLE__
int shown_windows(pid_t process) {
    const CFArrayRef all = CGWindowListCopyWindowInfo(kCGWindowListOptionOnScreenOnly, kCGNullWindowID);
    if (!all) return 0;
    int count = 0;
    for (CFIndex i = 0; i < CFArrayGetCount(all); ++i) {
        const auto window = static_cast<CFDictionaryRef>(CFArrayGetValueAtIndex(all, i));
        const auto owner = static_cast<CFNumberRef>(CFDictionaryGetValue(window, kCGWindowOwnerPID));
        int id = 0;
        if (owner && CFNumberGetValue(owner, kCFNumberIntType, &id)) count += id == process;
    }
    CFRelease(all);
    return count;
}
#else
int shown_windows(pid_t) {
    return 0;
}
#endif

Uint32 id_of(const sz::Window&) {
    // The only window of this program.
    for (Uint32 id = 1; id < 1000; ++id)
        if (SDL_GetWindowFromID(id)) return id;
    return 0;
}

pid_t shell_start(const std::string& path, const std::string& arguments) {
    std::string shell = "/bin/sh", option = "-c", command = "exec '" + path + "' " + arguments;
    char* argv[] = {&shell[0], &option[0], &command[0], nullptr};
    pid_t id = 0;
    return posix_spawn(&id, shell.c_str(), nullptr, nullptr, argv, environ) == 0 ? id : 0;
}

// Waits for the end, kills after `limit` ms; `each` runs while it lives. The exit code.
template <class Each>
int wait_for(pid_t id, uint32_t limit, Each each) {
    const uint32_t begin = sz::ticks();
    int status = 0;
    pid_t ended = 0;
    while ((ended = waitpid(id, &status, WNOHANG)) == 0 && sz::ticks() - begin < limit) {
        each();
        sz::sleep_ms(20);
    }
    if (ended == 0) {
        kill(id, SIGKILL);
        waitpid(id, &status, 0);
    }
    return WIFEXITED(status) ? WEXITSTATUS(status) : 2;
}

}  // namespace

std::string temp_dir() {
    const char* dir = std::getenv("TMPDIR");
    return std::string(dir ? dir : ".") + "/";
}

std::vector<std::string> zips_in(const std::string& folder) {
    std::vector<std::string> out;
    DIR* open = opendir(folder.c_str());
    if (!open) return out;
    while (const dirent* entry = readdir(open)) {
        const std::string name = entry->d_name;
        if (name.size() > 4 && name.compare(name.size() - 4, 4, ".zip") == 0) out.push_back(name);
    }
    closedir(open);
    std::sort(out.begin(), out.end());
    return out;
}

void make_folder(const std::string& folder) {
    mkdir(folder.c_str(), 0777);
}

void remove_folder(const std::string& folder) {
    rmdir(folder.c_str());
}

void link_file(const std::string& from, const std::string& to) {
    unlink(to.c_str());
    link(from.c_str(), to.c_str());
}

bool on_screen(const sz::Window&) {
    return shown_windows(getpid()) > 0;
}

bool in_foreground() {
    return shown_windows(getpid()) > 0;
}

void click(const sz::Window& window, int x, int y) {
    SDL_Event event = {};
    event.type = SDL_MOUSEBUTTONDOWN;
    event.button.windowID = id_of(window);
    event.button.button = SDL_BUTTON_LEFT;
    event.button.x = x;
    event.button.y = y;
    SDL_PushEvent(&event);
}

void close(const sz::Window& window) {
    SDL_Event event = {};
    event.type = SDL_WINDOWEVENT;
    event.window.windowID = id_of(window);
    event.window.event = SDL_WINDOWEVENT_CLOSE;
    SDL_PushEvent(&event);
}

struct Program::Process {
    void send(const std::string& line) { std::ofstream(input, std::ios::app) << line + "\n"; }

    pid_t id = 0;
    bool window = false;
    std::string input = temp_dir() + "input.txt";
};

Program::Program(const std::string& arguments) : process_(std::make_unique<Process>()) {
    std::ofstream(process_->input, std::ios::trunc).flush();  // empty: the game opens it when it starts
    setenv("SLAVEZERO_INPUT", process_->input.c_str(), 1);
    process_->id = shell_start(sz::exe_folder() + "slavezero", arguments);
    unsetenv("SLAVEZERO_INPUT");
}

Program::~Program() {
    if (process_->id) {
        kill(process_->id, SIGKILL);
        waitpid(process_->id, nullptr, 0);
    }
}

// It is hidden, so there is nothing to look for: the input file reaches it.
bool Program::find_window() {
    process_->window = process_->id && kill(process_->id, 0) == 0;
    return process_->window;
}

bool Program::has_window() const {
    return process_->window;
}

void Program::key(int code) {
    process_->send("key " + std::to_string(code));
}

void Program::key_up(int code) {
    process_->send("up " + std::to_string(code));
}

void Program::move(int x, int y) {
    process_->send("move " + std::to_string(x) + " " + std::to_string(y));
}

int Program::finish(int& foreground_samples) {
    if (!process_->id) return -1;
    const pid_t id = process_->id;
    process_->id = 0;
    return wait_for(id, 180000, [&] { foreground_samples += shown_windows(id) > 0; });
}

int run_program(const std::string& path, const std::string& arguments) {
    const pid_t id = shell_start(path, arguments);
    return id ? wait_for(id, 320000, [] {}) : -1;
}
