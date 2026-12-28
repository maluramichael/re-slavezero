// The setup: what it accepts as a game folder or disc, and whole runs of install, start through the launcher and
// uninstall.
// Everything goes below setup-test next to the build (/testroot): the user's Start menu and Apps stay as they are.
#include "platform.h"
#ifdef _WIN32
#include <windows.h>

#include <algorithm>
#include <fstream>
#include <iterator>
#include <string>

#include "assets/language.h"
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

// The folders of the CD below `root`, with `file(path on the disc, path in an installed game)` making each file.
template <typename File>
void make_disc(const std::string& root, const File& file) {
    for (const char* folder : {"", "\\SETUP", "\\SETUP\\InstData", "\\SETUP\\InstData\\GameData"})
        CreateDirectoryA((root + folder).c_str(), nullptr);
    const std::string data = root + "\\SETUP\\InstData\\GameData\\";
    for (const char* folder : {"COMMON", "COMMON\\Data", "COMMON\\Missions", "MUSIC", "MUSIC\\data", "ENGLISH",
                               "ENGLISH\\data", "GERMAN", "GERMAN\\data"})
        CreateDirectoryA((data + folder).c_str(), nullptr);
    for (const char* name : {"Data\\dat.zip", "Data\\textures.zip", "Data\\Gallery.zip", "Data\\audio.zip",
                             "Data\\i_font_menu.txt", "Missions\\m00_startup.zip", "Missions\\m01_a.zip",
                             "Missions\\m01_b.zip", "szOptions.ini", "Data\\ambient.zip"})
        file(data + "COMMON\\" + name, std::string(name));
    file(data + "COMMON\\prologue.txt", std::string("prologue.txt"));
    file(data + "COMMON\\credits.txt", std::string("credits.txt"));
    file(data + "COMMON\\GermanCredits.txt", std::string("GermanCredits.txt"));
    file(data + "COMMON\\GermanPrologue.txt", std::string("GermanPrologue.txt"));
    file(data + "MUSIC\\data\\music.zip", std::string("Data\\music.zip"));
    file(data + "ENGLISH\\data\\vo.zip", std::string("Data\\vo.zip"));
    file(data + "GERMAN\\data\\vo_gr.zip", std::string("Data\\vo_gr.zip"));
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

RE_TEST(setup_copies_a_disc) {
    const std::string root = exe_dir() + "setup-disc-check";
    make_disc(root, [](const std::string& path, const std::string& name) {
        SetFileAttributesA(path.c_str(), FILE_ATTRIBUTE_NORMAL);
        std::ofstream(path, std::ios::binary) << name;
        SetFileAttributesA(path.c_str(), FILE_ATTRIBUTE_READONLY);  // as on a CD
    });
    const std::string data = root + "\\SETUP\\InstData\\GameData";
    const std::wstring disc = disc_data(wide(root));
    check(disc == wide(data), "the disc by its root");
    check(!disc_data(wide(data + "\\COMMON")).empty(), "and by its COMMON folder");
    check(disc_data(wide(root + "\\SETUP")).empty() && disc_data(L"").empty(), "nothing else");
    check(disc_languages(disc) == std::vector<int>({0, 1}), "English and German");

    const std::string target = exe_dir() + "setup-disc-copy";
    const std::wstring to = wide(target);
    remove_disc_copy(to);
    check(may_copy_to(to), "a new folder");
    const Progress all = [](unsigned long long, unsigned long long) { return true; };
    for (int twice = 0; twice < 2; ++twice) {
        const std::wstring problem = copy_disc(disc, 1, to, all);
        check(problem.empty(), "copied, also over an older copy");
    }
    check(missing_file(to).empty() && missing_sound(to).empty(), "a whole game");
    check(content(target + "\\Data\\vo_gr.zip") == "Data\\vo_gr.zip", "the German speech");
    check(content(target + "\\GermanPrologue.txt") == "GermanPrologue.txt", "and its prologue");
    check(sz::language_of(target) == 1, "the copy says it is German");
    check(copy_disc(disc, 0, to, all).empty() && sz::language_of(target) == 0, "copied over it in English");
    check(exists(target + "\\Data\\vo.zip") && !exists(target + "\\Data\\vo_gr.zip") &&
              !exists(target + "\\GermanPrologue.txt"),
          "the German files of the older copy are gone");
    check(copy_disc(disc, 1, to, all).empty() && !exists(target + "\\Data\\vo.zip"), "and German again");
    check(!(GetFileAttributesA((target + "\\Data\\dat.zip").c_str()) & FILE_ATTRIBUTE_READONLY), "not read-only");
    check(may_copy_to(to), "our own copy");
    check(!may_copy_to(wide(fake_game(exe_dir() + "setup-check"))), "never over a game from elsewhere");

    std::ofstream(target + "\\Data\\mine.txt") << "mine";
    // As a setup that was ended in the middle of a copy leaves it.
    SetFileAttributesA((target + "\\Data\\dat.zip").c_str(), FILE_ATTRIBUTE_READONLY);
    remove_disc_copy(to);
    check(content(target + "\\Data\\mine.txt") == "mine" && !exists(target + "\\Data\\dat.zip") &&
              !exists(target + "\\Missions"),
          "only what was copied goes");
    DeleteFileA((target + "\\Data\\mine.txt").c_str());

    const std::wstring problem =
        copy_disc(disc, 0, to, [](unsigned long long done, unsigned long long) { return done < 20; });
    check(!problem.empty(), "cancelled");
    remove_disc_copy(to);
    check(!exists(target), "a cancelled copy can be taken away whole");
}

RE_TEST_DATA(setup_installs_from_a_disc) {
    const std::string root = exe_dir() + "setup-from-disc";
    CreateDirectoryA(root.c_str(), nullptr);
    const std::string disc = root + "\\disc";
    CreateDirectoryA(disc.c_str(), nullptr);
    // The CD's layout with the files of the game data, as links: the setup only reads them.
    const std::string& game = game_dir;
    make_disc(disc, [&](const std::string& path, const std::string& name) {
        std::string from = game + "\\" + name;
        if (name == "GermanPrologue.txt" || name == "Data\\vo_gr.zip") return;
        if (!exists(path) && !CreateHardLinkA(path.c_str(), from.c_str(), nullptr))
            CopyFileA(from.c_str(), path.c_str(), TRUE);
    });
    // The other missions too.
    WIN32_FIND_DATAA found;
    const HANDLE find = FindFirstFileA((game + "\\Missions\\*").c_str(), &found);
    check(find != INVALID_HANDLE_VALUE, "missions in the game data");
    do {
        const std::string path = disc + "\\SETUP\\InstData\\GameData\\COMMON\\Missions\\" + found.cFileName;
        if (!exists(path)) CreateHardLinkA(path.c_str(), (game + "\\Missions\\" + found.cFileName).c_str(), nullptr);
    } while (FindNextFileA(find, &found));
    FindClose(find);

    const std::string program = root + "\\Program\\";
    const std::string setup = "\"" + exe_dir() + "re-slavezero-setup.exe\" /S /testroot \"" + root + "\"";
    const std::string install = setup + " /game \"" + disc + "\"";
    for (const char* name : {"slavezero.ini", "slavezero.sav", "shot.bmp"}) DeleteFileA((program + name).c_str());

    check(run(install + " /lang klingon") == 1, "a language the disc does not have");
    check(!exists(root + "\\Program"), "leaves nothing");
    check(run(install + " /lang english") == 0, "install from the disc");
    for (const char* name : {"Data\\music.zip", "Data\\vo.zip", "Missions\\m01_a.zip", "prologue.txt", "szOptions.ini"})
        check(exists(program + "game\\" + name), name);
    const DWORD code = run("\"" + program + "re-slavezero-launcher.exe\" -background -set -level=m01_a " +
                           "-set -autopilot=2 -set \"-shot=" + program + "shot.bmp\" -play");
    check(code == 0, "the game through the launcher: " + std::to_string(code));
    check(content(program + "shot.bmp").size() > 100000, "a picture of the mission");
    const std::string log = content(program + "slavezero.log");
    check(log.find("m01_a") != std::string::npos, "the log names the mission");
    check(log.find("no sounds") == std::string::npos && log.find("no speech") == std::string::npos,
          "with music and speech: " + log);

    DeleteFileA((program + "shot.bmp").c_str());
    std::ofstream(program + "slavezero.sav") << "save";
    DeleteFileA((program + "slavezero.ini").c_str());
    check(run("\"" + program + "re-slavezero-setup.exe\" /S /uninstall /testroot \"" + root + "\"") == 0, "uninstall");
    check(goes_away(program + "re-slavezero-setup.exe"), "the setup copy is gone");
    check(!exists(program + "game") && !exists(program + "slavezero.exe") && installed_location().empty(),
          "the copy of the game is gone with the programs");
    check(DeleteFileA((program + "slavezero.sav").c_str()) != 0, "the save stayed");
    check(RemoveDirectoryA((root + "\\Program").c_str()) != 0, "and nothing else did");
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
RE_TEST_WINDOWS(setup_copies_a_disc) {}
RE_TEST_WINDOWS(setup_installs_from_a_disc) {}
#endif
