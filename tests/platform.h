// What the tests need from the operating system: platform_win32.cpp, platform_mac.cpp.
#pragma once
#include <memory>
#include <string>
#include <vector>

#include "platform/window.h"
#include "re/test.h"

// Cases that compare with Direct3D 9: elsewhere the test frame lists them as skipped.
#ifdef _WIN32
#define RE_TEST_WINDOWS(name) RE_TEST(name)
#define RE_TEST_DATA_WINDOWS(name) RE_TEST_DATA(name)
constexpr const char* kRenderers[] = {"d3d9", "gdi"};
#else
#define RE_TEST_WINDOWS(name) RE_TEST_NEEDS(name, "Windows")
#define RE_TEST_DATA_WINDOWS(name) RE_TEST_NEEDS(name, "Windows")
constexpr const char* kRenderers[] = {"gdi"};
#endif

// With a separator at its end; the test frame points it next to the program.
std::string temp_dir();
// The names of the *.zip in a folder, sorted.
std::vector<std::string> zips_in(const std::string& folder);
void make_folder(const std::string& folder);
void remove_folder(const std::string& folder);
// `to` is the file `from`, by a link where the drive allows one; what was there goes.
void link_file(const std::string& from, const std::string& to);

// A window of this program: seen on a screen, clicked and closed the way the system does it.
bool on_screen(const sz::Window& window);
bool in_foreground();
void click(const sz::Window& window, int x, int y);
void close(const sz::Window& window);

// Runs a program and waits for its end, at most 320 s; its exit code. Quotes in `arguments` are those of both shells.
int run_program(const std::string& path, const std::string& arguments);

// The game as a program of its own, next to the tests.
class Program {
public:
    explicit Program(const std::string& arguments);
    ~Program();
    Program(const Program&) = delete;
    Program& operator=(const Program&) = delete;

    // Once it has one; input goes there.
    bool find_window();
    bool has_window() const;
    void key(int code);
    void key_up(int code);
    void move(int x, int y);
    // Waits for the end, at most a minute, and gives the exit code. Counts how often the program was seen in the
    // foreground (macOS: on a screen at all).
    int finish(int& foreground_samples);

private:
    struct Process;
    std::unique_ptr<Process> process_;
};
