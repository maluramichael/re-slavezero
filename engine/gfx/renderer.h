// One drawing interface, two implementations that produce the same pixels: Direct3D 9 and a software rasterizer
// shown with GDI.
#pragma once
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

struct HWND__;  // NOLINT(bugprone-reserved-identifier): the type behind HWND

namespace sz {

struct Image {
    int width = 0, height = 0;
    // 0x00RRGGBB, rows from the top. In a picture for Renderer::picture() the high byte says how much of what lies
    // below shows through (0: nothing, kClear: everything); the colour is already multiplied with the rest.
    std::vector<uint32_t> pixels;
};
constexpr uint32_t kClear = 0xFF000000;

// Flat coloured screen triangle. Pixel (i, j) covers [i, i+1) x [j, j+1) and is drawn when its centre is inside,
// shared edges follow the top-left rule. Coordinates are rounded to 1/16 pixel, either winding is drawn.
struct Triangle {
    float x[3], y[3];
    uint32_t color;  // 0x00RRGGBB
};

inline float snap16(float v) {
    return static_cast<float>(static_cast<int>(v * 16.0f + (v < 0 ? -0.5f : 0.5f))) / 16.0f;
}

// Corner of a textured polygon. Position in pixels as above; depth is near plane / distance along the view, so 1 at
// the near plane and smaller further away. u, v place the texture (repeating), lu, lv the light map (clamped).
struct Vertex {
    float x, y, depth;
    float u, v, lu, lv;
    uint32_t add = 0;  // 0x00RRGGBB, light of this corner on top of Surface::shade
};

// The colour of a corner: both together, each channel up to white.
inline uint32_t corner_shade(uint32_t shade, uint32_t add) {
    uint32_t out = 0;
    for (int shift = 0; shift < 24; shift += 8) {
        const uint32_t sum = (shade >> shift & 255) + (add >> shift & 255);
        out |= (sum < 255 ? sum : 255) << shift;
    }
    return out;
}

enum class Blend : uint8_t { Opaque, Alpha };
enum class Depth : uint8_t { TestAndWrite, Test, Off };

struct Surface {
    int texture = 0;            // from add_texture()
    int light = -1;             // light map, multiplied with the texture; -1: none
    uint32_t shade = 0xFFFFFF;  // 0x00RRGGBB, the colour is multiplied with it
    uint8_t alpha = 255;        // of the whole polygon, used unless the blend is opaque
    Blend blend = Blend::Opaque;
    Depth depth = Depth::TestAndWrite;
};

// The table of the original's Gamma setting, as d3d.dll builds it for the display: 255 * (c/255)^(1/gamma), cut off.
inline std::array<uint8_t, 256> gamma_ramp(float gamma) {
    std::array<uint8_t, 256> ramp;
    for (int i = 0; i < 256; ++i)
        ramp[i] = static_cast<uint8_t>(255.0 * std::pow(i * (1.0 / 255.0), 1.0 / static_cast<double>(gamma)));
    return ramp;
}

struct Rect {
    int x, y, width, height;
};

// The largest picture of the aspect width x height that fits a client area, centred.
inline Rect fit_rect(int client_width, int client_height, int width, int height) {
    if (client_width <= 0 || client_height <= 0 || width <= 0 || height <= 0)
        return {0, 0, client_width, client_height};
    const bool wide = static_cast<int64_t>(client_width) * height > static_cast<int64_t>(client_height) * width;
    const int w = wide ? static_cast<int>(static_cast<int64_t>(client_height) * width / height) : client_width;
    const int h = wide ? client_height : static_cast<int>(static_cast<int64_t>(client_width) * height / width);
    return {(client_width - w) / 2, (client_height - h) / 2, w, h};
}

class Renderer {
public:
    virtual ~Renderer() = default;
    virtual const char* name() const = 0;
    // From now on a frame is exactly width x height pixels and is shown as large as the window allows, in its
    // aspect with black bars (fit_rect). Without this a frame has the client size of the window.
    virtual void fit(int, int) {}
    // Every frame from now on is shown through gamma_ramp(gamma), all of it, as the original's display did it; 1
    // (the start) changes nothing. A captured frame is what is shown.
    virtual void gamma(float) {}
    // Clears a frame (see fit()). False while nothing can be drawn (minimised, device lost).
    virtual bool begin_frame(uint32_t clear) = 0;
    virtual void draw(const Triangle* triangles, size_t count) = 0;
    // Takes a copy of width x height pixels 0xAARRGGBB, both sides powers of two; the handle counts from 0.
    // With `levels` above 1 the smaller ones follow in `pixels`, each side halved down to 1: what is drawn smaller
    // than the texture takes the nearest of them (mipmaps).
    virtual int add_texture(int width, int height, const uint32_t* pixels, int levels = 1) = 0;
    virtual void drop_textures() = 0;
    // Convex polygon, textures filtered bilinearly within a level.
    virtual void polygon(const Vertex* vertices, int count, const Surface& surface) = 0;
    // Puts the picture over the top left of the frame, one pixel to one pixel.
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
