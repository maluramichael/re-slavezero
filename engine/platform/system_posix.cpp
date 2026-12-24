#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#include <sys/stat.h>
#include <unistd.h>

#include <chrono>
#include <climits>
#include <cstdlib>
#include <filesystem>
#include <stdexcept>
#include <thread>

#include "platform/system.h"
#include "re/sdl/window.h"

namespace sz {

std::string exe_folder() {
    char path[PATH_MAX] = {}, real[PATH_MAX] = {};
#ifdef __APPLE__
    uint32_t size = sizeof(path);
    if (_NSGetExecutablePath(path, &size) != 0) return "./";
#else
    if (readlink("/proc/self/exe", path, sizeof(path) - 1) <= 0) return "./";
#endif
    if (!realpath(path, real)) return "./";
    const std::string exe(real);
    return exe.substr(0, exe.find_last_of('/') + 1);
}

bool file_exists(const std::string& path) {
    return access(path.c_str(), F_OK) == 0;
}

void delete_file(const std::string& path) {
    unlink(path.c_str());
}

bool replace_file(const std::string& fresh, const std::string& path) {
    return std::rename(fresh.c_str(), path.c_str()) == 0;
}

bool modified_at(const std::string& path, std::tm& when) {
    struct stat file = {};
    return stat(path.c_str(), &file) == 0 && localtime_r(&file.st_mtime, &when) != nullptr;
}

std::FILE* create_file(const std::wstring& path) {
    return std::fopen(stream_name(path).c_str(), "wb");
}

std::string stream_name(const std::wstring& path) {
    return std::filesystem::path(path).string();
}

std::wstring widen(const std::string& argument) {
    return std::filesystem::path(argument).wstring();
}

std::string narrow(const std::wstring& text, const char*) {
    return stream_name(text);
}

uint32_t ticks() {
    using std::chrono::milliseconds;
    return static_cast<uint32_t>(
        std::chrono::duration_cast<milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}

void sleep_ms(int milliseconds) {
    std::this_thread::sleep_for(std::chrono::milliseconds(milliseconds));
}

void enter_background_mode() {
    setenv("SLAVEZERO_BACKGROUND", "1", 1);
}

void show_error(const char* text) {
    re::sdl::show_error_box("re-slavezero", text);
}

}  // namespace sz
