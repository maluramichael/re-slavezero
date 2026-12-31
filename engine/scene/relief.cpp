#include "scene/relief.h"

#include <algorithm>
#include <cmath>

namespace sz {

std::vector<int8_t> slopes_of(const Texture& heights) {
    std::vector<int8_t> out;
    out.reserve((heights.pixels.size() + heights.smaller.size()) * 2);
    const uint32_t* level = heights.pixels.data();
    int width = heights.width, height = heights.height;
    for (int i = 0; i < heights.levels; ++i) {
        const auto at = [&](int x, int y) { return static_cast<int>(level[y * width + x] & 255); };
        // The difference is cut to a byte, so a cliff of more than 127 turns round (d3d.dll 0x100057d0).
        const auto fall = [](int from, int to) { return ((from - to + 128) & 255) - 128; };
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x) {
                const int here = at(x, y);
                // The files hold the bottom row first and Texture the top one: the next row is the one above, and v
                // runs the other way.
                const int right = fall(here, x + 1 < width ? at(x + 1, y) : here);
                const int next = fall(here, y > 0 ? at(x, y - 1) : here);
                out.push_back(static_cast<int8_t>(std::max(right, -127)));
                out.push_back(static_cast<int8_t>(std::min(-next, 127)));
            }
        level = i == 0 ? heights.smaller.data() : level + static_cast<size_t>(width) * height;
        width = std::max(1, width / 2);
        height = std::max(1, height / 2);
    }
    return out;
}

void shine_at(const Vec3& normal, const Vec3& right, const Vec3& up, float& u, float& v) {
    u = (1 + normal.x * right.x + normal.y * right.y + normal.z * right.z) / 2;
    v = (1 - normal.x * up.x - normal.y * up.y - normal.z * up.z) / 2;
    // Normals of the files hold uninitialised memory: such a corner reads the middle.
    if (!(std::fabs(u) <= 8 && std::fabs(v) <= 8)) u = v = 0.5f;
}

}  // namespace sz
