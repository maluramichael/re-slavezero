// What the engine asks of the operating system besides window and sound: system.cpp (Win32), system_posix.cpp.
#pragma once
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <string>
#include <vector>

namespace sz {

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
// A name from the command line as the file functions take it: ANSI on Windows, else UTF-8. Throws if it does not fit.
std::string narrow(const std::wstring& text, const char* what);
// The same for the constructors of streams, which take wide names on Windows only.
#ifdef _WIN32
inline const std::wstring& stream_name(const std::wstring& path) {
    return path;
}
#else
std::string stream_name(const std::wstring& path);
std::wstring widen(const std::string& argument);
#endif

// Milliseconds of a clock that never goes back.
uint32_t ticks();
void sleep_ms(int milliseconds);
// Sets SLAVEZERO_BACKGROUND, see background_mode().
void enter_background_mode();
// For somebody who is watching: a dialog.
void show_error(const char* text);

}  // namespace sz
