// The game window: window.cpp (Win32), window_sdl.cpp (SDL2). In background mode nobody sees it and it never takes the
// focus.
#pragma once
#include <vector>

#include "re/perf.h"

struct HWND__;  // NOLINT(bugprone-reserved-identifier): the type behind HWND; window_sdl.cpp has its own

namespace sz {

struct Image;
struct Rect;

// SLAVEZERO_BACKGROUND is set (any value but empty and "0"): tests and screenshots while somebody uses the machine.
bool background_mode();

// Mouse moves and left clicks in client pixels, keys and mouse buttons going down (keys again while held) and up as
// Windows virtual key codes.
// KeyUp with key 0: the window lost the keyboard, no key is held any more.
struct Input {
    enum class Kind { Move, Click, Key, KeyUp };
    Kind kind;
    int x = 0, y = 0, key = 0;
};

// The performance display of all rebuilds (anvil re/perf.h) and its key, Ctrl+F11.
class Performance {
public:
    re::perf::Display display;

    // True: a press of the display's own key, the game ignores it; display.level() is then the next one.
    bool takes(const Input& input);

private:
    bool ctrl_ = false, held_ = false;
};

class Window {
public:
    // Client area of width x height pixels. Throws std::runtime_error.
    Window(const wchar_t* title, int width, int height);
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    HWND__* handle() const { return handle_; }
    // What the renderer of this window draws over the frames it shows, never into those it hands out.
    Performance performance;
    // Handles waiting messages; false once the window was closed.
    bool pump();
    // What arrived since the last call, oldest first.
    std::vector<Input> take_input();
    // The frame the renderer shows is width x height pixels (Renderer::fit()): pointer positions from take_input()
    // are in it.
    void fit(int width, int height) {
        fit_width_ = width;
        fit_height_ = height;
    }
    // The largest client area the screen the window is on has room for.
    void room(int& width, int& height) const;
    // Gives the window that client area, in the middle of its screen. Does nothing in fullscreen; in background mode
    // the window stays where it is.
    void resize(int width, int height);
    // A borderless window over the whole screen it is on, or back to what it was. Does nothing in background mode.
    void set_fullscreen(bool on);
    bool fullscreen() const;
    // The game draws its own pointer.
    void hide_cursor();
    // How far the mouse moved since the last call, in counts; it is put back to the middle each time, so it never
    // reaches an edge. Zero while the window is not in the foreground.
    void mouse_delta(int& dx, int& dy);

private:
    HWND__* handle_ = nullptr;
    std::vector<Input> input_;
    int fit_width_ = 0, fit_height_ = 0;
    bool fullscreen_ = false;
    long placement_[4] = {};  // the window's rectangle before fullscreen
    bool centred_ = false;    // the pointer was put to the middle by mouse_delta
};

// For renderers that draw in memory. The client area in pixels, and a frame shown over the part `to` of it.
void client_size(HWND__* window, int& width, int& height);
void show_pixels(HWND__* window, const Image& frame, const Rect& to);

}  // namespace sz
