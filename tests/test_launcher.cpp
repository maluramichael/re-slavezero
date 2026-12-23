// The launcher: a control for every setting and switch, the ini files as the game reads them, and the game started
// with what was chosen.
#ifdef _WIN32
#include <windows.h>
#endif

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iterator>
#include <regex>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include "game/controls.h"
#include "game/settings.h"
#include "game_files.h"
#include "platform.h"
#include "platform/system.h"
#include "re/launcher/system.h"
#include "re/test.h"
#include "slavezero.h"

using re::test::check;
using namespace re::launcher;
namespace ui = re::launcher::ui;

namespace {

std::string content(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

// What the first group of `pattern` matches in a source file.
std::set<std::string> in_source(const char* file, const char* pattern) {
    const std::string text = content(std::string(SLAVEZERO_SOURCE "/") + file);
    const std::regex expression(pattern);
    std::set<std::string> out;
    for (std::sregex_iterator at(text.begin(), text.end(), expression), end; at != end; ++at) out.insert((*at)[1]);
    return out;
}

std::string listed(const std::vector<std::string>& names) {
    std::string out;
    for (const std::string& name : names) out += " " + name;
    return out;
}

// The launcher without a window, in a folder of its own.
struct Rig {
    sz::launcher::View view{sz::launcher::theme()};
    sz::launcher::Launcher launcher{sz::launcher::info(), view};
    std::string dir, game, ini;

    explicit Rig(const std::string& own_ini = {}, std::vector<std::string> args = {}) {
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        dir = join_path(join_path(executable_dir(), "launcher-model"), std::to_string(stamp));
        // A folder that holds what the launcher looks for, and nothing that can be read.
        game = join_path(dir, "game");
        for (const char* file : sz::kGameFiles) check(write_file(join_path(game, file), "x"), file);
        ini = join_path(dir, "slavezero.ini");
        if (!own_ini.empty()) check(write_file(ini, own_ini), "write the ini");
        args.insert(args.begin(), {"-background", "-ini", ini, "-data", game});
        view.attach(launcher);
        launcher.start(dir, args);
    }
    std::string value(const char* id) const { return launcher.model.value(id); }
};

}  // namespace

RE_TEST(launcher_every_switch_has_a_control) {
    const std::set<std::string> read = in_source("app/main.cpp", "arg == L\"(-[a-z]+)\"");
    // -background: the launcher hands it on by itself and a control for it would leave a hidden game behind.
    std::vector<std::string> switches(read.begin(), read.end());
    switches.erase(std::remove(switches.begin(), switches.end(), "-background"), switches.end());
    check(switches.size() > 8, "the parser of the game was read:" + listed(switches));
    Rig rig;
    const std::vector<std::string> missing = rig.launcher.model.uncovered_switches(switches);
    check(missing.empty(), "no control for" + listed(missing));
    for (const Control& control : rig.launcher.model.controls())
        check(!control.has_arg || read.count(control.arg.name), "the game does not know " + control.arg.name);
    check(!rig.launcher.model.find("-background"), "no control runs the game unseen");
}

RE_TEST(launcher_every_setting_has_a_control) {
    const std::set<std::string> read = in_source("engine/game/settings.cpp", "key == \"([^\"]+)\"");
    std::set<std::string> written;
    for (const auto& value : sz::ini_values(sz::Settings().text())) written.insert(value.first);
    check(read == written, "the settings the game reads and writes");
    std::set<std::string> wanted = read;
    for (const sz::Binding& binding : sz::key_bindings(""))
        for (const char* number : {"_1", "_2", "_3"}) wanted.insert(binding.action + number);
    Rig rig;
    std::set<std::string> held;
    for (const Control& control : rig.launcher.model.controls())
        for (const IniRef& ref : control.ini)
            if (ref.ini == "game") held.insert(ref.key);
    check(wanted == held, "one control per key of slavezero.ini:" + listed({wanted.begin(), wanted.end()}) + " |" +
                              listed({held.begin(), held.end()}));
}

RE_TEST(launcher_keeps_ini_files_of_players) {
    // As the game writes it, with what an earlier launcher appended without a section, and a later line that wins.
    const std::string before =
        "[Audio]\r\nMusic On=1\r\n;mine\r\n[Video]\r\nRenderer=gdi\r\nFIRE1_1=G\r\nFIRE1_2=NONE\r\nFIRE1_3=NONE\r\n"
        "Gamma=1.500000\r\nMusic Volume=0.500000\r\n";
    Rig rig(before);
    check(rig.value("Renderer") == "gdi" && rig.value("Gamma") == "1.5" && rig.value("Music Volume") == "0.5",
          "read as the game reads it: " + rig.value("Renderer") + " " + rig.value("Gamma"));
    check(rig.value("FIRE1") == "G" && rig.value("FORWARD") == "W", "keys: " + rig.value("FIRE1"));
    check(rig.launcher.save() && content(rig.ini) == before, "nothing changed, nothing written");
    rig.launcher.set("Music On", "0");
    rig.launcher.set("FIRE1", "G LEFT_MOUSE");
    check(rig.launcher.save(), "save");
    const std::string after = content(rig.ini);
    check(after ==
              "[Audio]\r\nMusic On=0\r\n;mine\r\n[Video]\r\nRenderer=gdi\r\nFIRE1_1=G\r\nFIRE1_2=LEFT_MOUSE\r\n"
              "FIRE1_3=NONE\r\nGamma=1.500000\r\nMusic Volume=0.500000\r\n",
          "only the changed lines: " + after);
}

RE_TEST(launcher_takes_over_the_renderer_of_0_1) {
    Rig rig;
    check(write_file(join_path(rig.dir, "launcher.ini"), "[launcher]\r\nrenderer=gdi\r\n"), "write launcher.ini");
    rig.launcher.reload();
    check(rig.value("Renderer") == "gdi", "taken over: " + rig.value("Renderer"));
    check(rig.launcher.save() && content(rig.ini).find("Renderer=gdi") != std::string::npos, "and saved as a setting");
    rig.launcher.set("Renderer", "auto");
    check(rig.launcher.save(), "save");
    rig.launcher.reload();
    check(rig.value("Renderer") == "auto", "a later choice stays: " + rig.value("Renderer"));
}

RE_TEST(launcher_starts_from_the_options_of_the_game_folder) {
    Rig rig;
    check(write_file(join_path(rig.game, "szOptions.ini"), "[Controls]\r\nFIRE1_1=CONTROL\r\nInvert Mouse=1\r\n"),
          "write szOptions.ini");
    rig.launcher.reload();
    check(rig.value("FIRE1") == "CONTROL" && rig.value("Invert Mouse") == "1", "keys: " + rig.value("FIRE1"));
}

RE_TEST(launcher_refuses_what_the_game_would_misread) {
    const std::string before = "Music On=1\r\n";
    Rig rig(before);
    const std::pair<const char*, const char*> wrong[] = {
        {"Gamma", "much"}, {"FIRE1", "MOUSE1"}, {"FIRE1", "A B C D"}, {"-res", "800"}, {"-camera", "1,2"}};
    for (const auto& [id, value] : wrong) {
        rig.launcher.model.reset("*");
        rig.launcher.set(id, value);
        check(!rig.launcher.problems(false).empty(), std::string(id) + " = " + value);
    }
    rig.launcher.model.reset("*");
    rig.launcher.set("Gamma", "much");
    check(!rig.launcher.save() && content(rig.ini) == before, "Save writes nothing while a value is wrong");
    rig.launcher.model.reset("*");
    rig.launcher.set("FIRE1", "MOUSE1");
    check(!rig.launcher.save() && content(rig.ini) == before, "nor with a key the game does not know");
    rig.launcher.model.reset("*");
    rig.launcher.set("Music Volume", "0,5");
    check(rig.launcher.save() && content(rig.ini).find("Music Volume=0.5") != std::string::npos,
          "a comma is written as the point the game reads: " + content(rig.ini));

    // A scenario runs unseen: only with what lets it end.
    rig.launcher.model.reset("*");
    rig.launcher.set("-scenario", "s.txt");
    check(!rig.launcher.problems(false).empty(), "a scenario without a mission");
    rig.launcher.set("-level", "m01_a");
    rig.launcher.set("-soundlog", "s.log");
    check(rig.launcher.problems(false).empty(), "a scenario with a mission and a sound log");
    rig.launcher.set("-camera", "1,2,3,4,5");
    check(!rig.launcher.problems(false).empty(), "a scenario with the free camera");

    Rig nothing;
    check(!nothing.launcher.set("game_dir", "") || !nothing.launcher.folder_state().ok, "no folder");
    check(write_file(join_path(nothing.game, "Data/audio.zip"), ""), "empty a file");
    nothing.launcher.set("game_dir", nothing.game);
    check(nothing.launcher.folder_state().text.find("Data/audio.zip") != std::string::npos,
          "an incomplete game: " + nothing.launcher.folder_state().text);
}

RE_TEST(launcher_box_takes_keys_as_the_game_spells_them) {
    Rig rig;
    const auto bind = [&](const char* id, const char* name, bool mouse) {
        rig.launcher.set(id, "");
        rig.view.show("controls", id);
        ui::KeyInput enter;
        enter.key = ui::Key::Enter;
        rig.view.key(enter);
        ui::KeyInput input;
        input.name = name;
        input.mouse = mouse;
        rig.view.key(input);
        return rig.value(id);
    };
    const std::tuple<const char*, const char*, bool, const char*> keys[] = {
        {"FIRE1", "Ctrl", false, "CONTROL"},
        {"FIRE2", "MouseRight", true, "RIGHT_MOUSE"},
        {"JUMP", "Space", false, "SPACE"},
        {"STOMP", "PageUp", false, "PAGEUP"}};
    for (const auto& [id, pressed, mouse, stored] : keys) {
        const std::string is = bind(id, pressed, mouse);
        check(is == stored, std::string(pressed) + " as " + stored + ": " + is);
    }
    check(ui::theme_problems(sz::launcher::theme()).empty(), "colours that can be read");
}

RE_TEST(launcher_command_line) {
    Rig rig({}, {"-set", "-level=m01_a", "-set", "-skipintro=1", "-set", "Music On=0"});
    const std::vector<std::string> args = rig.launcher.model.arguments();
    check(args == std::vector<std::string>{"-data", rig.game, "-level", "m01_a", "-skipintro"},
          "set switches only, no settings:" + listed(args));
}

RE_TEST_DATA(launcher_shows_the_start_screen_of_the_game) {
    Rig rig;
    check(rig.launcher.title_picture().empty(), "the built-in screenshot without the game's");
    rig.launcher.set("game_dir", game_dir);
    check(rig.launcher.folder_state().ok, "the game folder of the tests: " + rig.launcher.folder_state().text);
    const Picture picture = rig.launcher.title_picture();
    check(picture.width == 190 && picture.height == 560 && !picture.empty(), "the head from the player's data");
}

// The rest starts the launcher.
#ifdef _WIN32
namespace {

// Starts the launcher copied to `folder` and waits for it; its exit code.
DWORD run_launcher(const std::string& folder, const std::string& arguments) {
    std::string command = "\"" + folder + "re-slavezero-launcher.exe\" " + arguments;
    STARTUPINFOA start = {};
    start.cb = sizeof(start);
    PROCESS_INFORMATION process = {};
    if (!CreateProcessA(nullptr, &command[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &start, &process))
        return static_cast<DWORD>(-1);
    if (WaitForSingleObject(process.hProcess, 320000) != WAIT_OBJECT_0) TerminateProcess(process.hProcess, 2);
    DWORD code = static_cast<DWORD>(-1);
    GetExitCodeProcess(process.hProcess, &code);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return code;
}

// Launcher and game in a folder of their own, without settings: the ones next to the build stay as they are.
std::string fresh_install() {
    const std::string folder = sz::exe_folder() + "launcher-test\\";
    CreateDirectoryA(folder.c_str(), nullptr);
    for (const char* name : {"slavezero.exe", "re-slavezero-launcher.exe"})
        CopyFileA((sz::exe_folder() + name).c_str(), (folder + name).c_str(), FALSE);
    for (const char* name : {"slavezero.ini", "launcher.ini", "slavezero.log", "shot.bmp", "window.png", "sounds.log"})
        DeleteFileA((folder + name).c_str());
    return folder;
}

std::string quoted(const std::string& argument) {
    return "\"" + argument + "\"";
}

}  // namespace

// The game starts with what the launcher was told: settings by slavezero.ini, switches on its command line.
RE_TEST_DATA(launcher_starts_the_game_as_chosen) {
    const std::string folder = fresh_install();
    const std::string start = "-background -ini " + quoted(folder + "slavezero.ini") + " -data " + quoted(game_dir);
    DWORD code = run_launcher(folder, start +
                                          " -set \"Music On=0\" -set Resolution=600 -set FIRE1=G -set Renderer=gdi "
                                          "-set -controls=classic -set -skipintro=1 -set -res=800x600 "
                                          "-set -level=m01_a -set -autopilot=0 -set -camera=1247.3,-2975,298,90,0 "
                                          "-set " +
                                          quoted("-shot=" + folder + "shot.bmp") + " -play");
    check(code == 0, "exit code " + std::to_string(code));
    check(content(folder + "shot.bmp").size() == 54 + 800 * 600 * 4, "the picture of -shot at the size of -res");
    check(content(folder + "slavezero.log").find("renderer: gdi") != std::string::npos, "the chosen renderer");
    const std::string ini = content(folder + "slavezero.ini");
    check(ini.find("Music On=0") != std::string::npos && ini.find("Resolution=600") != std::string::npos &&
              ini.find("FIRE1_1=G") != std::string::npos && ini.find("Renderer=gdi") != std::string::npos &&
              ini.find("Gamma") == std::string::npos,
          "the changed settings and no others: " + ini);
    // The scenario switches, which -shot and -camera do not go with.
    std::ofstream(folder + "scenario.txt") << "level m01_a\nengine 100\n110 quit\n";
    code = run_launcher(folder, start + " -set -level=m01_a -set " + quoted("-scenario=" + folder + "scenario.txt") +
                                    " -set " + quoted("-soundlog=" + folder + "sounds.log") + " -play");
    check(code == 0, "scenario: exit code " + std::to_string(code));
    check(GetFileAttributesA((folder + "sounds.log").c_str()) != INVALID_FILE_ATTRIBUTES, "the sound log");
    check(GetFileAttributesA((folder + "launcher.ini").c_str()) == INVALID_FILE_ATTRIBUTES,
          "an unattended run stores nothing of the launcher");
    check(run_launcher(folder, start + " -set nothing=1 -quit") == 2, "an unknown control is an error");
}

RE_TEST(launcher_window_takes_its_picture) {
    const std::string folder = fresh_install();
    const DWORD code =
        run_launcher(folder, "-background -tab controls -shot " + quoted(folder + "window.png") + " -quit");
    check(code == 0, "exit code " + std::to_string(code));
    const std::string picture = content(folder + "window.png");
    check(picture.size() > 20000 && picture.compare(1, 3, "PNG") == 0, "a picture of the window");
}
#else
RE_TEST_WINDOWS(launcher_starts_the_game_as_chosen) {}
RE_TEST_WINDOWS(launcher_window_takes_its_picture) {}
#endif
