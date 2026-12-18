#include "platform/window.h"

#include <windows.h>

#include <stdexcept>

#include "re/background.h"

namespace sz {
namespace {

constexpr wchar_t kClass[] = L"re-slavezero";
constexpr wchar_t kClosed[] = L"closed";

LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
        case WM_ERASEBKGND:
            return 1;  // every frame covers the whole client area
        case WM_CLOSE:
            // Remembered on the window itself: a WM_QUIT would also end the next window of the same thread.
            ShowWindow(window, SW_HIDE);
            SetPropW(window, kClosed, reinterpret_cast<HANDLE>(1));
            return 0;
        default:
            return DefWindowProcW(window, message, wparam, lparam);
    }
}

}  // namespace

bool background_mode() {
    return re::background_mode("SLAVEZERO_BACKGROUND");
}

Window::Window(const wchar_t* title, int width, int height) {
    // Without this a scaled desktop stretches the picture. Loaded by name: it does not exist on XP.
    using SetAware = BOOL(WINAPI*)();
    if (const auto aware =
            reinterpret_cast<SetAware>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetProcessDPIAware")))
        aware();

    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSW wc = {};
    wc.lpfnWndProc = window_proc;
    wc.hInstance = instance;
    wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));  // IDC_ARROW, which is ANSI without UNICODE
    wc.lpszClassName = kClass;
    RegisterClassW(&wc);  // fails harmlessly for the second window

    constexpr DWORD style = WS_OVERLAPPEDWINDOW;
    RECT outer = {0, 0, width, height};
    AdjustWindowRect(&outer, style, FALSE);
    const bool background = background_mode();
    // Created off screen right away: the first show can be overridden by the start info of the caller.
    const int at = background ? re::kBackgroundPos : CW_USEDEFAULT;
    handle_ = CreateWindowExW(0, kClass, title, style, at, at, outer.right - outer.left, outer.bottom - outer.top,
                              nullptr, nullptr, instance, nullptr);
    if (!handle_) throw std::runtime_error("cannot create the window");
    if (background)
        SetWindowPos(handle_, HWND_BOTTOM, re::kBackgroundPos, re::kBackgroundPos, 0, 0,
                     SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    else
        ShowWindow(handle_, SW_SHOWNORMAL);
}

Window::~Window() {
    RemovePropW(handle_, kClosed);
    DestroyWindow(handle_);
}

bool Window::pump() {
    MSG message;
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return !GetPropW(handle_, kClosed);
}

}  // namespace sz
