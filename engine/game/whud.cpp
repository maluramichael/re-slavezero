#include "game/whud.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

#include "assets/zip.h"
#include "gfx/canvas.h"

namespace sz {
namespace {

// As wHud.dll draws its numbers: green or red at three quarters, the ammunition half as big as the health.
constexpr float kAmmoScale = 0.5f, kHealthScale = 1.0f, kOpacity = 0.75f;
constexpr uint32_t kColor = 0x00FF00, kLow = 0xFF0000, kWhite = 0xFFFFFF;

void icon(Image& out, const Texture& texture, float x, float y, uint32_t color) {
    const float w = static_cast<float>(texture.width), h = static_cast<float>(texture.height);
    draw_texture(out, texture, 0, 0, w, h, x, y, w, h, color);
}

}  // namespace

Hud::Hud(const std::string& game) {
    ZipArchive textures(game + "/Data/textures.zip");
    ZipArchive tables(game + "/Data/dat.zip");
    glyphs_ = read_tex(textures.read("i_font_menu.tex"));
    health_ = read_tex(textures.read("i_hud_health.tex"));
    ammo_[kSlug] = read_tex(textures.read("i_hud_ammo_slugs.tex"));
    ammo_[kEnergy] = read_tex(textures.read("i_hud_ammo_plasma.tex"));
    ammo_[kMissile] = read_tex(textures.read("i_hud_ammo_rockets.tex"));
    sight_ = read_tex(textures.read("I_reticule_pip.tex"));
    font_ = read_font(read_file(game + "/Data/i_font_menu.txt"));

    Dat dat = read_dat(tables.read("SlaveZero.dat"));
    const auto read = [&](const std::string& key, int& value) {
        const std::string& text = dat["wHud"][key];
        if (text.empty()) throw std::runtime_error("SlaveZero.dat misses [wHud] " + key);
        value = std::atoi(text.c_str());
    };
    read("Health X", health_x_);
    read("Health Y", health_y_);
    read("Health Red Threshold", health_low_);
    const char* kNames[kAmmoKinds] = {"Slug", "Energy", "Missile"};
    // The thresholds of all three kinds are named after the slugs.
    const char* kLows[kAmmoKinds] = {"Slug Red Threshold", "Slug Energy Threshold", "Slug Missile Threshold"};
    for (int i = 0; i < kAmmoKinds; ++i) {
        read(std::string(kNames[i]) + " Ammo X", ammo_x_[i]);
        read(std::string(kNames[i]) + " Ammo Y", ammo_y_[i]);
        read(kLows[i], ammo_low_[i]);
    }
}

void Hud::draw(Image& out, const Arms& arms, bool target) const {
    out.width = 640;
    out.height = 480;
    out.pixels.assign(static_cast<size_t>(out.width) * out.height, kClear);
    // Places relative to the icon: the number right of it, the maximum behind that and a little lower.
    const auto number = [&](const std::string& text, int x, int y, float scale, bool low) {
        const float height = static_cast<float>(font_.height) * scale * 4 / 3;
        draw_text(out, glyphs_, font_, text, static_cast<float>(x), static_cast<float>(y) + height / 2, scale,
                  scale * 4 / 3, low ? kLow : kColor, kOpacity);
    };
    for (int i = 0; i < kAmmoKinds; ++i) {
        const int x = ammo_x_[i], y = ammo_y_[i];
        char value[16];
        std::snprintf(value, sizeof(value), "%3d", arms.ammo[i]);
        icon(out, ammo_[i], static_cast<float>(x), static_cast<float>(y), kWhite);
        number(value, x + 36, y + 5, kAmmoScale, arms.ammo[i] < ammo_low_[i]);
        number("/" + std::to_string(arms.ammo_max[i]), x + 75, y + 10, kAmmoScale, false);
    }
    const int health = static_cast<int>(std::ceil(arms.health));
    icon(out, health_, static_cast<float>(health_x_), static_cast<float>(health_y_), kWhite);
    number(std::to_string(health), health_x_ + 36, health_y_, kHealthScale, health < health_low_);
    icon(out, sight_, static_cast<float>(out.width - sight_.width) / 2,
         static_cast<float>(out.height - sight_.height) / 2, target ? kLow : kWhite);
}

}  // namespace sz
