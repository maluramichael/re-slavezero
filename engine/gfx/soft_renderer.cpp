#include <algorithm>
#include <cmath>
#include <utility>

#include "gfx/renderer.h"
#include "platform/window.h"
#include "re/perf.h"

namespace sz {
namespace {

struct Pixels {
    int width, height;
    std::vector<uint32_t> argb;
};

// Bilinear, texel centres at .5; out is alpha, red, green, blue in 0..255.
void sample(const Pixels& t, float u, float v, bool repeat, int out[4]) {
    const float x = u * static_cast<float>(t.width) - 0.5f, y = v * static_cast<float>(t.height) - 0.5f;
    const float left = std::floor(x), top = std::floor(y);
    const int fx = static_cast<int>((x - left) * 256.0f), fy = static_cast<int>((y - top) * 256.0f);
    int col[2] = {static_cast<int>(left), static_cast<int>(left) + 1};
    int row[2] = {static_cast<int>(top), static_cast<int>(top) + 1};
    for (int i = 0; i < 2; ++i) {  // sides are powers of two
        col[i] = repeat ? col[i] & (t.width - 1) : std::max(0, std::min(t.width - 1, col[i]));
        row[i] = repeat ? row[i] & (t.height - 1) : std::max(0, std::min(t.height - 1, row[i]));
    }
    const uint32_t p[4] = {t.argb[row[0] * t.width + col[0]], t.argb[row[0] * t.width + col[1]],
                           t.argb[row[1] * t.width + col[0]], t.argb[row[1] * t.width + col[1]]};
    const int weight[4] = {(256 - fx) * (256 - fy), fx * (256 - fy), (256 - fx) * fy, fx * fy};
    for (int c = 0; c < 4; ++c) {
        int sum = 32768;
        for (int i = 0; i < 4; ++i) sum += weight[i] * static_cast<int>(p[i] >> (24 - 8 * c) & 255);
        out[c] = sum >> 16;
    }
}

// Calls put(column, row, weights of the three corners) for every pixel of the triangle inside width x height:
// edge functions in 1/16 pixel, evaluated at pixel centres.
template <class Put>
void raster(const float (&px)[3], const float (&py)[3], int width, int height, const Put& put) {
    int64_t x[3], y[3];
    int corner[3] = {0, 1, 2};
    for (int i = 0; i < 3; ++i) {
        x[i] = static_cast<int64_t>(snap16(px[i]) * 16.0f);
        y[i] = static_cast<int64_t>(snap16(py[i]) * 16.0f);
    }
    int64_t area = (x[1] - x[0]) * (y[2] - y[0]) - (y[1] - y[0]) * (x[2] - x[0]);
    if (area == 0) return;
    if (area < 0) {  // make it clockwise on screen
        std::swap(x[1], x[2]);
        std::swap(y[1], y[2]);
        std::swap(corner[1], corner[2]);
        area = -area;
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
    const int left = pixel(std::min({x[0], x[1], x[2]}), width);
    const int right = pixel(std::max({x[0], x[1], x[2]}) + 15, width);
    const int top = pixel(std::min({y[0], y[1], y[2]}), height);
    const int bottom = pixel(std::max({y[0], y[1], y[2]}) + 15, height);
    const float share = 1.0f / static_cast<float>(area);
    for (int row = top; row < bottom; ++row) {
        int64_t edge[3];
        for (int i = 0; i < 3; ++i) edge[i] = dx[i] * (row * 16 + 8 - y[i]) - dy[i] * (left * 16 + 8 - x[i]);
        for (int col = left; col < right; ++col) {
            if (edge[0] >= least[0] && edge[1] >= least[1] && edge[2] >= least[2]) {
                // The edge from corner i faces corner i + 2.
                float weight[3];
                for (int i = 0; i < 3; ++i) weight[corner[(i + 2) % 3]] = static_cast<float>(edge[i]) * share;
                put(col, row, weight);
            }
            for (int i = 0; i < 3; ++i) edge[i] -= dy[i] * 16;
        }
    }
}

// The picture sx by sy times as large, as Direct3D 9 stretches a texture: bilinear, edges clamped, every channel on
// its own. `x0` is where its left edge lies; the result starts at column `first` of the frame.
Image stretched(const Image& from, float sx, float sy, float x0, int& first_column) {
    Image out;
    first_column = std::max(0, static_cast<int>(std::ceil(x0 - 0.5f)));
    out.width = static_cast<int>(std::ceil(static_cast<float>(from.width) * sx + x0 - 0.5f)) - first_column;
    out.height = static_cast<int>(std::ceil(static_cast<float>(from.height) * sy - 0.5f));
    out.pixels.resize(static_cast<size_t>(out.width) * out.height);
    // The two texels around the centre of pixel `at`, and the weight of the second in 256ths.
    const auto around = [](float at, float scale, int size, int& first, int& second) {
        const float texel = (at + 0.5f) / scale - 0.5f;
        const float inside = std::max(0.0f, std::min(static_cast<float>(size - 1), texel));
        first = static_cast<int>(inside);
        second = std::min(first + 1, size - 1);
        return static_cast<uint32_t>((inside - static_cast<float>(first)) * 256.0f);
    };
    // Two channels at a time: each lands in the upper byte of its 16 bits.
    const auto mix = [](uint32_t a, uint32_t b, uint32_t weight) {
        const uint32_t even = ((a & 0xFF00FF) * (256 - weight) + (b & 0xFF00FF) * weight + 0x800080) >> 8;
        const uint32_t odd = (a >> 8 & 0xFF00FF) * (256 - weight) + (b >> 8 & 0xFF00FF) * weight + 0x800080;
        return (even & 0xFF00FF) | (odd & 0xFF00FF00);
    };
    for (int row = 0; row < out.height; ++row) {
        int top, bottom;
        const uint32_t down = around(static_cast<float>(row), sy, from.height, top, bottom);
        const uint32_t* upper = &from.pixels[static_cast<size_t>(top) * from.width];
        const uint32_t* lower = &from.pixels[static_cast<size_t>(bottom) * from.width];
        for (int col = 0; col < out.width; ++col) {
            int left, right;
            const uint32_t along = around(static_cast<float>(first_column + col) - x0, sx, from.width, left, right);
            out.pixels[static_cast<size_t>(row) * out.width + col] =
                mix(mix(upper[left], upper[right], along), mix(lower[left], lower[right], along), down);
        }
    }
    return out;
}

class SoftRenderer : public Renderer {
public:
    explicit SoftRenderer(HWND__* window) : window_(window) {}

    const char* name() const override { return "gdi"; }

    bool begin_frame(uint32_t clear) override {
        int width = 0, height = 0;
        client_size(window_, width, height);
        if (width <= 0 || height <= 0) return false;
        // ponytail: following the window would cost a multiple of the CPU time; only a chosen height is drawn larger.
        size_frame(width, height, lines_ == 0 ? kAsFitted : lines_);
        frame_.width = width_;
        frame_.height = height_;
        frame_.pixels.assign(static_cast<size_t>(frame_.width) * frame_.height, clear);
        depth_.assign(frame_.pixels.size(), 0.0f);
        return true;
    }

    void draw(const Triangle* triangles, size_t count) override {
        for (size_t i = 0; i < count; ++i) fill(triangles[i]);
    }

    int add_texture(int width, int height, const uint32_t* pixels, int levels) override {
        std::vector<Pixels> texture;
        for (int i = 0; i < levels; ++i) {
            const size_t size = static_cast<size_t>(width) * height;
            texture.push_back({width, height, {pixels, pixels + size}});
            pixels += size;
            width = std::max(1, width / 2);
            height = std::max(1, height / 2);
        }
        textures_.push_back(std::move(texture));
        return static_cast<int>(textures_.size()) - 1;
    }

    int add_slopes(int width, int height, const int8_t* pairs, int levels) override {
        std::vector<Pixels> map;
        for (int i = 0; i < levels; ++i) {
            const size_t size = static_cast<size_t>(width) * height;
            Pixels level{width, height, std::vector<uint32_t>(size)};
            for (uint32_t& texel : level.argb) {  // as red and green, 128 is flat
                texel = static_cast<uint32_t>(pairs[0] + 128) << 16 | static_cast<uint32_t>(pairs[1] + 128) << 8;
                pairs += 2;
            }
            map.push_back(std::move(level));
            width = std::max(1, width / 2);
            height = std::max(1, height / 2);
        }
        slopes_.push_back(std::move(map));
        return static_cast<int>(slopes_.size()) - 1;
    }

    void drop_textures() override {
        textures_.clear();
        slopes_.clear();
    }

    void polygon(const Vertex* vertices, int count, const Surface& surface) override {
        for (int i = 2; i < count; ++i) textured(vertices[0], vertices[i - 1], vertices[i], surface);
    }

    void picture(const Image& image) override {
        const float x0 = picture_left(image.width);
        if (scale_x() == 1.0f && scale_y() == 1.0f) return compose(image, static_cast<int>(x0));
        int first = 0;
        const Image larger = stretched(image, scale_x(), scale_y(), x0, first);
        compose(larger, first);
    }

    void gamma(float value) override {
        ramp_on_ = value != 1.0f;
        ramp_ = gamma_ramp(value);
    }

    // `left`: the column of the frame that the picture's first one goes to.
    void compose(const Image& image, int left) {
        const int columns = std::min(image.width, frame_.width - left), rows = std::min(image.height, frame_.height);
        for (int row = 0; row < rows; ++row) {
            const uint32_t* from = &image.pixels[static_cast<size_t>(row) * image.width];
            uint32_t* to = &frame_.pixels[static_cast<size_t>(row) * frame_.width];
            for (int col = std::max(0, -left); col < columns; ++col) {
                const uint32_t below = from[col] >> 24;
                uint32_t color = from[col] & 0xFFFFFF;
                if (below) {
                    color = 0;
                    for (int shift = 0; shift < 24; shift += 8)
                        color |= std::min(255u, (from[col] >> shift & 255) +
                                                    ((to[left + col] >> shift & 255) * below + 127) / 255)
                                 << shift;
                }
                to[left + col] = color;
            }
        }
    }

    void end_frame(Image* capture) override {
        if (ramp_on_)
            for (uint32_t& pixel : frame_.pixels)
                pixel = static_cast<uint32_t>(ramp_[pixel >> 16 & 255]) << 16 |
                        static_cast<uint32_t>(ramp_[pixel >> 8 & 255]) << 8 | ramp_[pixel & 255];
        int width = 0, height = 0;
        client_size(window_, width, height);
        const Rect to = shown_rect(width, height);
        const re::perf::Image* meter = performance_picture();
        if (meter) {  // on a copy: the frame stays as the game drew it
            shown_ = frame_;
            re::perf::blend(*meter, shown_.pixels.data(), shown_.width, shown_.height, shown_.width);
        }
        show_pixels(window_, meter ? shown_ : frame_,
                    fit_width_ ? to : Rect{to.x, to.y, frame_.width, frame_.height});
        if (capture) *capture = frame_;
    }

private:
    void fill(const Triangle& t) {
        raster(t.x, t.y, frame_.width, frame_.height, [&](int col, int row, const float*) {
            frame_.pixels[static_cast<size_t>(row) * frame_.width + col] = t.color;
        });
    }

    void textured(const Vertex& a, const Vertex& b, const Vertex& c, const Surface& surface) {
        const Vertex* corner[3] = {&a, &b, &c};
        const float x[3] = {a.x, b.x, c.x}, y[3] = {a.y, b.y, c.y};
        const std::vector<Pixels>& texture = textures_[surface.texture];
        const Pixels* light = surface.light >= 0 ? &textures_[surface.light].front() : nullptr;
        const std::vector<Pixels>* slopes = surface.slopes >= 0 ? &slopes_[surface.slopes] : nullptr;
        const Pixels* shine = slopes ? &textures_[surface.shine].front() : nullptr;
        // u/w, v/w and 1/w change evenly over the screen: their slopes along x and y tell how many texels a step of
        // one pixel crosses, and with that the level.
        float slope[3][2] = {};
        if (texture.size() > 1) {
            float sx[3], sy[3];
            for (int i = 0; i < 3; ++i) {
                sx[i] = snap16(x[i]);
                sy[i] = snap16(y[i]);
            }
            const float x1 = sx[1] - sx[0], x2 = sx[2] - sx[0], y1 = sy[1] - sy[0], y2 = sy[2] - sy[0];
            const float area = x1 * y2 - x2 * y1;
            if (area == 0) return;
            for (int k = 0; k < 3; ++k) {
                const auto value = [&](int i) {
                    return corner[i]->depth * (k == 0 ? corner[i]->u : k == 1 ? corner[i]->v : 1.0f);
                };
                const float one = value(1) - value(0), two = value(2) - value(0);
                slope[k][0] = (one * y2 - two * y1) / area;
                slope[k][1] = (two * x1 - one * x2) / area;
            }
        }
        float shade[3][3];  // red, green, blue of each corner, half a step up so that cutting off rounds
        for (int i = 0; i < 3; ++i) {
            const uint32_t color = corner_shade(surface.shade, corner[i]->add);
            for (int k = 0; k < 3; ++k) shade[i][k] = static_cast<float>(color >> (16 - 8 * k) & 255) + 0.5f;
        }
        raster(x, y, frame_.width, frame_.height, [&](int col, int row, const float* weight) {
            const size_t at = static_cast<size_t>(row) * frame_.width + col;
            float depth = 0, u = 0, v = 0, lu = 0, lv = 0, red = 0, green = 0, blue = 0;
            for (int i = 0; i < 3; ++i) {
                const float w = weight[i] * corner[i]->depth;
                depth += w;
                u += w * corner[i]->u;
                v += w * corner[i]->v;
                lu += w * corner[i]->lu;
                lv += w * corner[i]->lv;
                red += w * shade[i][0];
                green += w * shade[i][1];
                blue += w * shade[i][2];
            }
            if (surface.depth != Depth::Off && depth < depth_[at]) return;
            if (surface.depth == Depth::TestAndWrite) depth_[at] = depth;
            const float distance = 1.0f / depth;
            int argb[4];
            size_t level = 0;
            if (texture.size() > 1) {
                // Texels crossed by a step of one pixel to the right and one down.
                float du[2], dv[2];
                for (int axis = 0; axis < 2; ++axis) {
                    du[axis] = (slope[0][axis] - u * distance * slope[2][axis]) * distance *
                               static_cast<float>(texture[0].width);
                    dv[axis] = (slope[1][axis] - v * distance * slope[2][axis]) * distance *
                               static_cast<float>(texture[0].height);
                }
                // The longer axis of the ellipse that a pixel covers in the texture, squared.
                const float a = du[0] * du[0] + du[1] * du[1], c = dv[0] * dv[0] + dv[1] * dv[1];
                const float b = du[0] * dv[0] + du[1] * dv[1];
                const float crossed = (a + c) * 0.5f + std::sqrt((a - c) * (a - c) * 0.25f + b * b);
                // The nearest level: n from 2^(n - 1/2) texels per pixel on.
                for (float from = 2; level + 1 < texture.size() && crossed >= from; from *= 4) ++level;
            }
            sample(texture[level], u * distance, v * distance, true, argb);
            const auto times = [&](const Pixels& map, float at_u, float at_v) {
                int lit[4];
                sample(map, at_u, at_v, false, lit);
                for (int i = 1; i < 4; ++i) argb[i] = (argb[i] * lit[i] + 127) / 255;
            };
            if (slopes) {
                int push[4];
                sample((*slopes)[std::min(level, slopes->size() - 1)], u * distance, v * distance, true, push);
                times(*shine, lu * distance + static_cast<float>(push[1] - 128) / 127,
                      lv * distance + static_cast<float>(push[2] - 128) / 127);
            } else {
                const float tint[3] = {red, green, blue};
                for (int i = 1; i < 4; ++i)
                    argb[i] = (argb[i] * std::min(static_cast<int>(tint[i - 1] * distance), 255) + 127) / 255;
                if (light) times(*light, lu * distance, lv * distance);
            }
            uint32_t& out = frame_.pixels[at];
            const int alpha = (argb[0] * surface.alpha + 127) / 255;
            uint32_t color = 0;
            for (int i = 1, shift = 16; i < 4; ++i, shift -= 8) {
                const int below = static_cast<int>(out >> shift & 255);
                int value = argb[i];
                if (surface.blend == Blend::Alpha) value = (value * alpha + below * (255 - alpha) + 127) / 255;
                color |= static_cast<uint32_t>(value) << shift;
            }
            out = color;
        });
    }

    HWND__* window_;
    Image frame_;
    Image shown_;  // the frame with the performance display on it
    std::array<uint8_t, 256> ramp_ = {};
    bool ramp_on_ = false;
    std::vector<float> depth_;
    std::vector<std::vector<Pixels>> textures_, slopes_;  // the levels of each, the largest first
};

}  // namespace

std::unique_ptr<Renderer> make_soft_renderer(HWND__* window) {
    return std::make_unique<SoftRenderer>(window);
}

}  // namespace sz
