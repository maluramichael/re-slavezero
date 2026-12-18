// One drawing interface, two implementations that produce the same pixels: Direct3D 9 and a software rasterizer
// shown with GDI.
#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

struct HWND__;  // NOLINT(bugprone-reserved-identifier): the type behind HWND

namespace sz {

struct Image {
    int width = 0, height = 0;
    std::vector<uint32_t> pixels;  // 0x00RRGGBB, rows from the top
};

// Flat coloured screen triangle. Pixel (i, j) covers [i, i+1) x [j, j+1) and is drawn when its centre is inside,
// shared edges follow the top-left rule. Coordinates are rounded to 1/16 pixel, either winding is drawn.
struct Triangle {
    float x[3], y[3];
    uint32_t color;  // 0x00RRGGBB
};

inline float snap16(float v) {
    return static_cast<float>(static_cast<int>(v * 16.0f + (v < 0 ? -0.5f : 0.5f))) / 16.0f;
}

class Renderer {
public:
    virtual ~Renderer() = default;
    virtual const char* name() const = 0;
    // Clears a frame of the window's client size. False while nothing can be drawn (minimised, device lost).
    virtual bool begin_frame(uint32_t clear) = 0;
    virtual void draw(const Triangle* triangles, size_t count) = 0;
    // Copies the picture to the top left of the frame, one pixel to one pixel.
    virtual void picture(const Image& image) = 0;
    // Shows the frame; with `capture` also copies it out.
    virtual void end_frame(Image* capture = nullptr) = 0;
};

enum class RendererKind { Auto, D3d9, Gdi };

// nullptr with the reason in `error` when this machine has no usable Direct3D 9.
std::unique_ptr<Renderer> make_d3d9_renderer(HWND__* window, std::string& error);
std::unique_ptr<Renderer> make_soft_renderer(HWND__* window);
// Direct3D 9 unless GDI is asked for, falling back to GDI with the reason in the log.
std::unique_ptr<Renderer> make_renderer(HWND__* window, RendererKind kind);

}  // namespace sz
