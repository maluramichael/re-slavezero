// The menus of the original, their 2D parts (the scene behind them is scene/scene.h): the main menu, the menu of a
// mission, the lists of saved games and their questions. Draws a 640x480 picture from the files of the installed game.
#pragma once
#include <string>
#include <vector>

#include "assets/menu_data.h"
#include "game/settings.h"
#include "gfx/renderer.h"

namespace sz {

// Mission: the menu is gone, the game is on.
// The pages of the options follow the lists: audio, video, controls and the keys behind those.
enum class Screen {
    Main,
    Difficulty,
    Options,
    Confirm,
    Mission,
    Pause,
    SaveList,
    LoadList,
    Audio,
    Video,
    Controls,
    Keys
};

// What the player asked for; the program does it (take_pick).
enum class Pick { None, NewGame, Load, Save, Delete, Resume, Restart };

const char* screen_name(Screen screen);

class Menu {
public:
    static constexpr int kWidth = 640, kHeight = 480;

    // Throws std::runtime_error if the game folder lacks a file.
    explicit Menu(const std::string& game);

    void title();  // back to the main menu
    void pause();  // the menu of a mission
    // What the lists show: the titles of the named saved games and of the quick save (empty: there is none). Without
    // `can_save` nothing can be saved (the player is dead).
    void set_slots(std::vector<std::string> saves, std::string quick = {}, bool can_save = true);

    void move(int x, int y);
    void click(int x, int y);
    void select(int by);  // the next row of a list, else the next entry
    void tab(int by);     // the next button of a list, else the next entry
    void activate();      // the selected entry; on an options page the next value
    void adjust(int by);  // left and right: the value of an options page, else tab()
    void back();
    // A key or mouse button going down while the keys page waits for one (escape: it keeps the old one). False: it
    // does not wait, the key means what it always does. The left button comes as click().
    bool capture(int code);
    void step();    // one frame of the colour fade
    void settle();  // ends all fades
    // `background` fills what the menu leaves free: black, or backdrop() to let a scene below show. `wide` above
    // kWidth (widescreen): the menu stands in the middle; beside it `background` in a mission, black on the start
    // screen.
    void render(Image& out, bool cursor, uint32_t background = 0, int wide = kWidth) const;
    // The scene shows through: all of it behind the main menu, darkened while a mission is paused.
    uint32_t backdrop() const;

    // The options as the pages show them; set_settings() before the pages open. take_changed() tells once that the
    // player changed one, the program then keeps and applies settings().
    void set_settings(const Settings& settings) { settings_ = settings; }
    const Settings& settings() const { return settings_; }
    bool take_changed();
    // Another menu (internal_menu.h) changed one.
    void change_settings(const Settings& settings) {
        settings_ = settings;
        changed_ = true;
    }

    Screen screen() const { return screen_; }
    const std::string& selected_label() const;
    // What the selected entry shows and says below, in the language of the installation.
    const std::string& selected_text() const;
    const std::string& selected_help() const;
    // own_word() of assets/language.h in that language.
    std::string word(const std::string& english) const;
    bool quit() const { return quit_; }
    // The last request, once.
    Pick take_pick();
    // Of the last Load, Save or Delete: the index in the saves of set_slots; -1: a new one (Save), the quick save.
    int slot() const { return slot_; }
    int row() const { return row_; }  // of a list
    // Of the last NewGame.
    Difficulty difficulty() const { return chosen_; }

    // In the font of the menu: a line with its left edge at x and the middle of its height at y, and its width.
    void write(Image& out, const std::string& text, float x, float y, float sx, float sy, uint32_t color) const;
    float width(const std::string& text, float scale) const;
    // The hand, at a position of the 640 wide frame in the middle of `out`.
    void draw_pointer(Image& out, int x, int y) const;

private:
    // What an entry of an options page sets: nothing (a button), a switch or a choice, a number between `low` and
    // `high`, or the key of an action.
    enum class Kind { Button, Toggle, Slider, Binding };
    struct Entry {
        std::string label;  // key of the text, without prefix
        std::string help;
        std::string text;
        float x = 0, y = 0;  // centre on screen, or the right edge
        bool right = false;
        float glow = 0;  // 0 plain, 1 selected
        Kind kind = Kind::Button;
        float low = 0, high = 1, step = 0.1f;  // of a slider
        bool percent = true;                   // shown as a percentage
        float reach = 0;                       // pixels to the right of the text that count as the entry too
    };

    void show(Screen screen);
    void ask(const std::string& question, Screen from);
    void leave(Pick pick);
    void start(Screen list);
    bool paging() const {
        return screen_ == Screen::Audio || screen_ == Screen::Video || screen_ == Screen::Controls ||
               screen_ == Screen::Keys;
    }
    // The action of the selected entry of the keys page gets this key, every other one loses it.
    void bind(const std::string& key);
    // Where the setting of an options entry lies; nullptr: it has none of that kind.
    const float* number_at(const Entry& entry) const;
    const bool* flag_at(const Entry& entry) const;
    float* number_of(const Entry& entry) { return const_cast<float*>(number_at(entry)); }
    bool* flag_of(const Entry& entry) { return const_cast<bool*>(flag_at(entry)); }
    void change(int by, bool wrap);
    std::string value_text(const Entry& entry) const;
    std::vector<Entry>& entries();
    const std::vector<Entry>& entries() const;
    bool listing() const { return screen_ == Screen::SaveList || screen_ == Screen::LoadList; }
    bool enabled(const Entry& entry) const;
    int rows() const;
    int slot_of_row() const;
    int first_row() const;
    int hit(int x, int y) const;
    int hit_row(int x, int y) const;
    // `scale`, or less if the text would be wider than `room` pixels.
    float fit(const std::string& text, float scale, float room) const;
    float scale_of(const Entry& entry) const;
    void list(Image& out, Screen screen) const;

    Font font_;
    Texture glyphs_, logo_, legal_, panel_;
    std::vector<Entry> main_, difficulty_, options_, confirm_, pause_, save_list_, load_list_, audio_, video_,
        controls_, keys_;
    Settings settings_;
    std::vector<std::string> saves_;
    std::string quick_, new_save_, question_, sure_, overwrite_;
    Screen screen_ = Screen::Main, from_ = Screen::Main;  // from_: below the question
    Pick pick_ = Pick::None;
    int selected_ = 0, row_ = 0, slot_ = -1;
    Difficulty chosen_ = Difficulty::Medium;
    int language_ = 0;
    int mouse_x_ = kWidth / 2, mouse_y_ = kHeight / 2;
    bool quit_ = false, paused_ = false, on_rows_ = false, can_save_ = true;
    bool changed_ = false;
    bool waiting_ = false;  // the keys page waits for a key
    bool saving_ = false;   // the list is the one to save into
};

}  // namespace sz
