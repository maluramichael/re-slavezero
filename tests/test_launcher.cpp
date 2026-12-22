// The launcher: a control for every setting and switch, and the game started with what was chosen.
#ifdef _WIN32
#include <windows.h>

#include <shellapi.h>
#endif

#include <fstream>
#include <iterator>
#include <regex>
#include <set>
#include <string>

#include "game/controls.h"
#include "model.h"
#include "platform.h"
#include "platform/keys.h"
#include "platform/system.h"
#include "re/test.h"

using re::test::check;
using namespace sz::launcher;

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

std::set<std::string> ids(Store store) {
    std::set<std::string> out;
    for (const Row& row : rows())
        if (row.store == store) out.insert(row.id);
    return out;
}

std::string listed(const std::set<std::string>& names) {
    std::string out;
    for (const std::string& name : names) out += " " + name;
    return out;
}

#ifdef _WIN32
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
    for (const char* name : {"slavezero.ini", "launcher.ini", "slavezero.log", "shot.bmp", "window.bmp", "sounds.log"})
        DeleteFileA((folder + name).c_str());
    return folder;
}
#endif

}  // namespace

RE_TEST(launcher_every_switch_has_a_control) {
    const std::set<std::string> switches = in_source("app/main.cpp", "arg == L\"(-[a-z]+)\"");
    check(switches.size() > 8, "the parser of the game was read: " + listed(switches));
    check(switches == ids(Store::Switch), "parser:" + listed(switches) + "; launcher:" + listed(ids(Store::Switch)));
}

RE_TEST(launcher_every_setting_has_a_control) {
    std::set<std::string> read = in_source("engine/game/settings.cpp", "key == \"([^\"]+)\"");
    std::set<std::string> written;
    for (const auto& value : sz::ini_values(sz::Settings().text())) written.insert(value.first);
    check(read == written, "read:" + listed(read) + "; written:" + listed(written));
    check(read == ids(Store::Setting), "settings:" + listed(read) + "; launcher:" + listed(ids(Store::Setting)));
    std::set<std::string> actions;
    for (const sz::Binding& binding : sz::key_bindings("")) actions.insert(binding.action);
    check(actions == ids(Store::Binding), "actions:" + listed(actions) + "; launcher:" + listed(ids(Store::Binding)));
}

RE_TEST(launcher_writes_only_what_was_changed) {
    Values before = {{"Music On", "1"}, {"Gamma", "1.866667"}, {"FIRE1", "LEFT_MOUSE"}};
    Values now = before;
    check(changed_lines(before, now).empty(), "nothing changed, nothing written");
    now["Music On"] = "0";
    now["FIRE1"] = "g left_mouse";
    const sz::IniValues lines = changed_lines(before, now);
    check(lines == sz::IniValues{{"Music On", "0"}, {"FIRE1_1", "G"}, {"FIRE1_2", "LEFT_MOUSE"}, {"FIRE1_3", "NONE"}},
          "the changed setting and all three keys of the changed action");
    // Over the file of the game folder the launcher's keys win, and saving in the game's menu keeps them.
    const std::string original = "[Controls]\r\nFIRE1_1=LEFT_MOUSE\r\nFIRE1_2=CONTROL\r\n";
    const std::string own = sz::with_values("", lines);
    const std::string merged = sz::with_values(own, sz::ini_values(sz::Settings().text()));
    const sz::Controls controls(original + merged, false);
    check(controls.keys({'G'}).fire && controls.keys({VK_LBUTTON}).fire && !controls.keys({VK_CONTROL}).fire,
          "the chosen keys, not the game folder's");
    check(sz::with_values("a=1\r\n;note\r\nb=2\r\n", {{"b", "3"}, {"c", "4"}}) == "a=1\r\n;note\r\nb=3\r\nc=4\r\n",
          "other lines stay");
    check(problem(sz::exe_folder() + "nowhere", now).find("Data\\dat.zip") != std::string::npos,
          "a folder without the game");
}

RE_TEST_DATA(launcher_refuses_what_the_game_would_misread) {
    check(problem(game_dir, {{"Music Volume", "0.5"}, {"FIRE1", "g UP"}}).empty(), "numbers and known keys");
    check(!problem(game_dir, {{"Music Volume", "0,5"}}).empty(), "a comma");
    check(!problem(game_dir, {{"FIRE1", "MOUSE1"}}).empty(), "a key the game does not know");
    check(!problem(game_dir, {{"FIRE1", "A B C D"}}).empty(), "four keys");
}

// The rest starts the launcher, or splits its command line as Windows does.
#ifdef _WIN32
RE_TEST(launcher_command_line_survives_windows) {
    const std::vector<std::string> hard = {"plain", "with space", "C:\\dir\\", "C:\\my dir\\", "say \"hi\"", "a\\\"b"};
    std::wstring line = L"x.exe";
    for (const std::string& argument : hard) {
        const std::string q = quoted(argument);
        line += L" " + std::wstring(q.begin(), q.end());
    }
    int count = 0;
    wchar_t** split = CommandLineToArgvW(line.c_str(), &count);
    check(split && count == static_cast<int>(hard.size()) + 1, "as many arguments: " + std::to_string(count));
    for (size_t i = 0; split && i < hard.size() && static_cast<int>(i) + 1 < count; ++i)
        check(std::wstring(split[i + 1]) == std::wstring(hard[i].begin(), hard[i].end()), hard[i]);
    LocalFree(static_cast<void*>(split));
    check(
        arguments({{"-background", "1"}, {"-skipintro", "0"}, {"-level", "m01_a"}, {"-shot", ""}, {"Music On", "0"}}) ==
            "-level m01_a -background",
        "set switches only, in the order of the table, no settings");
}

// The game starts with what the launcher was told: settings by slavezero.ini, switches on its command line.
RE_TEST_DATA(launcher_starts_the_game_as_chosen) {
    const std::string folder = fresh_install();
    const std::string data = "-data " + quoted(game_dir) + " -background ";
    DWORD code = run_launcher(folder, data +
                                          "-set \"Music On=0\" -set Resolution=600 -set \"FIRE1=G\" "
                                          "-set -renderer=gdi -set -controls=classic -set -skipintro=1 "
                                          "-set -res=800x600 -set -level=m01_a -set -autopilot=0 "
                                          "-set -camera=1247.3,-2975,298,90,0 -set -background=1 " +
                                          quoted("-set") + " " + quoted("-shot=" + folder + "shot.bmp") + " -play");
    check(code == 0, "exit code " + std::to_string(code));
    check(content(folder + "shot.bmp").size() == 54 + 800 * 600 * 4, "the picture of -shot at the size of -res");
    check(content(folder + "slavezero.log").find("renderer: gdi") != std::string::npos, "the chosen renderer");
    const std::string ini = content(folder + "slavezero.ini");
    check(ini.find("Music On=0") != std::string::npos && ini.find("Resolution=600") != std::string::npos &&
              ini.find("FIRE1_1=G") != std::string::npos && ini.find("Gamma") == std::string::npos,
          "the changed settings and no others: " + ini);
    // The scenario switches, which -shot and -camera do not go with.
    std::ofstream(folder + "scenario.txt") << "level m01_a\nengine 100\n110 quit\n";
    code = run_launcher(folder, data + "-set -level=m01_a " + quoted("-set") + " " +
                                    quoted("-scenario=" + folder + "scenario.txt") + " " + quoted("-set") + " " +
                                    quoted("-soundlog=" + folder + "sounds.log") + " -play");
    check(code == 0, "scenario: exit code " + std::to_string(code));
    check(GetFileAttributesA((folder + "sounds.log").c_str()) != INVALID_FILE_ATTRIBUTES, "the sound log");
    // The renderer and the game folder are remembered, switches for one start are not.
    const std::string remembered = content(folder + "launcher.ini");
    check(remembered.find("renderer=gdi") != std::string::npos && remembered.find("data=") != std::string::npos &&
              remembered.find("level") == std::string::npos,
          "launcher.ini: " + remembered);
    check(run_launcher(folder, data + "-set nothing=1 -quit") == 1, "an unknown control is an error");
}

RE_TEST(launcher_window_takes_its_picture) {
    const std::string folder = fresh_install();
    const DWORD code =
        run_launcher(folder, "-background -tab 2 " + quoted("-shot") + " " + quoted(folder + "window.bmp") + " -quit");
    check(code == 0, "exit code " + std::to_string(code));
    check(content(folder + "window.bmp").size() > 100000, "a picture of the window");
}
#else
RE_TEST_WINDOWS(launcher_command_line_survives_windows) {}
RE_TEST_WINDOWS(launcher_starts_the_game_as_chosen) {}
RE_TEST_WINDOWS(launcher_window_takes_its_picture) {}
#endif
