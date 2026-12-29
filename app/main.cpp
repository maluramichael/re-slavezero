// slavezero.exe [-data <game folder>] [-renderer d3d9|gdi|auto] [-controls modern|classic] [-background]
//               [-shot <file.bmp>] [-level <mission> [-camera x,y,z,yaw,pitch[,roll]] [-autopilot <seconds>]]
//               [-skipintro] [-res <width>x<height>] [-level <mission> -scenario <file> -soundlog <file>]
//               [-showcase-record <file.mp4> [-level <mission>] [-showcase-speed <n>] [-showcase-seconds <s>]
//               [-showcase-nomusic]]
// Starts in the main menu. The game folder is the one holding Data and Missions; without -data it is the program's
// folder. -level starts in a mission (m01_a) as the player: keys as in szOptions.ini and the mouse, Enter logs where
// the player is, Esc ends. In a mission the enemies fight: left mouse fires (or punches what is right in front), right
// mouse rockets, F stomps, C changes to the energy weapon. Esc opens the menu of the mission (resume, restart, new
// game, load, save, options, quit). F10 opens the settings anywhere, and with "Cheats" on in slavezero.ini a teleporter
// into every section (internal_menu.h). A mission that is over leads to the next one, or after victory or death back to
// the main menu (-level: the program ends). Ctrl+6 quick saves and Ctrl+7 loads that, as in the original (modern
// controls: F5 and F9 too); it is also saved when a section of a mission is reached. Next to the program lie the quick
// save, slavezero.sav, and the named saves of the menu's lists, savegame01.sav to savegame99.sav.
// -autopilot lets the engine's autopilot play instead; it plays the first <seconds> without drawing, then on the screen
// (or one frame with -shot), through every section of the first mission. -controls classic takes the file as it is;
// modern (default, or as the options menu has it) also jumps with space and looks up when the mouse goes up. With
// -scenario plays a scenario of the oracle without drawing and writes what is heard to -soundlog (docs/oracle.md).
// -showcase-record writes a video of the autopilot to the file: the sections it gets through from -level (default
// m01_a) on, in order, drawn unseen in 1920x1080 with the step in the top right corner and the sound mixed without a
// device (needs ffmpeg in the PATH). -showcase-speed 2 or more takes only every so many steps into the video,
// -showcase-seconds ends it after that long, -showcase-nomusic leaves out the music and keeps effects, ambience and
// speech. -camera a free camera flies instead: W A S D move, space and C up and down, arrows and the mouse turn, + and
// - change the speed, Enter logs where it is. -shot draws one frame off screen, writes it and ends; exit code 1 if that
// fails. Messages go to slavezero.log next to the program. The options menu (Audio, Video, Controls with the keys)
// keeps its settings in slavezero.ini next to the program, which is read after szOptions.ini; all of them count at
// once. -renderer and -controls win over it for one start. The picture is 4:3, shown with black bars where the window
// is not; with "Widescreen" on the video page (off unless turned on) a wider window shows more of a mission to the
// sides instead: HUD at its edges, menus in the middle (the start screen keeps its bars). "Resolution" on the video
// page says how large it is drawn: a fixed size, which the window then takes if the screen has room, or "auto"
// (default): as large as it is shown, in a window of the largest whole multiple of 640x480 that fits. -res gives the
// window that size for one start and the picture what fits into it (also off screen, for pictures with -shot). A size
// wider than 4:3 turns widescreen on for this start. A new game starts with the intro m00_intro when the option "Skip
// Movies" is off (it is on unless turned off; -skipintro turns it on); fire or Esc skip the intro.
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <exception>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include "assets/zip.h"
#include "audio/soundscape.h"
#include "game/autopilot.h"
#include "game/autopilot_runs.h"
#include "game/battle.h"
#include "game/collision.h"
#include "game/controls.h"
#include "game/savegame.h"
#include "game/settings.h"
#include "game/wcamera.h"
#include "game/whud.h"
#include "game/zplayer.h"
#include "gfx/renderer.h"
#include "menu/internal_menu.h"
#include "menu/menu.h"
#include "platform/bmp.h"
#include "platform/keys.h"
#include "platform/system.h"
#include "platform/window.h"
#include "re/log.h"
#include "scenario.h"
#include "scene/scene.h"
#include "showcase.h"

namespace {

constexpr char kActor[] = "a_slave0_live";  // the player mech
constexpr char kStart[] = "player_start_1";
// The first mission, and the camera scenes a new game shows before it unless "Skip Movies" is on.
constexpr char kFirstMission[] = "m01_a", kIntro[] = "m00_intro";
constexpr char kCredits[] = "credits";  // the level after the last mission; it has no start for a player

std::string new_game(const sz::Settings& settings) {
    return settings.skip_movies ? kFirstMission : kIntro;
}

// Where the free camera stands; angles in degrees, as camera_at() takes them.
struct View {
    sz::Vec3 position;
    float yaw = 90, pitch = 0, roll = 0;
    sz::Camera camera() const { return sz::camera_at(position, yaw, pitch, roll); }
};

struct Options {
    std::string renderer;  // -renderer, empty: as the settings say
    bool background = false;
    std::wstring shot, scenario, sound_log;
    std::string data;
    std::string level;
    bool modern = true;  // -controls
    bool modern_forced = false;
    bool skip_intro = false;    // -skipintro
    int width = 0, height = 0;  // -res
    View view;
    bool placed = false;   // by -camera
    float autopilot = -1;  // seconds it plays unseen first; below 0: the player plays
    sz::ShowcaseOptions showcase;
};

Options parse(const std::vector<std::wstring>& argv) {
    const size_t argc = argv.size();
    Options options;
    for (size_t i = 0; i < argc; ++i) {
        const std::wstring& arg = argv[i];
        if (arg == L"-data" && i + 1 < argc) {
            options.data = sz::narrow(argv[++i], "-data");
        } else if (arg == L"-level" && i + 1 < argc) {
            options.level = sz::narrow(argv[++i], "-level");
        } else if (arg == L"-camera" && i + 1 < argc) {
            View& v = options.view;
            if (std::swscanf(argv[++i].c_str(), L"%f,%f,%f,%f,%f,%f", &v.position.x, &v.position.y, &v.position.z,
                             &v.yaw, &v.pitch, &v.roll) < 5)
                throw std::runtime_error("-camera needs x,y,z,yaw,pitch[,roll]");
            options.placed = true;
        } else if (arg == L"-autopilot" && i + 1 < argc) {
            options.autopilot = std::max(0.0f, static_cast<float>(std::wcstod(argv[++i].c_str(), nullptr)));
        } else if (arg == L"-controls" && i + 1 < argc) {
            const std::wstring& kind = argv[++i];
            if (kind != L"modern" && kind != L"classic") throw std::runtime_error("-controls needs modern or classic");
            options.modern = kind == L"modern";
            options.modern_forced = true;
        } else if (arg == L"-res" && i + 1 < argc) {
            if (std::swscanf(argv[++i].c_str(), L"%dx%d", &options.width, &options.height) != 2 || options.width < 1 ||
                options.height < 1)
                throw std::runtime_error("-res needs <width>x<height>");
        } else if (arg == L"-showcase-record" && i + 1 < argc) {
            options.showcase.file = sz::narrow(argv[++i], "-showcase-record");
            options.background = true;
        } else if (arg == L"-showcase-speed" && i + 1 < argc) {
            options.showcase.speed = std::wcstod(argv[++i].c_str(), nullptr);
            if (!(options.showcase.speed >= 1)) throw std::runtime_error("-showcase-speed needs 1 or more");
        } else if (arg == L"-showcase-seconds" && i + 1 < argc) {
            options.showcase.seconds = std::wcstod(argv[++i].c_str(), nullptr);
            if (!(options.showcase.seconds > 0)) throw std::runtime_error("-showcase-seconds needs more than 0");
        } else if (arg == L"-showcase-nomusic") {
            options.showcase.no_music = true;
        } else if (arg == L"-skipintro") {
            options.skip_intro = true;
        } else if (arg == L"-background") {
            options.background = true;
        } else if (arg == L"-shot" && i + 1 < argc) {
            options.shot = argv[++i];
            options.background = true;
        } else if (arg == L"-scenario" && i + 1 < argc) {
            options.scenario = argv[++i];
            options.background = true;
        } else if (arg == L"-soundlog" && i + 1 < argc) {
            options.sound_log = argv[++i];
        } else if (arg == L"-renderer" && i + 1 < argc) {
            const std::wstring& kind = argv[++i];
            if (kind != L"d3d9" && kind != L"gdi" && kind != L"auto")
                throw std::runtime_error("-renderer needs d3d9, gdi or auto");
            options.renderer = sz::narrow(kind, "-renderer");
        } else {
            throw std::runtime_error("unknown argument");
        }
    }
    // A scenario runs unseen: the menu and the free camera would never end.
    if (!options.scenario.empty() && (options.level.empty() || options.placed))
        throw std::runtime_error("-scenario needs -level and no -camera");
    const sz::ShowcaseOptions& video = options.showcase;
    if (video.file.empty() && (video.speed != 1 || video.seconds > 0 || video.no_music))
        throw std::runtime_error("-showcase-speed, -showcase-seconds and -showcase-nomusic need -showcase-record");
    if (!video.file.empty() &&
        (options.placed || options.autopilot >= 0 || !options.shot.empty() || !options.scenario.empty()))
        throw std::runtime_error("-showcase-record takes no -camera, -autopilot, -shot or -scenario");
    // The video is a full HD picture, drawn wide.
    if (!video.file.empty()) options.width = sz::Showcase::kWidth, options.height = sz::Showcase::kHeight;
    return options;
}

bool write_image(const std::wstring& path, const sz::Image& image) {
    return sz::write_bmp(path, image.width, image.height, image.pixels.data());
}

// The scene, if any, with a picture over it, if any. `seconds` is the clock of the animations: below 0 the wall clock,
// but a picture taken for a file shows them at their start, so that it can be repeated.
bool draw_frame(sz::Renderer& renderer, const sz::Scene* scene, const sz::Camera& camera, const sz::Image* over,
                sz::Image* capture, double seconds = -1) {
    if (!renderer.begin_frame(0)) return false;
    if (scene)
        scene->draw(renderer, camera, renderer.width(), renderer.height(),
                    seconds >= 0 ? seconds
                    : capture    ? 0
                                 : sz::ticks() * 0.001);
    if (over) renderer.picture(*over);
    renderer.end_frame(capture);
    return true;
}

void shoot(sz::Window& window, sz::Renderer& renderer, const sz::Scene* scene, const sz::Camera& camera,
           const sz::Image* over, const std::wstring& path) {
    sz::Image image;
    window.pump();
    if (!draw_frame(renderer, scene, camera, over, &image) || image.pixels.empty())
        throw std::runtime_error("cannot take the picture");
    if (!write_image(path, image)) throw std::runtime_error("cannot write the picture");
}

// The width of the pictures over the frame (HUD, menu): 640, more in widescreen.
int picture_width(const sz::Window& window, const sz::Renderer& renderer) {
    if (!renderer.widescreen()) return sz::Menu::kWidth;
    int width = 0, height = 0;
    sz::client_size(window.handle(), width, height);
    return sz::wide_width(width, height, sz::Menu::kWidth, sz::Menu::kHeight);
}

// Every change of screen or selection goes to the log: tests follow the program there.
void report(const sz::Menu& menu, std::string& last) {
    std::string now = std::string("screen: ") + sz::screen_name(menu.screen()) + " " + menu.selected_label();
    if (menu.screen() == sz::Screen::SaveList || menu.screen() == sz::Screen::LoadList)
        now += " row " + std::to_string(menu.row());
    if (now != last) re::log_line("%s", now.c_str());
    last = std::move(now);
}

// The engine's own settings, next to the program: they win over szOptions.ini and leave that file as it is.
std::string settings_path() {
    return sz::exe_folder() + "slavezero.ini";
}

// One value into the engine's settings, what else stands there stays.
void keep_setting(const char* key, const std::string& value) {
    const std::string own = settings_path(), text = sz::with_values(sz::file_text(own), {{key, value}});
    if (!std::ofstream(own, std::ios::binary).write(text.data(), static_cast<std::streamsize>(text.size())))
        re::log_line("cannot write %s", own.c_str());
}

// The level and the corner of the performance display, as the settings say.
void set_display(sz::Window& window, const sz::Settings& settings) {
    window.performance.display.set_level(re::perf::level_from(settings.performance_display));
    window.performance.display.set_corner(re::perf::corner_from(settings.performance_corner));
}

// What arrived at the window, without the presses of Ctrl+F11: those go to the performance display, and its new level
// is kept. `menu` or `internal`, if any, hold the settings that are saved later.
std::vector<sz::Input> input_of(sz::Window& window, sz::Menu* menu, sz::InternalMenu* internal) {
    std::vector<sz::Input> out;
    for (const sz::Input& input : window.take_input()) {
        if (!window.performance.takes(input)) {
            out.push_back(input);
            continue;
        }
        const std::string level = re::perf::kLevelNames[static_cast<int>(window.performance.display.level())];
        re::log_line("performance display: %s", level.c_str());
        if (internal) menu = &internal->host();
        if (menu) {
            sz::Settings now = menu->settings();
            now.performance_display = level;
            menu->set_settings(now);
        }
        if (internal) internal->reload();
        keep_setting(re::perf::kLevelKey, level);
    }
    return out;
}

// The free camera: moves while keys are held, turns with the arrows and the mouse.
void fly(sz::Window& window, sz::Renderer& renderer, const sz::Scene& scene, View view) {
    std::set<int> held;
    float speed = 4;  // units per frame
    int mouse_x = 0, mouse_y = 0;
    bool mouse_seen = false;
    uint64_t last = sz::ticks();
    while (window.pump()) {
        for (const sz::Input& input : input_of(window, nullptr, nullptr)) {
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
        const uint64_t now = sz::ticks();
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
        // A frame that was drawn has waited for the screen; a Sleep on top takes 15 ms and costs every other frame.
        if (!draw_frame(renderer, &scene, view.camera(), nullptr, nullptr)) sz::sleep_ms(5);
    }
}

// -controls, when given, wins over the options menu.
sz::Controls read_controls(const std::string& game, const Options& options) {
    const std::string text = sz::options_text(game, settings_path());
    return sz::Controls(text, options.modern_forced ? options.modern : sz::Settings::read(text).modern);
}

// The window for a chosen resolution, see window_size(), in widescreen 16:9 if the screen has room. Off screen it keeps
// its size.
void size_window(sz::Window& window, int lines, bool wide) {
    if (sz::background_mode()) return;
    int width = 0, height = 0;
    window.room(width, height);
    sz::Rect size = sz::window_size(width, height, sz::Menu::kWidth, sz::Menu::kHeight, lines);
    if (wide) size.width = std::min(width, size.height * 16 / 9);
    window.resize(size.width, size.height);
}

// -res names a size wider than 4:3.
bool res_wide(const Options& options) {
    return options.width * sz::Menu::kHeight > options.height * sz::Menu::kWidth;
}

// The lines of the picture that fits into the window of -res.
int res_lines(const Options& options) {
    return sz::fit_rect(options.width, options.height, sz::Menu::kWidth, sz::Menu::kHeight).height;
}

// The window's renderer: it changes with the option of its name.
using Gfx = std::unique_ptr<sz::Renderer>;

// Pictures laid out in 640x480, at the chosen resolution and through the Gamma setting.
Gfx make_gfx(sz::Window& window, const sz::Settings& settings) {
    const sz::RendererKind kind = settings.renderer == "gdi"    ? sz::RendererKind::Gdi
                                  : settings.renderer == "d3d9" ? sz::RendererKind::D3d9
                                                                : sz::RendererKind::Auto;
    Gfx renderer = sz::make_renderer(window.handle(), kind);
    re::log_line("renderer: %s", renderer->name());
    renderer->fit(sz::Menu::kWidth, sz::Menu::kHeight);
    renderer->gamma(settings.gamma);
    renderer->resolution(settings.resolution);
    renderer->widescreen(settings.widescreen);
    renderer->bump_mapping(settings.bump_mapping);
    renderer->performance(&window.performance.display);
    return renderer;
}

// Keeps what the options menu changed and puts it to work; true: something changed. `before` are the settings it
// had, `shown` is the scene the renderer holds the textures of, `sounds` is what plays now.
bool settings_changed(sz::Menu& menu, const sz::Settings& before, sz::Window& window, Gfx& renderer, sz::Scene& shown,
                      sz::Audio& audio, sz::Soundscape* sounds) {
    if (!menu.take_changed()) return false;
    const sz::Settings& now = menu.settings();
    if (!now.save(settings_path())) re::log_line("cannot write %s", settings_path().c_str());
    audio.apply(now);
    if (sounds) sounds->levels();
    const bool left_fullscreen = window.fullscreen() && !now.fullscreen;
    window.set_fullscreen(now.fullscreen);
    if (now.renderer != before.renderer) {
        renderer.reset();  // first: a window takes one at a time
        renderer = make_gfx(window, now);
        shown.upload(*renderer);
    }
    renderer->gamma(now.gamma);
    renderer->bump_mapping(now.bump_mapping);
    set_display(window, now);
    // Only when it changed (or the window comes back from fullscreen): one the player has sized keeps its size.
    if (now.resolution != before.resolution || now.widescreen != before.widescreen ||
        (left_fullscreen && now.resolution)) {
        renderer->resolution(now.resolution);
        renderer->widescreen(now.widescreen);
        size_window(window, now.resolution, now.widescreen);
    }
    re::log_line("options changed");
    return true;
}

// A mission with its fight: the things the scene has to move, and the numbers of the battle. Before upload().
struct Stage {
    static constexpr int kShots = 24;  // of one template at a time

    Stage(sz::Scene& into, const std::string& game)
        : scene(into),
          battle(
              sz::battle_tables(game), scene.moving(), [&](const std::string& model) { return scene.box(model); },
              [&](const std::string& name) { return scene.find(name); }, scene.placed(),
              [&](const std::string& name) { return scene.model(name); }, sz::sound_seconds(game)),
          hud(game),
          explosions(game) {
        player = scene.spawn(kActor);
        jets = scene.spawn("a_slave0_jets");
        for (const char* gun : {"w_avenger_gun", "w_ironroar_gun", "w_cyclone_gun", "w_plasma200_gun",
                                "w_plasmaburst_gun", "w_plasmarail_gun", "w_plasma400_gun", "w_dmat_gun",
                                "w_shrieker_gun", "w_stonedog_gun", "w_valhalla_gun"})
            guns[gun] = scene.spawn(gun);
        for (const sz::Enemy& enemy : battle.enemies()) {
            // The titan's glows are tiny until the scale keys of its animations blow them up, as is a turret's
            // flash; the flash of the others comes with their shot (Visual::over).
            things.push_back(scene.spawn(enemy.model, enemy.script == "ztitan" || enemy.script == "zturret"));
            if (enemy.skin >= 0) scene.skin(things.back(), enemy.skin);
        }
        for (const sz::Pickup& pickup : battle.pickups()) things.push_back(scene.spawn(pickup.model));
        // The cars answer the same grey whatever they stand on, and a wreck is still the same object.
        for (const sz::Mover& mover : battle.movers()) {
            things.push_back(scene.spawn(mover.model));
            scene.skin(things.back(), 0);  // zHover, zTraffic and zWalker hold the first livery
            if (!mover.walker) scene.tint(things.back(), car_light(mover), false);
        }
        for (const sz::Mover& mover : battle.movers()) {
            if (mover.wreck().empty()) continue;
            things.push_back(scene.spawn(mover.wreck()));
            scene.tint(things.back(), car_light(mover), false);
        }
        for (const sz::Enemy& enemy : battle.enemies())
            if (enemy.script == "zumberknight")
                things.push_back(scene.spawn("a_umbershield"));
            else if (enemy.script == "zblackwidow")
                things.push_back(scene.spawn("a_blackwidow_turret"));
            else if (enemy.script == "zembryo")
                things.push_back(scene.spawn("a_slaveembryotank2_dead"));
        // Buildings stand in the scene already, blockers are not seen.
        for (const sz::Prop& prop : battle.props()) {
            const sz::Instance& instance = scene.moving()[prop.moving];
            const bool drawn = instance.script == "zdestructible" || instance.script == "zsds";
            props.push_back(drawn ? scene.spawn(instance.name) : -1);
            // A destructible answers the light of its entry in szDestructible.dat; a hatch (zSDS) is not asked.
            if (props.back() >= 0 && prop.ambient) scene.tint(props.back(), prop.ambient, false);
        }
        // A boat of the convoy and what it leaves on the water, and the alarm lamps.
        for (const sz::Boat& boat : battle.boats()) {
            const char* const sort = boat.type == 2 ? "transport" : boat.type == 1 ? "gunship" : "escort";
            const std::string wake = std::string("e_") + (boat.type == 1 ? "gunboat" : sort) + "_wake_";
            boats.push_back({scene.spawn(boat.model), scene.spawn(std::string("v_boat_") + sort + "_wakepatch"),
                             scene.spawn(wake + "left", true), scene.spawn(wake + "right", true)});
        }
        for (const sz::Train& train : battle.trains()) {
            trains.push_back(scene.spawn(train.model));
            scene.skin(trains.back(), 0);
        }
        for (const sz::ZWarningLights& light : battle.warning_lights())
            lamps.push_back(scene.spawn(scene.moving()[light.moving].name));
        // Argilus fires its beam and its ring; both are things of their own, as the charge it wears for the ring.
        if (!battle.bosses().empty())
            for (const char* model : {"a_boss1_beam", "e_boss1_wavecharge", "w_boss1_waveattack"})
                boss_effects.push_back(scene.spawn(model, true));
        // Sangonar: its beam, what glows at both ends of it and around it while it charges.
        if (!battle.bosses2().empty())
            for (const char* model : {"w_boss2_megabeam_beam", "e_boss2_megamuzzle", "w_boss2_megabeam_contactspark",
                                      "e_boss2_supercharge"})
                boss2_effects.push_back(scene.spawn(model, true));
        // Maloar: the glow at its face while the beam winds up and burns, and the beam.
        if (!battle.bosses4().empty())
            for (const char* model :
                 {"w_boss4_facebeam_railcore", "w_boss4_facebeam_muzzle", "w_boss4_face_muzzle_idle"})
                boss4_effects.push_back(scene.spawn(model, true));
        // The SovKhan: the beam from its mouth and what glows at both ends of it.
        if (!battle.bosses5().empty())
            for (const char* model :
                 {"w_boss5_mouthbeam_beam", "w_boss5_mouthbeam_muzzlefx", "w_boss5_mbeam_contactspark"})
                boss5_effects.push_back(scene.spawn(model, true));
        for (const std::string& model : sz::Battle::shot_models())
            for (int i = 0; i < kShots; ++i) shots[model].push_back(scene.spawn(model, true));
        // Its bubbles and their trails show under water only (zTorpedo.dll 0x100012b0).
        for (const int torpedo : shots["w_torpedo_bullet"])
            scene.without(torpedo, {"w_torpedo_bubbleshell", "torpedo_trail01", "torpedo_trail02"});
        std::set<std::string> blasts;
        for (const std::string& blast : sz::Battle::effect_models()) blasts.insert(blast);
        for (const std::string& blast : battle.fma().blast_models()) blasts.insert(blast);
        for (const sz::Prop& prop : battle.props())
            if (!prop.explosion.empty()) blasts.insert(prop.explosion);
        for (const sz::DarkTarget& target : battle.dark_targets()) blasts.insert(target.explosion);
        for (const sz::Blast& fire : battle.fires()) blasts.insert(fire.model);
        for (const std::string& blast : blasts)
            for (const sz::Model* part : explosions.parts(blast, models())) scene.load(*part);
    }

    sz::ZExplosion::Find models() const {
        return [this](const std::string& name) { return scene.model(name); };
    }

    // What is to be seen of the explosions and the rain, for this camera; the drops `share` of the way through a step.
    void flash(const sz::Camera& camera, float share) {
        std::vector<sz::Puff> puffs;
        for (const sz::Blast& mark : battle.marks()) explosions.puffs(mark, camera, models(), puffs);
        for (const sz::Blast& blast : battle.blasts()) explosions.puffs(blast, camera, models(), puffs);
        for (const sz::Blast& fire : battle.fires()) explosions.puffs(fire, camera, models(), puffs);
        for (const sz::Streak& streak : battle.streaks()) explosions.puffs(streak, camera, models(), puffs);
        scene.raindrops(share, puffs);
        scene.puffs(puffs);
    }

    // Puts everything where the battle has it; the mech `share` of the way through a step.
    void pose(const sz::Player& mech, const sz::Vec3& at, float share) {
        const auto gun = [&](const std::string& model) { return model.empty() ? -1 : guns.at(model); };
        scene.hold(player, "a_slave0_live_point_back_dock", gun(battle.arms().stowed()));
        scene.hold(player, "a_slave0_live_point_weap_master", gun(battle.arms().gun()),
                   battle.muzzle() < 0 ? "" : "fire", std::max(battle.muzzle(), 0.0f));
        scene.hold(player, "a_slave0_live_point_rocket", gun(battle.arms().shoulder ? battle.arms().launcher() : ""));
        scene.hold(player, "a_slave0_live_point_jets_master", jets, mech.jets(), mech.jets_time(), mech.jets_loop());
        scene.pose(player, mech.place(at, share), mech.animation(), mech.animation_time(), mech.animation_loops(),
                   mech.fade(), mech.overlay(share));
        // In the air it keeps the light of the floor it left.
        uint32_t floor = 0;
        if (mech.state() != sz::Player::State::Air && scene.floor_light(mech.position(), floor))
            scene.light(player, floor);
        cast(mech);
        const std::vector<sz::Visual> visuals = battle.visuals();
        for (size_t i = 0; i < visuals.size(); ++i) {
            const sz::Visual& v = visuals[i];
            if (i < battle.enemies().size() && battle.enemies()[i].script == "ztitan")
                scene.without(things[i], sz::ZTitan::unseen(v.animation, v.time));
            // The arbiter's jets and, but for its dash, the shield on its arm are dark.
            if (i < battle.enemies().size() && battle.enemies()[i].script == "zarbiter") {
                std::vector<std::string> dark = {"a_slave0_jets_l_flame", "a_slave0_jets_l_flare",
                                                 "a_slave0_jets_l_flare01"};
                if (v.animation != "a_arbiter_slideforward") dark.push_back("a_arbiter_plasmashield");
                scene.without(things[i], dark);
            }
            if (i < battle.enemies().size() && !battle.enemies()[i].hides.empty())
                scene.without(things[i], battle.enemies()[i].hides);
            if (v.shown)
                scene.pose(things[i], v.place ? *v.place : sz::standing(v.position, v.yaw, v.pitch, v.roll),
                           v.animation, v.time, v.loop, {}, v.over);
            else
                scene.hide(things[i]);
        }
        // The enemies come first among the visuals, the turrets of the spiders last and lit as their spider is.
        const std::vector<sz::Enemy>& enemies = battle.enemies();
        const auto with_extra = [](const sz::Enemy& enemy) {
            return enemy.script == "zblackwidow" || enemy.script == "zumberknight" || enemy.script == "zembryo";
        };
        size_t turret = visuals.size() - static_cast<size_t>(std::count_if(enemies.begin(), enemies.end(), with_extra));
        for (size_t i = 0; i < enemies.size(); ++i) {
            const sz::Enemy& enemy = enemies[i];
            sz::FigureLight as = battle.figure_light(enemy.script);
            // A script knows its floor once it has moved against the walls: a turret does at its setup, a tank as soon
            // as it is in sight, the others once they are awake. Before that they have the level's base light.
            const bool stands = enemy.awake || enemy.script == "ztank" || enemy.script == "zturret";
            if (visuals[i].shown) light(things[i], as, visuals[i].position, stands);
            if (!with_extra(enemy)) continue;
            if (enemy.script != "zblackwidow") {
                ++turret;
                continue;
            }
            as.camera = false;  // the turret is a thing of its own, without that flag
            if (visuals[turret].shown) light(things[turret], as, visuals[i].position, stands);
            ++turret;
        }
        // A pickup answers a grey that sweeps up and down, at its own pace for each.
        glows.resize(battle.pickups().size());
        for (size_t i = 0; i < glows.size(); ++i) {
            const sz::Pickup& pickup = battle.pickups()[i];
            const size_t index = enemies.size() + i;
            if (pickup.girder || !visuals[index].shown) continue;
            const uint32_t grey = static_cast<uint32_t>(
                std::lround(glows[i].answer(battle.steps(), sz::glow_rate(pickup.model)) * 255.0f));
            scene.tint(things[index], grey << 16 | grey << 8 | grey, false);
        }
        for (size_t i = 0; i < props.size(); ++i) {
            const sz::Prop& prop = battle.props()[i];
            if (prop.gone) scene.fell(prop.moving, static_cast<float>(prop.fallen * 4));
            if (props[i] < 0 || scene.moving()[prop.moving].script == "zsds") continue;
            if (prop.gone)
                scene.hide(props[i]);
            else
                scene.pose(props[i], prop.place, "", 0, true);  // the Nemesis flies
        }
        for (const sz::Boss& boss : battle.bosses()) argilus(boss);
        for (const sz::Boss2& boss : battle.bosses2()) sangonar(boss);
        for (const sz::Boss4& boss : battle.bosses4()) maloar(boss);
        for (const sz::Boss5& boss : battle.bosses5()) sovkhan(boss);
        for (size_t i = 0; i < boats.size(); ++i) sail(battle.boats()[i], boats[i]);
        for (size_t i = 0; i < trains.size(); ++i) {
            const sz::Train& train = battle.trains()[i];
            if (!train.seen()) {
                scene.hide(trains[i]);
                continue;
            }
            if (train.airship)  // the next advertisement, each "Advertisement Time" of 190 ticks
                scene.skin(trains[i], static_cast<int>(battle.steps() * sz::Player::kTicks / 190 % 6));
            scene.pose(trains[i], train.at, "", 0, true);
        }
        for (size_t i = 0; i < lamps.size(); ++i) {
            const sz::ZWarningLights& light = battle.warning_lights()[i];
            scene.pose(lamps[i], scene.moving()[light.moving].matrix, light.animation(),
                       static_cast<float>(light.steps * 4), true);
        }
        for (const sz::Door& door : battle.doors())
            scene.pose(scene.actor_of(door.moving), door.door.place(), door.door.animation(), door.door.time(), false);
        for (const sz::Lift& lift : battle.lifts())
            scene.pose(scene.actor_of(lift.moving), lift.play.place(), lift.play.animation(), lift.play.time(), false);
        for (const sz::Hatch& hatch : battle.hatches()) {
            // Shot shut, only the wrecked plate is left of it.
            const std::string& s = hatch.script.suffix;
            const bool gone = battle.props()[hatch.prop].gone;
            scene.without(props[hatch.prop],
                          gone ? std::vector<std::string>{"p_sds_basedoora" + s, "p_sds_basedoorb" + s}
                               : std::vector<std::string>{"p_sds_basedoor_dead" + s});
            scene.pose(props[hatch.prop], hatch.place, "sds_open", std::max(hatch.time, 0.0f), false);
        }
        std::map<std::string, size_t> used;
        for (const sz::Shot& shot : battle.shots()) {
            const size_t i = used[shot.model]++;
            if (i >= shots[shot.model].size()) continue;
            // As every object of the original it plays its model's first animation from the start, 4 ticks a step.
            const sz::Model* model = scene.model(shot.model);
            scene.pose(
                shots[shot.model][i],
                sz::standing(shot.position, std::atan2(shot.velocity.y, shot.velocity.x) * 57.29578f,
                             std::atan2(shot.velocity.z, std::hypot(shot.velocity.x, shot.velocity.y)) * 57.29578f),
                model ? model->first_animation : std::string(), static_cast<float>(shot.age * 4), true);
        }
        for (const auto& pool : shots)
            for (size_t i = used[pool.first]; i < pool.second.size(); ++i) scene.hide(pool.second[i]);
    }

    // The boat with its animation, and while it moves its wake.
    void sail(const sz::Boat& boat, const std::array<int, 4>& actors) {
        if (boat.sunk) {
            for (const int actor : actors) scene.hide(actor);
            return;
        }
        const sz::Matrix place = sz::standing(boat.position, boat.yaw);
        const float time = static_cast<float>(boat.driven * 4);
        const sz::Model* model = scene.model(boat.model);
        scene.pose(actors[0], place, model ? model->first_animation : std::string(), time, true);
        for (size_t i = 1; i < actors.size(); ++i) {
            if (!boat.moves()) {
                scene.hide(actors[i]);
                continue;
            }
            const char* const side = i == 2 ? "left" : "right";
            const char* const sort = boat.type == 2 ? "transport" : boat.type == 1 ? "gunboat" : "escort";
            const sz::Model* wake = i == 1 ? nullptr : scene.model(std::string("e_") + sort + "_wake_" + side);
            scene.pose(actors[i], place, wake ? wake->first_animation : std::string(), time, true);
        }
    }

    // Argilus out of its scenes, where the battle has it, without its chains and lift and the armour it lost.
    void argilus(const sz::Boss& boss) {
        const sz::Enemy& enemy = battle.enemies()[boss.enemy];
        if (boss.mind.waits() || battle.fma().running()) {
            for (const int effect : boss_effects) scene.hide(effect);
            return;
        }
        std::vector<std::string> gone = {"a_boss1_live_lift", "a_boss1_chains_lf1_01", "a_boss1_chains_rt1_01",
                                         "a_boss1_chains_lf2_01", "a_boss1_chains_rt2_01"};
        const std::pair<sz::Argilus::Part, const char*> kArmour[] = {
            {sz::Argilus::kHead, "head_skull_armr"},    {sz::Argilus::kBody, "arm_rt_bicep_armr"},
            {sz::Argilus::kBody, "arm_lf_bicep_armr"},  {sz::Argilus::kBody, "arm_rt_tend_armr"},
            {sz::Argilus::kBody, "arm_lf_tend_armr"},   {sz::Argilus::kBody, "torso_armr"},
            {sz::Argilus::kLegs, "mid_armr"},           {sz::Argilus::kLegs, "thigh_frnt_armr"},
            {sz::Argilus::kLegs, "legs_thigh_rt_armr"}, {sz::Argilus::kLegs, "legs_thigh_lf_armr"}};
        for (const auto& piece : kArmour)
            if (boss.mind.broken(piece.first)) gone.push_back(std::string("a_boss1_live_") + piece.second);
        const int actor = scene.actor_of(boss.moving);
        const sz::Matrix place = sz::standing(enemy.position, enemy.yaw);
        scene.without(actor, std::move(gone));
        scene.pose(actor, place, boss.mind.animation(), boss.mind.time(), boss.mind.loops());
        light(actor, battle.figure_light(enemy.script), enemy.position);
        if (boss.beam) {  // its mesh is 1500 long and "grow" shows as much of it as the frame says
            const sz::Vec3 way = {boss.end.x - boss.emitter.x, boss.end.y - boss.emitter.y,
                                  boss.end.z - boss.emitter.z};
            const float flat = std::hypot(way.x, way.y);
            scene.pose(
                boss_effects[0],
                sz::standing(boss.emitter, std::atan2(way.y, way.x) * 57.29578f, std::atan2(way.z, flat) * 57.29578f),
                "grow", std::hypot(flat, way.z), false);
        } else {
            scene.hide(boss_effects[0]);
        }
        if (boss.mind.charge() >= 0)
            scene.pose(boss_effects[1], place, "waveattackcharge", boss.mind.charge(), false);
        else
            scene.hide(boss_effects[1]);
        if (boss.mind.ring() >= 0)
            scene.pose(boss_effects[2], place, "spread_out", boss.mind.ring(), false);
        else
            scene.hide(boss_effects[2]);
    }

    // Sangonar where its mind has it, unseen under the acid. Its scenes pose it themselves.
    void sangonar(const sz::Boss2& boss) {
        const auto hide = [&] {
            for (const int effect : boss2_effects) scene.hide(effect);
        };
        if (battle.fma().running()) return hide();
        const int actor = scene.actor_of(boss.moving);
        if (!boss.mind.shown()) {
            scene.hide(actor);
            return hide();
        }
        const sz::Enemy& enemy = battle.enemies()[boss.enemy];
        const sz::Matrix place = sz::standing(enemy.position, enemy.yaw);
        scene.pose(actor, place, boss.mind.animation(), boss.mind.time(), boss.mind.loops());
        light(actor, battle.figure_light(enemy.script), enemy.position);
        hide();
        if (boss.mind.charging()) scene.pose(boss2_effects[3], place, "supercharge", boss.mind.charged(), false);
        if (!boss.beam) return;
        const sz::Vec3 way = {boss.end.x - boss.muzzle.x, boss.end.y - boss.muzzle.y, boss.end.z - boss.muzzle.z};
        const float flat = std::hypot(way.x, way.y);
        const sz::Matrix aimed =
            sz::standing(boss.muzzle, std::atan2(way.y, way.x) * 57.29578f, std::atan2(way.z, flat) * 57.29578f);
        // The beam is one unit long and "boss2_rail_scale" stretches it by a unit a tick.
        scene.pose(boss2_effects[0], aimed, "boss2_rail_scale", std::max(std::hypot(flat, way.z), 1.0f), false);
        scene.pose(boss2_effects[1], aimed, "", 0, true);
        scene.pose(boss2_effects[2], sz::standing(boss.end, 0), "", 0, true);
    }

    // Maloar where its mind has it. Its scenes pose it themselves, and dead it is theirs.
    void maloar(const sz::Boss4& boss) {
        for (const int effect : boss4_effects) scene.hide(effect);
        if (battle.fma().running()) return;
        const int actor = scene.actor_of(boss.moving);
        if (boss.mind.dead()) {
            scene.hide(actor);
            return;
        }
        if (boss.mind.waits()) return;
        const sz::Enemy& enemy = battle.enemies()[boss.enemy];
        const sz::Matrix place = sz::standing(enemy.position, enemy.yaw);
        scene.without(actor, enemy.hides);
        scene.pose(actor, place, boss.mind.animation(), boss.mind.time(), boss.mind.loops());
        light(actor, battle.figure_light(enemy.script), enemy.position);
        // ponytail: the glows at the height of its face, its head is not turned after the player.
        if (boss.mind.winding()) scene.pose(boss4_effects[1], place, "face_muzzle", boss.mind.charged(), false);
        if (!boss.beam) return;
        const sz::Vec3 way = {boss.end.x - boss.muzzle.x, boss.end.y - boss.muzzle.y, boss.end.z - boss.muzzle.z};
        const float flat = std::hypot(way.x, way.y);
        const sz::Matrix aimed =
            sz::standing(boss.muzzle, std::atan2(way.y, way.x) * 57.29578f, std::atan2(way.z, flat) * 57.29578f);
        scene.pose(boss4_effects[0], aimed, "boss2_rail_scale", std::max(std::hypot(flat, way.z), 1.0f), false);
        scene.pose(boss4_effects[2], aimed, "shazaaam", 0, true);
    }

    // The SovKhan where its mind has it. Waiting or dead it is the scenes', which bring their own.
    void sovkhan(const sz::Boss5& boss) {
        for (const int effect : boss5_effects) scene.hide(effect);
        if (battle.fma().running() || boss.mind.dead()) return;
        const int actor = things[boss.enemy];  // the enemies come first among the things
        const sz::Enemy& enemy = battle.enemies()[boss.enemy];
        if (boss.mind.waits()) return;
        scene.pose(actor, sz::standing(enemy.position, enemy.yaw), boss.mind.animation(), boss.mind.time(),
                   boss.mind.loops());
        light(actor, battle.figure_light(enemy.script), enemy.position);
        if (!boss.beam) return;
        const sz::Vec3 way = {boss.end.x - boss.muzzle.x, boss.end.y - boss.muzzle.y, boss.end.z - boss.muzzle.z};
        const float flat = std::hypot(way.x, way.y);
        const sz::Matrix aimed =
            sz::standing(boss.muzzle, std::atan2(way.y, way.x) * 57.29578f, std::atan2(way.z, flat) * 57.29578f);
        scene.pose(boss5_effects[0], aimed, "a_plasma_rail_scale", std::max(std::hypot(flat, way.z), 1.0f), false);
        scene.pose(boss5_effects[1], aimed, "fire_mouthbeam", 0, true);
        scene.pose(boss5_effects[2], sz::standing(boss.end, 0), "", 0, true);
    }

    uint32_t car_light(const sz::Mover& mover) const {
        return battle.figure_light(mover.hover ? "zhover" : "ztraffic").fixed;
    }

    // The original asks every figure for its ambient light before it draws it (message 0x40a).
    void light(int actor, const sz::FigureLight& as, const sz::Vec3& feet, bool floor = true) {
        if (as.fixed) return scene.tint(actor, as.fixed, as.camera);
        Floor* under = floor ? &floors[actor] : nullptr;
        if (under && (!under->asked || under->at.x != feet.x || under->at.y != feet.y || under->at.z != feet.z)) {
            under->found = scene.floor_light(feet, under->color);
            under->at = feet;
            under->asked = true;
        }
        // Without a floor the script answers nothing: the base light alone.
        const bool found = under && under->found;
        scene.light(actor, found ? under->color : 0, as.camera, found ? as.add : 0);
    }

    // What the camera scenes move: at its own place, or where the running scene has it.
    void cast(const sz::Player& mech) {
        const std::vector<sz::FmaPose> played = battle.fma().actors();
        for (size_t i = 0; i < scene.moving().size(); ++i) {
            const sz::Instance& object = scene.moving()[i];
            // What the battle moves it draws itself; any other script leaves its object to the scenes (the people
            // of the intro are zGeneric).
            if (sz::battle_moves(object) || scene.actor_of(i) < 0) continue;
            const sz::Model* model = scene.model(object.name);
            const std::string own = model ? model->first_animation : std::string();
            const std::string name = sz::lower(object.object);
            const auto part = std::find_if(played.begin(), played.end(),
                                           [&](const sz::FmaPose& pose) { return pose.target == name; });
            if (part == played.end())
                scene.pose(scene.actor_of(i), object.matrix, own, 0, true);
            else
                scene.act(scene.actor_of(i), *part, own);
            if (part == played.end()) continue;
            // As the scripts set up their objects: the big enemies have their script's light and the camera's, the
            // lamps reach whoever is without the camera's.
            const sz::FigureLight as = battle.figure_light(object.script);
            if (as.camera)
                light(scene.actor_of(i), as, {part->place.m[12], part->place.m[13], part->place.m[14]});
            else
                scene.shine(scene.actor_of(i), *part);
        }
        for (const sz::FmaPose& pose : played) {
            if (pose.target != sz::kFmaPlayer) continue;
            scene.act(player, pose, "", sz::Battle::played_overlay(mech, pose));
            uint32_t floor = 0;
            if (scene.floor_light({pose.place.m[12], pose.place.m[13], pose.place.m[14]}, floor))
                scene.light(player, floor);
        }
    }

    sz::Scene& scene;
    sz::Battle battle;
    sz::Hud hud;
    int player = 0, jets = 0;
    std::map<std::string, int> guns;  // by model, the one in the hand is shown
    std::vector<int> things;          // one for each Visual of the battle
    std::vector<int> props;
    std::vector<sz::Glow> glows;            // one for each pickup
    std::vector<int> boss_effects;          // the beam, the charge and the ring of Argilus
    std::vector<int> boss2_effects;         // of Sangonar
    std::vector<int> boss4_effects;         // of Maloar
    std::vector<int> boss5_effects;         // of the SovKhan
    std::vector<std::array<int, 4>> boats;  // the boat, its wake patch and its two sprays
    std::vector<int> trains;
    std::vector<int> lamps;  // one for each zWarningLights
    std::map<std::string, std::vector<int>> shots;
    sz::ZExplosion explosions;
    struct Floor {
        sz::Vec3 at;
        uint32_t color = 0;
        bool asked = false, found = false;
    };
    std::map<int, Floor> floors;  // by actor: most stand still, and looking for their floor takes a moment
};

std::string save_path() {
    return sz::exe_folder() + "slavezero.sav";
}

// The saved game in `path`, if there is one.
std::unique_ptr<sz::Save> saved_game(const std::string& path = save_path()) {
    auto save = std::make_unique<sz::Save>();
    if (!save->read(path)) {
        re::log_line("no saved game");
        return nullptr;
    }
    return save;
}

void write_save(const sz::Save& save, sz::Battle& battle, const char* message, const std::string& path = save_path()) {
    const bool written = !path.empty() && save.write(path);
    re::log_line(written ? "game saved: %s, %zu steps" : "cannot save the game: %s, %zu steps", save.level().c_str(),
                 save.steps());
    battle.say(written ? message : "SAVE_GAME_FAILURE_MESSAGE");
}

// Hands the lists of the menu the saved games that are there.
void offer_saves(sz::Menu& menu, const std::string& game, bool can_save) {
    sz::ZipArchive tables(game + "/Data/dat.zip");
    const sz::Dat dat = sz::read_dat(tables.read("SlaveZero.dat"));
    const auto names = dat.find("Mission Chunk Names");
    const std::map<std::string, std::string> levels =
        names == dat.end() ? std::map<std::string, std::string>() : names->second;
    std::vector<std::string> titles;
    for (const std::string& path : sz::saved_slots(sz::exe_folder())) {
        const std::string title = sz::save_title(path, levels);
        titles.push_back(title.empty() ? "?" : title);  // keeps its place, so that it can be deleted
    }
    const std::string quick = sz::save_title(save_path(), levels);
    menu.set_slots(std::move(titles), quick.empty() ? quick : menu.word("QUICK: ") + quick, can_save);
}

// The file of the list's slot; -1: the quick save.
std::string slot_file(int slot) {
    const std::vector<std::string> slots = sz::saved_slots(sz::exe_folder());
    return slot >= 0 && slot < static_cast<int>(slots.size()) ? slots[static_cast<size_t>(slot)] : save_path();
}

// A key or the mouse in the menu.
void steer(sz::Menu& menu, const sz::Input& input) {
    if (input.kind == sz::Input::Kind::Move)
        menu.move(input.x, input.y);
    else if (input.kind == sz::Input::Kind::Click)
        menu.click(input.x, input.y);
    else if (input.kind == sz::Input::Kind::KeyUp || menu.capture(input.key))
        return;
    else if (input.key == VK_RETURN)
        menu.activate();
    else if (input.key == VK_ESCAPE)
        menu.back();
    else if (input.key == VK_UP || input.key == VK_DOWN)
        menu.select(input.key == VK_UP ? -1 : 1);
    else if (input.key == VK_LEFT || input.key == VK_RIGHT)
        menu.adjust(input.key == VK_LEFT ? -1 : 1);
    else if (input.key == VK_TAB)
        menu.tab(1);
}

// The options menu and the one behind F10, for the program or for a mission started by itself (-level).
struct Menus {
    Menus(const std::string& game, const sz::Settings& settings) : menu(game) {
        menu.set_settings(settings);
        // Unseen the F10 menu stays shut, as nobody could close it; a test may ask for it.
        if (!sz::background_mode() || std::getenv("SLAVEZERO_MENU_TEST"))
            internal = std::make_unique<sz::InternalMenu>(menu, game);
    }
    sz::Menu menu;
    std::unique_ptr<sz::InternalMenu> internal;
};

// The F10 menu takes the input it is meant for and says in the log what is selected.
bool taken(sz::InternalMenu* internal, const sz::Input& input) {
    if (!internal) return false;
    const std::string before = internal->selected();
    const bool its = internal->input(input);
    if (internal->selected() != before) re::log_line("internal menu: %s", internal->selected().c_str());
    return its;
}

// What the player has after a jump of the teleporter; `carried` may be null.
void equip(sz::Battle& battle, sz::Kit kit, const sz::Arms* carried) {
    sz::Arms arms = battle.arms();
    if (kit == sz::Kit::Carried && carried && carried->shoulder) {
        arms = *carried;
        if (arms.health <= 0) arms.health = sz::Arms().health;  // jumped while dying
    }
    if (kit == sz::Kit::Full) {
        std::copy(std::begin(arms.ammo_max), std::end(arms.ammo_max), std::begin(arms.ammo));
        arms.cyclone = arms.plasma = arms.beam = arms.valhalla = true;
    }
    battle.carry(arms);
}

// What goes with the player from one section to the next, besides the mission.
struct Session {
    sz::Menu* menu = nullptr;                      // comes up on Esc; without (-level) Esc ends
    std::unique_ptr<sz::Save> load;                // to be played again first
    const char* says = "QUICK_LOAD_GAME_MESSAGE";  // once it is, nullptr: nothing
    bool fresh = false;                            // the menu asked for a new game: nothing is carried into it
    sz::InternalMenu* internal = nullptr;          // comes up on F10
    bool jumped = false;                           // the teleporter of that menu leads to the next section
    sz::Showcase* showcase = nullptr;              // the video of the autopilot, nobody plays
};

// Says in the log what each camera scene let hear: the seconds of it in which the mixer made more than silence.
struct SceneSound {
    explicit SceneSound(const sz::Mixer& from) : mixer(from) {}
    SceneSound(const SceneSound&) = delete;
    SceneSound& operator=(const SceneSound&) = delete;
    ~SceneSound() { watch(false); }  // left in the middle of one

    void watch(bool running) {
        if (running == watching) return;
        watching = running;
        if (running) {
            mixed = mixer.mixed();
            heard = mixer.heard();
        } else {
            const auto seconds = [](size_t frames) { return static_cast<double>(frames) / sz::Mixer::kRate; };
            re::log_line("scene sound: %.1f of %.1f s", seconds(mixer.heard() - heard), seconds(mixer.mixed() - mixed));
        }
    }

    const sz::Mixer& mixer;
    bool watching = false;
    size_t mixed = 0, heard = 0;
};

// The player in a mission, until it is over, left through the menu or until the window closes. The game runs in steps
// of a thirtieth of a second; between two of them the mech and the camera are drawn on the way. `level` is the name of
// the mission, `autopilot` the seconds the autopilot still plays unseen. A saved game in `session` is played again
// first; quick load puts one there. Returns the mission that follows or is to be loaded, empty: none.
std::string play(sz::Window& window, Gfx& renderer, sz::Audio& audio, Stage& stage, const std::string& level,
                 const Options& options, float& autopilot, const std::string& game, Session& session) {
    std::unique_ptr<sz::Save>& load = session.load;
    sz::Showcase* const showcase = session.showcase;
    const sz::Instance* start = stage.scene.find(kStart);
    const bool credits = level == kCredits;
    if (!start && !credits) throw std::runtime_error("the mission has no start for the player");
    sz::World world(stage.scene.solid());
    stage.battle.enter(
        world, [&](size_t object) { return stage.scene.solid_of(object); },
        [&](const std::string& model) { return stage.scene.balls(model); },
        [&](size_t object) { return stage.scene.ruin_of(object); }, stage.scene.water());
    // The video is played with the keys of the tests.
    sz::Controls controls = showcase ? sz::Controls("", true) : read_controls(game, options);
    sz::Player player(start ? start->matrix : sz::Matrix{});
    const bool film = credits || level == kIntro;  // nobody plays it: it is watched or skipped
    const bool first_person = !film && (load ? load->first_person() : controls.first_person());
    player.set_first_person(first_person);
    player.step(world, {});  // onto the floor
    sz::Save save(level, stage.battle.arms(), first_person);
    if (load) {
        if (!load->replay(world, player, stage.battle)) {
            re::log_line("saved game no longer fits: back to the start of %s", level.c_str());
            load->rewind();
            return level;
        }
        save = std::move(*load);
        load.reset();
        save.rehear(stage.battle);
        re::log_line(session.says ? "game loaded: %s, %zu steps" : "section restarted: %s, %zu steps", level.c_str(),
                     save.steps());
        if (session.says) stage.battle.say(session.says);
    }
    sz::Vec3 before = player.position();
    const auto rainfall = [&](const sz::Camera& camera) {
        stage.scene.widen(static_cast<float>(picture_width(window, *renderer)) / sz::Menu::kWidth);
        stage.scene.rainfall(camera);
    };
    sz::Soundscape soundscape(audio, stage.scene.placed(),
                              [&](const std::string& name) { return stage.scene.find(name); });
    stage.scene.sky(false);  // until a weather object of the level switches it on
    size_t heard = 0;        // numbers of the battle the soundscape has had
    // What the animations and the weather go by: the steps of the section for the video, else the wall clock.
    const auto clock = [&] {
        return showcase ? static_cast<double>(stage.battle.steps()) * sz::Player::kStepSeconds : sz::ticks() * 0.001;
    };
    const auto new_numbers = [&] {
        const std::vector<uint32_t>& all = stage.battle.numbers();
        const std::vector<uint32_t> out(all.begin() + static_cast<std::ptrdiff_t>(heard), all.end());
        heard = all.size();
        for (const uint32_t number : out) stage.scene.hear(number, clock());  // the clock of draw_frame()
        return out;
    };
    // The screen after a mission: after a victory, or a failure that is not the player's death (that one has the words
    // of zPlayer on it, and fire leaves it).
    const auto over = [&] {
        return stage.battle.outcome() == sz::Outcome::Won ||
               (stage.battle.outcome() == sz::Outcome::Lost && !stage.battle.dead());
    };
    const auto sound = [&](std::vector<sz::Noise> noises) {
        const sz::Camera ear = stage.battle.view(world, player, player.position());
        const std::vector<uint32_t> numbers = new_numbers();  // first: they may switch the storm on
        stage.scene.weather_noises(clock(), noises);
        if (!over()) rainfall(ear);
        soundscape.duck(stage.battle.fma().running());
        soundscape.speak(stage.battle.voice());
        soundscape.step(ear.position, ear.right, numbers, noises);
    };
    size_t alive = stage.battle.alive();
    bool dead = false;
    int ended = 0;  // steps since the screen after a mission came up
    const auto left = [&] {
        return !stage.battle.next_level().empty() || (stage.battle.outcome() == sz::Outcome::Lost && !over());
    };
    bool turn_view = false;  // the options asked for the other view
    const auto advance = [&](sz::Keys held) {
        before = player.position();
        if (over()) {
            // The world stands still. Fire after a second, or ten seconds, lead on.
            ++ended;
            sound({});
            if (ended > 300 || (ended > 30 && held.fire)) ended = 1 << 20;
            return;
        }
        // As the key for it, so that a saved game plays it again.
        if (turn_view && stage.battle.takes_keys()) {
            held.view = true;
            turn_view = false;
        }
        const bool seen_from = player.first_person();
        save.step(world, player, stage.battle, held);
        if (player.first_person() != seen_from) re::log_line("view: %s", seen_from ? "behind" : "first person");
        if (stage.battle.alive() != alive) re::log_line("enemies left: %zu", alive = stage.battle.alive());
        if (stage.battle.dead() && !dead) re::log_line("player died");
        dead = stage.battle.dead();
        if (over()) re::log_line("mission %s", stage.battle.outcome() == sz::Outcome::Won ? "won" : "failed");
    };
    // What follows: the intro leads into a new game, whatever its zLevel names.
    const auto onward = [&](const char* how) {
        if (credits) return std::string();  // back to the menu, as the original to its start
        if (!film) return stage.battle.next_level();
        re::log_line("intro %s", how);
        session.fresh = true;
        return std::string(kFirstMission);
    };
    std::unique_ptr<sz::Autopilot> pilot;
    const auto piloted = [&] {
        const sz::Pad pad = pilot->step(world, player, stage.battle);
        player.look(controls.yaw(pad.dx), controls.pitch(pad.dy));
        advance(controls.keys(pad.held));
    };
    if (autopilot >= 0) {
        if (!film) pilot.reset(new sz::Autopilot(controls));
        for (; autopilot >= sz::Player::kStepSeconds && !left() && !over(); autopilot -= sz::Player::kStepSeconds) {
            if (pilot)
                piloted();
            else
                advance({});
        }
        if (!stage.battle.next_level().empty()) return onward("over");
    }
    if (!options.scenario.empty()) {
        // As the loop below, but the input comes from the file, nothing is drawn and the sound is only written down.
        sz::Scenario scenario(options.scenario);
        const std::string ini = scenario.with_options(sz::options_text(game, settings_path()));
        controls = sz::Controls(ini, false);  // the original's keys, as the oracle plays them
        audio.apply(sz::Settings::read(ini));
        audio.unplug();  // mixed below, a step's worth per step, so that the log does not depend on the clock
        std::ofstream log(sz::stream_name(options.sound_log));
        if (!log) throw std::runtime_error("-scenario needs a -soundlog that can be written");
        int frame = scenario.start;
        audio.mixer().watch([&](const std::string& line) { log << frame << ' ' << line << '\n'; });
        soundscape.catch_up(new_numbers());
        std::vector<int16_t> mixed(2 * sz::Mixer::kRate / 30);  // one step of sound, so that sounds come to their end
        for (; frame < scenario.quit && !left() && !over(); ++frame) {
            int dx = 0, dy = 0;
            scenario.advance(frame, dx, dy);
            if (!stage.battle.fma().running()) player.look(controls.yaw(dx), controls.pitch(dy));
            advance(controls.keys(scenario.held));
            if (!over()) sound(stage.battle.noises());
            audio.mixer().mix(mixed.data(), mixed.size() / 2);
        }
        audio.mixer().watch(nullptr);
        return {};
    }
    // What happened while nothing was heard, loading or the autopilot unseen: only the music follows it, and the line
    // that is being said.
    soundscape.catch_up(new_numbers());
    soundscape.speak(stage.battle.voice());
    // Rain that began meanwhile has been falling for a while.
    for (int i = 0; i < 600 && stage.scene.rain().on(); ++i)
        rainfall(stage.battle.view(world, player, player.position()));
    sz::Image overlay;
    const auto draw = [&](float share, sz::Image* capture, const sz::Image* menu_over = nullptr) {
        const sz::Vec3 &now = player.position(),
                       at = {before.x + (now.x - before.x) * share, before.y + (now.y - before.y) * share,
                             before.z + (now.z - before.z) * share};
        stage.pose(player, at, share);
        // What moves by itself runs by the steps, so it stands still with the game.
        stage.scene.play((static_cast<float>(stage.battle.steps()) + share) / 30.0);
        const bool watching = stage.battle.fma().running();
        const int width = picture_width(window, *renderer);
        if (menu_over) {
        } else if (watching || film) {
            stage.hud.draw_scene(overlay, stage.battle.fma().scrolled(), width, stage.battle.fma().credits());
        } else if (over()) {
            stage.hud.draw_end(overlay, level, stage.battle.outcome() == sz::Outcome::Won, width);
        } else {
            stage.hud.draw(overlay, stage.battle.arms(), stage.battle.aim(world, player).enemy >= 0, width);
            stage.hud.draw_events(overlay, stage.battle);
        }
        if (showcase && !menu_over) stage.hud.draw_caption(overlay, showcase->caption());
        const sz::Camera camera = stage.battle.view(world, player, at, share);
        stage.flash(camera, share);
        stage.scene.flares(camera,
                           [&](const sz::Vec3& eye, const sz::Vec3& lamp) { return world.ray(eye, lamp) >= 1; });
        // Between two scenes of the intro there is nothing to see.
        return draw_frame(*renderer, film && !watching ? nullptr : &stage.scene, camera,
                          menu_over ? menu_over : &overlay, capture, showcase ? clock() : -1);
    };
    if (!options.shot.empty()) {
        sz::Image image;
        window.pump();
        if (!draw(1, &image) || image.pixels.empty() || !write_image(options.shot, image))
            throw std::runtime_error("cannot take the picture");
        return {};
    }
    window.hide_cursor();
    SceneSound scene_sound(audio.mixer());
    if (showcase) {
        // As the loop below, but the steps come as fast as the pilot plays them, as in the tests, and each one that is
        // a picture of the video is drawn and mixed at once, no window, no clock. Whatever the pilot cannot get through
        // ends the video; a section it wins leads to the next one of the run.
        showcase->section(level);
        const sz::AutopilotRun* run = sz::autopilot_run(level);
        if (!film) pilot.reset(new sz::Autopilot(controls));
        constexpr int kMostSteps = 30 * 60 * 20, kPatience = 30 * 120;
        int given_up = 0, shown_after = 0, steps = 0;
        const char* how = nullptr;
        for (; steps < kMostSteps && !showcase->over(); ++steps) {
            const bool finished = film ? stage.battle.steps() > 30 && !stage.battle.fma().running()
                                       : left() || over() || stage.battle.dead();
            // What is seen after the last step: the screen of a won mission, the end of the credits, or where the pilot
            // died.
            const int hold = over() && stage.battle.outcome() == sz::Outcome::Won ? 90 : film ? 60 : 150;
            if (finished && (++shown_after > hold || (!film && !stage.battle.next_level().empty()))) break;
            if (!finished && pilot && pilot->given_up() && ++given_up > kPatience) {
                how = "pilot gave up";
                break;
            }
            if (finished || !pilot || pilot->given_up()) {
                advance({});
            } else {
                piloted();
            }
            if (showcase->due(film || !stage.battle.voice().line.empty())) {
                if (!over()) sound(stage.battle.noises());
                scene_sound.watch(stage.battle.fma().running());
                sz::Image picture;
                if (!draw(1, &picture)) throw std::runtime_error("cannot draw the picture, is the screen awake?");
                showcase->add(picture, audio.mixer());
            }
        }
        const bool won = stage.battle.outcome() == sz::Outcome::Won || !stage.battle.next_level().empty();
        if (!how)
            how = showcase->over()      ? "video length reached"
                  : steps >= kMostSteps ? "time limit of the section"
                  : film                ? "credits over"
                  : won                 ? "won"
                  : stage.battle.dead() ? "player died"
                                        : "failed";
        // The tests compare this with the same steps played without a video.
        const sz::Vec3& at = player.position();
        re::log_line("showcase %s: %s, %d steps, health %.0f, %zu enemies left, at %.1f %.1f %.1f", level.c_str(), how,
                     steps, static_cast<double>(stage.battle.arms().health), stage.battle.alive(),
                     static_cast<double>(at.x), static_cast<double>(at.y), static_cast<double>(at.z));
        if (!won || film || !run || showcase->over()) return {};
        const sz::AutopilotRun* after = sz::autopilot_run_after(level);
        return after ? after->level : run->follows;
    }
    std::set<int> held;
    float owed = 0;  // seconds not yet stepped
    auto last = std::chrono::steady_clock::now();
    bool paused = false;  // the menu is up, the game stands
    std::string reported;
    sz::Image menu_picture;
    const auto resume = [&] {
        paused = false;
        held.clear();
        audio.mixer().pause(false);
        int dx = 0, dy = 0;
        window.mouse_delta(dx, dy);  // the pointer moved in the menu
    };
    // Back to the caller; the mixer outlives the mission.
    const auto go = [&](std::string next) {
        audio.mixer().pause(false);
        return next;
    };
    const auto applied = [&](sz::Menu& menu, const sz::Settings& was) {
        if (!settings_changed(menu, was, window, renderer, stage.scene, audio, &soundscape)) return;
        controls = read_controls(game, options);
        if (menu.settings().first_person != was.first_person)
            turn_view = menu.settings().first_person != player.first_person();
    };
    while (window.pump()) {
        for (const sz::Input& input : input_of(window, session.menu, session.internal)) {
            const bool was_open = session.internal && session.internal->is_open();
            const sz::Settings had = session.internal ? session.internal->host().settings() : sz::Settings();
            if (taken(session.internal, input)) {
                if (session.internal->is_open() && !was_open) audio.mixer().pause(true);
                applied(session.internal->host(), had);
                const std::string to = session.internal->take_destination();
                if (!to.empty()) {
                    session.jumped = true;
                    return go(to);
                }
                if (was_open && !session.internal->is_open() && !paused) resume();
                continue;
            }
            if (film) {
                if (input.kind == sz::Input::Kind::Key && (input.key == VK_ESCAPE || controls.keys({input.key}).fire))
                    return onward("skipped");
            } else if (paused) {
                sz::Menu& menu = *session.menu;
                const sz::Settings was = menu.settings();
                steer(menu, input);
                applied(menu, was);
                report(menu, reported);
                if (menu.quit()) return go({});
                switch (menu.take_pick()) {
                    case sz::Pick::None:
                        break;
                    case sz::Pick::Resume:
                        resume();
                        break;
                    case sz::Pick::Restart:
                        load = std::make_unique<sz::Save>(save);
                        load->rewind();
                        session.says = nullptr;
                        return go(level);
                    case sz::Pick::NewGame:
                        session.fresh = true;
                        return go(new_game(menu.settings()));
                    case sz::Pick::Load:
                        session.says = menu.slot() < 0 ? "QUICK_LOAD_GAME_MESSAGE" : "LOAD_GAME_MESSAGE";
                        load = saved_game(slot_file(menu.slot()));
                        if (load) return go(load->level());
                        menu.pause();
                        break;
                    case sz::Pick::Save:
                        write_save(save, stage.battle, "SAVE_GAME_MESSAGE",
                                   menu.slot() < 0 ? sz::free_slot(sz::exe_folder()) : slot_file(menu.slot()));
                        resume();
                        break;
                    case sz::Pick::Delete:
                        sz::delete_file(slot_file(menu.slot()));
                        offer_saves(menu, game, !stage.battle.dead() && !over());
                        break;
                }
            } else if (input.kind == sz::Input::Kind::KeyUp) {
                if (input.key)
                    held.erase(input.key);
                else
                    held.clear();
            } else if (input.kind == sz::Input::Kind::Key) {
                held.insert(input.key);
                if (input.key == VK_ESCAPE) {
                    if (!session.menu) return {};
                    paused = true;
                    session.menu->pause();
                    offer_saves(*session.menu, game, !stage.battle.dead() && !over());
                    report(*session.menu, reported);
                    audio.mixer().pause(true);
                    continue;
                }
                const bool ctrl = held.count(VK_CONTROL) != 0;
                if (((ctrl && input.key == '6') || (controls.modern() && input.key == VK_F5)) && !stage.battle.dead() &&
                    !over())
                    write_save(save, stage.battle, "QUICK_SAVE_GAME_MESSAGE");
                if ((ctrl && input.key == '7') || (controls.modern() && input.key == VK_F9)) {
                    session.says = "QUICK_LOAD_GAME_MESSAGE";
                    load = saved_game();
                    if (load) return load->level();
                }
                if (input.key == VK_RETURN)
                    re::log_line("player %.2f,%.2f,%.2f,%.2f,%.2f", player.position().x, player.position().y,
                                 player.position().z, player.yaw(), player.pitch());
            }
        }
        const bool internal = session.internal && session.internal->is_open();
        if (paused || internal) {
            // The mission stands behind its menu; no time passes for it.
            const int width = picture_width(window, *renderer);
            if (paused) {
                session.menu->step();
                session.menu->render(menu_picture, !internal, session.menu->backdrop(), width);
            } else {
                menu_picture.width = std::max(width, sz::Menu::kWidth);
                menu_picture.height = sz::Menu::kHeight;
                menu_picture.pixels.assign(static_cast<size_t>(menu_picture.width) * menu_picture.height, sz::kClear);
            }
            if (internal) session.internal->draw(menu_picture);
            draw(owed / sz::Player::kStepSeconds, nullptr, &menu_picture);
            last = std::chrono::steady_clock::now();
            sz::sleep_ms(15);
            continue;
        }
        if (!pilot) {
            int dx = 0, dy = 0;
            window.mouse_delta(dx, dy);
            if (!film && !stage.battle.fma().running()) player.look(controls.yaw(dx), controls.pitch(dy));
        }
        const auto now = std::chrono::steady_clock::now();
        owed += std::min(std::chrono::duration<float>(now - last).count(), 0.2f);
        last = now;
        const int due = static_cast<int>(owed / sz::Player::kStepSeconds);
        owed -= static_cast<float>(due) * sz::Player::kStepSeconds;
        for (int i = 0; i < due; ++i) {
            if (pilot)
                piloted();
            else
                advance(controls.keys(held));
            if (!over()) sound(stage.battle.noises());
            scene_sound.watch(stage.battle.fma().running());
            // The credits name no mission to follow: their scene is all there is.
            const bool shown = credits && stage.battle.steps() > 30 && !stage.battle.fma().running();
            if (!stage.battle.next_level().empty() || shown) return onward("over");
            if (left()) return {};
            if (ended >= 1 << 20) {
                // Here zEndText sends 99999, on which zLevel loads the mission that follows.
                const std::string& next = stage.battle.level_after();
                return stage.battle.outcome() == sz::Outcome::Won ? next : std::string();
            }
        }
        if (!draw(owed / sz::Player::kStepSeconds, nullptr)) sz::sleep_ms(5);  // as in fly()
    }
    return {};
}

// The mission `level` and those that follow it, with what the player carries, until one is over or left. A saved game
// in `session` is the one it goes on from.
void campaign(sz::Window& window, Gfx& renderer, sz::Audio& audio, std::string level, const Options& options,
              const std::string& game, Session& session) {
    std::unique_ptr<sz::Save>& load = session.load;
    float autopilot = options.autopilot;
    std::unique_ptr<sz::Arms> carried;
    while (!level.empty()) {
        if (load) carried = std::make_unique<sz::Arms>(load->carried());
        sz::Scene scene(game, level, "", sz::battle_moves, sz::held_frame);
        if (!scene.find(kStart) && level != kCredits)
            throw std::runtime_error("the mission has no start for the player");
        Stage stage(scene, game);
        const bool jumped = session.jumped;
        session.jumped = false;
        if (jumped)
            equip(stage.battle, session.internal->kit(), carried.get());
        else if (carried)
            stage.battle.carry(*carried);
        if (level == kIntro) {
            sz::Arms bare;
            bare.shoulder = false;
            stage.battle.carry(bare);
        }
        scene.upload(*renderer);
        re::log_line("level %s: %zu faces", level.c_str(), scene.faces());
        for (const std::string& name : scene.missing()) re::log_line("no model: %s", name.c_str());
        // Reached by playing: saved, so that death or Esc do not lead back to the first section. Not after a jump, the
        // quick save may be the player's real game.
        if (level == kCredits) {
            // The campaign is through: a line of its own in the engine's settings says so. The quick save stays the one
            // of the last section.
            keep_setting("Campaign Finished", "1");
        } else if (carried && !load && !jumped) {
            const sz::Controls controls = read_controls(game, options);
            write_save(sz::Save(level, *carried, controls.first_person()), stage.battle, "SAVE_GAME_MESSAGE");
        }
        level = play(window, renderer, audio, stage, level, options, autopilot, game, session);
        carried = std::make_unique<sz::Arms>(stage.battle.arms());
        if (session.fresh) carried.reset();
        session.fresh = false;
    }
}

// The first renderer of a window, sized for what the command line and the settings say.
Gfx open_renderer(sz::Window& window, const Options& options, const std::string& game) {
    window.fit(sz::Menu::kWidth, sz::Menu::kHeight);
    sz::Settings settings = sz::Settings::load(game, settings_path());
    if (!options.renderer.empty()) settings.renderer = options.renderer;
    if (options.height) {
        window.resize(options.width, options.height);
        settings.resolution = res_lines(options);
        settings.widescreen = settings.widescreen || res_wide(options);
    } else {
        size_window(window, settings.resolution, settings.widescreen);
    }
    // Not in test screenshots, autopilot runs or comparison pictures; a test of the key asks for it.
    window.performance.display.set_allowed((!sz::background_mode() || std::getenv("SLAVEZERO_MENU_TEST")) &&
                                           options.autopilot < 0);
    set_display(window, settings);
    return make_gfx(window, settings);
}

// The settings of the files with what the command line says for this start.
sz::Settings start_settings(const Options& options, const std::string& game) {
    sz::Settings settings = sz::Settings::load(game, settings_path());
    if (options.modern_forced) settings.modern = options.modern;
    if (!options.renderer.empty()) settings.renderer = options.renderer;
    if (options.skip_intro) settings.skip_movies = true;
    if (options.height) settings.resolution = res_lines(options);
    if (res_wide(options)) settings.widescreen = true;
    return settings;
}

// The sections of the video one after the other, from `level`, each as autopilot_runs.h starts it. Nothing is saved:
// the saved games and the settings of the player stay as they are.
void record_campaign(sz::Window& window, Gfx& renderer, sz::Audio& audio, std::string level, const Options& options,
                     const std::string& game, sz::Showcase& showcase) {
    Session session;
    session.showcase = &showcase;
    float autopilot = -1;
    std::unique_ptr<sz::Arms> carried;
    while (!level.empty() && !showcase.over()) {
        sz::Scene scene(game, level, "", sz::battle_moves, sz::held_frame);
        Stage stage(scene, game);
        if (const sz::AutopilotRun* run = sz::autopilot_run(level))
            sz::start_run(stage.battle, *run, run->fresh ? nullptr : carried.get());
        scene.upload(*renderer);
        re::log_line("level %s: %zu faces", level.c_str(), scene.faces());
        level = play(window, renderer, audio, stage, level, options, autopilot, game, session);
        carried = std::make_unique<sz::Arms>(stage.battle.arms());
    }
}

// -showcase-record: the video of the autopilot from the section of -level (m01_a) on.
void record(const Options& options, const std::string& game) {
    const std::string first = options.level.empty() ? kFirstMission : options.level;
    if (!sz::autopilot_run(first)) throw std::runtime_error("the autopilot does not play " + first);
    sz::Window window(L"re-slavezero", sz::Menu::kWidth, sz::Menu::kHeight);
    Gfx renderer = open_renderer(window, options, game);
    // The sound of the defaults and of nothing else, so that the video does not depend on the player's options.
    sz::Audio audio(game);
    audio.mute_music(options.showcase.no_music);
    audio.apply(sz::Settings{});
    audio.unplug();
    audio.mixer().set_output_gain(0.4f);  // many loud voices at once add up past 16 bit
    sz::Showcase showcase(options.showcase);
    record_campaign(window, renderer, audio, first, options, game, showcase);
    showcase.finish();
}

void view_level(const Options& options, const std::string& game) {
    // With a camera it is a still picture of the whole level, without one the player's mission.
    sz::Scene scene(game, options.level, "", options.placed ? nullptr : sz::battle_moves, sz::held_frame);
    if (!options.placed && (scene.find(kStart) || !options.scenario.empty())) {
        sz::Window window(L"re-slavezero", sz::Menu::kWidth, sz::Menu::kHeight);
        Gfx renderer = open_renderer(window, options, game);
        sz::Audio audio(game, settings_path());
        Session session;
        std::unique_ptr<Menus> menus;
        if (options.shot.empty() && options.scenario.empty()) {
            menus = std::make_unique<Menus>(game, start_settings(options, game));
            session.internal = menus->internal.get();
        }
        campaign(window, renderer, audio, options.level, options, game, session);
        return;
    }
    re::log_line("level %s: %zu faces", options.level.c_str(), scene.faces());
    for (const std::string& name : scene.missing()) re::log_line("no model: %s", name.c_str());
    sz::Window window(L"re-slavezero", sz::Menu::kWidth, sz::Menu::kHeight);
    Gfx renderer = open_renderer(window, options, game);
    scene.upload(*renderer);
    View view = options.view;
    if (!options.placed) view.position = scene.middle();  // no player here: look at the middle of the level
    if (!options.shot.empty())
        shoot(window, *renderer, &scene, view.camera(), nullptr, options.shot);
    else
        fly(window, *renderer, scene, view);
}

int run(const Options& options) {
    if (options.background) sz::enter_background_mode();
    const std::string game = options.data.empty() ? sz::exe_folder() : options.data;
    if (!options.showcase.file.empty()) {
        record(options, game);
        return 0;
    }
    if (!options.level.empty()) {
        view_level(options, game);
        return 0;
    }
    Menus menus(game, start_settings(options, game));
    sz::Menu& menu = menus.menu;
    // Behind the menu stands the start level, seen from the camera object the game puts there.
    sz::Scene scene(game, "m00_startup", "r_startup_menu");
    const sz::World world(scene.solid());
    const sz::Instance* eye = scene.find("menu_start_1");
    if (!eye) throw std::runtime_error("m00_startup has no camera for the menu");
    const sz::Camera camera = sz::camera_from(eye->matrix);
    // The cars pass and the lamps flare into the lens, `seconds` after the level behind the menu was built.
    const auto animate = [&](double seconds) {
        scene.play(seconds);
        scene.flares(camera, [&](const sz::Vec3& from, const sz::Vec3& lamp) { return world.ray(from, lamp) >= 1; });
    };
    animate(0);
    sz::Window window(L"re-slavezero", sz::Menu::kWidth, sz::Menu::kHeight);
    Gfx renderer = open_renderer(window, options, game);
    scene.upload(*renderer);
    if (!options.shot.empty()) {
        sz::Image over;
        menu.render(over, true, menu.backdrop(), picture_width(window, *renderer));
        shoot(window, *renderer, &scene, camera, &over, options.shot);
        return 0;
    }
    window.set_fullscreen(menu.settings().fullscreen);
    window.hide_cursor();
    std::string last;
    report(menu, last);
    offer_saves(menu, game, false);
    sz::Audio audio(game, settings_path());
    const auto find = [&](const std::string& name) { return scene.find(name); };
    auto behind = std::make_unique<sz::Soundscape>(audio, scene.placed(), find);
    behind->play_first();
    uint32_t built = sz::ticks();
    while (!menu.quit() && window.pump()) {
        for (const sz::Input& input : input_of(window, &menu, menus.internal.get())) {
            const sz::Settings was = menu.settings();
            if (!taken(menus.internal.get(), input)) steer(menu, input);
            settings_changed(menu, was, window, renderer, scene, audio, behind.get());
            report(menu, last);
        }
        const sz::Pick pick = menu.take_pick();
        if (pick == sz::Pick::Delete) {
            sz::delete_file(slot_file(menu.slot()));
            offer_saves(menu, game, false);
        }
        const std::string to = menus.internal ? menus.internal->take_destination() : std::string();
        if (!to.empty() || pick == sz::Pick::NewGame || pick == sz::Pick::Load) {
            Session session;
            session.menu = &menu;
            session.internal = menus.internal.get();
            session.jumped = !to.empty();
            if (pick == sz::Pick::Load) {
                session.says = menu.slot() < 0 ? "QUICK_LOAD_GAME_MESSAGE" : "LOAD_GAME_MESSAGE";
                session.load = saved_game(slot_file(menu.slot()));
            }
            if (session.jumped || pick == sz::Pick::NewGame || session.load) {
                // ponytail: every new game is the first mission; the campaign and the difficulty come later.
                const std::string level = session.jumped ? to
                                          : session.load ? session.load->level()
                                                         : new_game(menu.settings());
                behind.reset();
                campaign(window, renderer, audio, level, options, game, session);
                re::log_line("mission left");
                behind = std::make_unique<sz::Soundscape>(audio, scene.placed(), find);
                behind->play_first();
                scene.upload(*renderer);
                built = sz::ticks();  // the original builds the level behind the menu again
            }
            if (!menu.quit()) {
                menu.title();
                offer_saves(menu, game, false);
                report(menu, last);
            }
        }
        menu.step();
        sz::Image over;
        const bool internal = menus.internal && menus.internal->is_open();
        menu.render(over, !internal, menu.backdrop(), picture_width(window, *renderer));
        if (internal) menus.internal->draw(over);
        animate(static_cast<double>(sz::ticks() - built) * 0.001);
        draw_frame(*renderer, &scene, camera, &over, nullptr);
        sz::sleep_ms(15);
    }
    if (menu.quit()) re::log_line("quit from the menu");
    return 0;
}

int start(const std::vector<std::wstring>& arguments) {
    re::log_open(sz::exe_folder() + "slavezero.log");
    try {
        return run(parse(arguments));
    } catch (const std::exception& error) {
        re::log_line("error: %s", error.what());
        // Unattended runs never open a dialog.
        const auto given = [&](const wchar_t* name) {
            return std::find(arguments.begin(), arguments.end(), name) != arguments.end();
        };
        if (!sz::background_mode() && !given(L"-shot") && !given(L"-scenario") && !given(L"-background") &&
            !given(L"-showcase-record"))
            sz::show_error(error.what());
        return 1;
    }
}

}  // namespace

#ifdef _WIN32
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    return start({__wargv + 1, __wargv + __argc});
}
#else
int main(int argc, char** argv) {
    std::vector<std::wstring> arguments;
    for (int i = 1; i < argc; ++i) arguments.push_back(sz::widen(argv[i]));
    return start(arguments);
}
#endif
