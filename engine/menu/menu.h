// The main menu of the original, its 2D parts (the scene behind it is scene/scene.h): entries, their submenus and the
// quit question. Draws a 640x480 picture from the files of the installed game.
#pragma once
#include <string>
#include <vector>

#include "assets/menu_data.h"
#include "gfx/renderer.h"

namespace sz {

enum class Screen { Main, Difficulty, Options, Confirm, Mission };

const char* screen_name(Screen screen);

class Menu {
public:
    static constexpr int kWidth = 640, kHeight = 480;

    // Throws std::runtime_error if the game folder lacks a file.
    explicit Menu(const std::string& game);

    void move(int x, int y);
    void click(int x, int y);
    void activate();  // the selected entry
    void back();
    void step();    // one frame of the colour fade
    void settle();  // ends all fades
    // `background` fills what the menu leaves free: black, or kClear to let a scene below show.
    void render(Image& out, bool cursor, uint32_t background = 0) const;

    Screen screen() const { return screen_; }
    const std::string& selected_label() const;
    bool quit() const { return quit_; }
    // Whether the mission screen came up to load the saved game.
    bool loading() const { return loading_; }

private:
    struct Entry {
        std::string label;  // key of the text, without prefix
        std::string help;
        std::string text;
        float x = 0, y = 0;  // centre on screen
        float glow = 0;      // 0 plain, 1 selected
    };

    void show(Screen screen);
    std::vector<Entry>& entries();
    const std::vector<Entry>& entries() const;
    int hit(int x, int y) const;
    float width(const std::string& text, float scale) const;
    void write(Image& out, const std::string& text, float x, float y, float sx, float sy, uint32_t color) const;

    Font font_;
    Texture glyphs_, logo_, legal_, panel_;
    std::vector<Entry> main_, difficulty_, options_, confirm_;
    std::string question_;
    Screen screen_ = Screen::Main;
    int selected_ = 0;
    int mouse_x_ = kWidth / 2, mouse_y_ = kHeight / 2;
    bool quit_ = false, loading_ = false;
};

}  // namespace sz
