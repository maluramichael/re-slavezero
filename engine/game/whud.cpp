#include "game/whud.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <stdexcept>

#include "assets/language.h"
#include "assets/zip.h"
#include "game/zendtext.h"
#include "gfx/canvas.h"
#include "platform/system.h"

namespace sz {
namespace {

// As wHud.dll draws its numbers: green or red at three quarters, the ammunition half as big as the health.
constexpr float kAmmoScale = 0.5f, kHealthScale = 1.0f, kOpacity = 0.75f;
constexpr uint32_t kColor = 0x00FF00, kLow = 0xFF0000, kWhite = 0xFFFFFF, kHalf = 0xFFFF00;
constexpr uint32_t kFullBar = 0x00FFFF;  // of a boss: cyan above two thirds (slavezero.exe 0x00409970)
// Where the picture of a camera scene stands, in rows of 480: taken from recordings of the original.
constexpr int kBarTop = 96, kBarBottom = 409;
// The text of the prologue, as wHud.dll draws it; its scroll is twice what the file says (recordings).
constexpr uint32_t kPrologueColor = 0x33FF00;
constexpr float kScrollDoubled = 2;

void icon(Image& out, const Texture& texture, float x, float y, uint32_t color) {
    const float w = static_cast<float>(texture.width), h = static_cast<float>(texture.height);
    draw_texture(out, texture, 0, 0, w, h, x, y, w, h, color);
}

}  // namespace

Hud::Hud(const std::string& game, Difficulty difficulty) : game_(game) {
    ZipArchive textures(game + "/Data/textures.zip");
    ZipArchive tables(game + "/Data/dat.zip");
    glyphs_ = read_tex(textures.read("i_font_menu.tex"));
    health_ = read_tex(textures.read("i_hud_health.tex"));
    ammo_[kSlug] = read_tex(textures.read("i_hud_ammo_slugs.tex"));
    ammo_[kEnergy] = read_tex(textures.read("i_hud_ammo_plasma.tex"));
    ammo_[kMissile] = read_tex(textures.read("i_hud_ammo_rockets.tex"));
    sight_ = read_tex(textures.read("I_reticule_pip.tex"));
    font_ = read_font(read_file(game + "/Data/i_font_menu.txt"));
    bar_ = read_tex(textures.read("i_hud_bosshealth.tex"));
    texts_ = game_texts(game);

    Dat dat = read_dat(tables.read(values_file(difficulty)));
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

    prologue_ = load_scroll(prologue_file(game));
    credits_ = load_scroll(credits_file(game));
}

// "#scrollspeed v", "#fontscale v", "#blanks n" (lines left empty), other "#" say nothing; empty lines are not.
// ponytail: the "#trigger" of a line is not sent; in the shipped files the director ends the scene itself.
Hud::Scroll Hud::load_scroll(const std::string& path) const {
    Scroll out;
    std::ifstream file(stream_name(path));
    float scale = 1, down = 0;  // in heights of the screen, from the first line
    for (std::string text; std::getline(file, text);) {
        while (!text.empty() && (text.back() == '\r' || text.back() == ' ')) text.pop_back();
        std::istringstream in(text);
        std::string word;
        in >> word;
        const float height = static_cast<float>(font_.height) / 480 * scale * 1.4f;
        if (word == "#scrollspeed") {
            in >> out.speed;
        } else if (word == "#fontscale") {
            in >> scale;
        } else if (word == "#blanks") {
            int blanks = 0;
            in >> blanks;
            down += static_cast<float>(blanks) * height;
        } else if (!text.empty() && text[0] != '#') {
            out.lines.push_back({text, 0.75f + static_cast<float>(font_.height) / 480 * scale + down, scale});
            down += height;
        }
    }
    return out;
}

void Hud::draw(Image& out, const Arms& arms, bool target, int width) const {
    out.width = width;
    out.height = 480;
    out.pixels.assign(static_cast<size_t>(out.width) * out.height, kClear);
    // Places relative to the icon: the number right of it, the maximum behind that and a little lower.
    const auto number = [&](const std::string& text, int x, int y, float scale, bool low) {
        const float height = static_cast<float>(font_.height) * scale * 4 / 3;
        draw_text(out, glyphs_, font_, text, static_cast<float>(x), static_cast<float>(y) + height / 2, scale,
                  scale * 4 / 3, low ? kLow : kColor, kOpacity);
    };
    const auto anchored = [&](int x) { return x < 320 ? x : x + width - 640; };
    for (int i = 0; i < kAmmoKinds; ++i) {
        const int x = anchored(ammo_x_[i]), y = ammo_y_[i];
        char value[16];
        std::snprintf(value, sizeof(value), "%3d", arms.ammo[i]);
        icon(out, ammo_[i], static_cast<float>(x), static_cast<float>(y), kWhite);
        number(value, x + 36, y + 5, kAmmoScale, arms.ammo[i] < ammo_low_[i]);
        number("/" + std::to_string(arms.ammo_max[i]), x + 75, y + 10, kAmmoScale, false);
    }
    const int health = static_cast<int>(std::ceil(arms.health));
    const int left = anchored(health_x_);
    icon(out, health_, static_cast<float>(left), static_cast<float>(health_y_), kWhite);
    number(std::to_string(health), left + 36, health_y_, kHealthScale, health < health_low_);
    icon(out, sight_, static_cast<float>(out.width - sight_.width) / 2,
         static_cast<float>(out.height - sight_.height) / 2, target ? kLow : kWhite);
}

void Hud::draw_caption(Image& out, const std::string& text) const {
    constexpr float kScale = 0.45f, kMargin = 10;
    float width = 0;
    for (const char c : text)
        width += static_cast<float>(c == ' ' ? font_.space : font_.glyphs[static_cast<uint8_t>(c)].width);
    width *= kScale;
    const float height = static_cast<float>(font_.height) * kScale * 4 / 3;
    draw_text(out, glyphs_, font_, text, static_cast<float>(out.width) - kMargin - width, kMargin + height / 2, kScale,
              kScale * 4 / 3, kWhite);
}

void Hud::line(Image& out, const std::string& text, float y, float scale, uint32_t color) const {
    float width = 0;
    for (const char c : text)
        width += static_cast<float>(c == ' ' ? font_.space : font_.glyphs[static_cast<uint8_t>(c)].width);
    // Some lines of the other languages are longer than the screen is wide.
    scale = std::min(scale, static_cast<float>(out.width - 20) / std::max(1.0f, width));
    width *= scale;
    draw_text(out, glyphs_, font_, text, (static_cast<float>(out.width) - width) / 2, y, scale, scale * 4 / 3, color);
}

// Where the message and the words to the death stand is taken by eye: the original draws them from its program.
void Hud::draw_events(Image& out, const Battle& battle) {
    const auto message = texts_.find(battle.message());
    if (message != texts_.end()) line(out, message->second, 120, 0.5f, kColor);
    const auto bar = [&](const HealthMeter& meter) {
        auto label = meters_.find(meter.texture);
        if (label == meters_.end()) {
            ZipArchive textures(game_ + "/Data/textures.zip");
            label = meters_.emplace(meter.texture, read_tex(textures.read(meter.texture + ".tex"))).first;
        }
        // Places as in slavezero.exe 0x00409970. A hit doubles the label and dyes it red, then both wear off. It grows
        // about its middle, but the original's blit stretches heights by 4/3 (d3d.dll hwAPI_BlitPoly) and leaves the
        // upper edge, so more of it goes down than up.
        const float hurt = meter.hurt / HealthMeter::kHurtTicks, scale = 1 + hurt;
        const float wide = static_cast<float>(label->second.width), high = static_cast<float>(label->second.height);
        const uint32_t pale = static_cast<uint32_t>(std::lround(255 * (1 - hurt)));
        const float opacity = meter.bright > 0 ? 1 : 0.5f;
        draw_texture(out, label->second, 0, 0, wide, high, 10 - wide * hurt / 2, meter.top - high * hurt * 0.375f,
                     wide * scale, high * scale, 0xFF0000 | pale << 8 | pale, opacity);
        draw_texture(out, bar_, 0, 0, static_cast<float>(bar_.width), static_cast<float>(bar_.height), 45, 26,
                     static_cast<float>(out.width) * meter.width * meter.share, 32.0f / 3,
                     meter.share < 0.333f   ? kLow
                     : meter.share < 0.667f ? kHalf
                                            : kFullBar,
                     opacity);
    };
    for (const Prop& prop : battle.props())
        if (prop.meter.shown && !prop.gone) bar(prop.meter);
    for (const Enemy& enemy : battle.enemies())
        if (enemy.meter.shown && enemy.there()) bar(enemy.meter);
    for (const Train& train : battle.trains())
        if (train.meter.shown && !train.gone) bar(train.meter);
    for (const Base& base : battle.bases())
        if (base.meter.shown) bar(base.meter);
    if (!battle.dead()) return;
    const char* kLines[] = {"Player Death Line1", "Player Death Line2", "Player Death Line3"};
    for (int i = 0; i < 3; ++i)
        line(out, texts_[kLines[i]], 190.0f + static_cast<float>(i) * 40, i ? 0.6f : 1.2f, i ? kWhite : kLow);
}

void Hud::draw_scene(Image& out, float seconds, int width, bool credits) const {
    out.width = width;
    out.height = 480;
    out.pixels.assign(static_cast<size_t>(out.width) * out.height, kClear);
    fill_rect(out, 0, 0, out.width, kBarTop, 0);
    fill_rect(out, 0, kBarBottom, out.width, out.height - kBarBottom, 0);
    if (seconds < 0) return;
    const Scroll& scroll = credits ? credits_ : prologue_;
    // Only the recordings of the prologue show twice the speed of its file.
    const float gone = seconds * scroll.speed * (credits ? 1 : kScrollDoubled);
    for (const Line& each : scroll.lines) {
        const float height = static_cast<float>(font_.height) / 480 * each.scale;
        const float top = each.top - gone;
        if (top >= 0.97f || top < -height / 2) continue;
        // Comes up out of the dark below and goes back into it above.
        const float near = top < 0.53f ? (top - 0.05f) * 2.0833f : 1 - (top - 0.53f) * 2.2727f;
        const float opacity = std::pow(std::clamp(near, 0.0f, 1.0f), 4.0f);
        float length = 0;
        for (const char c : each.text)
            length += static_cast<float>(c == ' ' ? font_.space : font_.glyphs[static_cast<uint8_t>(c)].width);
        // Some lines are longer than the screen is wide.
        const float scale = std::min(each.scale, static_cast<float>(out.width - 20) / std::max(1.0f, length));
        draw_text(out, glyphs_, font_, each.text, (static_cast<float>(out.width) - length * scale) / 2,
                  (top + height * 2 / 3) * static_cast<float>(out.height), scale, scale * 4 / 3, kPrologueColor,
                  opacity);
    }
}

void Hud::draw_end(Image& out, const std::string& level, bool won, int width) const {
    out.width = width;
    out.height = 480;
    out.pixels.assign(static_cast<size_t>(out.width) * out.height, 0x60000000);
    float y = 120;
    int i = 0;
    for (const std::string& text : end_text(texts_, level, won)) {
        line(out, text, y, i < 2 ? 1.0f : 0.5f, i < 2 ? (won ? kColor : kLow) : kWhite);
        y += i++ < 2 ? 40.0f : 24.0f;
    }
}

}  // namespace sz
