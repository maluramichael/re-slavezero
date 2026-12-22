#include "platform/bmp.h"

#include <windows.h>

#include <cstdio>

namespace sz {

bool write_bmp(const std::wstring& path, int width, int height, const uint32_t* pixels) {
    BITMAPFILEHEADER file = {};
    BITMAPINFOHEADER info = {};
    const DWORD bytes = static_cast<DWORD>(width) * static_cast<DWORD>(height) * 4;  // 32 bit per pixel
    file.bfType = 0x4D42;                                                            // "BM"
    file.bfOffBits = sizeof(file) + sizeof(info);
    file.bfSize = file.bfOffBits + bytes;
    info.biSize = sizeof(info);
    info.biWidth = width;
    info.biHeight = -height;
    info.biPlanes = 1;
    info.biBitCount = 32;
    FILE* out = nullptr;
    if (_wfopen_s(&out, path.c_str(), L"wb") != 0 || !out) return false;
    const bool written = std::fwrite(&file, sizeof(file), 1, out) == 1 &&
                         std::fwrite(&info, sizeof(info), 1, out) == 1 && std::fwrite(pixels, 1, bytes, out) == bytes;
    return std::fclose(out) == 0 && written;
}

}  // namespace sz
