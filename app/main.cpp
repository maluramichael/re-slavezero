// slavezero.exe [-data <game folder>] [-renderer d3d9|gdi|auto] [-controls modern|classic] [-background]
//               [-shot <file.bmp>] [-level <mission> [-camera x,y,z,yaw,pitch[,roll]]]
// Starts in the main menu. The game folder is the one holding Data and Missions; without -data it is the program's
// folder. -level starts in a mission (m01_a) as the player: keys as in szOptions.ini and the mouse, Enter logs where
// the player is, Esc ends. -controls classic takes the file as it is; modern (default) also jumps with space and looks
// up when the mouse goes up. With -camera a free camera flies instead: W A S D move, space and C up and down, arrows
// and the mouse turn, + and - change the speed, Enter logs where it is. -shot draws one frame off screen, writes it
// and ends; exit code 1 if that fails. Messages go to slavezero.log next to the program.
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <exception>
#include <fstream>
#include <iterator>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>

#include "game/collision.h"
#include "game/controls.h"
#include "game/wcamera.h"
#include "game/zplayer.h"
#include "gfx/renderer.h"
#include "menu/menu.h"
#include "platform/window.h"
#include "re/log.h"
#include "scene/scene.h"

namespace {

constexpr char kActor[] = "a_slave0_live";  // the player mech
constexpr char kStart[] = "player_start_1";

// Where the free camera stands; angles in degrees, as camera_at() takes them.
struct View {
    sz::Vec3 position;
    float yaw = 90, pitch = 0, roll = 0;
    sz::Camera camera() const { return sz::camera_at(position, yaw, pitch, roll); }
};

struct Options {
    sz::RendererKind renderer = sz::RendererKind::Auto;
    bool background = false;
    std::wstring shot;
    std::string data;
    std::string level;
    bool modern = true;  // -controls
    View view;
    bool placed = false;  // by -camera
};

std::string ansi(const wchar_t* text, const char* what) {
    // ponytail: folder in the ANSI code page, as the file functions take it; wide paths if one ever fails.
    char out[MAX_PATH] = {};
    if (!WideCharToMultiByte(CP_ACP, 0, text, -1, out, MAX_PATH, nullptr, nullptr))
        throw std::runtime_error(std::string(what) + ": name too long");
    return out;
}

Options parse(int argc, wchar_t** argv) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::wstring arg = argv[i];
        if (arg == L"-data" && i + 1 < argc) {
            options.data = ansi(argv[++i], "-data");
        } else if (arg == L"-level" && i + 1 < argc) {
            options.level = ansi(argv[++i], "-level");
        } else if (arg == L"-camera" && i + 1 < argc) {
            View& v = options.view;
            if (swscanf_s(argv[++i], L"%f,%f,%f,%f,%f,%f", &v.position.x, &v.position.y, &v.position.z, &v.yaw,
                          &v.pitch, &v.roll) < 5)
                throw std::runtime_error("-camera needs x,y,z,yaw,pitch[,roll]");
            options.placed = true;
        } else if (arg == L"-controls" && i + 1 < argc) {
            const std::wstring kind = argv[++i];
            if (kind != L"modern" && kind != L"classic") throw std::runtime_error("-controls needs modern or classic");
            options.modern = kind == L"modern";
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

// The scene, if any, with the menu picture over it, if any.
bool draw_frame(sz::Renderer& renderer, const sz::Scene* scene, const sz::Camera& camera, const sz::Menu* menu,
                bool cursor, sz::Image* capture) {
    if (!renderer.begin_frame(0)) return false;
    if (scene) scene->draw(renderer, camera, sz::Menu::kWidth, sz::Menu::kHeight);
    if (menu) {
        sz::Image image;
        menu->render(image, cursor, scene ? sz::kClear : 0);
        renderer.picture(image);
    }
    renderer.end_frame(capture);
    return true;
}

void shoot(sz::Window& window, sz::Renderer& renderer, const sz::Scene* scene, const sz::Camera& camera,
           const sz::Menu* menu, const std::wstring& path) {
    sz::Image image;
    window.pump();
    if (!draw_frame(renderer, scene, camera, menu, true, &image) || image.pixels.empty())
        throw std::runtime_error("cannot take the picture");
    if (!write_bmp(path, image)) throw std::runtime_error("cannot write the picture");
}

// Every change of screen or selection goes to the log: tests follow the program there.
void report(const sz::Menu& menu, std::string& last) {
    std::string now = std::string("screen: ") + sz::screen_name(menu.screen()) + " " + menu.selected_label();
    if (now != last) re::log_line("%s", now.c_str());
    last = std::move(now);
}

// The free camera: moves while keys are held, turns with the arrows and the mouse.
void fly(sz::Window& window, sz::Renderer& renderer, const sz::Scene& scene, View view) {
    std::set<int> held;
    float speed = 4;  // units per frame
    int mouse_x = 0, mouse_y = 0;
    bool mouse_seen = false;
    ULONGLONG last = GetTickCount();
    while (window.pump()) {
        for (const sz::Input& input : window.take_input()) {
            if (input.kind == sz::Input::Kind::Move) {
                if (mouse_seen) {
                    view.yaw -= static_cast<float>(input.x - mouse_x) * 0.25f;
                    view.pitch -= static_cast<float>(input.y - mouse_y) * 0.25f;
                }
                mouse_x = input.x;
                mouse_y = input.y;
                mouse_seen = true;
            } else if (input.kind == sz::Input::Kind::KeyUp) {
                if (input.key)
                    held.erase(input.key);
                else
                    held.clear();
            } else if (input.kind == sz::Input::Kind::Key) {
                held.insert(input.key);
                if (input.key == VK_ESCAPE) return;
                if (input.key == VK_OEM_PLUS || input.key == VK_ADD) speed = std::min(speed * 2, 128.0f);
                if (input.key == VK_OEM_MINUS || input.key == VK_SUBTRACT) speed = std::max(speed / 2, 0.25f);
                if (input.key == VK_RETURN)
                    re::log_line("camera %.2f,%.2f,%.2f,%.2f,%.2f", view.position.x, view.position.y, view.position.z,
                                 view.yaw, view.pitch);
            }
        }
        // Steps of a sixtieth of a second, however long a frame takes.
        const ULONGLONG now = GetTickCount();
        const float steps = std::min<float>(static_cast<float>(now - last) * 0.06f, 6);
        last = now;
        const auto axis = [&](int plus, int minus) {
            return static_cast<float>(static_cast<int>(held.count(plus)) - static_cast<int>(held.count(minus)));
        };
        view.yaw += axis(VK_LEFT, VK_RIGHT) * 1.5f * steps;
        view.pitch = std::max(-89.0f, std::min(89.0f, view.pitch + axis(VK_UP, VK_DOWN) * 1.5f * steps));
        const sz::Camera camera = view.camera();
        const float ahead = axis('W', 'S') * speed * steps, aside = axis('D', 'A') * speed * steps;
        view.position.x += camera.forward.x * ahead + camera.right.x * aside;
        view.position.y += camera.forward.y * ahead + camera.right.y * aside;
        view.position.z += camera.forward.z * ahead + camera.right.z * aside + axis(VK_SPACE, 'C') * speed * steps;
        draw_frame(renderer, &scene, view.camera(), nullptr, false, nullptr);
        Sleep(5);
    }
}

sz::Controls read_controls(const std::string& game, bool modern) {
    std::ifstream in(game + "/szOptions.ini", std::ios::binary);
    return sz::Controls({std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()}, modern);
}

// The player in a mission, until Esc or until the window closes. The game runs in steps of a thirtieth of a second;
// between two of them the mech and the camera are drawn on the way.
void play(sz::Window& window, sz::Renderer& renderer, sz::Scene& scene, const Options& options,
          const std::string& game) {
    const sz::Instance* start = scene.find(kStart);
    if (!start) throw std::runtime_error("the mission has no start for the player");
    const sz::World world(scene.solid());
    const sz::Controls controls = read_controls(game, options.modern);
    sz::Player player(start->matrix);
    player.step(world, {});  // onto the floor
    sz::Vec3 before = player.position();
    const auto draw = [&](float share, sz::Image* capture) {
        const sz::Vec3 &now = player.position(),
                       at = {before.x + (now.x - before.x) * share, before.y + (now.y - before.y) * share,
                             before.z + (now.z - before.z) * share};
        scene.pose(sz::standing(at, player.yaw()), player.animation(), player.animation_time(),
                   player.animation_loops());
        return draw_frame(renderer, &scene, sz::follow_camera(world, at, player.yaw(), player.pitch()), nullptr, false,
                          capture);
    };
    if (!options.shot.empty()) {
        sz::Image image;
        window.pump();
        if (!draw(1, &image) || image.pixels.empty() || !write_bmp(options.shot, image))
            throw std::runtime_error("cannot take the picture");
        return;
    }
    window.hide_cursor();
    std::set<int> held;
    float owed = 0;  // seconds not yet stepped
    auto last = std::chrono::steady_clock::now();
    while (window.pump()) {
        for (const sz::Input& input : window.take_input()) {
            if (input.kind == sz::Input::Kind::KeyUp) {
                if (input.key)
                    held.erase(input.key);
                else
                    held.clear();
            } else if (input.kind == sz::Input::Kind::Key) {
                held.insert(input.key);
                if (input.key == VK_ESCAPE) return;
                if (input.key == VK_RETURN)
                    re::log_line("player %.2f,%.2f,%.2f,%.2f,%.2f", player.position().x, player.position().y,
                                 player.position().z, player.yaw(), player.pitch());
            }
        }
        int dx = 0, dy = 0;
        window.mouse_delta(dx, dy);
        player.look(controls.yaw(dx), controls.pitch(dy));
        const auto now = std::chrono::steady_clock::now();
        owed += std::min(std::chrono::duration<float>(now - last).count(), 0.2f);
        last = now;
        const int due = static_cast<int>(owed / sz::Player::kStepSeconds);
        owed -= static_cast<float>(due) * sz::Player::kStepSeconds;
        for (int i = 0; i < due; ++i) {
            before = player.position();
            player.step(world, controls.keys(held));
        }
        draw(owed / sz::Player::kStepSeconds, nullptr);
        Sleep(5);
    }
}

void view_level(const Options& options, const std::string& game) {
    sz::Scene scene(game, options.level, "", options.placed ? "" : kActor);
    re::log_line("level %s: %zu faces", options.level.c_str(), scene.faces());
    for (const std::string& name : scene.missing()) re::log_line("no model: %s", name.c_str());
    sz::Window window(L"re-slavezero", sz::Menu::kWidth, sz::Menu::kHeight);
    const auto renderer = sz::make_renderer(window.handle(), options.renderer);
    re::log_line("renderer: %s", renderer->name());
    scene.upload(*renderer);
    if (!options.placed && scene.find(kStart)) return play(window, *renderer, scene, options, game);
    View view = options.view;
    if (!options.placed) view.position = scene.middle();  // no player here: look at the middle of the level
    if (!options.shot.empty())
        shoot(window, *renderer, &scene, view.camera(), nullptr, options.shot);
    else
        fly(window, *renderer, scene, view);
}

int run(const Options& options) {
    if (options.background) _putenv_s("SLAVEZERO_BACKGROUND", "1");
    const std::string game = options.data.empty() ? exe_folder() : options.data;
    if (!options.level.empty()) {
        view_level(options, game);
        return 0;
    }
    sz::Menu menu(game);
    // Behind the menu stands the start level, seen from the camera object the game puts there.
    sz::Scene scene(game, "m00_startup", "r_startup_menu");
    const sz::Instance* eye = scene.find("menu_start_1");
    if (!eye) throw std::runtime_error("m00_startup has no camera for the menu");
    const sz::Camera camera = sz::camera_from(eye->matrix);
    sz::Window window(L"re-slavezero", sz::Menu::kWidth, sz::Menu::kHeight);
    const auto renderer = sz::make_renderer(window.handle(), options.renderer);
    re::log_line("renderer: %s", renderer->name());
    scene.upload(*renderer);
    if (!options.shot.empty()) {
        shoot(window, *renderer, &scene, camera, &menu, options.shot);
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
            else if (input.kind == sz::Input::Kind::KeyUp)
                continue;
            else if (input.key == VK_RETURN)
                menu.activate();
            else if (input.key == VK_ESCAPE)
                menu.back();
            report(menu, last);
        }
        if (menu.screen() == sz::Screen::Mission) {
            // ponytail: every new game is the first mission; the campaign and the difficulty come later.
            {
                sz::Scene mission(game, "m01_a", "", kActor);
                mission.upload(*renderer);
                play(window, *renderer, mission, options, game);
            }
            re::log_line("mission left");
            scene.upload(*renderer);
            menu.back();
            report(menu, last);
        }
        menu.step();
        draw_frame(*renderer, &scene, camera, &menu, true, nullptr);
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
