// A picture as a file: 32 bit BMP.
#pragma once
#include <cstdint>
#include <string>

namespace sz {

// width x height pixels, rows from the top; false: not written.
bool write_bmp(const std::wstring& path, int width, int height, const uint32_t* pixels);

}  // namespace sz
