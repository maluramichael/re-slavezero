#include "menu/internal_menu.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <stdexcept>
#include <utility>

#include "assets/menu_data.h"
#include "assets/zip.h"
#include "gfx/canvas.h"
#include "platform/keys.h"
#include "re/perf.h"

namespace sz {
namespace {

using re::menu::Entry;
using re::menu::Kind;
using re::menu::Nav;

constexpr re::menu::Style kStyle{{0, 0, Menu::kWidth, Menu::kHeight}, 500, 24, 16, 0};
constexpr float kTextX = 0.4f, kTextY = 0.4f * 4 / 3;
constexpr uint32_t kPanel = 0x180C1216;  // a little of the game shows through
constexpr int kF1 = 0x70;                // VK_F1

constexpr const char* kSections[] = {"A", "B", "C"};
constexpr const char* kKits[] = {"as carried", "as in a new game", "all, fully loaded"};
constexpr const char* kViews[] = {"0", "3"};  // "Fly Mode"
constexpr const char* kLines[] = {"0", "480", "600", "768", "960", "1200", "1440"};
static_assert(std::size(kLines) == std::size(kResolutions), "one name for each resolution");
constexpr const char* kDrawers[] = {"auto", "d3d9", "gdi"};
// ponytail: anvil's menu does not scroll, and more rows than these do not fit into 480 lines: the tab leaves out the
// first slots then, the menu of the mission lists them all.
constexpr size_t kMostSlotRows = 12;

// Kept as fractions, shown in percent.
bool in_percent(const std::string& key) {
    return key == "Music Volume" || key == "SFX Volume" || key == "Mouse Sensitivity" || key == "Gamma";
}

std::string label_of(std::string_view id) {
    static const std::map<std::string, std::string, std::less<>> kLabels = {
        {"0", "auto"},
        {"d3d9", "Direct3D 9"},
        {"gdi", "software"},
        {"menu_key", "Key of this menu (F1 to F12)"},
        {"skip_movies", "Skip movies"},
        {"modern", "Modern controls"},
        {"first_person", "First person view"},
        {"fullscreen", "Fullscreen"},
        {"resolution", "Resolution, lines"},
        {"widescreen", "Widescreen"},
        {"gamma", "Gamma, percent"},
        {"bump_mapping", "Bump mapping"},
        {"renderer", "Renderer"},
        {"performance_display", "Performance display"},
        {"performance_corner", "Corner of the display"},
        {"top_left", "top left"},
        {"top_right", "top right"},
        {"bottom_left", "bottom left"},
        {"bottom_right", "bottom right"},
        {"audio", "Sound"},
        {"music", "Music"},
        {"ambient", "Ambient sound"},
        {"music_volume", "Music volume, percent"},
        {"sfx_volume", "Effects volume, percent"},
        {"reverb", "Reverb (modern controls)"},
        {"invert_mouse", "Invert mouse"},
        {"mouse_speed", "Mouse speed, percent"},
        {"mission", "Mission"},
        {"section", "Section"},
        {"weapons", "Health and weapons"},
        {"go", "Go there"},
        {"quick_save", "Quick save"},
        {"quick_load", "Quick load"}};
    const auto found = kLabels.find(id);
    return found != kLabels.end() ? found->second : std::string(id);
}

}  // namespace

std::vector<MissionEntry> missions_of(const std::string& game) {
    std::map<int, MissionEntry> found;
    ZipArchive tables(game + "/Data/dat.zip");
    const Dat dat = read_dat(tables.read("SlaveZero.dat"));
    const auto names = dat.find("Mission Chunk Names");
    if (names == dat.end()) return {};
    for (const auto& [name, title] : names->second) {  // "M03_b", "Lab Attack B"
        std::string level = name;
        for (char& c : level) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (level.size() != 5 || level[0] != 'm' || level[3] != '_' || level[4] < 'a' || level[4] > 'c') continue;
        try {
            ZipArchive(game + "/Missions/" + level + ".zip");
        } catch (const std::runtime_error&) {
            continue;  // the table also names sections that were never made
        }
        MissionEntry& mission = found[std::atoi(level.c_str() + 1)];
        mission.number = std::atoi(level.c_str() + 1);
        mission.sections += level[4];
        mission.title = title.size() > 2 && title[title.size() - 2] == ' ' ? title.substr(0, title.size() - 2) : title;
    }
    std::vector<MissionEntry> out;
    for (auto& [number, mission] : found) {
        std::sort(mission.sections.begin(), mission.sections.end());
        out.push_back(std::move(mission));
    }
    return out;
}

InternalMenu::InternalMenu(Menu& host, const std::string& game)
    : host_(host), missions_(host.settings().cheats ? missions_of(game) : std::vector<MissionEntry>()), menu_({}, {}) {
    for (const MissionEntry& mission : missions_)
        names_.push_back(std::to_string(mission.number) + " " + mission.title);
    for (const std::string& name : names_) choices_.push_back(name.c_str());
    menu_ = build();
}

re::menu::Menu InternalMenu::build() {
    re::menu::Hooks hooks;
    hooks.label = [this](std::string_view id) { return label(id); };
    hooks.changed = [this](const char* id, int) {
        if (std::string_view(id) == "mission" || std::string_view(id) == "section")
            valid_section();
        else
            keep();
    };
    hooks.act = [this](const char* id) { act(id); };
    hooks.hint = [this](std::string_view id) { return hint(id); };
    re::menu::Menu menu(entries(), std::move(hooks));
    menu.set_developer(!missions_.empty());
    menu.set_enabled("quick_save", saves_ && saves_->can_save);
    menu.set_enabled("quick_load", saves_ && !saves_->quick.empty());
    return menu;
}

void InternalMenu::act(std::string_view id) {
    if (id == "go") {
        go_ = destination();
    } else {
        pick_ = id == "quick_save" ? Pick::Save : Pick::Load;
        slot_ = slot_of(id);
    }
    menu_.close();
}

std::string InternalMenu::label(std::string_view id) const {
    const int slot = slot_of(id);
    return saves_ && slot >= 0 ? saves_->slots[static_cast<size_t>(slot)] : host_.word(label_of(id));
}

std::string InternalMenu::hint(std::string_view id) const {
    if (id == "quick_load") return saves_ ? saves_->quick : std::string();
    const bool teleporter = id == "mission" || id == "section" || id == "weapons" || id == "go";
    return teleporter ? destination() : std::string();
}

int InternalMenu::slot_of(std::string_view id) const {
    const auto found = std::find(slot_ids_.begin(), slot_ids_.end(), id);
    return found == slot_ids_.end() ? -1 : static_cast<int>(found - slot_ids_.begin());
}

void InternalMenu::set_saves(std::optional<SavedTitles> saves) {
    // The rows are new ones: what was selected and chosen moves over, by name.
    const bool open = is_open();
    const std::string tab = menu_.tabs()[static_cast<size_t>(menu_.tab())];
    const std::string row = menu_.rows()[static_cast<size_t>(menu_.row())]->id;
    const int mission = menu_.value("mission"), section = menu_.value("section"), weapons = menu_.value("weapons");
    saves_ = std::move(saves);
    slot_ids_.clear();
    for (size_t i = 0; saves_ && i < saves_->slots.size(); ++i) slot_ids_.push_back("slot " + std::to_string(i + 1));
    menu_ = build();
    menu_.set("mission", mission);
    menu_.set("section", section);
    menu_.set("weapons", weapons);
    reload();
    const std::vector<std::string> tabs = menu_.tabs();
    const auto same_tab = std::find(tabs.begin(), tabs.end(), tab);
    menu_.select(same_tab == tabs.end() ? 0 : static_cast<int>(same_tab - tabs.begin()), 0);
    const std::vector<const Entry*> rows = menu_.rows();
    const auto same_row = std::find_if(rows.begin(), rows.end(), [&](const Entry* entry) { return entry->id == row; });
    if (same_row != rows.end()) menu_.select(menu_.tab(), static_cast<int>(same_row - rows.begin()));
    if (open) menu_.open();
}

std::vector<Entry> InternalMenu::entries() const {
    const auto toggle = [](const char* id, const char* tab, const char* section, const char* key) {
        return Entry{id, tab, Kind::Toggle, section, key};
    };
    const auto number = [](const char* id, const char* tab, const char* section, const char* key, int low, int high,
                           int step) { return Entry{id, tab, Kind::Number, section, key, low, low, high, step}; };
    std::vector<Entry> out = {
        toggle("skip_movies", "Game", "Video", "Skip Movies"),
        toggle("modern", "Game", "Controls", "Modern Controls"),
        {"first_person", "Game", Kind::Toggle, "Controls", "Fly Mode", 0, 0, 1, 1, kViews},
        number("menu_key", "Game", "Controls", "Menu Key", 1, 12, 1),
        toggle("fullscreen", "Picture", "Video", "Fullscreen"),
        {"resolution", "Picture", Kind::Choice, "Video", "Resolution", 0, 0, static_cast<int>(std::size(kLines)) - 1, 1,
         kLines},
        toggle("widescreen", "Picture", "Video", "Widescreen"),
        number("gamma", "Picture", "Video", "Gamma", 10, 2000, 10),
        toggle("bump_mapping", "Picture", "Video", "Master Bumpmapping"),
        {"renderer", "Picture", Kind::Choice, "Video", "Renderer", 0, 0, static_cast<int>(std::size(kDrawers)) - 1, 1,
         kDrawers},
        toggle("audio", "Sound", "Audio", "Audio On"),
        toggle("music", "Sound", "Audio", "Music On"),
        toggle("ambient", "Sound", "Audio", "Ambient On"),
        number("music_volume", "Sound", "Audio", "Music Volume", 0, 100, 5),
        number("sfx_volume", "Sound", "Audio", "SFX Volume", 0, 100, 5),
        toggle("reverb", "Sound", "Audio", "Reverb"),
        toggle("invert_mouse", "Controls", "Controls", "Invert Mouse"),
        number("mouse_speed", "Controls", "Controls", "Mouse Sensitivity", 25, 300, 25),
    };
    // Behind the other rows of the picture tab.
    const std::vector<Entry> display = re::perf::menu_entries("Picture", "Video");
    out.insert(std::find_if(out.begin(), out.end(), [](const Entry& e) { return std::string_view(e.tab) == "Sound"; }),
               display.begin(), display.end());
    append_saves(out);
    if (choices_.empty()) return out;
    const auto cheat = [&](const char* id, Kind kind, int max, const char* const* names) {
        Entry entry{id, "Teleporter", kind, nullptr, nullptr, 0, 0, max, 1, names};
        entry.developer = true;
        out.push_back(entry);
    };
    cheat("mission", Kind::Choice, static_cast<int>(choices_.size()) - 1, choices_.data());
    cheat("section", Kind::Choice, static_cast<int>(std::size(kSections)) - 1, kSections);
    cheat("weapons", Kind::Choice, static_cast<int>(std::size(kKits)) - 1, kKits);
    cheat("go", Kind::Action, 0, nullptr);
    return out;
}

void InternalMenu::append_saves(std::vector<Entry>& out) const {
    if (!saves_) return;
    out.push_back({"quick_save", "Saves", Kind::Action});
    out.push_back({"quick_load", "Saves", Kind::Action});
    const size_t left_out = slot_ids_.size() - std::min(slot_ids_.size(), kMostSlotRows);
    for (size_t i = left_out; i < slot_ids_.size(); ++i) out.push_back({slot_ids_[i].c_str(), "Saves", Kind::Action});
}

std::string InternalMenu::destination() const {
    if (missions_.empty()) return {};
    const MissionEntry& mission = missions_[static_cast<size_t>(menu_.value("mission"))];
    const std::string number = std::to_string(mission.number);
    return "m" + std::string(number.size() < 2 ? "0" : "") + number + "_" +
           static_cast<char>('a' + menu_.value("section"));
}

// Not every mission has three sections: past the last one comes the first.
void InternalMenu::valid_section() {
    const MissionEntry& mission = missions_[static_cast<size_t>(menu_.value("mission"))];
    if (mission.sections.find(static_cast<char>('a' + menu_.value("section"))) == std::string::npos)
        menu_.set("section", mission.sections.front() - 'a');
}

re::menu::Store InternalMenu::store() {
    values_ = ini_values(host_.settings().text());
    return {[this](const char*, const char* key) -> std::optional<std::string> {
                const std::string& value = values_[key];
                return in_percent(key) ? std::to_string(std::lround(std::atof(value.c_str()) * 100)) : value;
            },
            [this](const char*, const char* key, const std::string& value) {
                values_[key] = in_percent(key) ? std::to_string(std::atof(value.c_str()) / 100) : value;
            }};
}

// A changed setting counts at once.
void InternalMenu::keep() {
    const re::menu::Store settings = store();
    menu_.save(settings);
    std::string text;
    for (const auto& [key, value] : values_) text.append(key).append("=").append(value).append("\n");
    host_.change_settings(Settings::read(text, host_.settings()));
    menu_.load(settings);
}

void InternalMenu::reload() {
    menu_.load(store());
}

void InternalMenu::open() {
    reload();
    menu_.open();
}

bool InternalMenu::input(const Input& input) {
    if (input.kind == Input::Kind::KeyUp) {
        if (!input.key || input.key == held_) held_ = 0;
        return is_open();
    }
    const bool key = input.kind == Input::Kind::Key;
    if (key && held_ && input.key == held_) return true;
    const bool toggles = key && input.key == kF1 - 1 + host_.settings().menu_key;
    if (!is_open()) {
        if (!toggles) return false;
        held_ = input.key;
        open();
        return true;
    }
    if (toggles || (key && input.key == VK_ESCAPE)) {
        held_ = input.key;
        menu_.close();
        return true;
    }
    if (key) {
        static const std::map<int, Nav> kKeys = {
            {VK_UP, Nav::Up},         {VK_DOWN, Nav::Down},    {VK_LEFT, Nav::Left},   {VK_RIGHT, Nav::Right},
            {VK_PRIOR, Nav::PrevTab}, {VK_NEXT, Nav::NextTab}, {VK_TAB, Nav::NextTab}, {VK_RETURN, Nav::Activate}};
        const auto found = kKeys.find(input.key);
        if (found != kKeys.end()) menu_.nav(found->second);
        return true;
    }
    const bool moved = input.x != x_ || input.y != y_;
    x_ = input.x;
    y_ = input.y;
    const bool click = input.kind == Input::Kind::Click;
    if (!moved && !click) return true;
    const re::menu::Hit at = re::menu::hit(menu_.layout(canvas(nullptr), kStyle), x_, y_);
    if (at.area == re::menu::Hit::Area::Tab && click) menu_.select(at.index, 0);
    if (at.area == re::menu::Hit::Area::Row && menu_.select(menu_.tab(), at.index) && click) menu_.nav(Nav::Activate);
    return true;
}

re::menu::Canvas InternalMenu::canvas(Image* out) const {
    re::menu::Canvas canvas;
    canvas.text_width = [this](const std::string& text) {
        return static_cast<int>(std::ceil(host_.width(text, kTextX)));
    };
    if (!out) return canvas;
    const int beside = (out->width - Menu::kWidth) / 2;
    canvas.fill = [=](int x, int y, int w, int h, std::uint32_t) { fill_rect(*out, x + beside, y, w, h, kPanel); };
    canvas.text = [=](int x, int y, const std::string& text, std::uint32_t color) {
        host_.write(*out, text, static_cast<float>(x + beside), static_cast<float>(y) + kStyle.line / 2.0f, kTextX,
                    kTextY, color & 0xFFFFFF);
    };
    return canvas;
}

void InternalMenu::draw(Image& out) const {
    if (!is_open()) return;
    menu_.draw(canvas(&out), kStyle);
    host_.draw_pointer(out, x_, y_);
}

std::string InternalMenu::take_destination() {
    return std::exchange(go_, {});
}

Pick InternalMenu::take_pick() {
    return std::exchange(pick_, Pick::None);
}

std::string InternalMenu::selected() const {
    const std::vector<const Entry*> rows = menu_.rows();
    if (!is_open() || rows.empty()) return "closed";
    const Entry& entry = *rows[static_cast<size_t>(menu_.row())];
    const std::string shown = menu_.shown(entry);
    return std::string(entry.tab) + " " + entry.id + (shown.empty() ? "" : " " + shown);
}

}  // namespace sz
