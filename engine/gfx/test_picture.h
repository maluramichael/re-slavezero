// What the skeleton shows until there is game content: a fan of triangles with shared, slanted edges, so that
// any difference between the two renderers is visible.
#pragma once
#include <cmath>
#include <vector>

#include "gfx/renderer.h"

namespace sz {

constexpr uint32_t kTestBackground = 0x101418;

inline std::vector<Triangle> test_picture(int width, int height) {
    constexpr int kSpokes = 24;
    constexpr float kStep = 6.2831853f / kSpokes;
    const auto w = static_cast<float>(width), h = static_cast<float>(height);
    const float cx = w / 2, cy = h / 2, radius = (w < h ? w : h) * 0.45f;
    std::vector<Triangle> out;
    for (int i = 0; i < kSpokes; ++i) {
        const float a = static_cast<float>(i) * kStep, b = static_cast<float>(i + 1) * kStep;
        const uint32_t color = i % 2 ? 0xC41E24u + static_cast<uint32_t>(i) * 0x000400u : 0xE8E4D8u;
        out.push_back({{cx, cx + radius * std::cos(a), cx + radius * std::cos(b)},
                       {cy, cy + radius * std::sin(a), cy + radius * std::sin(b)},
                       color});
    }
    // Reaches beyond the left and bottom edge: clipping.
    out.push_back({{-20.0f, width * 0.2f, -20.0f}, {height * 0.7f, height + 20.0f, height + 20.0f}, 0x2E6F9Eu});
    return out;
}

}  // namespace sz
