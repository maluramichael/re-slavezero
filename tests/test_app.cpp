// Window and program run invisibly: off all screens, never in the foreground.
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "platform.h"
#include "platform/keys.h"
#include "platform/system.h"
#include "platform/window.h"
#include "re/test.h"

using re::test::check;

namespace {

std::string content(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

// Pixels of two BMPs of the same size whose channels differ by more than a little.
size_t differing(const std::string& a, const std::string& b) {
    size_t count = 0;
    for (size_t i = 54; i + 3 < a.size() && i + 3 < b.size(); i += 4) {
        bool off = false;
        for (size_t c = 0; c < 3; ++c)
            off |= std::abs(static_cast<uint8_t>(a[i + c]) - static_cast<uint8_t>(b[i + c])) > 16;
        count += off;
    }
    return count;
}

// The game reports every screen and selection in its log.
bool logged(const std::string& line, int times = 1) {
    const auto found = [&] {
        const std::string log = content(sz::exe_folder() + "slavezero.log");
        int count = 0;
        for (size_t at = log.find(line); at != std::string::npos; at = log.find(line, at + 1)) ++count;
        return count >= times;
    };
    const uint32_t begin = sz::ticks();
    while (!found()) {
        if (sz::ticks() - begin > 90000) return false;  // AddressSanitizer is slow
        sz::sleep_ms(20);
    }
    return true;
}

int run_game(const std::string& arguments, int& foreground_samples) {
    return Program(arguments).finish(foreground_samples);
}

// For the programs started from now on: the F10 menu and the performance display's key work although nobody sees them.
void menu_test(bool on) {
#ifdef _WIN32
    _putenv_s("SLAVEZERO_MENU_TEST", on ? "1" : "");
#else
    if (on)
        setenv("SLAVEZERO_MENU_TEST", "1", 1);
    else
        unsetenv("SLAVEZERO_MENU_TEST");
#endif
}

}  // namespace

RE_TEST(app_background_window_stays_invisible) {
    sz::Window window(L"test", 640, 480);
    check(window.pump(), "window open");
    check(!on_screen(window), "window on no screen");
    check(!in_foreground(), "not in the foreground");
    int room_width = 0, room_height = 0;
    window.room(room_width, room_height);
    check(room_width >= 640 && room_height >= 480, "room on the screen");
    // Also larger than any screen (-res).
    window.resize(3200, 2400);
    int width = 0, height = 0;
    sz::client_size(window.handle(), width, height);
    check(width == 3200 && height == 2400, "resized: " + std::to_string(width) + "x" + std::to_string(height));
    check(!on_screen(window), "still on no screen");
    close(window);
    check(!window.pump(), "closing ends the loop");
}

RE_TEST_DATA_WINDOWS(app_shot_same_picture_from_both_renderers) {
    std::string pictures[2];
    const char* renderers[2] = {"d3d9", "gdi"};
    for (int i = 0; i < 2; ++i) {
        const std::string shot = sz::exe_folder() + "shot-" + renderers[i] + ".bmp";
        sz::delete_file(shot);
        int foreground = 0;
        const int code =
            run_game("-data \"" + game_dir + "\" -renderer " + renderers[i] + " -shot \"" + shot + "\"", foreground);
        check(code == 0, std::string(renderers[i]) + ": exit code " + std::to_string(code));
        check(foreground == 0, std::string(renderers[i]) + ": never in the foreground");
        // Without this a silent fall back to GDI would compare GDI with itself.
        check(content(sz::exe_folder() + "slavezero.log").find(std::string("renderer: ") + renderers[i]) !=
                  std::string::npos,
              std::string(renderers[i]) + ": really used");
        pictures[i] = content(shot);
    }
    check(pictures[0].size() == 54 + 640 * 480 * 4, "640x480 picture");
    // The menu stands before a 3D scene: the two renderers filter textures with their own precision.
    check(pictures[0].size() == pictures[1].size() && differing(pictures[0], pictures[1]) * 100 <= 640 * 480,
          "the same picture but for single pixels: " + std::to_string(differing(pictures[0], pictures[1])));
}

RE_TEST_DATA(app_level_shot) {
    const std::string shot = sz::exe_folder() + "shot-level.bmp";
    sz::delete_file(shot);
    int foreground = 0;
    const int code = run_game(
        "-data \"" + game_dir + "\" -level m01_a -camera 1247.3,-2975,298,90,0 -shot \"" + shot + "\"", foreground);
    check(code == 0, "exit code " + std::to_string(code));
    check(foreground == 0, "never in the foreground");
    check(content(shot).size() == 54 + 640 * 480 * 4, "640x480 picture");
}

// -res draws the picture larger, off screen as well.
RE_TEST_DATA(app_level_shot_higher_resolution) {
    const std::string shot = sz::exe_folder() + "shot-level-res.bmp";
    for (const char* renderer : kRenderers) {
        sz::delete_file(shot);
        int foreground = 0;
        const int code = run_game("-data \"" + game_dir + "\" -renderer " + renderer + " -res 1600x1200 -level m01_a " +
                                      "-camera 1247.3,-2975,298,90,0 -shot \"" + shot + "\"",
                                  foreground);
        check(code == 0, std::string(renderer) + ": exit code " + std::to_string(code));
        check(content(shot).size() == 54 + 1600 * 1200 * 4, std::string(renderer) + ": 1600x1200 picture");
    }
}

// -res wider than 4:3 shows more to the sides: the middle is the 4:3 picture.
RE_TEST_DATA(app_level_shot_widescreen) {
    const std::string shot = sz::exe_folder() + "shot-level-wide.bmp";
    for (const char* renderer : kRenderers) {
        std::string pictures[2];
        const char* sizes[2] = {"720x540", "960x540"};
        for (int i = 0; i < 2; ++i) {
            sz::delete_file(shot);
            int foreground = 0;
            const int code = run_game("-data \"" + game_dir + "\" -renderer " + renderer + " -res " + sizes[i] +
                                          " -level m01_a -camera 1247.3,-2975,298,90,0 -shot \"" + shot + "\"",
                                      foreground);
            check(code == 0, std::string(renderer) + ": exit code " + std::to_string(code));
            pictures[i] = content(shot);
        }
        check(pictures[0].size() == 54 + 720 * 540 * 4 && pictures[1].size() == 54 + 960 * 540 * 4,
              std::string(renderer) + ": sizes");
        if (pictures[1].size() != 54 + 960 * 540 * 4) return;
        std::string middle = pictures[1].substr(0, 54);
        for (int row = 0; row < 540; ++row) middle += pictures[1].substr(54 + (row * 960 + 120) * 4, 720 * 4);
        const size_t off = differing(pictures[0], middle);
        check(off * 200 <= 720 * 540,
              std::string(renderer) + ": the middle but for single pixels: " + std::to_string(off));
        // The sides are drawn: not all black.
        size_t dark = 0;
        for (int row = 0; row < 540; ++row)
            for (int x = 0; x < 120; ++x)
                dark += pictures[1].compare(54 + (row * 960 + x) * 4, 3, std::string(3, '\0')) == 0;
        check(dark * 2 < 120 * 540, std::string(renderer) + ": world at the left: " + std::to_string(dark));
    }
}

// A scenario of the oracle, played without drawing, leaves the sound log tools/sounds.py compares.
RE_TEST_DATA(app_scenario_writes_sound_log) {
    const std::string scenario = sz::exe_folder() + "scenario.txt", log = sz::exe_folder() + "sounds.log";
    std::ofstream(scenario) << "level m01_a\noption Music On=1\nengine 100\n130 down 87\n160 quit\n";
    sz::delete_file(log);
    int foreground = 0;
    const int code = run_game(
        "-data \"" + game_dir + "\" -level m01_a -background -scenario \"" + scenario + "\" -soundlog \"" + log + "\"",
        foreground);
    check(code == 0, "exit code " + std::to_string(code));
    check(foreground == 0, "never in the foreground");
    check(content(log).find("100 play #1 trainstoppingpt1mix loop=1 vol=") != std::string::npos,
          "the first music in the first frame: " + content(log).substr(0, 200));
}

// Nobody sees a scenario run: without a mission it ends with an error instead of standing in the menu for ever.
RE_TEST_DATA(app_scenario_without_mission_ends) {
    const std::string scenario = sz::exe_folder() + "scenario.txt", log = sz::exe_folder() + "sounds.log";
    std::ofstream(scenario) << "level m01_a\nengine 100\n110 quit\n";
    for (const char* level : {"", " -level m01_a -camera 1247.3,-2975,298,90,0"}) {
        int foreground = 0;
        const int code =
            run_game("-data \"" + game_dir + "\"" + level + " -scenario \"" + scenario + "\" -soundlog \"" + log + "\"",
                     foreground);
        check(code == 1, "exit code " + std::to_string(code) + " with" + level);
    }
}

// The lines of speech of a sound log (tools/sounds.py): when and which.
std::vector<std::pair<int, std::string>> radio_of(const std::string& path) {
    std::vector<std::pair<int, std::string>> out;
    std::istringstream log(content(path));
    for (std::string row; std::getline(log, row);) {
        std::istringstream words(row);
        int frame = 0;
        std::string kind, voice, name;
        words >> frame >> kind >> voice >> name;
        for (char& c : name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (kind == "play" && name.rfind("vo_", 0) == 0) out.emplace_back(frame, name);
    }
    return out;
}

// The opening of the first mission says the same lines at the same time as the original (tools/oracle.py sound_m01_a).
RE_TEST_CASE_(app_radio_like_original, true, SLAVEZERO_ORACLE) {
    const std::string log = sz::exe_folder() + "radio.log";
    sz::delete_file(log);
    int foreground = 0;
    const int code =
        run_game("-data \"" + game_dir + "\" -level m01_a -background -scenario \"" + std::string(SLAVEZERO_SOURCE) +
                     "/tools/oracle/scenarios/sound_m01_a.txt\" -soundlog \"" + log + "\"",
                 foreground);
    check(code == 0, "exit code " + std::to_string(code));
    const auto original = radio_of(std::string(SLAVEZERO_ORACLE) + "/sound_m01_a-1/sounds.log");
    const auto engine = radio_of(log);
    check(original.size() == 6,
          "log of the original (tools/oracle.py sound_m01_a): " + std::to_string(original.size()));
    check(engine.size() == original.size(), "lines: " + std::to_string(engine.size()));
    for (size_t i = 0; i < std::min(engine.size(), original.size()); ++i)
        check(engine[i].second == original[i].second && std::abs(engine[i].first - original[i].first) <= 2,
              original[i].second + " at " + std::to_string(original[i].first) + ": " + engine[i].second + " at " +
                  std::to_string(engine[i].first));
}

// W moves the free camera forward, here along +y; Enter logs where it is.
RE_TEST_DATA(app_free_camera_moves) {
    sz::delete_file(sz::exe_folder() + "slavezero.log");
    Program process("-data \"" + game_dir + "\" -background -level m01_a -camera 1247.3,-2975,298,90,0");
    check(logged("renderer: "), "started");
    check(process.find_window(), "game window found");

    float y = -2975;
    if (process.has_window()) {
        process.key('W');
        const uint32_t begin = sz::ticks();
        while (y < -2955 && sz::ticks() - begin < 30000) {
            process.key(VK_RETURN);
            sz::sleep_ms(50);
            const std::string log = content(sz::exe_folder() + "slavezero.log");
            const size_t at = log.rfind("camera ");
            if (at != std::string::npos) std::sscanf(log.c_str() + at, "camera %*f,%f", &y);
        }
        process.key_up('W');
        process.key(VK_ESCAPE);
    }
    int foreground = 0;
    const int code = process.finish(foreground);
    check(y >= -2955, "moved forward to y " + std::to_string(y));
    check(code == 0, "exit code " + std::to_string(code));
    check(foreground == 0, "never in the foreground");
}

// -level without a camera puts the player into the mission: W walks, here along +y, Enter logs where the player is.
RE_TEST_DATA(app_player_walks) {
    sz::delete_file(sz::exe_folder() + "slavezero.log");
    Program process("-data \"" + game_dir + "\" -background -level m01_a");
    check(logged("renderer: "), "started");
    check(process.find_window(), "game window found");

    float y = -2896;
    if (process.has_window()) {
        process.key('W');
        const uint32_t begin = sz::ticks();
        while (y < -2800 && sz::ticks() - begin < 90000) {  // the opening scene stands for some 17 s first
            process.key(VK_RETURN);
            sz::sleep_ms(50);
            const std::string log = content(sz::exe_folder() + "slavezero.log");
            const size_t at = log.rfind("player ");
            if (at != std::string::npos) std::sscanf(log.c_str() + at, "player %*f,%f", &y);
        }
        process.key_up('W');
        process.key(VK_ESCAPE);
    }
    int foreground = 0;
    const int code = process.finish(foreground);
    check(y >= -2800, "walked forward to y " + std::to_string(y));
    check(code == 0, "exit code " + std::to_string(code));
    check(foreground == 0, "never in the foreground");
}

// Started without anything but the game folder, the program shows the menu; mouse moves and keys go to its window as
// messages, the way Windows delivers real input. The menu of a mission saves into a slot, loads it, resumes and quits;
// a second start loads from the main menu.
RE_TEST_DATA(app_autopilot_new_game_and_quit) {
    sz::delete_file(sz::exe_folder() + "slavezero.sav");
    sz::delete_file(sz::exe_folder() + "slavezero.ini");  // the options as they come: movies are skipped
    for (int i = 1; i <= 99; ++i) {
        char name[32];
        std::snprintf(name, sizeof(name), "savegame%02d.sav", i);
        sz::delete_file(sz::exe_folder() + name);
    }

    std::unique_ptr<Program> process;
    const auto start = [&] {
        sz::delete_file(sz::exe_folder() + "slavezero.log");
        process = std::make_unique<Program>("-data \"" + game_dir + "\" -background");
        check(logged("screen: main New Game"), "starts in the main menu");
        check(process->find_window(), "game window found");
    };
    const auto key = [&](int code, int times = 1) {
        for (int i = 0; i < times; ++i) process->key(code);
    };
    const auto finish = [&] {
        int foreground = 0;
        const int code = process->finish(foreground);
        check(code == 0, "exit code " + std::to_string(code));
        check(foreground == 0, "never in the foreground");
        check(logged("quit from the menu"), "ended by the menu");
    };
    const auto quit_from_the_mission = [&](int pauses) {
        key(VK_ESCAPE);
        check(logged("screen: pause Resume Game", pauses), "Esc opens the menu");
        key(VK_UP);
        check(logged("screen: pause Quit"), "up from the first is the last");
        key(VK_RETURN);
        check(logged("screen: confirm NO"), "quit asks first");
        key(VK_LEFT);
        check(logged("screen: confirm YES"), "yes");
        key(VK_RETURN);
    };

    start();
    if (process->has_window()) {
        key(VK_RETURN);
        check(logged("screen: difficulty Easy"), "new game asks for the difficulty");
        key(VK_RETURN);
        check(logged("screen: mission"), "the mission starts");
        check(logged("level m01_a: "), "the level is there");
        check(logged("difficulty: easy"), "with the difficulty of the menu");
        check(content(sz::exe_folder() + "slavezero.log").find("m00_intro") == std::string::npos, "without the intro");
        key(VK_F5);
        check(logged("game saved: m01_a, "), "F5 saves");
        key(VK_F9);
        check(logged("game loaded: m01_a, "), "F9 loads");

        key(VK_ESCAPE);
        check(logged("screen: pause Resume Game"), "Esc opens the menu of the mission");
        key(VK_DOWN, 4);
        check(logged("screen: pause Save Game"), "save game");
        key(VK_RETURN);
        check(logged("screen: save list Save row 0"), "the list with a new save");
        key(VK_RETURN);
        check(logged("game saved: m01_a, ", 2), "saved into a slot, and back in the game");
        check(content(sz::exe_folder() + "savegame01.sav").rfind("slavezero-save", 0) == 0, "the slot's file");

        key(VK_ESCAPE);
        check(logged("screen: pause Resume Game", 2), "the menu again");
        key(VK_DOWN, 3);
        key(VK_RETURN);
        check(logged("screen: load list Load Game row 0"), "the load list, the quick save first");
        key(VK_DOWN);
        check(logged("screen: load list Load Game row 1"), "the slot");
        key(VK_RETURN);
        check(logged("game loaded: m01_a, ", 2), "the slot is loaded");

        key(VK_ESCAPE);
        check(logged("screen: pause Resume Game", 3), "and the menu");
        key(VK_ESCAPE);
        check(logged("screen: mission", 3), "resumed");
        key(VK_RETURN);
        check(logged("player "), "the game takes keys again");
        quit_from_the_mission(4);
    }
    finish();

    start();
    if (process->has_window()) {
        process->move(320, 188);
        check(logged("screen: main Load Game"), "the pointer selects load game");
        key(VK_RETURN);
        check(logged("screen: load list Load Game row 0"), "the list from the main menu");
        key(VK_DOWN);
        key(VK_RETURN);
        check(logged("game loaded: m01_a, "), "the saved game starts");
        quit_from_the_mission(1);
    }
    finish();
}

// Ctrl+F11 in the running program: the next level is kept in the ini. A test run leaves it alone unless it asks.
RE_TEST_DATA(app_performance_display_key) {
    const std::string ini = sz::exe_folder() + "slavezero.ini";
    for (const bool asked : {false, true}) {
        sz::delete_file(ini);
        sz::delete_file(sz::exe_folder() + "slavezero.log");
        menu_test(asked);
        Program process("-data \"" + game_dir + "\" -background");
        menu_test(false);
        check(logged("screen: main New Game"), "starts in the main menu");
        check(process.find_window(), "game window found");
        if (process.has_window()) {
            process.key(VK_CONTROL);
            process.key(re::kVkF11);
            process.key_up(re::kVkF11);
            process.key_up(VK_CONTROL);
            process.key(VK_UP);  // to the last entry, Quit, and yes
            process.key(VK_RETURN);
            process.key(VK_LEFT);
            process.key(VK_RETURN);
        }
        int foreground = 0;
        const int code = process.finish(foreground);
        check(code == 0, "exit code " + std::to_string(code));
        check(logged("quit from the menu"), "ended by the menu");
        check((content(ini).find("performance_display=small") != std::string::npos) == asked,
              asked ? "the new level is kept" : "no key in a test run");
    }
    sz::delete_file(ini);
}

// Options changed while the game runs, in the main menu and in a mission: the renderer is made anew, a key bound and
// the view turned.
RE_TEST_DATA_WINDOWS(app_options_change_while_it_runs) {
    const std::string ini = sz::exe_folder() + "slavezero.ini";
    sz::delete_file(ini);
    sz::delete_file(sz::exe_folder() + "slavezero.log");
    Program process("-data \"" + game_dir + "\" -background");
    check(logged("screen: main New Game"), "starts in the main menu");
    check(process.find_window(), "game window found");
    const auto key = [&](int code, int times = 1) {
        for (int i = 0; i < times; ++i) process.key(code);
    };
    // The entry under the selection, or the program stops being steered: every later key would do something else.
    const auto reached = [&](const std::string& line, int times = 1) {
        const bool there = logged(line, times);
        check(there, line);
        return there;
    };
    const auto steer = [&] {
        process.move(320, 285);
        if (!reached("screen: main Options")) return;
        key(VK_RETURN);
        key(VK_DOWN);
        key(VK_RETURN);
        if (!reached("screen: video Fullscreen")) return;
        key(VK_DOWN, 5);
        if (!reached("screen: video Renderer")) return;
        key(VK_RIGHT, 2);
        if (!reached("renderer: gdi")) return;  // at once, behind the menu
        key(VK_UP, 2);                          // gamma, a step down
        key(VK_LEFT);
        key(VK_ESCAPE);
        key(VK_DOWN, 2);
        key(VK_RETURN);
        if (!reached("screen: controls Mouse Speed")) return;
        key(VK_UP, 2);
        if (!reached("screen: controls Configure Controls")) return;
        key(VK_RETURN);
        if (!reached("screen: keys FORWARD")) return;
        key(VK_RETURN);
        key('G');
        key(VK_ESCAPE, 3);
        if (!reached("screen: main New Game", 2)) return;
        key(VK_RETURN, 2);
        if (!reached("level m01_a: ")) return;
        key(VK_ESCAPE);
        if (!reached("screen: pause Resume Game")) return;
        key(VK_DOWN, 6);
        key(VK_RETURN);
        key(VK_DOWN);
        key(VK_RETURN);
        if (!reached("screen: video Fullscreen", 2)) return;
        key(VK_DOWN, 5);
        key(VK_LEFT, 2);
        if (!reached("renderer: d3d9", 4)) return;  // in the mission, with its textures again
        key(VK_ESCAPE);
        key(VK_DOWN, 2);
        key(VK_RETURN);
        if (!reached("screen: controls Mouse Speed", 2)) return;
        key(VK_DOWN, 2);
        key(VK_RETURN);
        key(VK_ESCAPE, 3);
        if (!reached("view: first person")) return;  // the view turns at once
        key(VK_ESCAPE);
        key(VK_UP);
        key(VK_RETURN);
        key(VK_LEFT);
        key(VK_RETURN);
    };
    if (process.has_window()) steer();
    int foreground = 0;
    const int code = process.finish(foreground);
    check(code == 0, "exit code " + std::to_string(code));
    check(foreground == 0, "never in the foreground");
    const std::string kept = content(ini);
    for (const char* line : {"Renderer=auto", "Gamma=1.800000", "FORWARD_1=G", "Fly Mode=3"})
        check(kept.find(line) != std::string::npos, std::string(line) + " is kept");
    sz::delete_file(ini);
}

// The seconds with something to hear in the `nth` camera scene the log has reported.
double scene_sound(int nth) {
    const std::string log = content(sz::exe_folder() + "slavezero.log"), line = "scene sound: ";
    size_t at = log.find(line);
    while (nth-- > 0 && at != std::string::npos) at = log.find(line, at + 1);
    return at == std::string::npos ? -1 : std::atof(log.c_str() + at + line.size());
}

// With "Skip movies" off, New Game plays m00_intro first: to its end (the autopilot's unseen seconds pass it at once),
// or until Esc. Without the autopilot the intro and then the first mission's opening are watched for a few seconds, and
// the sound of both has to reach the mixer: the path the player takes, not a viewer of its own.
RE_TEST_DATA(app_new_game_plays_the_intro) {
    const std::string settings = sz::exe_folder() + "slavezero.ini";
    std::ofstream(settings, std::ios::binary) << "Skip Movies=0\r\n";
    for (const bool skipped : {false, true}) {
        sz::delete_file(sz::exe_folder() + "slavezero.log");
        Program process("-data \"" + game_dir + "\" -background" + (skipped ? "" : " -autopilot 140"));
        check(logged("screen: main New Game"), "starts in the main menu");
        process.find_window();
        const auto key = [&](int code) { process.key(code); };
        key(VK_RETURN);
        check(logged("screen: difficulty Easy"), "new game asks for the difficulty");
        key(VK_RETURN);
        check(logged("level m00_intro: "), "the intro comes first");
        if (skipped) {
            sz::sleep_ms(4000);
            key(VK_ESCAPE);
        }
        check(logged(skipped ? "intro skipped" : "intro over"), "the intro ends");
        check(logged("level m01_a: "), "then the mission");
        if (skipped) {
            check(logged("scene sound: ") && scene_sound(0) > 1,
                  "the intro is heard: " + std::to_string(scene_sound(0)));
            sz::sleep_ms(4000);
        }
        key(VK_ESCAPE);
        check(logged("screen: pause Resume Game"), "Esc opens the menu of the mission");
        key(VK_UP);
        key(VK_RETURN);
        key(VK_LEFT);
        key(VK_RETURN);
        int foreground = 0;
        const int code = process.finish(foreground);
        check(code == 0, "exit code " + std::to_string(code));
        check(foreground == 0, "never in the foreground");
        if (skipped) check(scene_sound(1) > 1, "so is the mission's opening: " + std::to_string(scene_sound(1)));
    }
    sz::delete_file(settings);
}

// The menu behind F10: from the main menu and from a mission into another one. It keeps the quick save, takes the keys
// from the game while it is open, and changes a setting at once.
RE_TEST_DATA(app_internal_menu_teleports) {
    const std::string ini = sz::exe_folder() + "slavezero.ini", quick = sz::exe_folder() + "slavezero.sav";
    const auto write = [](const std::string& path, const std::string& text) {
        std::ofstream(path, std::ios::binary) << text;
    };
    write(ini, "Cheats=1\r\n");
    write(quick, "mine");
    sz::delete_file(sz::exe_folder() + "slavezero.log");
    menu_test(true);
    Program process("-data \"" + game_dir + "\" -background");
    menu_test(false);
    constexpr int kF10 = 0x79;
    const auto key = [&](int code) {
        process.key(code);
        process.key_up(code);
    };
    const auto reached = [&](const std::string& line, int times = 1) {
        const bool there = logged(line, times);
        check(there, line);
        return there;
    };
    const auto steer = [&] {
        key(kF10);
        if (!reached("internal menu: Game skip_movies on")) return;
        key(VK_PRIOR);
        if (!reached("internal menu: Teleporter mission 1 Comm Tower")) return;
        key(VK_RIGHT);
        key(VK_RIGHT);
        if (!reached("internal menu: Teleporter mission 3 Lab Attack")) return;
        key(VK_DOWN);
        key(VK_RIGHT);
        if (!reached("internal menu: Teleporter section B")) return;
        key(VK_UP);
        key(VK_UP);
        if (!reached("internal menu: Teleporter go")) return;
        key(VK_RETURN);
        if (!reached("level m03_b: ")) return;
        // From here on in a mission.
        key(kF10);
        if (!reached("internal menu: Teleporter go", 2)) return;
        key(VK_NEXT);
        key(VK_RIGHT);
        if (!reached("internal menu: Game skip_movies off") || !reached("options changed")) return;
        key(VK_PRIOR);
        key(VK_LEFT);
        if (!reached("internal menu: Teleporter mission 2 Lower City", 2)) return;
        key(VK_DOWN);
        key(VK_DOWN);
        key(VK_LEFT);
        if (!reached("internal menu: Teleporter weapons all, fully loaded")) return;
        key(VK_DOWN);
        key(VK_RETURN);
        if (!reached("level m02_b: ")) return;
        // Closed with Esc the mission goes on, and only the next Esc opens its own menu.
        key(kF10);
        if (!reached("internal menu: Teleporter go", 4)) return;
        process.key(VK_ESCAPE);
        process.key(VK_ESCAPE);  // held down
        process.key_up(VK_ESCAPE);
        if (!reached("internal menu: closed", 3)) return;
        key(VK_RETURN);
        if (!reached("player ")) return;
        check(content(sz::exe_folder() + "slavezero.log").find("screen: pause") == std::string::npos,
              "the key that closes it means nothing else");
        key(VK_ESCAPE);
        if (!reached("screen: pause Resume Game")) return;
        key(VK_UP);
        key(VK_RETURN);
        key(VK_LEFT);
        key(VK_RETURN);
    };
    check(logged("screen: main New Game"), "starts in the main menu");
    check(process.find_window(), "game window found");
    if (process.has_window()) steer();
    int foreground = 0;
    const int code = process.finish(foreground);
    check(code == 0, "exit code " + std::to_string(code));
    check(foreground == 0, "never in the foreground");
    check(content(quick) == "mine", "a jump leaves the quick save alone");
    check(content(ini).find("Skip Movies=0") != std::string::npos, "the setting is kept");
    sz::delete_file(ini);
    sz::delete_file(quick);
}

// The tab "Saves" of the menu behind F10: what it saves is what it loads, from the quick save and from a slot. A second
// start loads out of a camera scene, in which nothing can be saved.
RE_TEST_DATA(app_internal_menu_saves) {
    const std::string ini = sz::exe_folder() + "slavezero.ini", quick = sz::exe_folder() + "slavezero.sav",
                      slot = sz::exe_folder() + "savegame01.sav";
    for (int i = 1; i <= 99; ++i) {
        char name[32];
        std::snprintf(name, sizeof(name), "savegame%02d.sav", i);
        sz::delete_file(sz::exe_folder() + name);
    }
    sz::delete_file(ini);
    sz::delete_file(quick);
    constexpr int kF10 = 0x79;
    std::unique_ptr<Program> process;
    const auto start = [&](const std::string& level) {
        sz::delete_file(sz::exe_folder() + "slavezero.log");
        menu_test(true);
        process = std::make_unique<Program>("-data \"" + game_dir + "\" -background -level " + level);
        menu_test(false);
        check(logged("level " + level + ": "), level);
        check(process->find_window(), "game window found");
    };
    const auto key = [&](int code) {
        process->key(code);
        process->key_up(code);
    };
    const auto reached = [](const std::string& line, int times = 1) {
        const bool there = logged(line, times);
        check(there, line);
        return there;
    };
    const auto finish = [&] {
        int foreground = 0;
        const int code = process->finish(foreground);
        check(code == 0, "exit code " + std::to_string(code));
        check(foreground == 0, "never in the foreground");
    };
    // The last line of the log that starts with `what`, without that.
    const auto last_line = [](const std::string& what) {
        const std::string log = content(sz::exe_folder() + "slavezero.log");
        const size_t from = log.rfind(what);
        if (from == std::string::npos) return std::string();
        return log.substr(from + what.size(), log.find_first_of("\r\n", from) - from - what.size());
    };
    int asked = 0;
    const auto place = [&] {  // where the mech stands
        key(VK_RETURN);
        reached("player ", ++asked);
        return last_line("player ");
    };
    const auto standing = [&] {  // once the section runs and the mech has come down onto the floor
        std::string before, now = place();
        for (const uint32_t begin = sz::ticks(); before != now && sz::ticks() - begin < 60000;) {
            sz::sleep_ms(500);
            before = now;
            now = place();
        }
        return now;
    };
    const auto walk = [&](const std::string& from) {
        process->key('W');
        std::string to = from;
        for (const uint32_t begin = sz::ticks(); to == from && sz::ticks() - begin < 60000;) {
            sz::sleep_ms(200);
            to = place();
        }
        process->key_up('W');
        check(to != from, "walked away from " + from);
    };
    const auto steer = [&] {
        const std::string stood = standing();
        key(kF10);
        if (!reached("internal menu: Game skip_movies on")) return;
        key(VK_PRIOR);
        if (!reached("internal menu: Saves quick_save")) return;
        key(VK_RETURN);
        if (!reached("game saved: m01_b, ")) return;
        const std::string saved = last_line("game saved: ");
        check(!content(quick).empty(), "the quick save is there");
        std::ofstream(slot, std::ios::binary) << content(quick);
        walk(stood);

        key(kF10);
        if (!reached("internal menu: Saves quick_save", 2)) return;
        key(VK_DOWN);
        if (!reached("internal menu: Saves quick_load")) return;
        key(VK_RETURN);
        if (!reached("game loaded: m01_b, ")) return;
        check(last_line("game loaded: ") == saved, "as many steps as saved: " + saved);
        const std::string back = place();
        check(back == stood, "the quick save stands at " + stood + ": " + back);
        walk(stood);

        key(kF10);
        if (!reached("internal menu: Saves quick_load", 2)) return;
        key(VK_DOWN);
        if (!reached("internal menu: Saves slot 1")) return;
        key(VK_RETURN);
        if (!reached("game loaded: m01_b, ", 2)) return;
        check(last_line("game loaded: ") == saved, "the slot has as many steps: " + saved);
        const std::string again = place();
        check(again == stood, "the slot stands at " + stood + ": " + again);
    };
    start("m01_b");
    if (process->has_window()) {
        steer();
        key(VK_ESCAPE);
    }
    finish();

    start("m01_a");
    asked = 0;
    if (process->has_window()) {
        standing();  // the scene has begun
        key(kF10);
        reached("internal menu: Game skip_movies on");
        key(VK_PRIOR);
        reached("internal menu: Saves quick_load");  // not the row above it
        key(VK_RETURN);
        reached("game loaded: m01_b, ");
        key(VK_ESCAPE);
    }
    finish();
    sz::delete_file(quick);
    sz::delete_file(slot);
}
