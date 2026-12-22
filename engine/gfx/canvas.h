// 2D drawing into a picture in memory, which either renderer puts over the frame as it is (Image, kClear).
#pragma once
#include "assets/menu_data.h"
#include "gfx/renderer.h"

namespace sz {

void fill_rect(Image& target, int x, int y, int width, int height, uint32_t color);
// Makes the picture `width` wide, what it holds in the middle and `color` left and right of it.
void widen(Image& image, int width, uint32_t color);
// The texels [u, u+uw) x [v, v+vh) stretched over [x, x+w) x [y, y+h): filtered bilinearly, multiplied with `color`
// and blended with the texel alpha times `opacity`. Pixels are sampled at whole coordinates, as the original (Direct3D
// 6) does.
void draw_texture(Image& target, const Texture& texture, float u, float v, float uw, float vh, float x, float y,
                  float w, float h, uint32_t color, float opacity = 1);
// A line of the font's glyphs, left edge at x, middle of its height at y, scaled by sx and sy.
void draw_text(Image& target, const Texture& glyphs, const Font& font, const std::string& text, float x, float y,
               float sx, float sy, uint32_t color, float opacity = 1);

}  // namespace sz
