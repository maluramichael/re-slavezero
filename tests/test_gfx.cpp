#include <windows.h>

#include <string>

#include "gfx/renderer.h"
#include "gfx/test_picture.h"
#include "platform/window.h"
#include "re/test.h"

using re::test::check;

namespace {

sz::Image render(sz::Renderer& renderer, const std::vector<sz::Triangle>& triangles) {
    sz::Image image;
    if (renderer.begin_frame(sz::kTestBackground)) {
        renderer.draw(triangles.data(), triangles.size());
        renderer.end_frame(&image);
    }
    return image;
}

size_t differences(const sz::Image& a, const sz::Image& b) {
    if (a.width != b.width || a.height != b.height || a.pixels.size() != b.pixels.size())
        return static_cast<size_t>(-1);
    size_t count = 0;
    for (size_t i = 0; i < a.pixels.size(); ++i) count += a.pixels[i] != b.pixels[i];
    return count;
}

}  // namespace

// Two triangles sharing a diagonal fill exactly their rectangle: no gap, nothing twice.
RE_TEST(gfx_soft_top_left) {
    sz::Window window(L"test", 200, 100);  // Windows has a minimum window width
    const auto soft = sz::make_soft_renderer(window.handle());
    const std::vector<sz::Triangle> first = {{{4.5f, 20.5f, 4.5f}, {4.5f, 4.5f, 20.5f}, 0xFF0000u}};
    const std::vector<sz::Triangle> second = {{{20.5f, 20.5f, 4.5f}, {4.5f, 20.5f, 20.5f}, 0x00FF00u}};
    const sz::Image a = render(*soft, first), b = render(*soft, second);
    size_t both = 0, red = 0, green = 0;
    for (size_t i = 0; i < a.pixels.size() && i < b.pixels.size(); ++i) {
        const bool in_a = a.pixels[i] == 0xFF0000u, in_b = b.pixels[i] == 0x00FF00u;
        both += in_a && in_b;
        red += in_a;
        green += in_b;
    }
    check(a.width == 200 && a.height == 100, "picture of the client size");
    check(both == 0, "no pixel in both triangles");
    // Edges through pixel centres: rows and columns 4 to 19 belong to the rectangle, 20 does not.
    check(red + green == 16 * 16, "rectangle covered: " + std::to_string(red + green));
}

RE_TEST(gfx_d3d9_matches_soft) {
    for (const auto& size : {std::pair<int, int>{640, 480}, {317, 211}}) {
        const std::string label = std::to_string(size.first) + "x" + std::to_string(size.second);
        sz::Window window(L"test", size.first, size.second);
        window.pump();
        const auto picture = sz::test_picture(size.first, size.second);
        sz::Image hard;
        {
            std::string error;
            const auto d3d9 = sz::make_d3d9_renderer(window.handle(), error);
            check(d3d9 != nullptr, label + ": Direct3D 9 device " + error);
            if (!d3d9) return;
            hard = render(*d3d9, picture);
        }
        const auto soft = sz::make_soft_renderer(window.handle());
        const sz::Image image = render(*soft, picture);
        check(image.width == size.first && image.height == size.second, label + ": client size");
        const size_t wrong = differences(hard, image);
        check(wrong == 0, label + ": same picture, differing pixels " + std::to_string(wrong));
    }
}

// The menu is composed in memory: both renderers have to show it pixel for pixel.
RE_TEST(gfx_picture_same_in_both_renderers) {
    sz::Window window(L"test", 320, 240);
    window.pump();
    sz::Image source;
    source.width = 301;  // no power of two, smaller than the window
    source.height = 199;
    for (int y = 0; y < source.height; ++y)
        for (int x = 0; x < source.width; ++x)
            source.pixels.push_back(static_cast<uint32_t>(x % 256 << 16 | y % 256 << 8 | (x + y) % 256));
    const auto show = [&](sz::Renderer& renderer) {
        sz::Image image;
        if (renderer.begin_frame(sz::kTestBackground)) {
            renderer.picture(source);
            renderer.end_frame(&image);
        }
        return image;
    };
    sz::Image hard;
    {
        std::string error;
        const auto d3d9 = sz::make_d3d9_renderer(window.handle(), error);
        check(d3d9 != nullptr, "Direct3D 9 device " + error);
        if (!d3d9) return;
        hard = show(*d3d9);
    }
    const auto soft = sz::make_soft_renderer(window.handle());
    const sz::Image image = show(*soft);
    check(differences(hard, image) == 0, "same picture, differing pixels " + std::to_string(differences(hard, image)));
    check(image.width == 320 && image.pixels[0] == source.pixels[0] && image.pixels[320 + 1] == source.pixels[302] &&
              image.pixels[319] == sz::kTestBackground,
          "one pixel to one pixel, the rest stays cleared");
}
