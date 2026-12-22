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

bool window_picture(HWND__* window, const std::wstring& path) {
    RECT area = {};
    GetWindowRect(window, &area);
    const int width = area.right - area.left, height = area.bottom - area.top;
    const HDC screen = GetDC(nullptr);
    const HDC context = CreateCompatibleDC(screen);
    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    const HBITMAP bitmap = CreateDIBSection(context, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    bool written = false;
    if (bitmap) {
        const HGDIOBJ old = SelectObject(context, bitmap);
        // 2: PW_RENDERFULLCONTENT, for the themed controls of Windows 8.1 and later; older ones ignore it.
        if (PrintWindow(window, context, 2) || PrintWindow(window, context, 0)) {
            GdiFlush();
            written = write_bmp(path, width, height, static_cast<const uint32_t*>(bits));
        }
        SelectObject(context, old);
        DeleteObject(bitmap);
    }
    DeleteDC(context);
    ReleaseDC(nullptr, screen);
    return written;
}

}  // namespace sz
