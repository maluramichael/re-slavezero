// What the options menu changes. The original keeps these in szOptions.ini; the engine leaves that file alone and
// writes its own, slavezero.ini, which is read after it and wins (same key names, plus the engine's own).
#pragma once
#include <map>
#include <string>

namespace sz {

// What a new game asks for: a value of the running game, no stored setting. A saved game holds the number.
enum class Difficulty { Easy, Medium, Hard };
constexpr const char* kDifficultyNames[] = {"easy", "medium", "hard"};
inline const char* difficulty_name(Difficulty difficulty) {
    return kDifficultyNames[static_cast<int>(difficulty)];
}
// The file of Data/dat.zip with the values of that difficulty (slavezero.exe 0x00407920). Each is a whole table.
const char* values_file(Difficulty difficulty);

// The values of every `key=value` line of an ini text; section headers do not matter, a later line wins.
using IniValues = std::map<std::string, std::string>;
IniValues ini_values(const std::string& text);
// `text` with these values: a line with one of the keys gets the new one, keys it lacks are added at its end.
std::string with_values(const std::string& text, const IniValues& values);
// The file's content, empty when there is none.
std::string file_text(const std::string& path);

// The heights "Resolution" offers, 0: auto.
constexpr int kResolutions[] = {0, 480, 600, 768, 960, 1200, 1440};

struct Settings {
    // [Audio]
    bool audio = true, music = true, ambient = true;
    float music_volume = 1, sfx_volume = 1;
    bool reverb = false;  // the engine's own, heard only together with `modern`
    // [Controls]: "Mouse Sensitivity", "Invert Mouse", "Fly Mode" (3 looks out of the head); `modern` is the engine's
    // own: space jumps, V changes the view, F5 and F9 save and load, the mouse looking up looks up.
    float mouse_speed = 1;
    bool invert_mouse = false, first_person = false, modern = true;
    // [Video], the engine's own: a borderless window over the whole screen.
    bool fullscreen = false;
    // [Video] "Resolution", the engine's own: the lines of the 4:3 frame the game draws, 0: as large as it is shown.
    int resolution = 0;
    // [Video] "Widescreen", the engine's own: a wider window shows more to the sides instead of black bars.
    bool widescreen = false;
    // [Video] "Gamma", the original's: see Renderer::gamma().
    float gamma = 1.866667f;
    // [Video] "Master Bumpmapping", the original's, off as shipped: see Renderer::bump_mapping().
    bool bump_mapping = false;
    bool skip_movies = true;
    // [Video] "Renderer", the engine's own: "auto" (Direct3D 9 where there is one), "d3d9" or "gdi".
    std::string renderer = "auto";
    // [Controls] "Menu Key", the engine's own: the F key (1 to 12) of the menu of internal_menu.h.
    int menu_key = 10;
    // [Video] "performance_display" and "performance_corner", as in every rebuild (anvil re/perf.h).
    std::string performance_display = "off", performance_corner = "top_right";
    // [Testing] "Cheats", the engine's own: that menu has the teleporter. Only the launcher switches it.
    bool cheats = false;
    // The key lines the file has, FIRE1_1 and so on; see key_bindings().
    IniValues keys;

    // The values of every `key=value` line of the text; what it lacks stays as it is, a later line wins.
    static Settings read(const std::string& text);
    static Settings read(const std::string& text, Settings from);
    // The files of a game folder: szOptions.ini, then `own` (a path, may be missing).
    static Settings load(const std::string& game, const std::string& own);
    // Every setting as lines of an ini file.
    std::string text() const;
    // Writes them to `own`; what else stands there (key bindings) stays.
    bool save(const std::string& own) const;
};

// szOptions.ini and `own` as one text, for Controls.
std::string options_text(const std::string& game, const std::string& own);

}  // namespace sz
