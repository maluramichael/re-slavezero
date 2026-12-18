// The picture over a mission: health, ammunition and the sight. Places as in wHud.dll and its section of SlaveZero.dat.
#pragma once
#include <string>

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

private:
    Texture glyphs_, health_, ammo_[kAmmoKinds], sight_;
    Font font_;
    int health_x_ = 0, health_y_ = 0, ammo_x_[kAmmoKinds] = {}, ammo_y_[kAmmoKinds] = {};
    int health_low_ = 0, ammo_low_[kAmmoKinds] = {};
};

}  // namespace sz
