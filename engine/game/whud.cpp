#include "game/whud.h"

#include <cmath>
#include <cstdlib>
#include <stdexcept>

#include "assets/zip.h"
#include "gfx/canvas.h"

namespace sz {
namespace {

constexpr float kTextX = 0.625f, kTextY = 0.625f * 4 / 3;
constexpr uint32_t kColor = 0x33FF00, kLow = 0xFF0000, kWhite = 0xFFFFFF;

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
    const auto line = [&](const Texture& picture, int x, int y, int value, bool low) {
        const uint32_t color = low ? kLow : kColor;
        icon(out, picture, static_cast<float>(x), static_cast<float>(y), kWhite);
        draw_text(out, glyphs_, font_, std::to_string(value), static_cast<float>(x + picture.width + 6),
                  static_cast<float>(y) + static_cast<float>(picture.height) / 2, kTextX, kTextY, color);
    };
    // Weapons not carried show no ammunition.
    for (int i = 0; i < kAmmoKinds; ++i)
        if (i != kEnergy || arms.plasma)
            line(ammo_[i], ammo_x_[i], ammo_y_[i], arms.ammo[i], arms.ammo[i] < ammo_low_[i]);
    const int health = static_cast<int>(std::ceil(arms.health));
    line(health_, health_x_, health_y_, health, health < health_low_);
    icon(out, sight_, static_cast<float>(out.width - sight_.width) / 2,
         static_cast<float>(out.height - sight_.height) / 2, target ? kLow : kWhite);
}

}  // namespace sz
