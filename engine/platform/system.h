// What the engine asks of the operating system besides window and sound: system.cpp (Win32), system_posix.cpp.
#pragma once
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <string>
#include <vector>

namespace sz {

// Every path and name here is UTF-8.

// The folder of the program with a separator at its end.
std::string exe_folder();
bool file_exists(const std::string& path);
void delete_file(const std::string& path);
// `path` becomes what `fresh` is, in one step; false: nothing changed.
bool replace_file(const std::string& fresh, const std::string& path);
// When the file was last written, in local time; false: there is none.
bool modified_at(const std::string& path, std::tm& when);
// nullptr: cannot be written.
std::FILE* create_file(const std::wstring& path);
// Between the wide text of the command line and the UTF-8 the engine works with.
std::string narrow(const std::wstring& text);
std::wstring widen(const std::string& text);
// A path as the constructors of streams take it: they read a narrow name in the ANSI code page on Windows, so a
// UTF-8 path given to them as it is opens the wrong file or none, and the compiler says nothing.
#ifdef _WIN32
inline std::wstring stream_name(const std::wstring& path) {
    return path;
}
inline std::wstring stream_name(const std::string& path) {
    return widen(path);
}
// For fopen, which reads the ANSI code page: only for re::log_open of anvil v0.14.0. Goes when this repo pins a tag
// that opens the log by its wide name (re/file.h).
std::string narrow_fopen_name(const std::string& path);
#else
std::string stream_name(const std::wstring& path);
inline const std::string& stream_name(const std::string& path) {
    return path;
}
inline const std::string& narrow_fopen_name(const std::string& path) {
    return path;
}
#endif

// Milliseconds of a clock that never goes back.
uint32_t ticks();
void sleep_ms(int milliseconds);
// Sets SLAVEZERO_BACKGROUND, see background_mode().
void enter_background_mode();
// For somebody who is watching: a dialog.
void show_error(const char* text);

}  // namespace sz
