#include "gfx/canvas.h"

#include <algorithm>
#include <cmath>

namespace sz {
namespace {

// Alpha, red, green, blue of the texture at (x, y) in texels, texel centres at .5, clamped at the edges.
void sample(const Texture& t, float x, float y, float out[4]) {
    x -= 0.5f;
    y -= 0.5f;
    const float left = std::floor(x), top = std::floor(y);
    const float fx = x - left, fy = y - top;
    const auto texel = [&](int col, int row) {
        col = std::max(0, std::min(t.width - 1, col));
        row = std::max(0, std::min(t.height - 1, row));
        return t.pixels[static_cast<size_t>(row) * t.width + col];
    };
    const int col = static_cast<int>(left), row = static_cast<int>(top);
    const uint32_t p[4] = {texel(col, row), texel(col + 1, row), texel(col, row + 1), texel(col + 1, row + 1)};
    const float weight[4] = {(1 - fx) * (1 - fy), fx * (1 - fy), (1 - fx) * fy, fx * fy};
    for (int c = 0; c < 4; ++c) {
        out[c] = 0;
        for (int i = 0; i < 4; ++i) out[c] += weight[i] * static_cast<float>(p[i] >> (24 - 8 * c) & 255);
    }
}

}  // namespace

void widen(Image& image, int width, uint32_t color) {
    if (width <= image.width) return;
    const auto row = static_cast<size_t>(image.width);
    std::vector<uint32_t> out(static_cast<size_t>(width) * image.height, color);
    for (int y = 0; y < image.height; ++y)
        std::copy_n(
            image.pixels.begin() + static_cast<std::ptrdiff_t>(row * y), row,
            out.begin() + static_cast<std::ptrdiff_t>(static_cast<size_t>(width) * y + (width - image.width) / 2));
    image.pixels = std::move(out);
    image.width = width;
}

void fill_rect(Image& target, int x, int y, int width, int height, uint32_t color) {
    for (int row = std::max(0, y); row < std::min(target.height, y + height); ++row)
        for (int col = std::max(0, x); col < std::min(target.width, x + width); ++col)
            target.pixels[static_cast<size_t>(row) * target.width + col] = color;
}

void draw_texture(Image& target, const Texture& texture, float u, float v, float uw, float vh, float x, float y,
                  float w, float h, uint32_t color, float opacity) {
    if (w <= 0 || h <= 0 || texture.pixels.empty()) return;
    const int left = std::max(0, static_cast<int>(std::ceil(x)));
    const int right = std::min(target.width, static_cast<int>(std::ceil(x + w)));
    const int top = std::max(0, static_cast<int>(std::ceil(y)));
    const int bottom = std::min(target.height, static_cast<int>(std::ceil(y + h)));
    for (int row = top; row < bottom; ++row) {
        const float ty = v + (static_cast<float>(row) - y) / h * vh;
        for (int col = left; col < right; ++col) {
            float argb[4];
            sample(texture, u + (static_cast<float>(col) - x) / w * uw, ty, argb);
            const float alpha = argb[0] / 255.0f * opacity;
            if (alpha <= 0) continue;
            uint32_t& pixel = target.pixels[static_cast<size_t>(row) * target.width + col];
            // What lies below the picture still shows through only as far as this texel lets it.
            uint32_t mixed = static_cast<uint32_t>(std::lround(static_cast<float>(pixel >> 24) * (1 - alpha))) << 24;
            for (int shift = 16, c = 1; shift >= 0; shift -= 8, ++c) {
                const float front = argb[c] * static_cast<float>(color >> shift & 255) / 255.0f;
                const float back = static_cast<float>(pixel >> shift & 255);
                mixed |= static_cast<uint32_t>(std::lround(front * alpha + back * (1 - alpha))) << shift;
            }
            pixel = mixed;
        }
    }
}

void draw_text(Image& target, const Texture& glyphs, const Font& font, const std::string& text, float x, float y,
               float sx, float sy, uint32_t color, float opacity) {
    const float height = static_cast<float>(font.height);
    for (const char c : text) {
        const Glyph& glyph = font.glyphs[static_cast<uint8_t>(c)];
        const float wide = static_cast<float>(c == ' ' ? font.space : glyph.width);
        if (c != ' ' && glyph.width > 0)
            draw_texture(target, glyphs, static_cast<float>(glyph.x), static_cast<float>(glyph.y), wide, height, x,
                         y - height * sy / 2, wide * sx, height * sy, color, opacity);
        x += wide * sx;
    }
}

}  // namespace sz
