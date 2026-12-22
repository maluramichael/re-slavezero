#include "scene/flare.h"

#include <algorithm>
#include <cmath>

#include "scene/scene.h"

namespace sz {
namespace {

constexpr float kLampRadius = 5;  // it counts as seen while a ball of this size touches the view
constexpr float kGlowSize = 0.1f;

// Where a ghost lies: steps of a quarter of the way from the lamp to the middle of the picture; the lamp's colour and
// strength are multiplied.
struct Kind {
    int frame, steps;
    float size, opacity;
    Vec3 color;
};
constexpr Kind kGhosts[] = {
    {2, 1, 0.15f, 0.4f, {1.1f, 0.9f, 1.1f}}, {1, 2, 0.04f, 0.2f, {1, 0.7f, 1.2f}},
    {1, 3, 0.15f, 0.1f, {1.4f, 0.3f, 1}},    {2, 6, 0.1f, 0.1f, {0.8f, 1.1f, 0.9f}},
    {1, 7, 0.12f, 0.08f, {1.1f, 1, 0.9f}},   {1, 8, 0.1f, 0.12f, {0.8f, 1.2f, 1}},
    {2, 9, 0.16f, 0.3f, {1, 0.6f, 1}},       {1, 10, 0.05f, 0.09f, {1.1f, 1, 0.8f}},
    {1, 11, 0.03f, 0.2f, {1.1f, 1, 0.8f}},
};

float dot(const Vec3& a, const Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

}  // namespace

float flare_strength(const Lamp& lamp, const Matrix& place, const Camera& camera) {
    const float range = lamp.reach * lamp.power;  // from further away there is no flare
    if (!(lamp.flags & (kLampGlow | kLampGhosts)) || range <= 0) return 0;
    const float* m = place.m;
    const Vec3 to = {m[12] - camera.position.x, m[13] - camera.position.y, m[14] - camera.position.z};
    const float distance = std::sqrt(dot(to, to));
    if (distance > range || distance <= 0) return 0;
    if (lamp.flags & kLampSpot) {
        const float along = dot(to, {m[8], m[9], m[10]}) / distance;
        if (along <= 0 || std::acos(std::min(along, 1.0f)) > lamp.outer) return 0;
    }
    // The picture is 4:3 and 90 degrees wide.
    const float ahead = dot(to, camera.forward), side = std::abs(dot(to, camera.right)),
                height = std::abs(dot(to, camera.up));
    if (ahead <= 0 || (side - ahead) * 0.70710678f > kLampRadius || (height - 0.75f * ahead) * 0.8f > kLampRadius)
        return 0;
    return 1 - distance / range;
}

std::vector<Ghost> flare_ghosts(const Lamp& lamp, float strength, float x, float y) {
    std::vector<Ghost> out;
    const Vec3& c = lamp.colour;
    if (lamp.flags & kLampGlow) out.push_back({0, x, y, kGlowSize, strength, c});
    if (!(lamp.flags & kLampGhosts)) return out;
    for (const Kind& kind : kGhosts) {
        const float way = 0.25f * static_cast<float>(kind.steps);
        out.push_back({kind.frame,
                       x + (0.5f - x) * way,
                       y + (0.5f - y) * way,
                       kind.size,
                       strength * kind.opacity,
                       {std::min(c.x * kind.color.x, 1.0f), std::min(c.y * kind.color.y, 1.0f),
                        std::min(c.z * kind.color.z, 1.0f)}});
    }
    return out;
}

}  // namespace sz
