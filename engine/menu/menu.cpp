// Sizes and places were measured on pictures of the original (tools/oracle.py), docs/exploration.md.
#include "menu/menu.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <stdexcept>

#include "assets/language.h"
#include "assets/level.h"
#include "assets/zip.h"
#include "game/controls.h"
#include "gfx/canvas.h"
#include "platform/keys.h"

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
// The list of saved games: its box, the letters and the rows, of which the first stands at kRowMiddle.
constexpr int kListX = 283, kListY = 57, kListWidth = 346, kListHeight = 304, kRows = 13;
constexpr float kRowLeft = 297.8f, kRowMiddle = 67.2f, kRowPitch = 25 * 0.7f * 4 / 3;
constexpr float kRowX = 0.4375f, kRowY = 0.4375f * 4 / 3;
constexpr uint32_t kRowColor = 0x303054, kRowSelected = 0x008F00, kRowSelectedIdle = 0x004000;
constexpr uint32_t kDisabledColor = 0x3C0000, kHeadColor = 0x0C1E0C;
// The pages of the options (the engine's own layout): the names stand left of x = kPageLabel, the values right of
// kPageValue, a slider is a bar of kBarWidth pixels with its number after it.
constexpr float kPageTop = 150, kPagePitch = 38, kPageLabel = 300, kPageValue = 322, kPageReach = 230;
constexpr int kBarWidth = 120, kBarHeight = 10;
// The keys page has a row for every action, closer together.
constexpr float kKeysTop = 62, kKeysPitch = 22;
constexpr const char* kRenderers[] = {"auto", "d3d9", "gdi"};
constexpr const char* kRendererNames[] = {"auto", "direct3d 9", "software"};
constexpr uint32_t kBarEmpty = 0x0C1E0C, kBarFull = 0x2E8A00;
// How far the frozen mission shows through its menu, of 255.
constexpr uint32_t kPauseShows = 64;

uint32_t mix(float glow) {
    uint32_t color = 0;
    for (int c = 0; c < 3; ++c)
        color =
            color << 8 | static_cast<uint32_t>(std::lround((kPlain[c] + (kSelected[c] - kPlain[c]) * glow) * 255.0f));
    return color;
}

}  // namespace

const char* screen_name(Screen screen) {
    constexpr const char* kNames[] = {"main",      "difficulty", "options", "confirm", "mission",  "pause",
                                      "save list", "load list",  "audio",   "video",   "controls", "keys"};
    return kNames[static_cast<int>(screen)];
}

Menu::Menu(const std::string& game) {
    ZipArchive textures(game + "/Data/textures.zip");
    ZipArchive tables(game + "/Data/dat.zip");
    ZipArchive startup(game + "/Missions/m00_startup.zip");
    glyphs_ = read_tex(textures.read("i_font_menu.tex"));
    // The publisher's logo and legal line: not every edition has them (GitHub #1). An empty picture draws nothing.
    const auto branding = [&](const char* name) {
        const ZipEntry* entry = textures.find(name);
        return entry ? read_tex(textures.read(*entry)) : Texture{};
    };
    logo_ = branding("i_logo_infogrames_small.tex");
    legal_ = branding("i_legal.tex");
    panel_ = read_tex(textures.read("i_menu_dialogback.tex"));
    font_ = read_font(read_file(game + "/Data/i_font_menu.txt"));
    language_ = language_of(game);
    const std::map<std::string, std::string> texts = game_texts(game);
    // The objects of the menu of a mission, the lists among them, are the same in every mission.
    ZipArchive mission(game + "/Missions/m01_a.zip");
    const Region start_region = read_region(startup.read("r_startupMenuIncludeRegion.reg"));
    const Region game_region = read_region(mission.read("r_gameMenuIncludeRegion.reg"));
    const auto place_in = [](const Region& region, const std::string& object) {
        for (const Instance& instance : region.instances)
            if (instance.name == object)
                return Vec3{instance.matrix.m[12], instance.matrix.m[13], instance.matrix.m[14]};
        throw std::runtime_error("missing menu object: " + object);
    };

    const auto text = [&](const std::string& key) {
        const auto found = texts.find(key);
        if (found == texts.end()) throw std::runtime_error("missing text: " + key);
        return found->second;
    };
    const auto make_in = [&](const Region& region, const char* object, const char* label, const char* help = nullptr) {
        const Vec3 eye = place_in(region, "menu_origin"), at = place_in(region, object);
        Entry entry;
        entry.label = label;
        entry.text = text(std::string("MENU_TEXT_") + label);
        entry.help = text(std::string("MENU_HELP_TEXT_") + (help ? help : label));
        entry.x = kMiddleX - (at.y - eye.y) * kPixelsPerUnit;
        entry.y = kMiddleY - (at.z - eye.z) * kPixelsPerUnit;
        return entry;
    };
    const auto make = [&](const char* object, const char* label) { return make_in(start_region, object, label); };
    const auto in_game = [&](const char* object, const char* label, const char* help = nullptr) {
        return make_in(game_region, object, label, help);
    };
    main_ = {make("main_new_game", "New Game"), make("main_load_game", "Load Game"),
             make("main_multiplayer", "Multiplayer"), make("main_options", "Options"), make("main_quit_game", "Quit")};
    difficulty_ = {make("new_game_easy", "Easy"), make("new_game_medium", "Medium"), make("new_game_hard", "Hard"),
                   make("new_game_back", "Back")};
    options_ = {make("options_audio", "Audio"), make("options_video", "Video"), make("options_controls", "Controls"),
                make("options_back", "Back")};
    // The pages of the options: what the original's strings have, and what is new in this engine.
    const auto help_of = [&](const std::string& label) {
        const auto found = texts.find("MENU_HELP_TEXT_" + label);
        return found != texts.end() ? found->second : text("MENU_HELP_TEXT_" + lower(label));
    };
    struct Row {
        const char* label;
        const char* text;  // nullptr: the original's
        const char* help;
        Kind kind;
        float low, high, step;
        bool percent;
    };
    const auto page = [&](std::vector<Entry>& into, const std::vector<Row>& rows, float y = kPageTop,
                          float pitch = kPagePitch) {
        for (const Row& row : rows) {
            Entry entry;
            entry.label = row.label;
            entry.text = row.text ? word(row.text) : text(std::string("MENU_TEXT_") + row.label);
            entry.help = row.help ? word(row.help) : help_of(row.label);
            entry.x = kPageLabel;
            entry.y = y;
            entry.right = true;
            entry.reach = kPageReach;
            entry.kind = row.kind;
            entry.low = row.low;
            entry.high = row.high;
            entry.step = row.step;
            entry.percent = row.percent;
            into.push_back(entry);
            y += pitch;
        }
        into.push_back(options_.back());  // Back stands where it does on the page before
    };
    constexpr Kind kSwitch = Kind::Toggle, kSlide = Kind::Slider;
    page(audio_,
         {{"Audio Enable", nullptr, nullptr, kSwitch, 0, 1, 1, true},
          {"Music", "music", "play the music", kSwitch, 0, 1, 1, true},
          {"Ambient", "ambient sound", "play the sounds of the surroundings", kSwitch, 0, 1, 1, true},
          {"Music Volume", nullptr, nullptr, kSlide, 0, 1, 0.1f, true},
          {"SFX Volume", nullptr, nullptr, kSlide, 0, 1, 0.1f, true},
          {"Reverb", "reverb", "sounds echo in halls and streets, only with modern controls", kSwitch, 0, 1, 1, true}});
    page(video_,
         {{"Fullscreen", "fullscreen", "show the game over the whole screen, without a frame", kSwitch, 0, 1, 1, true},
          {"Resolution", nullptr, nullptr, kSwitch, 0, 1, 1, true},
          {"Widescreen", "widescreen", "a wider screen shows more to the sides instead of black bars", kSwitch, 0, 1, 1,
           true},
          // In steps of a fifteenth, so that the original's 1.866667 is one of them.
          {"Gamma", nullptr, nullptr, kSlide, 1, 3, 1.0f / 15, false},
          {"Bump Mapping", "bump mapping", "the armour of your mech gets a relief", kSwitch, 0, 1, 1, true},
          {"Renderer", "renderer", "direct3d 9 or the software renderer", kSwitch, 0, 1, 1, true},
          {"Skip Movies", "skip movies", "a new game starts in the first mission, without the intro", kSwitch, 0, 1, 1,
           true}});
    page(controls_, {{"Mouse Speed", nullptr, nullptr, kSlide, 0.25f, 3, 0.25f, false},
                     {"Invert Mouse", nullptr, nullptr, kSwitch, 0, 1, 1, true},
                     {"First Person View", nullptr, nullptr, kSwitch, 0, 1, 1, true},
                     {"Modern Controls", "modern controls",
                      "space jumps, v changes the view, f5 and f9 save and load, the mouse moves as in other games",
                      kSwitch, 0, 1, 1, true},
                     {"Configure Controls", nullptr, nullptr, Kind::Button, 0, 1, 1, true}});
    std::vector<Row> keys;
    constexpr const char* kActions[][2] = {{"FORWARD", "forward"},
                                           {"BACKWARD", "backward"},
                                           {"STRAFE_LEFT", "strafe left"},
                                           {"STRAFE_RIGHT", "strafe right"},
                                           {"TURN_LEFT", "turn left"},
                                           {"TURN_RIGHT", "turn right"},
                                           {"LOOK_UP", "look up"},
                                           {"LOOK_DOWN", "look down"},
                                           {"CENTER_LOOK", "look ahead"},
                                           {"JUMP", "jump"},
                                           {"FIRE1", "fire"},
                                           {"FIRE2", "rockets"},
                                           {"STOMP", "stomp"},
                                           {"SWITCH_WEAPON", "change weapon"},
                                           {"VIEW", "change view"}};
    for (const auto& action : kActions)
        keys.push_back({action[0], action[1], "enter or click, then press the new key", Kind::Binding, 0, 1, 1, true});
    page(keys_, keys, kKeysTop, kKeysPitch);
    pause_ = {
        in_game("main_resume_game", "Resume Game"), in_game("main_restart_level", "Restart Level", "restart level"),
        in_game("main_new_game", "New Game"),       in_game("main_load_game", "Load Game"),
        in_game("main_save_game", "Save Game"),     in_game("main_multiplayer", "Multiplayer"),
        in_game("main_options", "Options"),         in_game("main_quit_game", "Quit")};
    save_list_ = {in_game("save_game", "Save"), in_game("save_game_delete", "Delete"),
                  in_game("save_game_back", "Back")};
    load_list_ = {in_game("load_game", "Load Game"), in_game("load_game_delete", "Delete"),
                  in_game("load_game_back", "Back")};
    load_list_[0].help = text("MENU_HELP_TEXT_Load Game");
    for (auto* buttons : {&save_list_, &load_list_})
        for (Entry& entry : *buttons) entry.right = true;  // their right edge stands at the object
    new_save_ = text("MENU_TEXT_NEW SAVE");
    // A question is flat: two answers under a red line on a panel.
    sure_ = text("MENU_TEXT_ARE_YOU_SURE");
    overwrite_ = text("MENU_TEXT_OVERWRITE_SAVE_GAME");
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
        case Screen::Audio:
            return audio_;
        case Screen::Video:
            return video_;
        case Screen::Controls:
            return controls_;
        case Screen::Keys:
            return keys_;
        case Screen::Pause:
            return pause_;
        case Screen::SaveList:
            return save_list_;
        case Screen::LoadList:
            return load_list_;
        default:
            return none;
    }
}

const std::string& Menu::selected_label() const {
    static const std::string none;
    return entries().empty() ? none : entries()[selected_].label;
}

const std::string& Menu::selected_text() const {
    static const std::string none;
    return entries().empty() ? none : entries()[selected_].text;
}

const std::string& Menu::selected_help() const {
    static const std::string none;
    return entries().empty() ? none : entries()[selected_].help;
}

void Menu::show(Screen screen) {
    screen_ = screen;
    waiting_ = false;
    selected_ = screen == Screen::Confirm ? 1 : 0;  // a question starts on "no"
    for (Entry& entry : entries()) entry.glow = 0;
}

void Menu::title() {
    paused_ = false;
    pick_ = Pick::None;
    show(Screen::Main);
}

void Menu::pause() {
    paused_ = true;
    pick_ = Pick::None;
    // The pointer comes up in the middle; only a move away from there selects.
    mouse_x_ = kWidth / 2;
    mouse_y_ = kHeight / 2;
    show(Screen::Pause);
    settle();
}

void Menu::set_slots(std::vector<std::string> saves, std::string quick, bool can_save) {
    saves_ = std::move(saves);
    quick_ = std::move(quick);
    can_save_ = can_save;
    row_ = std::max(0, std::min(row_, rows() - 1));
    if (listing()) tab(0);
}

int Menu::rows() const {
    // The save list starts with a new one, the load list with the quick save if there is one.
    return static_cast<int>(saves_.size()) + (saving_ || !quick_.empty() ? 1 : 0);
}

int Menu::slot_of_row() const {
    if (saving_) return row_ - 1;
    return row_ - (quick_.empty() ? 0 : 1);
}

int Menu::first_row() const {
    return std::max(0, row_ - kRows + 1);
}

bool Menu::enabled(const Entry& entry) const {
    if (saving_) {
        if (entry.label == "Save") return can_save_;
        if (entry.label == "Delete") return row_ > 0;
    } else if (entry.label == "Load Game" || entry.label == "Delete") {
        return rows() > 0;
    }
    return true;
}

void Menu::start(Screen list) {
    saving_ = list == Screen::SaveList;
    row_ = 0;
    on_rows_ = false;
    show(list);
    tab(0);
}

void Menu::ask(const std::string& question, Screen from) {
    question_ = question;
    from_ = from;
    show(Screen::Confirm);
}

void Menu::leave(Pick pick) {
    pick_ = pick;
    show(Screen::Mission);
}

Pick Menu::take_pick() {
    const Pick pick = pick_;
    pick_ = Pick::None;
    return pick;
}

uint32_t Menu::backdrop() const {
    return paused_ ? kPauseShows << 24 : kClear;
}

float Menu::width(const std::string& text, float scale) const {
    int texels = 0;
    for (const char c : text) texels += c == ' ' ? font_.space : font_.glyphs[static_cast<uint8_t>(c)].width;
    return static_cast<float>(texels) * scale;
}

std::string Menu::word(const std::string& english) const {
    return own_word(language_, english);
}

float Menu::fit(const std::string& text, float scale, float room) const {
    return std::min(scale, room / std::max(1.0f, width(text, 1)));
}

// The words of the other languages are longer: an entry that would leave the screen is pressed into it.
float Menu::scale_of(const Entry& entry) const {
    const float x = entry.x;
    return fit(entry.text, kEntryX, (entry.right ? x : 2 * std::min(x, kWidth - x)) - 6);
}

int Menu::hit(int x, int y) const {
    const auto& list = entries();
    const bool question = screen_ == Screen::Confirm;
    for (size_t i = 0; i < list.size(); ++i) {
        const float half_width = width(list[i].text, question ? kDialogX : scale_of(list[i])) / 2;
        const float half_height = static_cast<float>(font_.height) * (question ? kDialogY : kEntryY) / 2;
        const float middle = list[i].x - (list[i].right ? half_width : 0);
        const float right_of = static_cast<float>(x) - middle - half_width;
        if (std::fabs(static_cast<float>(x) - middle) <= half_width + list[i].reach * (right_of > 0 ? 1 : 0) &&
            std::fabs(static_cast<float>(y) - list[i].y) <= half_height && (!listing() || enabled(list[i])))
            return static_cast<int>(i);
    }
    return -1;
}

int Menu::hit_row(int x, int y) const {
    if (!listing() || x < kListX || x >= kListX + kListWidth) return -1;
    const float below = static_cast<float>(y) - (kRowMiddle - kRowPitch / 2);
    if (below < 0 || below >= kRowPitch * kRows) return -1;
    const int at = first_row() + static_cast<int>(below / kRowPitch);
    return at < rows() ? at : -1;
}

void Menu::move(int x, int y) {
    // A message about where the pointer already is selects nothing: it would undo the keys.
    if (x == mouse_x_ && y == mouse_y_) return;
    mouse_x_ = x;
    mouse_y_ = y;
    const int at = hit(x, y);
    if (at >= 0 && !waiting_) {
        selected_ = at;
        on_rows_ = false;
    }
}

void Menu::click(int x, int y) {
    move(x, y);
    if (waiting_) return bind("LEFT_MOUSE");
    const int row = hit_row(x, y);
    if (row >= 0) {
        row_ = row;
        on_rows_ = true;
        tab(0);
        return;
    }
    const int at = hit(x, y);
    if (at < 0) return;
    selected_ = at;
    const Entry& entry = entries()[at];
    const auto along = static_cast<float>(x) - kPageValue;
    if (paging() && entry.kind == Kind::Slider && along >= 0 && along <= kBarWidth) {
        // A click on the bar sets the number there.
        const float share = along / kBarWidth;
        const float steps = std::round((entry.high - entry.low) * share / entry.step);
        if (float* number = number_of(entry)) *number = std::min(entry.high, entry.low + steps * entry.step);
        changed_ = true;
        return;
    }
    activate();
}

void Menu::select(int by) {
    if (!listing()) return tab(by);
    on_rows_ = true;
    if (rows() > 0) row_ = (row_ + by % rows() + rows()) % rows();
    tab(0);
}

void Menu::tab(int by) {
    const auto& list = entries();
    const int count = static_cast<int>(list.size());
    if (count == 0) return;
    if (by != 0) on_rows_ = false;
    selected_ = (selected_ + by % count + count) % count;
    // Past what cannot be chosen; Back always can.
    for (int i = 0; listing() && i < count && !enabled(list[selected_]); ++i)
        selected_ = (selected_ + (by < 0 ? count - 1 : 1)) % count;
}

void Menu::activate() {
    const std::string label = selected_label();
    switch (screen_) {
        case Screen::Main:
        case Screen::Pause:
            // Multiplayer has nothing behind it yet.
            if (label == "Resume Game") leave(Pick::Resume);
            if (label == "Restart Level") leave(Pick::Restart);
            if (label == "New Game") show(Screen::Difficulty);
            if (label == "Load Game") start(Screen::LoadList);
            if (label == "Save Game") start(Screen::SaveList);
            if (label == "Options") show(Screen::Options);
            if (label == "Quit") ask(sure_, screen_);
            break;
        case Screen::Difficulty:
            if (label == "Back") return back();
            chosen_ = label == "Easy" ? Difficulty::Easy : label == "Hard" ? Difficulty::Hard : Difficulty::Medium;
            leave(Pick::NewGame);
            break;
        case Screen::Options:
            if (label == "Audio") show(Screen::Audio);
            if (label == "Video") show(Screen::Video);
            if (label == "Controls") show(Screen::Controls);
            if (label == "Back") back();
            break;
        case Screen::Audio:
        case Screen::Video:
        case Screen::Controls:
        case Screen::Keys:
            if (label == "Back")
                back();
            else if (label == "Configure Controls")
                show(Screen::Keys);
            else if (screen_ == Screen::Keys)
                waiting_ = true;
            else
                change(1, true);
            break;
        case Screen::SaveList:
        case Screen::LoadList:
            if (label == "Back") return back();
            if (!enabled(entries()[selected_])) return;
            slot_ = slot_of_row();
            if (label == "Delete") return ask(sure_, screen_);
            if (screen_ == Screen::LoadList) return leave(Pick::Load);
            if (slot_ >= 0) return ask(overwrite_, screen_);
            leave(Pick::Save);
            break;
        case Screen::Confirm: {
            const bool list = from_ == Screen::SaveList || from_ == Screen::LoadList;
            if (label != "YES") return back();
            if (!list) {
                quit_ = true;
            } else if (question_ == overwrite_) {
                leave(Pick::Save);
            } else {
                pick_ = Pick::Delete;
                back();
            }
            break;
        }
        case Screen::Mission:
            break;
    }
}

void Menu::adjust(int by) {
    if (paging() && selected_label() != "Back")
        change(by, false);
    else
        tab(by);
}

const float* Menu::number_at(const Entry& entry) const {
    if (entry.label == "Music Volume") return &settings_.music_volume;
    if (entry.label == "SFX Volume") return &settings_.sfx_volume;
    if (entry.label == "Gamma") return &settings_.gamma;
    if (entry.label == "Mouse Speed") return &settings_.mouse_speed;
    return nullptr;
}

const bool* Menu::flag_at(const Entry& entry) const {
    if (entry.label == "Audio Enable") return &settings_.audio;
    if (entry.label == "Music") return &settings_.music;
    if (entry.label == "Ambient") return &settings_.ambient;
    if (entry.label == "Reverb") return &settings_.reverb;
    if (entry.label == "Fullscreen") return &settings_.fullscreen;
    if (entry.label == "Widescreen") return &settings_.widescreen;
    if (entry.label == "Bump Mapping") return &settings_.bump_mapping;
    if (entry.label == "Skip Movies") return &settings_.skip_movies;
    if (entry.label == "Invert Mouse") return &settings_.invert_mouse;
    if (entry.label == "First Person View") return &settings_.first_person;
    if (entry.label == "Modern Controls") return &settings_.modern;
    return nullptr;
}

// A switch turns over; a number goes one step, past its end it starts again (`wrap`, a key press) or stops.
void Menu::change(int by, bool wrap) {
    const Entry& entry = entries()[selected_];
    if (entry.label == "Resolution") {
        // The next height above or below the one in force, which may be none of the list's (-res).
        const int now = settings_.resolution;
        int next = now;
        if (by > 0) {
            const int* above = std::upper_bound(std::begin(kResolutions), std::end(kResolutions), now);
            next = above != std::end(kResolutions) ? *above : wrap ? kResolutions[0] : now;
        } else {
            const int* below = std::lower_bound(std::begin(kResolutions), std::end(kResolutions), now);
            if (below != std::begin(kResolutions)) next = below[-1];
        }
        settings_.resolution = next;
    } else if (entry.label == "Renderer") {
        const int count = static_cast<int>(std::size(kRenderers));
        const int now = static_cast<int>(std::find(std::begin(kRenderers), std::end(kRenderers), settings_.renderer) -
                                         std::begin(kRenderers));
        const int next = wrap ? (now + by + count) % count : std::max(0, std::min(count - 1, now + by));
        settings_.renderer = kRenderers[next];
    } else if (bool* flag = flag_of(entry)) {
        *flag = !*flag;
    } else if (float* number = number_of(entry)) {
        float next = std::round((*number + static_cast<float>(by) * entry.step) / entry.step) * entry.step;
        if (next > entry.high + entry.step / 2) next = wrap ? entry.low : entry.high;
        *number = std::max(entry.low, std::min(entry.high, next));
    } else {
        return;
    }
    changed_ = true;
}

bool Menu::capture(int code) {
    if (!waiting_) return false;
    if (code == VK_ESCAPE) {
        waiting_ = false;
    } else if (code != VK_LBUTTON) {
        const std::string key = key_name(code);
        if (!key.empty()) bind(key);  // a key without a name in the file: it goes on waiting
    }
    return true;
}

void Menu::bind(const std::string& key) {
    const std::string action = selected_label();
    for (Binding binding : key_bindings(settings_.text())) {
        const auto same = [&](const std::string& other) { return key_code(other) == key_code(key); };
        if (binding.action == action)
            binding.keys = {key};
        else if (std::any_of(binding.keys.begin(), binding.keys.end(), same))
            binding.keys.erase(std::remove_if(binding.keys.begin(), binding.keys.end(), same), binding.keys.end());
        else
            continue;
        for (size_t i = 0; i < 3; ++i)
            settings_.keys[binding.action + "_" + std::to_string(i + 1)] =
                i < binding.keys.size() ? binding.keys[i] : "NONE";
    }
    waiting_ = false;
    changed_ = true;
}

bool Menu::take_changed() {
    const bool changed = changed_;
    changed_ = false;
    return changed;
}

std::string Menu::value_text(const Entry& entry) const {
    if (const bool* flag = flag_at(entry)) return word(*flag ? "on" : "off");
    if (entry.label == "Renderer") {
        for (size_t i = 0; i < std::size(kRenderers); ++i)
            if (settings_.renderer == kRenderers[i]) return word(kRendererNames[i]);
    }
    if (entry.kind == Kind::Binding) {
        if (waiting_ && &entry == &keys_[selected_]) return word("press a key");
        const std::vector<Binding> bindings = key_bindings(settings_.text());
        std::vector<std::string> names;
        std::set<int> taken;
        for (const Binding& binding : bindings)
            for (const std::string& key : binding.keys) {
                taken.insert(key_code(key));
                if (binding.action == entry.label) names.push_back(key);
            }
        // What modern controls add, see Controls.
        if (settings_.modern && entry.label == "JUMP" && !taken.count(VK_SPACE)) names.emplace_back("SPACE");
        if (settings_.modern && entry.label == "VIEW" && !taken.count('V')) names.emplace_back("V");
        std::string shown;
        for (const std::string& name : names) {
            std::string spoken = lower(name);
            std::replace(spoken.begin(), spoken.end(), '_', ' ');
            shown += (shown.empty() ? "" : ", ") + word(spoken);
        }
        return shown.empty() ? "-" : shown;
    }
    char out[16] = {};
    if (entry.label == "Resolution") {
        if (settings_.resolution == 0) return "auto";
        // In widescreen the window says how wide the picture is.
        if (settings_.widescreen) return std::to_string(settings_.resolution) + " " + word("lines");
        std::snprintf(out, sizeof out, "%dx%d", settings_.resolution * kWidth / kHeight, settings_.resolution);
    }
    if (const float* number = number_at(entry)) {
        if (entry.percent)
            std::snprintf(out, sizeof out, "%d%%", static_cast<int>(std::lround(*number * 100)));
        else
            std::snprintf(out, sizeof out, "%.2f", static_cast<double>(*number));
    }
    return out;
}

void Menu::back() {
    const Screen root = paused_ ? Screen::Pause : Screen::Main;
    if (screen_ == Screen::Pause) return leave(Pick::Resume);
    if (screen_ == Screen::Confirm && (from_ == Screen::SaveList || from_ == Screen::LoadList)) {
        screen_ = from_;
        selected_ = 0;
        for (Entry& entry : entries()) entry.glow = 0;
        return tab(0);
    }
    if (screen_ == Screen::Keys) {
        show(Screen::Controls);
        selected_ = static_cast<int>(controls_.size()) - 2;  // where it was opened from
        return;
    }
    if (paging()) return show(Screen::Options);
    if (screen_ != root) show(root);
}

void Menu::step() {
    auto& list = entries();
    for (size_t i = 0; i < list.size(); ++i) {
        const float target = static_cast<int>(i) == selected_ && !(listing() && on_rows_) ? 1.0f : 0.0f;
        list[i].glow += (target - list[i].glow) / 3;  // as the original: a third of the way per frame
    }
}

void Menu::settle() {
    auto& list = entries();
    for (size_t i = 0; i < list.size(); ++i)
        list[i].glow = static_cast<int>(i) == selected_ && !(listing() && on_rows_) ? 1.0f : 0.0f;
}

void Menu::write(Image& out, const std::string& text, float x, float y, float sx, float sy, uint32_t color) const {
    draw_text(out, glyphs_, font_, text, x, y, sx, sy, color);
}

// The box with the saved games of a list screen, also behind its questions.
void Menu::list(Image& out, Screen screen) const {
    // Darkened and tinted: half of what lies below shows through.
    for (int y = kListY; y < kListY + kListHeight; ++y)
        for (int x = kListX; x < kListX + kListWidth; ++x) {
            uint32_t& pixel = out.pixels[static_cast<size_t>(y) * out.width + x];
            const uint32_t half = pixel >> 1 & 0x7F7F7F7F;
            pixel = half + ((panel_.pixels.front() >> 1) & 0x007F7F7F);
        }
    const int head = screen == Screen::SaveList ? 1 : 0;  // the rows before the saves
    const bool quick = screen == Screen::LoadList && !quick_.empty();
    for (int row = first_row(); row < std::min(rows(), first_row() + kRows); ++row) {
        const float y = kRowMiddle + static_cast<float>(row - first_row()) * kRowPitch;
        if (head && row == 0)
            fill_rect(out, kListX, static_cast<int>(y - kRowPitch / 2) + 2, kListWidth, static_cast<int>(kRowPitch) - 2,
                      kHeadColor);
        const int slot = row - head - (quick ? 1 : 0);
        const std::string& text = head && row == 0 ? new_save_ : slot < 0 ? quick_ : saves_[slot];
        // Too long a title is pressed into the box.
        const float room = static_cast<float>(kListX + kListWidth) - kRowLeft - 6;
        const float sx = std::min(kRowX, room / std::max(1.0f, width(text, 1)));
        const uint32_t color = row != row_ ? kRowColor : on_rows_ ? kRowSelected : kRowSelectedIdle;
        write(out, text, kRowLeft, y, sx, kRowY, color);
    }
}

void Menu::render(Image& out, bool cursor, uint32_t background, int wide) const {
    out.width = kWidth;
    out.height = kHeight;
    out.pixels.assign(static_cast<size_t>(kWidth) * kHeight, screen_ == Screen::Mission ? 0 : background);
    if (screen_ == Screen::Mission) return;  // the game is on the screen

    const bool question = screen_ == Screen::Confirm;
    const Screen below = question ? from_ : screen_;
    const bool saves = below == Screen::SaveList || below == Screen::LoadList;
    const auto row = [&](const Entry& entry, float sx, float sy, uint32_t color) {
        if (sx == kEntryX) sx = scale_of(entry);
        const float left = entry.x - width(entry.text, sx) / (entry.right ? 1.0f : 2.0f);
        write(out, entry.text, left, entry.y, sx, sy, color);
    };
    if (!paused_ && !saves) {
        draw_texture(out, logo_, 0, 0, static_cast<float>(logo_.width), static_cast<float>(logo_.height), 541.5f,
                     383.4f, 88.5f, 68.5f, kImageColor);
        draw_texture(out, legal_, 0, 0, static_cast<float>(legal_.width), static_cast<float>(legal_.height), 388.25f,
                     447.9f, 245.2f, 29.8f, kImageColor);
    }
    if (saves) list(out, below);
    const std::vector<Entry>& behind = !question                   ? entries()
                                       : below == Screen::SaveList ? save_list_
                                       : below == Screen::LoadList ? load_list_
                                       : below == Screen::Pause    ? pause_
                                                                   : main_;
    for (const Entry& entry : behind)
        row(entry, kEntryX, kEntryY, saves && !enabled(entry) ? kDisabledColor : mix(entry.glow));
    if (paging()) {
        for (const Entry& entry : entries()) {
            if (entry.kind == Kind::Button) continue;
            const uint32_t color = mix(0.4f + 0.6f * entry.glow);
            float after = kPageValue;
            if (entry.kind == Kind::Slider) {
                const float number = number_at(entry) ? *number_at(entry) : 0;
                const float share = std::max(0.0f, std::min(1.0f, (number - entry.low) / (entry.high - entry.low)));
                const int filled = static_cast<int>(std::lround(share * kBarWidth));
                const int top = static_cast<int>(entry.y) - kBarHeight / 2;
                fill_rect(out, static_cast<int>(kPageValue), top, kBarWidth, kBarHeight, kBarEmpty);
                fill_rect(out, static_cast<int>(kPageValue), top, filled, kBarHeight, kBarFull);
                after += kBarWidth + 12;
            }
            const std::string value = value_text(entry);
            write(out, value, after, entry.y, fit(value, kEntryX, static_cast<float>(kWidth) - after - 4), kEntryY,
                  color);
        }
    }
    if (question) {
        fill_rect(out, kPanelX, kPanelY, kPanelWidth, kPanelHeight, panel_.pixels.front() & 0xFFFFFF);
        const float sx = fit(question_, kDialogX, kPanelWidth - 10);
        write(out, question_, kMiddleX - width(question_, sx) / 2, kQuestionMiddle, sx, kDialogY, kQuestionColor);
        // Over a list the original lights the answer as dimly as a row.
        for (const Entry& entry : confirm_)
            row(entry, kDialogX, kDialogY, saves && entry.glow > 0.5f ? kRowSelected : mix(entry.glow));
    } else if (!(saves && on_rows_)) {
        const std::string& help = entries()[selected_].help;
        write(out, help, kHelpLeft, kHelpMiddle, fit(help, kHelpX, kWidth - kHelpLeft - 4), kHelpY, kHelpColor);
    }
    // The set behind the start screen is built for 4:3, beside it there is nothing: black bars there.
    widen(out, wide, paused_ ? background : 0);
    if (cursor) draw_pointer(out, mouse_x_, mouse_y_);
}

void Menu::draw_pointer(Image& out, int x, int y) const {
    const int beside = (out.width - kWidth) / 2;
    const Glyph& hand = font_.glyphs[static_cast<uint8_t>('^')];
    draw_texture(out, glyphs_, static_cast<float>(hand.x), static_cast<float>(hand.y), static_cast<float>(hand.width),
                 static_cast<float>(font_.height), static_cast<float>(x + beside), static_cast<float>(y),
                 static_cast<float>(hand.width) * kCursorX, static_cast<float>(font_.height) * kCursorY, 0x33FF00);
}

}  // namespace sz
