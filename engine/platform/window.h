// The game window. In background mode it sits off all screens and never takes the focus.
#pragma once

struct HWND__;  // NOLINT(bugprone-reserved-identifier): the type behind HWND

namespace sz {

// SLAVEZERO_BACKGROUND is set (any value but empty and "0"): tests and screenshots while somebody uses the machine.
bool background_mode();

class Window {
public:
    // Client area of width x height pixels. Throws std::runtime_error.
    Window(const wchar_t* title, int width, int height);
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    HWND__* handle() const { return handle_; }
    // Handles waiting messages; false once the window was closed.
    bool pump();

private:
    HWND__* handle_ = nullptr;
};

}  // namespace sz
