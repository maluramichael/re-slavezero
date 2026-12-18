#include <windows.h>

#include <algorithm>
#include <utility>

#include "gfx/renderer.h"

namespace sz {
namespace {

class SoftRenderer : public Renderer {
public:
    explicit SoftRenderer(HWND window) : window_(window) {}

    const char* name() const override { return "gdi"; }

    bool begin_frame(uint32_t clear) override {
        RECT client = {};
        GetClientRect(window_, &client);
        frame_.width = client.right;
        frame_.height = client.bottom;
        frame_.pixels.assign(static_cast<size_t>(client.right) * client.bottom, clear);
        return !frame_.pixels.empty();
    }

    void draw(const Triangle* triangles, size_t count) override {
        for (size_t i = 0; i < count; ++i) fill(triangles[i]);
    }

    void picture(const Image& image) override {
        const int columns = std::min(image.width, frame_.width), rows = std::min(image.height, frame_.height);
        for (int row = 0; row < rows; ++row)
            std::copy_n(&image.pixels[static_cast<size_t>(row) * image.width], columns,
                        &frame_.pixels[static_cast<size_t>(row) * frame_.width]);
    }

    void end_frame(Image* capture) override {
        BITMAPINFO info = {};
        info.bmiHeader.biSize = sizeof(info.bmiHeader);
        info.bmiHeader.biWidth = frame_.width;
        info.bmiHeader.biHeight = -frame_.height;  // top-down
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        HDC dc = GetDC(window_);
        SetDIBitsToDevice(dc, 0, 0, frame_.width, frame_.height, 0, 0, 0, frame_.height, frame_.pixels.data(), &info,
                          DIB_RGB_COLORS);
        ReleaseDC(window_, dc);
        if (capture) *capture = frame_;
    }

private:
    // Edge functions in 1/16 pixel, evaluated at pixel centres.
    // ponytail: tests every pixel of the bounding box; step the edges incrementally once real scenes are drawn.
    void fill(const Triangle& t) {
        int64_t x[3], y[3];
        for (int i = 0; i < 3; ++i) {
            x[i] = static_cast<int64_t>(snap16(t.x[i]) * 16.0f);
            y[i] = static_cast<int64_t>(snap16(t.y[i]) * 16.0f);
        }
        const int64_t area = (x[1] - x[0]) * (y[2] - y[0]) - (y[1] - y[0]) * (x[2] - x[0]);
        if (area == 0) return;
        if (area < 0) {  // make it clockwise on screen
            std::swap(x[1], x[2]);
            std::swap(y[1], y[2]);
        }
        int64_t dx[3], dy[3], least[3];
        for (int i = 0; i < 3; ++i) {
            const int j = (i + 1) % 3;
            dx[i] = x[j] - x[i];
            dy[i] = y[j] - y[i];
            // A pixel exactly on an edge belongs to the triangle only on its top or left edges.
            least[i] = (dy[i] < 0 || (dy[i] == 0 && dx[i] > 0)) ? 0 : 1;
        }
        const auto pixel = [](int64_t v, int limit) {
            return static_cast<int>(std::max<int64_t>(0, std::min<int64_t>(limit, v / 16)));
        };
        const int left = pixel(std::min({x[0], x[1], x[2]}), frame_.width);
        const int right = pixel(std::max({x[0], x[1], x[2]}) + 15, frame_.width);
        const int top = pixel(std::min({y[0], y[1], y[2]}), frame_.height);
        const int bottom = pixel(std::max({y[0], y[1], y[2]}) + 15, frame_.height);
        for (int row = top; row < bottom; ++row) {
            uint32_t* out = &frame_.pixels[static_cast<size_t>(row) * frame_.width];
            for (int col = left; col < right; ++col) {
                const int64_t cx = col * 16 + 8, cy = row * 16 + 8;
                bool inside = true;
                for (int i = 0; i < 3 && inside; ++i) inside = dx[i] * (cy - y[i]) - dy[i] * (cx - x[i]) >= least[i];
                if (inside) out[col] = t.color;
            }
        }
    }

    HWND window_;
    Image frame_;
};

}  // namespace

std::unique_ptr<Renderer> make_soft_renderer(HWND__* window) {
    return std::make_unique<SoftRenderer>(window);
}

}  // namespace sz
