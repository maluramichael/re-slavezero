#include "platform/window.h"

#include <windows.h>
#include <windowsx.h>

#include <stdexcept>

#include "gfx/renderer.h"
#include "platform/bmp.h"
#include "re/background.h"

namespace sz {
namespace {

constexpr wchar_t kClass[] = L"re-slavezero";
constexpr wchar_t kClosed[] = L"closed";

constexpr wchar_t kOwnPointer[] = L"own pointer";

LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    auto* input = reinterpret_cast<std::vector<Input>*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    switch (message) {
        case WM_MOUSEMOVE:
        case WM_LBUTTONDOWN:
            if (input)
                input->push_back({message == WM_MOUSEMOVE ? Input::Kind::Move : Input::Kind::Click,
                                  GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam), 0});
            // The buttons are held like keys as well: firing.
            if (input && message == WM_LBUTTONDOWN) input->push_back({Input::Kind::Key, 0, 0, VK_LBUTTON});
            return 0;
        case WM_RBUTTONDOWN:
            if (input) input->push_back({Input::Kind::Key, 0, 0, VK_RBUTTON});
            return 0;
        case WM_LBUTTONUP:
        case WM_RBUTTONUP:
            if (input) input->push_back({Input::Kind::KeyUp, 0, 0, message == WM_LBUTTONUP ? VK_LBUTTON : VK_RBUTTON});
            return 0;
        // F10 comes as a system key. Handed on it would open the window's own menu, which then takes the arrows.
        case WM_SYSKEYDOWN:
        case WM_SYSKEYUP:
            if (wparam != VK_F10) return DefWindowProcW(window, message, wparam, lparam);
            if (input)
                input->push_back({message == WM_SYSKEYDOWN ? Input::Kind::Key : Input::Kind::KeyUp, 0, 0, VK_F10});
            return 0;
        case WM_KEYDOWN:
            if (input) input->push_back({Input::Kind::Key, 0, 0, static_cast<int>(wparam)});
            return 0;
        case WM_KEYUP:
        case WM_KILLFOCUS:
            if (input) input->push_back({Input::Kind::KeyUp, 0, 0, message == WM_KEYUP ? static_cast<int>(wparam) : 0});
            return 0;
        case WM_SETCURSOR:
            if (LOWORD(lparam) == HTCLIENT && GetPropW(window, kOwnPointer)) {
                SetCursor(nullptr);
                return TRUE;
            }
            return DefWindowProcW(window, message, wparam, lparam);
        case WM_ERASEBKGND: {
            // The bars around a fitted frame; the frame itself covers the rest.
            RECT area = {};
            GetClientRect(window, &area);
            FillRect(reinterpret_cast<HDC>(wparam), &area, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
            return 1;
        }
        case WM_GETMINMAXINFO:
            // Larger than the screen is allowed: pictures of higher resolutions (-res) in background mode.
            reinterpret_cast<MINMAXINFO*>(lparam)->ptMaxTrackSize = {16384, 16384};
            return 0;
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

void client_size(HWND__* window, int& width, int& height) {
    RECT client = {};
    GetClientRect(window, &client);
    width = client.right;
    height = client.bottom;
}

void show_pixels(HWND__* window, const Image& frame, const Rect& to) {
    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = frame.width;
    info.bmiHeader.biHeight = -frame.height;  // top-down
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    HDC dc = GetDC(window);
    if (to.width != frame.width || to.height != frame.height) {
        SetStretchBltMode(dc, HALFTONE);
        StretchDIBits(dc, to.x, to.y, to.width, to.height, 0, 0, frame.width, frame.height, frame.pixels.data(), &info,
                      DIB_RGB_COLORS, SRCCOPY);
    } else {
        SetDIBitsToDevice(dc, to.x, to.y, frame.width, frame.height, 0, 0, 0, frame.height, frame.pixels.data(), &info,
                          DIB_RGB_COLORS);
    }
    ReleaseDC(window, dc);
}

Window::Window(const wchar_t* title, int width, int height) {
    // Without this a scaled desktop stretches the picture. Loaded by name: it does not exist on XP.
    using SetAware = BOOL(WINAPI*)();
    if (const auto aware =
            reinterpret_cast<SetAware>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetProcessDPIAware")))
        aware();

    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSW wc = {};
    wc.style = CS_HREDRAW | CS_VREDRAW;  // the bars are erased again when the size changes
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
    SetWindowLongPtrW(handle_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&input_));
    if (background)
        SetWindowPos(handle_, HWND_BOTTOM, re::kBackgroundPos, re::kBackgroundPos, 0, 0,
                     SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    else
        ShowWindow(handle_, SW_SHOWNORMAL);
}

Window::~Window() {
    SetWindowLongPtrW(handle_, GWLP_USERDATA, 0);
    RemovePropW(handle_, kOwnPointer);
    RemovePropW(handle_, kClosed);
    DestroyWindow(handle_);
}

void Window::room(int& width, int& height) const {
    MONITORINFO monitor = {sizeof monitor};
    GetMonitorInfoW(MonitorFromWindow(handle_, MONITOR_DEFAULTTONEAREST), &monitor);
    RECT frame = {};
    AdjustWindowRect(&frame, WS_OVERLAPPEDWINDOW, FALSE);
    width = (monitor.rcWork.right - monitor.rcWork.left) - (frame.right - frame.left);
    height = (monitor.rcWork.bottom - monitor.rcWork.top) - (frame.bottom - frame.top);
}

void Window::resize(int width, int height) {
    if (fullscreen_) return;
    RECT outer = {0, 0, width, height};
    AdjustWindowRect(&outer, WS_OVERLAPPEDWINDOW, FALSE);
    const int w = outer.right - outer.left, h = outer.bottom - outer.top;
    UINT flags = SWP_NOZORDER | SWP_NOACTIVATE;
    int x = 0, y = 0;
    if (background_mode()) {
        flags |= SWP_NOMOVE;
    } else {
        if (IsZoomed(handle_)) ShowWindow(handle_, SW_RESTORE);
        MONITORINFO monitor = {sizeof monitor};
        GetMonitorInfoW(MonitorFromWindow(handle_, MONITOR_DEFAULTTONEAREST), &monitor);
        x = (monitor.rcWork.left + monitor.rcWork.right - w) / 2;
        y = (monitor.rcWork.top + monitor.rcWork.bottom - h) / 2;
    }
    SetWindowPos(handle_, nullptr, x, y, w, h, flags);
}

void Window::set_fullscreen(bool on) {
    if (on == fullscreen_ || background_mode()) return;
    constexpr DWORD kWindowed = WS_OVERLAPPEDWINDOW | WS_VISIBLE;
    if (on) {
        RECT now;
        GetWindowRect(handle_, &now);
        placement_[0] = now.left, placement_[1] = now.top, placement_[2] = now.right, placement_[3] = now.bottom;
        MONITORINFO monitor = {sizeof monitor};
        GetMonitorInfoW(MonitorFromWindow(handle_, MONITOR_DEFAULTTONEAREST), &monitor);
        const RECT& all = monitor.rcMonitor;
        SetWindowLongPtrW(handle_, GWL_STYLE, WS_POPUP | WS_VISIBLE);
        SetWindowPos(handle_, HWND_TOP, all.left, all.top, all.right - all.left, all.bottom - all.top,
                     SWP_FRAMECHANGED | SWP_NOACTIVATE);
    } else {
        SetWindowLongPtrW(handle_, GWL_STYLE, kWindowed);
        SetWindowPos(handle_, HWND_NOTOPMOST, placement_[0], placement_[1], placement_[2] - placement_[0],
                     placement_[3] - placement_[1], SWP_FRAMECHANGED | SWP_NOACTIVATE);
    }
    fullscreen_ = on;
}

bool Window::pump() {
    MSG message;
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return !GetPropW(handle_, kClosed);
}

bool Window::fullscreen() const {
    return fullscreen_;
}

void Window::hide_cursor() {
    SetPropW(handle_, kOwnPointer, reinterpret_cast<HANDLE>(1));
}

void Window::mouse_delta(int& dx, int& dy) {
    dx = dy = 0;
    if (GetForegroundWindow() != handle_) {
        centred_ = false;
        return;
    }
    RECT area = {};
    GetClientRect(handle_, &area);
    POINT middle = {area.right / 2, area.bottom / 2};
    ClientToScreen(handle_, &middle);
    POINT now = {};
    GetCursorPos(&now);
    if (centred_) {
        dx = now.x - middle.x;
        dy = now.y - middle.y;
    }
    centred_ = SetCursorPos(middle.x, middle.y) != 0;
}

bool window_picture(HWND__* window, const std::wstring& path) {
    RECT area = {};
    GetWindowRect(window, &area);
    const int width = area.right - area.left, height = area.bottom - area.top;
    const HDC screen = GetDC(nullptr);
    const HDC context = CreateCompatibleDC(screen);
    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    const HBITMAP bitmap = CreateDIBSection(context, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    bool written = false;
    if (bitmap) {
        const HGDIOBJ old = SelectObject(context, bitmap);
        // 2: PW_RENDERFULLCONTENT, for the themed controls of Windows 8.1 and later; older ones ignore it.
        if (PrintWindow(window, context, 2) || PrintWindow(window, context, 0)) {
            GdiFlush();
            written = write_bmp(path, width, height, static_cast<const uint32_t*>(bits));
        }
        SelectObject(context, old);
        DeleteObject(bitmap);
    }
    DeleteDC(context);
    ReleaseDC(nullptr, screen);
    return written;
}

}  // namespace sz
