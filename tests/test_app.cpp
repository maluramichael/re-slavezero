// Window and program run invisibly: off all screens, never in the foreground.
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>

#include "platform/window.h"
#include "re/test.h"

using re::test::check;

namespace {

std::string exe_dir() {
    char path[MAX_PATH] = {};
    const DWORD length = GetModuleFileNameA(nullptr, path, MAX_PATH);
    const std::string exe(path, length);
    return exe.substr(0, exe.find_last_of('\\') + 1);
}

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

bool in_foreground(DWORD process) {
    DWORD owner = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &owner);
    return owner == process;
}

PROCESS_INFORMATION start_game(const std::string& arguments) {
    std::string command = "\"" + exe_dir() + "slavezero.exe\" " + arguments;
    STARTUPINFOA start = {};
    start.cb = sizeof(start);
    PROCESS_INFORMATION process = {};
    CreateProcessA(nullptr, &command[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &start, &process);
    return process;
}

// Waits for the end, at most a minute, and samples whether the program ever held the foreground.
DWORD finish_game(const PROCESS_INFORMATION& process, int& foreground_samples) {
    if (!process.hProcess) return static_cast<DWORD>(-1);
    const ULONGLONG begin = GetTickCount();
    DWORD waited = WAIT_TIMEOUT;
    while ((waited = WaitForSingleObject(process.hProcess, 10)) == WAIT_TIMEOUT && GetTickCount() - begin < 60000)
        foreground_samples += in_foreground(process.dwProcessId);
    if (waited != WAIT_OBJECT_0) TerminateProcess(process.hProcess, 2);
    DWORD code = static_cast<DWORD>(-1);
    GetExitCodeProcess(process.hProcess, &code);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return code;
}

DWORD run_game(const std::string& arguments, int& foreground_samples) {
    return finish_game(start_game(arguments), foreground_samples);
}

struct Search {
    DWORD process;
    HWND window;
};

BOOL CALLBACK of_process(HWND window, LPARAM to) {
    auto* search = reinterpret_cast<Search*>(to);
    DWORD owner = 0;
    GetWindowThreadProcessId(window, &owner);
    char name[32] = {};
    GetClassNameA(window, name, sizeof(name));
    if (owner != search->process || std::string(name) != "re-slavezero") return TRUE;
    search->window = window;
    return FALSE;
}

// The game reports every screen and selection in its log.
bool logged(const std::string& line, int times = 1) {
    const auto found = [&] {
        const std::string log = content(exe_dir() + "slavezero.log");
        int count = 0;
        for (size_t at = log.find(line); at != std::string::npos; at = log.find(line, at + 1)) ++count;
        return count >= times;
    };
    const ULONGLONG begin = GetTickCount();
    while (!found()) {
        if (GetTickCount() - begin > 90000) return false;  // AddressSanitizer is slow
        Sleep(20);
    }
    return true;
}

}  // namespace

RE_TEST(app_background_window_stays_invisible) {
    sz::Window window(L"test", 640, 480);
    check(window.pump(), "window open");
    check(MonitorFromWindow(window.handle(), MONITOR_DEFAULTTONULL) == nullptr, "window on no screen");
    check(!in_foreground(GetCurrentProcessId()), "not in the foreground");
    int room_width = 0, room_height = 0;
    window.room(room_width, room_height);
    check(room_width >= 640 && room_height >= 480, "room on the screen");
    // Also larger than any screen (-res).
    window.resize(3200, 2400);
    RECT area = {};
    GetClientRect(window.handle(), &area);
    check(area.right == 3200 && area.bottom == 2400,
          "resized: " + std::to_string(area.right) + "x" + std::to_string(area.bottom));
    check(MonitorFromWindow(window.handle(), MONITOR_DEFAULTTONULL) == nullptr, "still on no screen");
    PostMessageW(window.handle(), WM_CLOSE, 0, 0);
    check(!window.pump(), "closing ends the loop");
}

RE_TEST_DATA(app_shot_same_picture_from_both_renderers) {
    std::string pictures[2];
    const char* renderers[2] = {"d3d9", "gdi"};
    for (int i = 0; i < 2; ++i) {
        const std::string shot = exe_dir() + "shot-" + renderers[i] + ".bmp";
        DeleteFileA(shot.c_str());
        int foreground = 0;
        const DWORD code =
            run_game("-data \"" + game_dir + "\" -renderer " + renderers[i] + " -shot \"" + shot + "\"", foreground);
        check(code == 0, std::string(renderers[i]) + ": exit code " + std::to_string(code));
        check(foreground == 0, std::string(renderers[i]) + ": never in the foreground");
        // Without this a silent fall back to GDI would compare GDI with itself.
        check(content(exe_dir() + "slavezero.log").find(std::string("renderer: ") + renderers[i]) != std::string::npos,
              std::string(renderers[i]) + ": really used");
        pictures[i] = content(shot);
    }
    check(pictures[0].size() == 54 + 640 * 480 * 4, "640x480 picture");
    // The menu stands before a 3D scene: the two renderers filter textures with their own precision.
    check(pictures[0].size() == pictures[1].size() && differing(pictures[0], pictures[1]) * 100 <= 640 * 480,
          "the same picture but for single pixels: " + std::to_string(differing(pictures[0], pictures[1])));
}

RE_TEST_DATA(app_level_shot) {
    const std::string shot = exe_dir() + "shot-level.bmp";
    DeleteFileA(shot.c_str());
    int foreground = 0;
    const DWORD code = run_game(
        "-data \"" + game_dir + "\" -level m01_a -camera 1247.3,-2975,298,90,0 -shot \"" + shot + "\"", foreground);
    check(code == 0, "exit code " + std::to_string(code));
    check(foreground == 0, "never in the foreground");
    check(content(shot).size() == 54 + 640 * 480 * 4, "640x480 picture");
}

// -res draws the picture larger, off screen as well.
RE_TEST_DATA(app_level_shot_higher_resolution) {
    const std::string shot = exe_dir() + "shot-level-res.bmp";
    for (const char* renderer : {"d3d9", "gdi"}) {
        DeleteFileA(shot.c_str());
        int foreground = 0;
        const DWORD code =
            run_game("-data \"" + game_dir + "\" -renderer " + renderer + " -res 1600x1200 -level m01_a " +
                         "-camera 1247.3,-2975,298,90,0 -shot \"" + shot + "\"",
                     foreground);
        check(code == 0, std::string(renderer) + ": exit code " + std::to_string(code));
        check(content(shot).size() == 54 + 1600 * 1200 * 4, std::string(renderer) + ": 1600x1200 picture");
    }
}

// A scenario of the oracle, played without drawing, leaves the sound log tools/sounds.py compares.
RE_TEST_DATA(app_scenario_writes_sound_log) {
    const std::string scenario = exe_dir() + "scenario.txt", log = exe_dir() + "sounds.log";
    std::ofstream(scenario) << "level m01_a\noption Music On=1\nengine 100\n130 down 87\n160 quit\n";
    DeleteFileA(log.c_str());
    int foreground = 0;
    const DWORD code = run_game(
        "-data \"" + game_dir + "\" -level m01_a -background -scenario \"" + scenario + "\" -soundlog \"" + log + "\"",
        foreground);
    check(code == 0, "exit code " + std::to_string(code));
    check(foreground == 0, "never in the foreground");
    check(content(log).find("100 play #1 trainstoppingpt1mix loop=1 vol=") != std::string::npos,
          "the first music in the first frame: " + content(log).substr(0, 200));
}

// W moves the free camera forward, here along +y; Enter logs where it is.
RE_TEST_DATA(app_free_camera_moves) {
    DeleteFileA((exe_dir() + "slavezero.log").c_str());
    const PROCESS_INFORMATION process =
        start_game("-data \"" + game_dir + "\" -background -level m01_a -camera 1247.3,-2975,298,90,0");
    check(logged("renderer: "), "started");
    Search search = {process.dwProcessId, nullptr};
    EnumWindows(of_process, reinterpret_cast<LPARAM>(&search));
    check(search.window != nullptr, "game window found");

    const auto send = [&](UINT message, int code) {
        PostMessageW(search.window, message, static_cast<WPARAM>(code), 0);
    };
    float y = -2975;
    if (search.window) {
        send(WM_KEYDOWN, 'W');
        const ULONGLONG begin = GetTickCount();
        while (y < -2955 && GetTickCount() - begin < 30000) {
            send(WM_KEYDOWN, VK_RETURN);
            Sleep(50);
            const std::string log = content(exe_dir() + "slavezero.log");
            const size_t at = log.rfind("camera ");
            if (at != std::string::npos) sscanf_s(log.c_str() + at, "camera %*f,%f", &y);
        }
        send(WM_KEYUP, 'W');
        send(WM_KEYDOWN, VK_ESCAPE);
    }
    int foreground = 0;
    const DWORD code = finish_game(process, foreground);
    check(y >= -2955, "moved forward to y " + std::to_string(y));
    check(code == 0, "exit code " + std::to_string(code));
    check(foreground == 0, "never in the foreground");
}

// -level without a camera puts the player into the mission: W walks, here along +y, Enter logs where the player is.
RE_TEST_DATA(app_player_walks) {
    DeleteFileA((exe_dir() + "slavezero.log").c_str());
    const PROCESS_INFORMATION process = start_game("-data \"" + game_dir + "\" -background -level m01_a");
    check(logged("renderer: "), "started");
    Search search = {process.dwProcessId, nullptr};
    EnumWindows(of_process, reinterpret_cast<LPARAM>(&search));
    check(search.window != nullptr, "game window found");

    const auto send = [&](UINT message, int code) {
        PostMessageW(search.window, message, static_cast<WPARAM>(code), 0);
    };
    float y = -2896;
    if (search.window) {
        send(WM_KEYDOWN, 'W');
        const ULONGLONG begin = GetTickCount();
        while (y < -2800 && GetTickCount() - begin < 90000) {  // the opening scene stands for some 17 s first
            send(WM_KEYDOWN, VK_RETURN);
            Sleep(50);
            const std::string log = content(exe_dir() + "slavezero.log");
            const size_t at = log.rfind("player ");
            if (at != std::string::npos) sscanf_s(log.c_str() + at, "player %*f,%f", &y);
        }
        send(WM_KEYUP, 'W');
        send(WM_KEYDOWN, VK_ESCAPE);
    }
    int foreground = 0;
    const DWORD code = finish_game(process, foreground);
    check(y >= -2800, "walked forward to y " + std::to_string(y));
    check(code == 0, "exit code " + std::to_string(code));
    check(foreground == 0, "never in the foreground");
}

// Started without anything but the game folder, the program shows the menu; mouse moves and keys go to its window as
// messages, the way Windows delivers real input. The menu of a mission saves into a slot, loads it, resumes and quits;
// a second start loads from the main menu.
RE_TEST_DATA(app_autopilot_new_game_and_quit) {
    // The game is DPI aware: without this, on a scaled desktop Windows scales the pointer positions posted to it.
    // Loaded by name, as the game does: it does not exist on XP.
    using SetAware = BOOL(WINAPI*)();
    if (const auto aware =
            reinterpret_cast<SetAware>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetProcessDPIAware")))
        aware();
    DeleteFileA((exe_dir() + "slavezero.sav").c_str());
    DeleteFileA((exe_dir() + "slavezero.ini").c_str());  // the options as they come: movies are skipped
    for (int i = 1; i <= 99; ++i) {
        char name[32];
        std::snprintf(name, sizeof(name), "savegame%02d.sav", i);
        DeleteFileA((exe_dir() + name).c_str());
    }

    Search search = {0, nullptr};
    const auto start = [&] {
        DeleteFileA((exe_dir() + "slavezero.log").c_str());
        const PROCESS_INFORMATION process = start_game("-data \"" + game_dir + "\" -background");
        check(logged("screen: main New Game"), "starts in the main menu");
        search = {process.dwProcessId, nullptr};
        EnumWindows(of_process, reinterpret_cast<LPARAM>(&search));
        check(search.window != nullptr, "game window found");
        return process;
    };
    const auto move = [&](int x, int y) { PostMessageW(search.window, WM_MOUSEMOVE, 0, MAKELPARAM(x, y)); };
    const auto key = [&](int code, int times = 1) {
        for (int i = 0; i < times; ++i) PostMessageW(search.window, WM_KEYDOWN, static_cast<WPARAM>(code), 0);
    };
    const auto finish = [&](const PROCESS_INFORMATION& process) {
        int foreground = 0;
        const DWORD code = finish_game(process, foreground);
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

    PROCESS_INFORMATION process = start();
    if (search.window) {
        key(VK_RETURN);
        check(logged("screen: difficulty Easy"), "new game asks for the difficulty");
        key(VK_RETURN);
        check(logged("screen: mission"), "the mission starts");
        check(logged("level m01_a: "), "the level is there");
        check(content(exe_dir() + "slavezero.log").find("m00_intro") == std::string::npos, "without the intro");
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
        check(content(exe_dir() + "savegame01.sav").rfind("slavezero-save", 0) == 0, "the slot's file");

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
    finish(process);

    process = start();
    if (search.window) {
        move(320, 188);
        check(logged("screen: main Load Game"), "the pointer selects load game");
        key(VK_RETURN);
        check(logged("screen: load list Load Game row 0"), "the list from the main menu");
        key(VK_DOWN);
        key(VK_RETURN);
        check(logged("game loaded: m01_a, "), "the saved game starts");
        quit_from_the_mission(1);
    }
    finish(process);
}

// The seconds with something to hear in the `nth` camera scene the log has reported.
double scene_sound(int nth) {
    const std::string log = content(exe_dir() + "slavezero.log"), line = "scene sound: ";
    size_t at = log.find(line);
    while (nth-- > 0 && at != std::string::npos) at = log.find(line, at + 1);
    return at == std::string::npos ? -1 : std::atof(log.c_str() + at + line.size());
}

// With "Skip movies" off, New Game plays m00_intro first: to its end (the autopilot's unseen seconds pass it at once),
// or until Esc. Without the autopilot the intro and then the first mission's opening are watched for a few seconds, and
// the sound of both has to reach the mixer: the path the player takes, not a viewer of its own.
RE_TEST_DATA(app_new_game_plays_the_intro) {
    const std::string settings = exe_dir() + "slavezero.ini";
    std::ofstream(settings, std::ios::binary) << "Skip Movies=0\r\n";
    for (const bool skipped : {false, true}) {
        DeleteFileA((exe_dir() + "slavezero.log").c_str());
        const PROCESS_INFORMATION process =
            start_game("-data \"" + game_dir + "\" -background" + (skipped ? "" : " -autopilot 140"));
        check(logged("screen: main New Game"), "starts in the main menu");
        Search search = {process.dwProcessId, nullptr};
        EnumWindows(of_process, reinterpret_cast<LPARAM>(&search));
        const auto key = [&](int code) { PostMessageW(search.window, WM_KEYDOWN, static_cast<WPARAM>(code), 0); };
        key(VK_RETURN);
        check(logged("screen: difficulty Easy"), "new game asks for the difficulty");
        key(VK_RETURN);
        check(logged("level m00_intro: "), "the intro comes first");
        if (skipped) {
            Sleep(4000);
            key(VK_ESCAPE);
        }
        check(logged(skipped ? "intro skipped" : "intro over"), "the intro ends");
        check(logged("level m01_a: "), "then the mission");
        if (skipped) {
            check(logged("scene sound: ") && scene_sound(0) > 1,
                  "the intro is heard: " + std::to_string(scene_sound(0)));
            Sleep(4000);
        }
        key(VK_ESCAPE);
        check(logged("screen: pause Resume Game"), "Esc opens the menu of the mission");
        key(VK_UP);
        key(VK_RETURN);
        key(VK_LEFT);
        key(VK_RETURN);
        int foreground = 0;
        const DWORD code = finish_game(process, foreground);
        check(code == 0, "exit code " + std::to_string(code));
        check(foreground == 0, "never in the foreground");
        if (skipped) check(scene_sound(1) > 1, "so is the mission's opening: " + std::to_string(scene_sound(1)));
    }
    DeleteFileA(settings.c_str());
}
