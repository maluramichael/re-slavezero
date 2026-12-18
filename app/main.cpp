// slavezero.exe [-renderer d3d9|gdi|auto] [-background] [-shot <file.bmp>]
// -shot draws one frame off screen, writes it and ends; exit code 1 if that fails. Messages go to slavezero.log
// next to the program.
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <exception>
#include <stdexcept>
#include <string>

#include "gfx/renderer.h"
#include "gfx/test_picture.h"
#include "platform/window.h"
#include "re/log.h"

namespace {

struct Options {
    sz::RendererKind renderer = sz::RendererKind::Auto;
    bool background = false;
    std::wstring shot;
};

Options parse(int argc, wchar_t** argv) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::wstring arg = argv[i];
        if (arg == L"-background") {
            options.background = true;
        } else if (arg == L"-shot" && i + 1 < argc) {
            options.shot = argv[++i];
            options.background = true;
        } else if (arg == L"-renderer" && i + 1 < argc) {
            const std::wstring kind = argv[++i];
            if (kind == L"d3d9")
                options.renderer = sz::RendererKind::D3d9;
            else if (kind == L"gdi")
                options.renderer = sz::RendererKind::Gdi;
            else if (kind != L"auto")
                throw std::runtime_error("-renderer needs d3d9, gdi or auto");
        } else {
            throw std::runtime_error("unknown argument");
        }
    }
    return options;
}

std::string log_path() {
    char path[MAX_PATH] = {};
    const DWORD length = GetModuleFileNameA(nullptr, path, MAX_PATH);
    const std::string exe(path, length);
    return exe.substr(0, exe.find_last_of("\\/") + 1) + "slavezero.log";
}

// 32 bit BMP, rows from the top.
bool write_bmp(const std::wstring& path, const sz::Image& image) {
    BITMAPFILEHEADER file = {};
    BITMAPINFOHEADER info = {};
    const DWORD bytes = static_cast<DWORD>(image.pixels.size()) * 4;  // 32 bit per pixel
    file.bfType = 0x4D42;                                             // "BM"
    file.bfOffBits = sizeof(file) + sizeof(info);
    file.bfSize = file.bfOffBits + bytes;
    info.biSize = sizeof(info);
    info.biWidth = image.width;
    info.biHeight = -image.height;
    info.biPlanes = 1;
    info.biBitCount = 32;
    FILE* out = nullptr;
    if (_wfopen_s(&out, path.c_str(), L"wb") != 0 || !out) return false;
    const bool written = std::fwrite(&file, sizeof(file), 1, out) == 1 &&
                         std::fwrite(&info, sizeof(info), 1, out) == 1 &&
                         std::fwrite(image.pixels.data(), 1, bytes, out) == bytes;
    return std::fclose(out) == 0 && written;
}

bool draw_frame(sz::Renderer& renderer, HWND window, sz::Image* capture) {
    RECT client = {};
    GetClientRect(window, &client);
    if (!renderer.begin_frame(sz::kTestBackground)) return false;
    const auto picture = sz::test_picture(client.right, client.bottom);
    renderer.draw(picture.data(), picture.size());
    renderer.end_frame(capture);
    return true;
}

int run(const Options& options) {
    if (options.background) _putenv_s("SLAVEZERO_BACKGROUND", "1");
    sz::Window window(L"re-slavezero", 640, 480);
    const auto renderer = sz::make_renderer(window.handle(), options.renderer);
    re::log_line("renderer: %s", renderer->name());
    if (!options.shot.empty()) {
        sz::Image image;
        window.pump();
        if (!draw_frame(*renderer, window.handle(), &image) || image.pixels.empty())
            throw std::runtime_error("cannot take the picture");
        if (!write_bmp(options.shot, image)) throw std::runtime_error("cannot write the picture");
        return 0;
    }
    while (window.pump()) {
        draw_frame(*renderer, window.handle(), nullptr);
        Sleep(10);
    }
    return 0;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    re::log_open(log_path());
    try {
        return run(parse(__argc, __wargv));
    } catch (const std::exception& error) {
        re::log_line("error: %s", error.what());
        // Unattended runs never open a dialog.
        if (!sz::background_mode() && !std::wcsstr(GetCommandLineW(), L"-shot") &&
            !std::wcsstr(GetCommandLineW(), L"-background"))
            MessageBoxA(nullptr, error.what(), "re-slavezero", MB_ICONERROR);
        return 1;
    }
}
