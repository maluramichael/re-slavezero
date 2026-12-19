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

    // A 640x480 picture for Renderer::picture(). `target`: the sight rests on an enemy.
    void draw(Image& out, const Arms& arms, bool target) const;
    // On top of it: the message of a pickup, the health bar of a generator, the words to the player's death.
    void draw_events(Image& out, const Battle& battle);
    // The screen after the mission `level`, over the picture: darkened, with the words of zendtext.h.
    void draw_end(Image& out, const std::string& level, bool won) const;

private:
    // A line in the middle of the screen, `y` its middle.
    void line(Image& out, const std::string& text, float y, float scale, uint32_t color) const;
    std::string game_;
    std::map<std::string, std::string> texts_;  // the section English of strings.dat
    std::map<std::string, Texture> meters_;     // labels of health bars, loaded when first shown
    Texture bar_;
    Texture glyphs_, health_, ammo_[kAmmoKinds], sight_;
    Font font_;
    int health_x_ = 0, health_y_ = 0, ammo_x_[kAmmoKinds] = {}, ammo_y_[kAmmoKinds] = {};
    int health_low_ = 0, ammo_low_[kAmmoKinds] = {};
};

}  // namespace sz
