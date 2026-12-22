// The picture over a mission: health, ammunition and the sight. Places as in wHud.dll and its section of SlaveZero.dat.
#pragma once
#include <map>
#include <string>
#include <vector>

#include "assets/menu_data.h"
#include "game/battle.h"
#include "gfx/renderer.h"

namespace sz {

class Hud {
public:
    // `game` is the folder holding Data. Throws std::runtime_error.
    explicit Hud(const std::string& game);

    // A picture 480 high for Renderer::picture(), `width` wide: 640, or more in widescreen (wide_width()). What the
    // original puts left or right stays at that edge. `target`: the sight rests on an enemy.
    void draw(Image& out, const Arms& arms, bool target, int width = 640) const;
    // On top of it: the message of a pickup, the health bar of a generator, the words to the player's death.
    void draw_events(Image& out, const Battle& battle);
    // The picture over a camera scene: black bars above and below, and the text of prologue.txt `prologue` seconds into
    // its scroll (below 0: none).
    void draw_scene(Image& out, float prologue, int width = 640) const;
    // The screen after the mission `level`, over the picture: darkened, with the words of zendtext.h.
    void draw_end(Image& out, const std::string& level, bool won, int width = 640) const;

private:
    // A line in the middle of the screen, `y` its middle.
    void line(Image& out, const std::string& text, float y, float scale, uint32_t color) const;
    std::string game_;
    std::map<std::string, std::string> texts_;  // the section English of strings.dat
    std::map<std::string, Texture> meters_;     // labels of health bars, loaded when first shown
    Texture bar_;
    Texture glyphs_, health_, ammo_[kAmmoKinds], sight_;
    Font font_;
    struct Line {
        std::string text;
        float top;  // where it starts, in heights of the screen
    };
    std::vector<Line> prologue_;
    float scroll_ = 0.125f, prologue_scale_ = 1;  // as wHud.dll has them if the file does not say
    int health_x_ = 0, health_y_ = 0, ammo_x_[kAmmoKinds] = {}, ammo_y_[kAmmoKinds] = {};
    int health_low_ = 0, ammo_low_[kAmmoKinds] = {};
};

}  // namespace sz
