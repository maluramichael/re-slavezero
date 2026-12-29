#include <algorithm>
#include <cstdlib>
#include <string>

#include "gfx/canvas.h"
#include "gfx/renderer.h"
#include "gfx/test_picture.h"
#include "platform.h"
#include "platform/window.h"
#include "re/perf.h"
#include "re/vk.h"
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

// GitHub's runners have no graphics card, their software Direct3D rounds differently: the two comparisons that are
// exact on a card are only reported there.
bool no_graphics_card() {
    return std::getenv("GITHUB_ACTIONS") != nullptr;
}

}  // namespace

// The performance display is drawn on the shown picture only: a captured frame is the same with and without it.
RE_TEST(gfx_performance_display_is_not_captured) {
    sz::Window window(L"test", 320, 240);
    window.pump();
    re::perf::Display& display = window.performance.display;
    display.set_level(re::perf::Level::Detailed);
    display.frame(0);
    display.frame(0.5);
    check(display.image(320, 240) != nullptr, "there is something to draw");
    const auto picture = sz::test_picture(320, 240);
    for (const auto kind : {sz::RendererKind::Gdi, sz::RendererKind::D3d9}) {
        const auto renderer = sz::make_renderer(window.handle(), kind);
        const sz::Image plain = render(*renderer, picture);
        renderer->performance(&display);
        check(differences(plain, render(*renderer, picture)) == 0, std::string(renderer->name()) + ": not captured");
    }
}

// Ctrl+F11 goes through the levels and the game gets neither that press nor its repeats; F11 alone is the game's.
RE_TEST(gfx_performance_display_key) {
    sz::Performance performance;
    const auto down = [&](int key) { return performance.takes({sz::Input::Kind::Key, 0, 0, key}); };
    const auto up = [&](int key) { return performance.takes({sz::Input::Kind::KeyUp, 0, 0, key}); };
    const auto at = [&](re::perf::Level level) { return performance.display.level() == level; };
    check(!down(re::kVkF11) && at(re::perf::Level::Off), "F11 alone is the game's");
    up(re::kVkF11);
    check(!down(re::kVkControl), "Ctrl is the game's");
    check(down(re::kVkF11) && at(re::perf::Level::Small), "small");
    check(down(re::kVkF11) && at(re::perf::Level::Small), "held down: the same level");
    up(re::kVkF11);
    check(down(re::kVkF11) && at(re::perf::Level::Detailed), "detailed");
    up(re::kVkF11);
    check(down(re::kVkF11) && at(re::perf::Level::Off), "off again");
    up(re::kVkF11);
    up(0);  // the window lost the keyboard
    check(!down(re::kVkF11) && at(re::perf::Level::Off), "Ctrl is not held any more");
    up(re::kVkF11);
    performance.display.set_allowed(false);
    down(re::kVkControl);
    check(!down(re::kVkF11) && at(re::perf::Level::Off), "nothing in test runs");
}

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

RE_TEST_WINDOWS(gfx_d3d9_matches_soft) {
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
        check(wrong == 0 || no_graphics_card(), label + ": same picture, differing pixels " + std::to_string(wrong));
    }
}

// A wall 1:1 to its texture, a floor leading away with a light map, something behind the wall, and both ways to let
// the floor show through. Exact equality is not to be had here: the chip interpolates and filters with its own
// precision, so single pixels may differ by a little.
// A floor that leads away, its texture with a colour for each level: the far part takes the smaller ones.
RE_TEST_WINDOWS(gfx_mipmaps_d3d9_matches_soft) {
    sz::Window window(L"test", 320, 240);
    window.pump();
    const uint32_t colours[] = {0xFFFF0000u, 0xFF00FF00u, 0xFF0000FFu, 0xFFFFFF00u,
                                0xFF00FFFFu, 0xFFFF00FFu, 0xFFFFFFFFu};
    std::vector<uint32_t> chain;
    for (int level = 0; level < 7; ++level) chain.insert(chain.end(), (64 >> level) * (64 >> level), colours[level]);
    const auto draw = [&](sz::Renderer& renderer) {
        const int texture = renderer.add_texture(64, 64, chain.data(), 7);
        sz::Image image;
        if (!renderer.begin_frame(0)) return image;
        const sz::Vertex floor[4] = {{145, 40, 0.1f, 0, 0, 0, 0},
                                     {175, 40, 0.1f, 4, 0, 0, 0},
                                     {310, 230, 1, 4, 4, 0, 0},
                                     {10, 230, 1, 0, 4, 0, 0}};
        renderer.polygon(floor, 4, {texture});
        renderer.end_frame(&image);
        return image;
    };
    sz::Image hard;
    {
        std::string error;
        const auto d3d9 = sz::make_d3d9_renderer(window.handle(), error);
        check(d3d9 != nullptr, "Direct3D 9 device " + error);
        if (!d3d9) return;
        hard = draw(*d3d9);
    }
    const auto soft = sz::make_soft_renderer(window.handle());
    const sz::Image image = draw(*soft);
    check(image.width == 320 && hard.width == 320, "two pictures");
    if (image.width != 320 || hard.width != 320) return;
    size_t drawn = 0, off = 0;
    for (size_t i = 0; i < image.pixels.size(); ++i) {
        drawn += image.pixels[i] != 0;
        off += image.pixels[i] != hard.pixels[i];
    }
    // The bands meet within a row or two of each other.
    check(off * 20 <= drawn || no_graphics_card(),
          "same levels, pixels off " + std::to_string(off) + " of " + std::to_string(drawn));
    const auto at = [&](int x, int y) { return image.pixels[static_cast<size_t>(y) * 320 + x]; };
    check(at(160, 228) == 0xFF0000, "the largest level nearest: " + std::to_string(at(160, 228)));
    check(at(160, 45) != 0xFF0000 && at(160, 45) != 0x00FF00, "a small level far away: " + std::to_string(at(160, 45)));
}

RE_TEST_WINDOWS(gfx_textured_d3d9_matches_soft) {
    sz::Window window(L"test", 320, 240);
    window.pump();
    std::vector<uint32_t> checker, ramp;
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            checker.push_back(((x / 4 + y / 4) % 2 ? 0x80FF8040u : 0xFF2060C0u));
            ramp.push_back(0xFF000000u | static_cast<uint32_t>(x * 8) * 0x010101u);
        }
    const auto draw = [&](sz::Renderer& renderer) {
        const int texture = renderer.add_texture(32, 32, checker.data());
        const int light = renderer.add_texture(32, 32, ramp.data());
        const auto quad = [&](float x, float y, float w, float h, float depth, const sz::Surface& surface) {
            const sz::Vertex corners[4] = {{x, y, depth, 0, 0, 0, 0},
                                           {x + w, y, depth, w / 32, 0, 1, 0},
                                           {x + w, y + h, depth, w / 32, h / 32, 1, 1},
                                           {x, y + h, depth, 0, h / 32, 0, 1}};
            renderer.polygon(corners, 4, surface);
        };
        sz::Image image;
        if (!renderer.begin_frame(sz::kTestBackground)) return image;
        const sz::Vertex floor[4] = {{120, 100, 0.1f, 0, 0, 0, 0},
                                     {200, 100, 0.1f, 8, 0, 1, 0},
                                     {310, 230, 1, 8, 8, 1, 1},
                                     {10, 230, 1, 0, 8, 0, 1}};
        renderer.polygon(floor, 4, {texture, light});
        quad(20, 20, 64, 64, 0.5f, {texture});
        quad(40, 40, 64, 64, 0.25f, {light});  // behind the wall: only where the wall is not
        quad(100, 140, 64, 64, 1, {texture, -1, 255, 128, sz::Blend::Alpha, sz::Depth::Test});
        quad(200, 140, 64, 64, 1, {texture, -1, 128, 255, sz::Blend::Alpha, sz::Depth::Test});
        sz::Surface tinted{texture};
        tinted.shade = 0x80FF40;
        quad(240, 20, 32, 32, 1, tinted);
        // Light of the corners on top of the shade, up to white.
        sz::Surface dim{texture};
        dim.shade = 0x404040;
        const sz::Vertex lit[4] = {{240, 60, 1, 0, 0, 0, 0, 0x404040},
                                   {272, 60, 1, 1, 0, 0, 0, 0x404040},
                                   {272, 92, 1, 1, 1, 0, 0, 0xFFFFFF},
                                   {240, 92, 1, 0, 1, 0, 0, 0xFFFFFF}};
        renderer.polygon(lit, 4, dim);
        renderer.end_frame(&image);
        return image;
    };
    sz::Image hard;
    {
        std::string error;
        const auto d3d9 = sz::make_d3d9_renderer(window.handle(), error);
        check(d3d9 != nullptr, "Direct3D 9 device " + error);
        if (!d3d9) return;
        hard = draw(*d3d9);
    }
    const auto soft = sz::make_soft_renderer(window.handle());
    const sz::Image image = draw(*soft);
    check(image.width == 320 && hard.width == 320, "two pictures");
    if (image.width != 320 || hard.width != 320) return;
    size_t off = 0, far_off = 0;
    for (size_t i = 0; i < image.pixels.size(); ++i) {
        int worst = 0;
        for (int shift = 0; shift <= 16; shift += 8)
            worst = std::max(worst, std::abs(static_cast<int>(image.pixels[i] >> shift & 255) -
                                             static_cast<int>(hard.pixels[i] >> shift & 255)));
        off += worst > 3;
        far_off += worst > 48;
    }
    check(off * 100 <= image.pixels.size() && far_off * 1000 <= image.pixels.size(),
          "nearly the same picture, pixels off " + std::to_string(off) + ", far off " + std::to_string(far_off));
    const auto at = [&](int x, int y) { return image.pixels[static_cast<size_t>(y) * 320 + x]; };
    check(at(21, 21) == 0x2060C0 && at(25, 21) == 0xFF8040, "texture 1:1 on the wall");
    check(at(241, 60) == 0x103162, "shade and corner light add up: " + std::to_string(at(241, 60)));
    check(at(245, 21) == 0x808010, "shaded channel by channel");
    check(at(45, 45) == at(21 + 24 % 8, 21 + 24 % 8), "the nearer wall covers what is drawn after it");
}

// The Gamma setting goes over the whole shown frame, also after the frame changed its size.
RE_TEST_WINDOWS(gfx_gamma_d3d9_matches_soft) {
    sz::Window window(L"test", 320, 240);
    window.pump();
    sz::Image source;
    source.width = 256;
    source.height = 4;
    for (int i = 0; i < source.width * source.height; ++i) {
        const uint32_t v = static_cast<uint32_t>(i % 256);
        source.pixels.push_back(v << 16 | (255 - v) << 8 | (i / 256 == 0 ? v : 64u));
    }
    const auto show = [&](sz::Renderer& renderer, int width, int height, float gamma) {
        renderer.gamma(gamma);
        renderer.fit(width, height);
        sz::Image image;
        if (renderer.begin_frame(0x404040)) {
            renderer.picture(source);
            renderer.end_frame(&image);
        }
        return image;
    };
    std::string error;
    const auto d3d9 = sz::make_d3d9_renderer(window.handle(), error);
    check(d3d9 != nullptr, "Direct3D 9 device " + error);
    if (!d3d9) return;
    const auto soft = sz::make_soft_renderer(window.handle());
    for (const auto& [width, height] : {std::pair{320, 240}, std::pair{256, 128}}) {
        const sz::Image hard = show(*d3d9, width, height, 1.866667f);
        const sz::Image image = show(*soft, width, height, 1.866667f);
        check(image.width == width && differences(hard, image) == 0,
              "same picture, differing pixels " + std::to_string(differences(hard, image)));
    }
    const sz::Image bright = show(*soft, 320, 240, 1.866667f);
    check(bright.pixels[0] == 0x00FF00 && bright.pixels[255] == 0xFF00FF, "black and white stay");
    check(bright.pixels[static_cast<size_t>(320) * 100] == 0x797979,
          "grey 64 becomes 121: " + std::to_string(bright.pixels[static_cast<size_t>(320) * 100]));
    check(show(*d3d9, 320, 240, 1.0f).pixels == show(*soft, 320, 240, 1.0f).pixels, "gamma 1 is off again");
    check(show(*soft, 320, 240, 1.0f).pixels[static_cast<size_t>(320) * 100] == 0x404040, "gamma 1 changes nothing");
}

// The menu is composed in memory: both renderers have to show it pixel for pixel.
RE_TEST_WINDOWS(gfx_picture_same_in_both_renderers) {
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

// A fitted frame keeps its size however the window is shaped; the window turns pointer positions into it.
RE_TEST(gfx_fit_keeps_the_frame_size) {
    const sz::Rect wide = sz::fit_rect(1000, 500, 640, 480), tall = sz::fit_rect(320, 600, 640, 480);
    check(wide.width == 666 && wide.height == 500 && wide.x == 167 && wide.y == 0, "bars left and right");
    check(tall.width == 320 && tall.height == 240 && tall.x == 0 && tall.y == 180, "bars above and below");
    sz::Window window(L"test", 300, 150);
    window.pump();
    window.fit(100, 100);
    // Shown as 150x150 from x 75, factor 1.5: the centre of a window pixel says which frame pixel it shows.
    window.take_input();
    for (const int x : {74, 75, 76, 79, 224}) click(window, x, x - 75);
    std::vector<int> hit;
    for (const sz::Input& input : window.take_input())
        if (input.kind == sz::Input::Kind::Click) hit.insert(hit.end(), {input.x, input.y});
    check(hit == std::vector<int>{-1, -1, 0, 0, 1, 1, 3, 3, 99, 99}, "clicks at the edges of frame pixels");
    std::string error;
    const auto d3d9 = sz::make_d3d9_renderer(window.handle(), error);
#ifdef _WIN32
    check(d3d9 != nullptr, "Direct3D 9 device " + error);
#endif
    const auto soft = sz::make_soft_renderer(window.handle());
    for (sz::Renderer* renderer : {d3d9.get(), soft.get()}) {
        if (!renderer) continue;
        renderer->fit(100, 100);
        const sz::Image image = render(*renderer, {});
        check(image.width == 100 && image.height == 100, std::string(renderer->name()) + ": frame of the fitted size");
    }
}

RE_TEST(gfx_frame_and_window_sizes) {
    const auto is = [](const sz::Rect& size, int width, int height) {
        return size.width == width && size.height == height;
    };
    check(is(sz::frame_size(1920, 1080, 640, 480, 0), 1440, 1080), "as shown");
    check(is(sz::frame_size(300, 1000, 640, 480, 0), 640, 480), "as shown, never below the fitted size");
    check(is(sz::frame_size(1920, 1080, 640, 480, 600), 800, 600), "a chosen height");
    check(is(sz::frame_size(1920, 1080, 640, 480, sz::Renderer::kAsFitted), 640, 480), "as fitted");
    check(is(sz::frame_size(1000, 500, 0, 0, 0), 1000, 500), "not fitted: the client area");
    check(is(sz::window_size(1900, 1009, 640, 480, 0), 1280, 960), "the largest whole multiple");
    check(is(sz::window_size(500, 400, 640, 480, 0), 500, 375), "a small screen");
    check(is(sz::window_size(1900, 1009, 640, 480, 768), 1024, 768), "the chosen size");
    check(is(sz::window_size(1900, 1009, 640, 480, 1440), 1345, 1009), "no more than the screen has room for");
    check(is(sz::frame_size(1920, 1080, 640, 480, 0, true), 1920, 1080), "widescreen: the window's shape");
    check(is(sz::frame_size(1920, 1080, 640, 480, 600, true), 1066, 600), "widescreen: the same on both sides");
    check(is(sz::frame_size(1600, 1200, 640, 480, 0, true), 1600, 1200), "widescreen: 4:3 stays");
    check(is(sz::frame_size(1000, 1200, 640, 480, 0, true), 1000, 750), "widescreen: a narrow window keeps bars");
    check(sz::wide_width(1920, 1080, 640, 480) == 854 && sz::wide_width(1600, 1200, 640, 480) == 640 &&
              sz::wide_width(1000, 1200, 640, 480) == 640,
          "the width of the pictures");
}

// A fitted frame drawn larger: both renderers stretch the picture over it, its see-through parts too.
RE_TEST_WINDOWS(gfx_resolution_stretches_the_picture_in_both_renderers) {
    sz::Window window(L"test", 320, 240);
    window.pump();
    sz::Image source;
    source.width = 160;
    source.height = 120;
    for (int y = 0; y < source.height; ++y)
        for (int x = 0; x < source.width; ++x) {
            // Left half solid, right half lets the frame through.
            const uint32_t below = x < 80 ? 0u : 0x80000000u;
            source.pixels.push_back(below | static_cast<uint32_t>((x / 8 + y / 8) % 2 ? 0x604020 : 0x102030 + x % 16));
        }
    for (const int lines : {120, 200, 240}) {
        const auto show = [&](sz::Renderer& renderer) {
            renderer.fit(160, 120);
            renderer.resolution(lines);
            sz::Image image;
            if (renderer.begin_frame(0x404040)) {
                renderer.picture(source);
                renderer.end_frame(&image);
            }
            return image;
        };
        const std::string label = std::to_string(lines) + " lines: ";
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
        check(image.width == lines * 4 / 3 && image.height == lines && hard.width == image.width, label + "size");
        if (hard.pixels.size() != image.pixels.size()) return;
        size_t off = 0;
        for (size_t i = 0; i < image.pixels.size(); ++i)
            for (int shift = 0; shift <= 16; shift += 8)
                off += std::abs(static_cast<int>(image.pixels[i] >> shift & 255) -
                                static_cast<int>(hard.pixels[i] >> shift & 255)) > 3;
        check(off == 0, label + "same picture, channels off " + std::to_string(off));
        // The last pixel is the last one of the picture over the frame, not something beside it in the texture.
        const uint32_t last = image.pixels.back(), end = source.pixels.back();
        check((last & 0xFF) >= (end & 0xFF) + 0x1F && (last & 0xFF) <= (end & 0xFF) + 0x21,
              label + "covered to the edge: " + std::to_string(last));
    }
}

// A widescreen frame: a picture stands with its middle over the middle, at the same size as without.
RE_TEST_WINDOWS(gfx_widescreen_centres_the_picture_in_both_renderers) {
    sz::Window window(L"test", 480, 240);
    window.pump();
    sz::Image source;
    source.width = 160;
    source.height = 120;
    for (int y = 0; y < source.height; ++y)
        for (int x = 0; x < source.width; ++x)
            source.pixels.push_back(static_cast<uint32_t>((x / 8 + y / 8) % 2 ? 0x604020 : 0x102030 + x % 16));
    sz::Image whole = source;
    sz::widen(whole, sz::wide_width(480, 240, 160, 120), 0x800000);
    check(whole.width == 240 && whole.pixels[0] == 0x800000 && whole.pixels[40] == source.pixels[0], "widened");
    for (const int lines : {120, 240}) {
        const int side = lines / 3;  // of the frame, left and right of the 4:3 part
        for (const sz::Image* picture : {&source, &whole}) {
            const auto show = [&](sz::Renderer& renderer, bool wide) {
                renderer.fit(160, 120);
                renderer.resolution(lines);
                renderer.widescreen(wide);
                sz::Image image;
                if (renderer.begin_frame(0x404040)) {
                    renderer.picture(wide ? *picture : source);
                    renderer.end_frame(&image);
                }
                return image;
            };
            const std::string label =
                std::to_string(lines) + " lines, picture " + std::to_string(picture->width) + ": ";
            sz::Image hard;
            {
                std::string error;
                const auto d3d9 = sz::make_d3d9_renderer(window.handle(), error);
                check(d3d9 != nullptr, "Direct3D 9 device " + error);
                if (!d3d9) return;
                hard = show(*d3d9, true);
            }
            const auto soft = sz::make_soft_renderer(window.handle());
            const sz::Image narrow = show(*soft, false), wide = show(*soft, true);
            check(wide.width == lines * 2 && wide.height == lines && hard.width == wide.width, label + "size");
            if (hard.pixels.size() != wide.pixels.size() || narrow.width != lines * 4 / 3) return;
            size_t off = 0, moved = 0;
            for (size_t i = 0; i < wide.pixels.size(); ++i)
                for (int shift = 0; shift <= 16; shift += 8)
                    off += std::abs(static_cast<int>(wide.pixels[i] >> shift & 255) -
                                    static_cast<int>(hard.pixels[i] >> shift & 255)) > 3;
            check(off == 0, label + "same picture, channels off " + std::to_string(off));
            // Without the outermost columns: stretched, the wider picture blends its neighbour into them.
            for (int y = 0; y < lines; ++y)
                for (int x = 2; x < narrow.width - 2; ++x)
                    moved += narrow.pixels[static_cast<size_t>(y) * narrow.width + x] !=
                             wide.pixels[static_cast<size_t>(y) * wide.width + side + x];
            check(moved == 0, label + "the middle as in 4:3, pixels off " + std::to_string(moved));
            const uint32_t corner = picture == &whole ? 0x800000u : 0x404040u;
            check(wide.pixels[0] == corner && wide.pixels[static_cast<size_t>(wide.width) - 1] == corner,
                  label + "the sides");
        }
    }
}

// Bump mapping: a dome of slopes on a flat texture under a round light, tilted in depth, small and large.
sz::Image bumps_drawn(sz::Renderer& renderer) {
    constexpr int kSide = 64;
    std::vector<uint32_t> color, light;
    std::vector<int8_t> slopes;
    for (int y = 0; y < kSide; ++y)
        for (int x = 0; x < kSide; ++x) {
            color.push_back(x < kSide / 2 ? 0xFF80C0FFu : 0xFFFFFFFFu);
            const int dx = x - kSide / 2, dy = y - kSide / 2;
            light.push_back(0xFF000000u |
                            static_cast<uint32_t>(std::max(0, 255 - (dx * dx + dy * dy) / 4)) * 0x010101u);
            slopes.push_back(static_cast<int8_t>(dx));
            slopes.push_back(static_cast<int8_t>(dy));
        }
    const int texture = renderer.add_texture(kSide, kSide, color.data());
    const int shine = renderer.add_texture(kSide, kSide, light.data());
    sz::Surface surface{texture};
    surface.slopes = renderer.add_slopes(kSide, kSide, slopes.data(), 1);
    surface.shine = shine;
    surface.shade = 0;  // the light takes its place
    sz::Image image;
    if (surface.slopes < 0 || !renderer.begin_frame(sz::kTestBackground)) return image;
    const sz::Vertex near_by[4] = {{10, 10, 1, 0, 0, 0.5f, 0.5f},
                                   {138, 10, 1, 1, 0, 0.5f, 0.5f},
                                   {138, 138, 1, 1, 1, 0.5f, 0.5f},
                                   {10, 138, 1, 0, 1, 0.5f, 0.5f}};
    renderer.polygon(near_by, 4, surface);
    // What follows must not keep the third texture.
    const sz::Vertex plain[4] = {{10, 160, 1, 0, 0}, {74, 160, 1, 1, 0}, {74, 224, 1, 1, 1}, {10, 224, 1, 0, 1}};
    renderer.polygon(plain, 4, {texture, shine});
    const sz::Vertex tilted[4] = {{180, 40, 0.3f, 0, 0, 0.3f, 0.3f},
                                  {240, 40, 0.3f, 1, 0, 0.7f, 0.3f},
                                  {300, 220, 1, 1, 1, 0.7f, 0.7f},
                                  {120, 220, 1, 0, 1, 0.3f, 0.7f}};
    renderer.polygon(tilted, 4, surface);
    renderer.end_frame(&image);
    return image;
}

RE_TEST(gfx_bumps_push_the_light) {
    sz::Window window(L"test", 320, 240);
    const auto soft = sz::make_soft_renderer(window.handle());
    const sz::Image image = bumps_drawn(*soft);
    check(image.width == 320, "picture");
    if (image.width != 320) return;
    const auto at = [&](int x, int y) { return image.pixels[static_cast<size_t>(y) * 320 + x]; };
    check((at(76, 74) & 255) > 245, "flat in the middle: the brightest light");
    check((at(130, 74) & 255) < (at(100, 74) & 255), "a slope looks at darker light");
    check((at(76, 130) & 255) < (at(76, 100) & 255), "up and down as well");
    check((at(20, 74) >> 16 & 255) < (at(20, 74) & 255), "the colour of the texture stays");
}

RE_TEST_WINDOWS(gfx_bumps_d3d9_match_soft) {
    sz::Window window(L"test", 320, 240);
    window.pump();
    sz::Image hard;
    {
        std::string error;
        const auto d3d9 = sz::make_d3d9_renderer(window.handle(), error);
        check(d3d9 != nullptr, "Direct3D 9 device " + error);
        if (!d3d9) return;
        hard = bumps_drawn(*d3d9);
    }
    const sz::Image image = bumps_drawn(*sz::make_soft_renderer(window.handle()));
    check(image.width == 320 && hard.width == 320, "two pictures");
    if (image.width != 320 || hard.width != 320) return;
    size_t off = 0, far_off = 0;
    for (size_t i = 0; i < image.pixels.size(); ++i) {
        int worst = 0;
        for (int shift = 0; shift <= 16; shift += 8)
            worst = std::max(worst, std::abs(static_cast<int>(image.pixels[i] >> shift & 255) -
                                             static_cast<int>(hard.pixels[i] >> shift & 255)));
        off += worst > 8;
        far_off += worst > 48;
    }
    check(off * 100 <= image.pixels.size() && far_off * 1000 <= image.pixels.size(),
          "nearly the same picture, pixels off " + std::to_string(off) + ", far off " + std::to_string(far_off));
}
