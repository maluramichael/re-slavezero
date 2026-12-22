// The setup: what it accepts as a game folder, and a whole run of install, start through the launcher and uninstall.
// Everything goes below setup-test next to the build (/testroot): the user's Start menu and Apps stay as they are.
#include "platform.h"
#ifdef _WIN32
#include <windows.h>

#include <algorithm>
#include <fstream>
#include <iterator>
#include <string>

#include "game_dir.h"
#include "re/test.h"

using re::test::check;
using namespace sz::setup;

namespace {

std::string exe_dir() {
    char path[MAX_PATH] = {};
    const DWORD length = GetModuleFileNameA(nullptr, path, MAX_PATH);
    const std::string exe(path, length);
    return exe.substr(0, exe.find_last_of('\\') + 1);
}

std::wstring wide(const std::string& s) {
    return std::wstring(s.begin(), s.end());
}

std::string content(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

bool exists(const std::string& path) {
    return GetFileAttributesA(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

// Runs a command line and waits for it; its exit code.
DWORD run(std::string command) {
    STARTUPINFOA start = {};
    start.cb = sizeof(start);
    PROCESS_INFORMATION process = {};
    if (!CreateProcessA(nullptr, &command[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &start, &process))
        return static_cast<DWORD>(-1);
    if (WaitForSingleObject(process.hProcess, 320000) != WAIT_OBJECT_0) TerminateProcess(process.hProcess, 9);
    DWORD code = static_cast<DWORD>(-1);
    GetExitCodeProcess(process.hProcess, &code);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return code;
}

// A game folder of files that only look like one.
std::string fake_game(const std::string& folder) {
    CreateDirectoryA(folder.c_str(), nullptr);
    CreateDirectoryA((folder + "\\Data").c_str(), nullptr);
    CreateDirectoryA((folder + "\\Missions").c_str(), nullptr);
    for (const char* file :
         {"Data\\dat.zip", "Data\\textures.zip", "Data\\Gallery.zip", "Data\\audio.zip", "Data\\i_font_menu.txt",
          "Missions\\m00_startup.zip", "Missions\\m01_a.zip", "Missions\\m01_b.zip", "SlaveZero.exe"})
        std::ofstream(folder + "\\" + file) << "original";
    return folder;
}

std::string installed_location() {
    char value[MAX_PATH] = {};
    DWORD size = sizeof(value) - 1, type = 0;
    HKEY key = nullptr;
    if (RegOpenKeyExA(HKEY_CURRENT_USER, "Software\\re-slavezero-test", 0, KEY_READ, &key) != ERROR_SUCCESS) return {};
    RegQueryValueExA(key, "InstallLocation", nullptr, &type, reinterpret_cast<BYTE*>(value), &size);
    RegCloseKey(key);
    return value;
}

// The setup copy deletes itself a moment after it has ended.
bool goes_away(const std::string& path) {
    for (int i = 0; i < 200 && exists(path); ++i) Sleep(100);
    return !exists(path);
}

}  // namespace

RE_TEST(setup_accepts_only_a_game_folder) {
    const std::string root = exe_dir() + "setup-check";
    const std::string game = fake_game(root);
    check(missing_file(wide(game)).empty(), "all files there");
    check(holds_a_game(wide(game)), "never a target of the setup");
    check(missing_sound(wide(game)) == L"Data\\music.zip, Data\\vo.zip", "music and speech are named");
    std::ofstream(game + "\\Data\\textures.zip", std::ios::trunc).flush();
    check(missing_file(wide(game)) == L"Data\\textures.zip", "an empty file counts as missing");
    check(missing_file(wide(root + "\\nowhere")) == L"Data\\dat.zip", "no folder");
    check(missing_file(L"") == L"Data\\dat.zip", "nothing chosen");
    check(!holds_a_game(wide(root + "\\nowhere")), "an empty folder is a target");
    check(is_full_path(L"C:\\Games\\re-slavezero") && is_full_path(L"D:/Games") && is_full_path(L"\\\\server\\share"),
          "full paths");
    check(!is_full_path(L"Games") && !is_full_path(L"\\Games") && !is_full_path(L"C:"), "relative ones");
}

RE_TEST_DATA(setup_installs_starts_and_uninstalls) {
    const std::string root = exe_dir() + "setup-test";
    CreateDirectoryA(root.c_str(), nullptr);
    const std::string program = root + "\\Program\\";
    const std::string menu = root + "\\StartMenu\\re-slavezero\\re-slavezero.lnk";
    const std::string desktop = root + "\\Desktop\\re-slavezero.lnk";
    // With forward slashes, as a shell or a typed folder may give them: the setup copy must still find itself.
    std::string slashed = root;
    std::replace(slashed.begin(), slashed.end(), '\\', '/');
    const std::string setup = "\"" + exe_dir() + "re-slavezero-setup.exe\" /S /testroot \"" + slashed + "\"";
    const std::string install = setup + " /game \"" + game_dir + "\" /desktop";
    const std::string uninstall =
        "\"" + program + "re-slavezero-setup.exe\" /S /uninstall /testroot \"" + slashed + "\"";
    for (const char* name : {"slavezero.ini", "slavezero.sav", "shot.bmp"}) DeleteFileA((program + name).c_str());

    const std::string fake = fake_game(root + "\\game");
    check(run(setup + " /game \"" + root + "\\nowhere\"") == 3, "no game data");
    check(run(install + " /dir \"" + fake + "\"") == 1, "not into a game folder");
    check(content(fake + "\\SlaveZero.exe") == "original", "the original program is untouched");

    check(run(install) == 0, "install into an empty folder");
    for (const char* name : {"slavezero.exe", "re-slavezero-launcher.exe", "re-slavezero-setup.exe", "LICENSE.txt",
                             "NOTICE.txt", "launcher.ini"})
        check(exists(program + name), name);
    check(exists(menu) && exists(desktop), "shortcuts");
    check(installed_location() == program.substr(0, program.size() - 1), "Apps entry: " + installed_location());

    // Uninstall right away: nothing is left.
    check(run(uninstall) == 0, "uninstall");
    check(goes_away(root + "\\Program"), "the folder is gone");
    check(!exists(menu) && !exists(desktop) && installed_location().empty(), "shortcuts and Apps entry are gone");

    // Again, and into the first mission through the installed launcher: it knows the game folder from the setup.
    check(run(install) == 0, "install again");
    const DWORD code = run("\"" + program + "re-slavezero-launcher.exe\" -background -set -level=m01_a " +
                           "-set -autopilot=2 -set \"-shot=" + program + "shot.bmp\" -play");
    check(code == 0, "the game through the launcher: " + std::to_string(code));
    check(content(program + "shot.bmp").size() > 100000, "a picture of the mission");
    check(content(program + "slavezero.log").find("m01_a") != std::string::npos, "the log names the mission");

    // What the player has made stays.
    DeleteFileA((program + "shot.bmp").c_str());
    std::ofstream(program + "slavezero.sav") << "save";
    std::ofstream(program + "slavezero.ini", std::ios::app) << "";
    check(run(uninstall) == 0, "uninstall with a saved game");
    check(goes_away(program + "re-slavezero-setup.exe"), "the setup copy is gone");
    check(!exists(program + "slavezero.exe") && !exists(program + "re-slavezero-launcher.exe") &&
              !exists(program + "slavezero.log") && !exists(menu) && installed_location().empty(),
          "programs, log, shortcut and Apps entry are gone");
    check(exists(program + "slavezero.sav") && exists(program + "slavezero.ini"), "save and settings stay");
}
#else
RE_TEST_WINDOWS(setup_accepts_only_a_game_folder) {}
RE_TEST_WINDOWS(setup_installs_starts_and_uninstalls) {}
#endif
