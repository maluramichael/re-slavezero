// The parts of the window that are the same on every system.
#include <cmath>

#include "gfx/renderer.h"
#include "platform/keys.h"
#include "platform/window.h"
#include "re/background.h"

namespace sz {

bool background_mode() {
    return re::background_mode("SLAVEZERO_BACKGROUND");
}

bool Performance::takes(const Input& input) {
    const bool down = input.kind == Input::Kind::Key;
    if (!down && input.kind != Input::Kind::KeyUp) return false;
    const bool lost = !down && !input.key;  // the window lost the keyboard
    if (lost || input.key == VK_CONTROL) ctrl_ = down;
    if (lost || input.key == re::perf::kKey) {
        if (!down)
            held_ = false;
        else if (!held_)  // held down it repeats
            held_ = display.key(input.key, ctrl_);
        return down && held_;
    }
    return false;
}

std::vector<Input> Window::take_input() {
    std::vector<Input> out;
    out.swap(input_);
    if (fit_width_) {
        // Pointer positions are in the fitted frame, not in the window.
        int width = 0, height = 0;
        client_size(handle_, width, height);
        const Rect to = fit_rect(width, height, fit_width_, fit_height_);
        // The centre of the window pixel says which frame pixel is shown there; in the bars it is outside the frame.
        const auto in_frame = [](int at, int size, int shown) {
            return static_cast<int>(std::floor((at + 0.5) * size / shown));
        };
        if (to.width > 0 && to.height > 0)
            for (Input& input : out)
                if (input.kind == Input::Kind::Move || input.kind == Input::Kind::Click) {
                    input.x = in_frame(input.x - to.x, fit_width_, to.width);
                    input.y = in_frame(input.y - to.y, fit_height_, to.height);
                }
    }
    return out;
}

}  // namespace sz
