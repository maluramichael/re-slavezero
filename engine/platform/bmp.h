// A picture as a file: 32 bit BMP.
#pragma once
#include <cstdint>
#include <string>

struct HWND__;  // NOLINT(bugprone-reserved-identifier): the type behind HWND; window_sdl.cpp has its own

namespace sz {

// width x height pixels, rows from the top; false: not written.
bool write_bmp(const std::wstring& path, int width, int height, const uint32_t* pixels);
// The window with its frame as it draws itself, also off screen; false: not written.
bool window_picture(HWND__* window, const std::wstring& path);

}  // namespace sz
