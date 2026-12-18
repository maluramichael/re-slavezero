// Sizes and places were measured on pictures of the original (tools/oracle.py), docs/exploration.md.
#include "menu/menu.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <stdexcept>

#include "assets/level.h"
#include "assets/zip.h"
#include "gfx/canvas.h"

namespace sz {
namespace {

// The camera looks along +x at 90 degrees: 32 pixels per unit at the distance of the entries.
constexpr float kPixelsPerUnit = 32.0f;
constexpr float kMiddleX = Menu::kWidth / 2.0f, kMiddleY = Menu::kHeight / 2.0f;
// Screen pixels per texel of an entry.
constexpr float kEntryX = 0.625f, kEntryY = 0.625f * 4 / 3;
constexpr float kHelpX = 0.35f, kHelpY = 0.35f * 4 / 3, kHelpLeft = 20, kHelpMiddle = 440 + 25 * kHelpY / 2;
// The quit question has its own, larger letters.
constexpr float kDialogX = 0.7f, kDialogY = 0.7f * 4 / 3, kQuestionMiddle = 175, kAnswerMiddle = 261.25f;
constexpr float kCursorX = 1, kCursorY = 4.0f / 3;
constexpr uint32_t kHelpColor = 0x33FF00, kQuestionColor = 0xFF0000, kImageColor = 0xFFFFFF;
constexpr float kPlain[3] = {0.0f, 0.25f, 0.0f}, kSelected[3] = {0.2f, 0.9f, 0.0f};
constexpr int kPanelX = 145, kPanelY = 110, kPanelWidth = 350, kPanelHeight = 200;

std::vector<uint8_t> entry_of(ZipArchive& archive, const std::string& name) {
    for (const ZipEntry& entry : archive.entries())
        if (entry.name == name) return archive.read(entry);
    throw std::runtime_error("missing in the game data: " + name);
}

std::vector<uint8_t> loose_file(const std::string& path) {
    FILE* file = nullptr;
    if (fopen_s(&file, path.c_str(), "rb") != 0 || !file) throw std::runtime_error("cannot open " + path);
    std::vector<uint8_t> out;
    uint8_t block[4096];
    for (size_t got; (got = std::fread(block, 1, sizeof(block), file)) > 0;) out.insert(out.end(), block, block + got);
    std::fclose(file);
    return out;
}

uint32_t mix(float glow) {
    uint32_t color = 0;
    for (int c = 0; c < 3; ++c)
        color =
            color << 8 | static_cast<uint32_t>(std::lround((kPlain[c] + (kSelected[c] - kPlain[c]) * glow) * 255.0f));
    return color;
}

}  // namespace

const char* screen_name(Screen screen) {
    constexpr const char* kNames[] = {"main", "difficulty", "options", "confirm", "mission"};
    return kNames[static_cast<int>(screen)];
}

Menu::Menu(const std::string& game) {
    ZipArchive textures(game + "/Data/textures.zip");
    ZipArchive tables(game + "/Data/dat.zip");
    ZipArchive startup(game + "/Missions/m00_startup.zip");
    glyphs_ = read_tex(entry_of(textures, "i_font_menu.tex"));
    logo_ = read_tex(entry_of(textures, "i_logo_infogrames_small.tex"));
    legal_ = read_tex(entry_of(textures, "i_legal.tex"));
    panel_ = read_tex(entry_of(textures, "i_menu_dialogback.tex"));
    font_ = read_font(loose_file(game + "/Data/i_font_menu.txt"));
    const std::map<std::string, std::string> texts = read_dat(entry_of(tables, "strings.dat"))["English"];
    const Region region = read_region(entry_of(startup, "r_startupMenuIncludeRegion.reg"));
    const auto place = [&](const std::string& object) {
        for (const Instance& instance : region.instances)
            if (instance.name == object)
                return Vec3{instance.matrix.m[12], instance.matrix.m[13], instance.matrix.m[14]};
        throw std::runtime_error("missing menu object: " + object);
    };
    const Vec3 eye = place("menu_origin");

    const auto text = [&](const std::string& key) {
        const auto found = texts.find(key);
        if (found == texts.end()) throw std::runtime_error("missing text: " + key);
        return found->second;
    };
    const auto make = [&](const char* object, const char* label) {
        const Vec3 at = place(object);
        Entry entry;
        entry.label = label;
        entry.text = text(std::string("MENU_TEXT_") + label);
        entry.help = text(std::string("MENU_HELP_TEXT_") + label);
        entry.x = kMiddleX - (at.y - eye.y) * kPixelsPerUnit;
        entry.y = kMiddleY - (at.z - eye.z) * kPixelsPerUnit;
        return entry;
    };
    main_ = {make("main_new_game", "New Game"), make("main_load_game", "Load Game"),
             make("main_multiplayer", "Multiplayer"), make("main_options", "Options"), make("main_quit_game", "Quit")};
    difficulty_ = {make("new_game_easy", "Easy"), make("new_game_medium", "Medium"), make("new_game_hard", "Hard"),
                   make("new_game_back", "Back")};
    options_ = {make("options_audio", "Audio"), make("options_video", "Video"), make("options_controls", "Controls"),
                make("options_back", "Back")};
    // The quit question is flat: two answers under a red line on a panel.
    question_ = text("MENU_TEXT_ARE_YOU_SURE");
    for (const auto& [label, x] : {std::pair<const char*, float>{"YES", 281.5f}, {"NO", 350.75f}}) {
        Entry entry;
        entry.label = label;
        entry.text = text(std::string("MENU_TEXT_") + label);
        entry.x = x;
        entry.y = kAnswerMiddle;
        confirm_.push_back(entry);
    }
    show(Screen::Main);
    settle();
}

std::vector<Menu::Entry>& Menu::entries() {
    return const_cast<std::vector<Entry>&>(static_cast<const Menu*>(this)->entries());
}

const std::vector<Menu::Entry>& Menu::entries() const {
    static const std::vector<Entry> none;
    switch (screen_) {
        case Screen::Main:
            return main_;
        case Screen::Difficulty:
            return difficulty_;
        case Screen::Options:
            return options_;
        case Screen::Confirm:
            return confirm_;
        default:
            return none;
    }
}

const std::string& Menu::selected_label() const {
    static const std::string none;
    return entries().empty() ? none : entries()[selected_].label;
}

void Menu::show(Screen screen) {
    screen_ = screen;
    selected_ = screen == Screen::Confirm ? 1 : 0;  // the question starts on "no"
    for (Entry& entry : entries()) entry.glow = 0;
    if (screen == Screen::Confirm)
        for (Entry& entry : main_) entry.glow = 0;
}

float Menu::width(const std::string& text, float scale) const {
    int texels = 0;
    for (const char c : text) texels += c == ' ' ? font_.space : font_.glyphs[static_cast<uint8_t>(c)].width;
    return static_cast<float>(texels) * scale;
}

int Menu::hit(int x, int y) const {
    const auto& list = entries();
    const bool question = screen_ == Screen::Confirm;
    for (size_t i = 0; i < list.size(); ++i) {
        const float half_width = width(list[i].text, question ? kDialogX : kEntryX) / 2;
        const float half_height = static_cast<float>(font_.height) * (question ? kDialogY : kEntryY) / 2;
        if (std::fabs(static_cast<float>(x) - list[i].x) <= half_width &&
            std::fabs(static_cast<float>(y) - list[i].y) <= half_height)
            return static_cast<int>(i);
    }
    return -1;
}

void Menu::move(int x, int y) {
    mouse_x_ = x;
    mouse_y_ = y;
    const int at = hit(x, y);
    if (at >= 0) selected_ = at;
}

void Menu::click(int x, int y) {
    move(x, y);
    if (hit(x, y) >= 0) activate();
}

void Menu::activate() {
    const std::string label = selected_label();
    switch (screen_) {
        case Screen::Main:
            // Load Game and Multiplayer have nothing behind them yet.
            if (label == "New Game") show(Screen::Difficulty);
            if (label == "Options") show(Screen::Options);
            if (label == "Quit") show(Screen::Confirm);
            break;
        case Screen::Difficulty:
            show(label == "Back" ? Screen::Main : Screen::Mission);
            break;
        case Screen::Options:
            if (label == "Back") show(Screen::Main);
            break;
        case Screen::Confirm:
            if (label == "YES")
                quit_ = true;
            else
                show(Screen::Main);
            break;
        case Screen::Mission:
            break;
    }
}

void Menu::back() {
    if (screen_ != Screen::Main) show(Screen::Main);
}

void Menu::step() {
    auto& list = entries();
    for (size_t i = 0; i < list.size(); ++i) {
        const float target = static_cast<int>(i) == selected_ ? 1.0f : 0.0f;
        list[i].glow += (target - list[i].glow) / 3;  // as the original: a third of the way per frame
    }
}

void Menu::settle() {
    auto& list = entries();
    for (size_t i = 0; i < list.size(); ++i) list[i].glow = static_cast<int>(i) == selected_ ? 1.0f : 0.0f;
}

void Menu::write(Image& out, const std::string& text, float x, float y, float sx, float sy, uint32_t color) const {
    const float height = static_cast<float>(font_.height);
    for (const char c : text) {
        const Glyph& glyph = font_.glyphs[static_cast<uint8_t>(c)];
        const float wide = static_cast<float>(c == ' ' ? font_.space : glyph.width);
        if (c != ' ' && glyph.width > 0)
            draw_texture(out, glyphs_, static_cast<float>(glyph.x), static_cast<float>(glyph.y), wide, height, x,
                         y - height * sy / 2, wide * sx, height * sy, color);
        x += wide * sx;
    }
}

void Menu::render(Image& out, bool cursor, uint32_t background) const {
    out.width = kWidth;
    out.height = kHeight;
    out.pixels.assign(static_cast<size_t>(kWidth) * kHeight, screen_ == Screen::Mission ? 0 : background);
    if (screen_ == Screen::Mission) return;  // the missions come later

    const auto row = [&](const Entry& entry, float sx, float sy) {
        write(out, entry.text, entry.x - width(entry.text, sx) / 2, entry.y, sx, sy, mix(entry.glow));
    };
    draw_texture(out, logo_, 0, 0, static_cast<float>(logo_.width), static_cast<float>(logo_.height), 541.5f, 383.4f,
                 88.5f, 68.5f, kImageColor);
    draw_texture(out, legal_, 0, 0, static_cast<float>(legal_.width), static_cast<float>(legal_.height), 388.25f,
                 447.9f, 245.2f, 29.8f, kImageColor);
    for (const Entry& entry : screen_ == Screen::Confirm ? main_ : entries()) row(entry, kEntryX, kEntryY);
    if (screen_ == Screen::Confirm) {
        fill_rect(out, kPanelX, kPanelY, kPanelWidth, kPanelHeight, panel_.pixels.front() & 0xFFFFFF);
        write(out, question_, kMiddleX - width(question_, kDialogX) / 2, kQuestionMiddle, kDialogX, kDialogY,
              kQuestionColor);
        for (const Entry& entry : confirm_) row(entry, kDialogX, kDialogY);
    } else {
        write(out, entries()[selected_].help, kHelpLeft, kHelpMiddle, kHelpX, kHelpY, kHelpColor);
    }
    if (!cursor) return;
    const Glyph& hand = font_.glyphs[static_cast<uint8_t>('^')];
    draw_texture(out, glyphs_, static_cast<float>(hand.x), static_cast<float>(hand.y), static_cast<float>(hand.width),
                 static_cast<float>(font_.height), static_cast<float>(mouse_x_), static_cast<float>(mouse_y_),
                 static_cast<float>(hand.width) * kCursorX, static_cast<float>(font_.height) * kCursorY, 0x33FF00);
}

}  // namespace sz
