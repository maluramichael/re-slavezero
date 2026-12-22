// What the options menu changes. The original keeps these in szOptions.ini; the engine leaves that file alone and
// writes its own, slavezero.ini, which is read after it and wins (same key names, plus the engine's own).
#pragma once
#include <string>

namespace sz {

struct Settings {
    // [Audio]
    bool audio = true, music = true, ambient = true;
    float music_volume = 1, sfx_volume = 1;
    // [Controls]: "Mouse Sensitivity", "Invert Mouse", "Fly Mode" (3 looks out of the head); `modern` is the engine's
    // own: space jumps, V changes the view, F5 and F9 save and load, the mouse looking up looks up.
    float mouse_speed = 1;
    bool invert_mouse = false, first_person = false, modern = true;
    // [Video], the engine's own: a borderless window over the whole screen.
    bool fullscreen = false;
    // [Video] "Resolution", the engine's own: the lines of the 4:3 frame the game draws, 0: as large as it is shown.
    int resolution = 0;
    // [Video] "Gamma", the original's: see Renderer::gamma(). The options menu has no slider for it yet.
    float gamma = 1.866667f;
    bool skip_movies = true;

    // The values of every `key=value` line of the text; what it lacks stays as it is, a later line wins.
    static Settings read(const std::string& text);
    static Settings read(const std::string& text, Settings from);
    // The files of a game folder: szOptions.ini, then `own` (a path, may be missing).
    static Settings load(const std::string& game, const std::string& own);
    // The text for `own`.
    std::string text() const;
    bool save(const std::string& own) const;
};

// szOptions.ini and `own` as one text, for Controls.
std::string options_text(const std::string& game, const std::string& own);

}  // namespace sz
