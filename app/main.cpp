// slavezero.exe [-data <game folder>] [-renderer d3d9|gdi|auto] [-background] [-shot <file.bmp>]
// Starts in the main menu. The game folder is the one holding Data and Missions; without -data it is the program's
// folder. -shot draws one frame off screen, writes it and ends; exit code 1 if that fails. Messages go to
// slavezero.log next to the program.
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <exception>
#include <stdexcept>
#include <string>

#include "gfx/renderer.h"
#include "menu/menu.h"
#include "platform/window.h"
#include "re/log.h"

namespace {

struct Options {
    sz::RendererKind renderer = sz::RendererKind::Auto;
    bool background = false;
    std::wstring shot;
    std::string data;
};

Options parse(int argc, wchar_t** argv) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::wstring arg = argv[i];
        if (arg == L"-data" && i + 1 < argc) {
            // ponytail: folder in the ANSI code page, as the file functions take it; wide paths if one ever fails.
            char path[MAX_PATH] = {};
            if (!WideCharToMultiByte(CP_ACP, 0, argv[++i], -1, path, MAX_PATH, nullptr, nullptr))
                throw std::runtime_error("-data: folder name too long");
            options.data = path;
        } else if (arg == L"-background") {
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

std::string exe_folder() {
    char path[MAX_PATH] = {};
    const DWORD length = GetModuleFileNameA(nullptr, path, MAX_PATH);
    const std::string exe(path, length);
    return exe.substr(0, exe.find_last_of("\\/") + 1);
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

bool draw_frame(sz::Renderer& renderer, const sz::Menu& menu, bool cursor, sz::Image* capture) {
    sz::Image image;
    menu.render(image, cursor);
    if (!renderer.begin_frame(0)) return false;
    renderer.picture(image);
    renderer.end_frame(capture);
    return true;
}

// Every change of screen or selection goes to the log: tests follow the program there.
void report(const sz::Menu& menu, std::string& last) {
    std::string now = std::string("screen: ") + sz::screen_name(menu.screen()) + " " + menu.selected_label();
    if (now != last) re::log_line("%s", now.c_str());
    last = std::move(now);
}

int run(const Options& options) {
    if (options.background) _putenv_s("SLAVEZERO_BACKGROUND", "1");
    sz::Menu menu(options.data.empty() ? exe_folder() : options.data);
    sz::Window window(L"re-slavezero", sz::Menu::kWidth, sz::Menu::kHeight);
    const auto renderer = sz::make_renderer(window.handle(), options.renderer);
    re::log_line("renderer: %s", renderer->name());
    if (!options.shot.empty()) {
        sz::Image image;
        window.pump();
        if (!draw_frame(*renderer, menu, true, &image) || image.pixels.empty())
            throw std::runtime_error("cannot take the picture");
        if (!write_bmp(options.shot, image)) throw std::runtime_error("cannot write the picture");
        return 0;
    }
    window.hide_cursor();
    std::string last;
    report(menu, last);
    while (!menu.quit() && window.pump()) {
        for (const sz::Input& input : window.take_input()) {
            if (input.kind == sz::Input::Kind::Move)
                menu.move(input.x, input.y);
            else if (input.kind == sz::Input::Kind::Click)
                menu.click(input.x, input.y);
            else if (input.key == VK_RETURN)
                menu.activate();
            else if (input.key == VK_ESCAPE)
                menu.back();
            report(menu, last);
        }
        menu.step();
        draw_frame(*renderer, menu, true, nullptr);
        Sleep(15);
    }
    if (menu.quit()) re::log_line("quit from the menu");
    return 0;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    re::log_open(exe_folder() + "slavezero.log");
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
