// The window on SDL2: re::sdl::Window (anvil) opens it, shows the pixels and scales, an event watch keeps the input in
// the order it came. In background mode the window is hidden and keeps the size it was asked for; then the lines
// appended to the file SLAVEZERO_INPUT names are input too ("key 87", "up 87", "move 320 188", "click 320 188"), as
// tests on Windows post messages to the window. Such a game ends with the program that started it: a test cut off at
// its time limit would leave it running unseen for good.
#include <SDL.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <sstream>
#include <string>

#include "gfx/renderer.h"
#include "platform/keys.h"
#include "platform/system.h"
#include "platform/window.h"
#include "re/sdl/keymap.h"
#include "re/sdl/window.h"

struct HWND__ {  // NOLINT(bugprone-reserved-identifier): what Window::handle() points to here
    HWND__(int w, int h) : window("re-slavezero", w, h, nullptr, "SLAVEZERO_BACKGROUND"), width(w), height(h) {}
    SDL_Window* sdl() const { return static_cast<SDL_Window*>(window.native_handle()); }

    re::sdl::Window window;
    int width, height;  // asked for, counts in background mode
    std::vector<sz::Input>* input = nullptr;
    bool looking = false;  // mouse_delta() was called since the last pump()
    uint32_t pumped = 0;
    std::unique_ptr<std::FILE, int (*)(std::FILE*)> script{nullptr, std::fclose};
    pid_t parent = getppid();
};

namespace sz {
namespace {

using Kind = Input::Kind;

int key_code(SDL_Keycode key) {
    if (key == SDLK_KP_PLUS) return VK_ADD;
    if (key == SDLK_KP_MINUS) return VK_SUBTRACT;
    return re::sdl::vk_from_key(key);
}

// A position in the window, which SDL gives in points, in client pixels.
Input at(const HWND__& window, Kind kind, int x, int y) {
    int width = 0, height = 0, shown_width = 0, shown_height = 0;
    client_size(const_cast<HWND__*>(&window), width, height);
    SDL_GetWindowSize(window.sdl(), &shown_width, &shown_height);
    return {kind, x * width / std::max(shown_width, 1), y * height / std::max(shown_height, 1), 0};
}

int SDLCALL watch(void* to, SDL_Event* event) {
    auto& window = *static_cast<HWND__*>(to);
    std::vector<Input>& input = *window.input;
    const Uint32 id = SDL_GetWindowID(window.sdl());
    switch (event->type) {
        case SDL_MOUSEMOTION:
            if (event->motion.windowID == id && !SDL_GetRelativeMouseMode())
                input.push_back(at(window, Kind::Move, event->motion.x, event->motion.y));
            break;
        case SDL_MOUSEBUTTONDOWN:
        case SDL_MOUSEBUTTONUP: {
            const bool left = event->button.button == SDL_BUTTON_LEFT, down = event->type == SDL_MOUSEBUTTONDOWN;
            if (event->button.windowID != id || (!left && event->button.button != SDL_BUTTON_RIGHT)) break;
            if (left && down) input.push_back(at(window, Kind::Click, event->button.x, event->button.y));
            // The buttons are held like keys as well: firing.
            input.push_back({down ? Kind::Key : Kind::KeyUp, 0, 0, left ? VK_LBUTTON : VK_RBUTTON});
            break;
        }
        case SDL_KEYDOWN:
        case SDL_KEYUP: {
            const int key = key_code(event->key.keysym.sym);
            const bool down = event->type == SDL_KEYDOWN;
            // With Option or Command Enter switches to fullscreen and back (anvil).
            if (event->key.windowID != id || !key ||
                (down && key == VK_RETURN && (event->key.keysym.mod & (KMOD_ALT | KMOD_GUI))))
                break;
            input.push_back({down ? Kind::Key : Kind::KeyUp, 0, 0, key});
            break;
        }
        case SDL_WINDOWEVENT:
            if (event->window.windowID == id && event->window.event == SDL_WINDOWEVENT_FOCUS_LOST)
                input.push_back({Kind::KeyUp, 0, 0, 0});
            break;
        default:
            break;
    }
    return 1;
}

void read_script(HWND__& window) {
    if (!window.script) return;
    std::clearerr(window.script.get());  // it was at the end of the file so far
    for (char line[64]; std::fgets(line, sizeof(line), window.script.get());) {
        std::istringstream words(line);
        std::string what;
        int first = 0, second = 0;
        words >> what >> first >> second;
        if (what == "key" || what == "up")
            window.input->push_back({what == "key" ? Kind::Key : Kind::KeyUp, 0, 0, first});
        else if (what == "move" || what == "click")
            window.input->push_back({what == "move" ? Kind::Move : Kind::Click, first, second, 0});
    }
}

// Pixels to a point of the screen the window is on.
int density(const HWND__& window) {
    int points = 0, height = 0;
    SDL_GetWindowSize(window.sdl(), &points, &height);
    return points > 0 ? std::max(1, window.window.width() / points) : 1;
}

}  // namespace

void client_size(HWND__* window, int& width, int& height) {
    const bool hidden = window->window.background();
    width = hidden ? window->width : window->window.width();
    height = hidden ? window->height : window->window.height();
}

void show_pixels(HWND__* window, const Image& frame, const Rect&) {
    window->window.present(frame.pixels.data(), frame.width, frame.height);  // fits it as fit_rect() does
}

Window::Window(const wchar_t* title, int width, int height) {
    SDL_SetHint(SDL_HINT_RENDER_VSYNC, "1");
    auto window = std::make_unique<HWND__>(width, height);
    SDL_SetWindowTitle(window->sdl(), stream_name(title).c_str());
    window->window.set_escape_closes(false);
    window->window.set_presentation(false, false);
    window->input = &input_;
    const char* script = std::getenv("SLAVEZERO_INPUT");
    if (script && window->window.background()) window->script.reset(std::fopen(script, "r"));
    handle_ = window.release();
    SDL_AddEventWatch(watch, handle_);
}

Window::~Window() {
    SDL_DelEventWatch(watch, handle_);
    SDL_SetRelativeMouseMode(SDL_FALSE);
    delete handle_;
}

void Window::room(int& width, int& height) const {
    SDL_Rect usable = {};
    SDL_GetDisplayUsableBounds(std::max(0, SDL_GetWindowDisplayIndex(handle_->sdl())), &usable);
    int top = 0;
    SDL_GetWindowBordersSize(handle_->sdl(), &top, nullptr, nullptr, nullptr);
    width = usable.w * density(*handle_);
    height = (usable.h - top) * density(*handle_);
}

void Window::resize(int width, int height) {
    if (fullscreen()) return;
    handle_->width = width;
    handle_->height = height;
    if (handle_->window.background()) return;
    const int pixels = density(*handle_);
    SDL_SetWindowSize(handle_->sdl(), width / pixels, height / pixels);
    SDL_SetWindowPosition(handle_->sdl(), SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
}

void Window::set_fullscreen(bool on) {
    if (handle_->window.background()) return;
    handle_->window.set_mode(on ? re::WindowMode::Borderless : re::WindowMode::Windowed);
}

bool Window::fullscreen() const {
    return handle_->window.mode() != re::WindowMode::Windowed;
}

bool Window::pump() {
    // The menu does not ask for the mouse's way: there the pointer is free again.
    if (!handle_->looking && SDL_GetRelativeMouseMode()) SDL_SetRelativeMouseMode(SDL_FALSE);
    handle_->looking = false;
    if (handle_->window.background()) {
        // No screen to wait for: at most a hundred frames a second.
        const uint32_t since = ticks() - handle_->pumped;
        if (since < 10) sleep_ms(static_cast<int>(10 - since));
        handle_->pumped = ticks();
    }
    const bool open = handle_->window.pump_messages();
    read_script(*handle_);
    return open && (!handle_->script || getppid() == handle_->parent);
}

void Window::hide_cursor() {
    handle_->window.set_cursor_hidden(true);
}

void Window::mouse_delta(int& dx, int& dy) {
    dx = dy = 0;
    handle_->looking = true;
    const bool front = !handle_->window.background() && (SDL_GetWindowFlags(handle_->sdl()) & SDL_WINDOW_INPUT_FOCUS);
    if (front && SDL_GetRelativeMouseMode()) {
        SDL_GetRelativeMouseState(&dx, &dy);
    } else if (front) {
        SDL_SetRelativeMouseMode(SDL_TRUE);
        SDL_GetRelativeMouseState(nullptr, nullptr);  // the way so far does not count
    } else if (SDL_GetRelativeMouseMode()) {
        SDL_SetRelativeMouseMode(SDL_FALSE);
    }
}

}  // namespace sz
