// One drawing interface, two implementations that produce the same pixels: Direct3D 9 and a software rasterizer
// shown with GDI (on macOS with SDL2, the only one there).
#pragma once
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

struct HWND__;  // NOLINT(bugprone-reserved-identifier): the type behind HWND

namespace re::perf {
class Display;
struct Image;
}  // namespace re::perf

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

struct DrawCounts {
    size_t calls = 0, vertices = 0;
};

struct Surface {
    int texture = 0;            // from add_texture()
    int light = -1;             // light map, multiplied with the texture; -1: none
    uint32_t shade = 0xFFFFFF;  // 0x00RRGGBB, the colour is multiplied with it
    uint8_t alpha = 255;        // of the whole polygon, used unless the blend is opaque
    Blend blend = Blend::Opaque;
    Depth depth = Depth::TestAndWrite;
    // Bump mapping, both or neither (-1): the slopes from add_slopes() lie over the texture and push the place where
    // `shine` is read, a texture that takes the place of the light: the colour is texture * shine, without `shade`,
    // `Vertex::add` and `light`. lu, lv of the corners are the place in `shine` (clamped).
    int slopes = -1, shine = -1;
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

// The size of a frame fitted to width x height (Renderer::fit()) and drawn `lines` high: 0 as high as the window shows
// it, but never below `height`; below 0 `height` itself. Without a fitted size it is the client area. `wide`: for a
// window wider than that aspect the frame has the window's, grown by the same number of pixels left and right.
inline Rect frame_size(int client_width, int client_height, int width, int height, int lines, bool wide = false) {
    if (width <= 0 || height <= 0) return {0, 0, client_width, client_height};
    Rect size = {0, 0, 0, 0};
    if (lines == 0) {
        const Rect shown = fit_rect(client_width, client_height, width, height);
        if (shown.height >= height) size = {0, 0, shown.width, shown.height};
    }
    if (!size.height) {
        if (lines <= 0) lines = height;
        size = {0, 0, static_cast<int>(static_cast<int64_t>(lines) * width / height), lines};
    }
    if (wide && client_height > 0) {
        const auto full = static_cast<int>(static_cast<int64_t>(size.height) * client_width / client_height);
        if (full > size.width) size.width += (full - size.width) / 2 * 2;
    }
    return size;
}

// The width of a picture `height` high that covers a window of that shape: `width`, and the same number of pixels left
// and right of it as far as the window is wider.
inline int wide_width(int client_width, int client_height, int width, int height) {
    if (client_width <= 0 || client_height <= 0) return width;
    const auto full =
        static_cast<int>((static_cast<int64_t>(height) * client_width + client_height - 1) / client_height);
    return full > width ? width + (full - width + 1) / 2 * 2 : width;
}

// The client area of a window for frames `lines` high in the aspect of width x height, 0: the largest whole multiple
// of that size. Never more than the room there is.
inline Rect window_size(int room_width, int room_height, int width, int height, int lines) {
    if (lines <= 0) {
        const int times = room_width / width < room_height / height ? room_width / width : room_height / height;
        lines = height * (times > 1 ? times : 1);
    }
    const Rect wanted = frame_size(0, 0, width, height, lines);
    if (wanted.width <= room_width && wanted.height <= room_height) return wanted;
    const Rect most = fit_rect(room_width, room_height, width, height);
    return {0, 0, most.width, most.height};
}

class Renderer {
public:
    static constexpr int kAsFitted = -1;
    virtual ~Renderer() = default;
    virtual const char* name() const = 0;
    // From now on a frame is width x height pixels and is shown as large as the window allows, in its aspect with black
    // bars (fit_rect). Without this a frame has the client size of the window.
    void fit(int width, int height) {
        fit_width_ = width;
        fit_height_ = height;
    }
    // A fitted frame is drawn `lines` pixels high in the same aspect, pictures stretched to match: see frame_size().
    // kAsFitted (the start) keeps the size of fit().
    void resolution(int lines) { lines_ = lines; }
    int lines() const { return lines_; }
    // A fitted frame takes the shape of a window that is wider, see frame_size(); pictures keep their size and stand in
    // the middle of it.
    void widescreen(bool on) { wide_ = on; }
    bool widescreen() const { return wide_; }
    // Of the frame, from begin_frame() on.
    int width() const { return width_; }
    int height() const { return height_; }
    // Every frame from now on is shown through gamma_ramp(gamma), all of it, as the original's display did it; 1
    // (the start) changes nothing. A captured frame is what is shown.
    virtual void gamma(float) {}
    // Every frame from now on is counted and shown with this display on top (nullptr: none). A captured frame never
    // has it.
    void performance(re::perf::Display* display) { performance_ = display; }
    void count_draws(DrawCounts* counts) { draw_counts_ = counts; }
    // Clears a frame (see fit()). False while nothing can be drawn (minimised, device lost).
    virtual bool begin_frame(uint32_t clear) = 0;
    virtual void draw(const Triangle* triangles, size_t count) = 0;
    // Takes a copy of width x height pixels 0xAARRGGBB, both sides powers of two; the handle counts from 0.
    // With `levels` above 1 the smaller ones follow in `pixels`, each side halved down to 1: what is drawn smaller
    // than the texture takes the nearest of them (mipmaps).
    virtual int add_texture(int width, int height, const uint32_t* pixels, int levels = 1) = 0;
    // A map of slopes for Surface::slopes: two values a texel, how far it pushes along u and v in 127ths of the shine
    // texture. Counts apart from add_texture(); -1: this renderer cannot do it.
    virtual int add_slopes(int /*width*/, int /*height*/, const int8_t* /*pairs*/, int /*levels*/) { return -1; }
    // Whether the scene draws with bump mapping what has a map of slopes; off at the start.
    void bump_mapping(bool on) { bumps_ = on; }
    bool bump_mapping() const { return bumps_; }
    virtual void drop_textures() = 0;
    // Convex polygon, textures filtered bilinearly within a level.
    virtual void polygon(const Vertex* vertices, int count, const Surface& surface) = 0;
    // Puts the picture over the top left of the frame, one pixel of it over one pixel of the size given to fit(). In a
    // widescreen frame the middle of a picture lies over the middle of the frame, see wide_width().
    virtual void picture(const Image& image) = 0;
    // Shows the frame; with `capture` also copies it out.
    virtual void end_frame(Image* capture = nullptr) = 0;

protected:
    void size_frame(int client_width, int client_height, int lines) {
        base_width_ = frame_size(client_width, client_height, fit_width_, fit_height_, lines).width;
        const Rect size = frame_size(client_width, client_height, fit_width_, fit_height_, lines, wide_);
        width_ = size.width;
        height_ = size.height;
    }
    // Pictures are drawn that much larger.
    float scale_x() const {
        return fit_width_ ? static_cast<float>(base_width_) / static_cast<float>(fit_width_) : 1.0f;
    }
    float scale_y() const { return fit_height_ ? static_cast<float>(height_) / static_cast<float>(fit_height_) : 1.0f; }
    // Where the left edge of a picture goes: outside of the frame or inside it in widescreen, else 0.
    float picture_left(int image_width) const {
        if (!wide_ || !fit_width_) return 0;
        return static_cast<float>(width_ - base_width_) / 2 -
               static_cast<float>(image_width - fit_width_) / 2 * scale_x();
    }
    // The part of the client area that shows the frame.
    // A widened frame has the shape of the window, but for a pixel: it takes all of it.
    Rect shown_rect(int client_width, int client_height) const {
        if (wide_ && width_ > base_width_) return {0, 0, client_width, client_height};
        return fit_rect(client_width, client_height, fit_width_, fit_height_);
    }

    // For end_frame(): counts the frame and gives what to draw over it, nullptr: nothing.
    const re::perf::Image* performance_picture();
    void record_draw(size_t vertices) {
        if (!draw_counts_) return;
        ++draw_counts_->calls;
        draw_counts_->vertices += vertices;
    }

    re::perf::Display* performance_ = nullptr;
    int fit_width_ = 0, fit_height_ = 0;
    int lines_ = kAsFitted, width_ = 0, height_ = 0;
    int base_width_ = 0;  // of the frame without widescreen
    bool wide_ = false, bumps_ = false;

private:
    DrawCounts* draw_counts_ = nullptr;
};

enum class RendererKind { Auto, D3d9, Gdi };

// nullptr with the reason in `error` when this machine has no usable Direct3D 9.
std::unique_ptr<Renderer> make_d3d9_renderer(HWND__* window, std::string& error);
std::unique_ptr<Renderer> make_soft_renderer(HWND__* window);
// Direct3D 9 unless GDI is asked for, falling back to GDI with the reason in the log.
std::unique_ptr<Renderer> make_renderer(HWND__* window, RendererKind kind);

}  // namespace sz
