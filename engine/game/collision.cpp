#include "game/collision.h"

#include <algorithm>
#include <cmath>

namespace sz {
namespace {

constexpr float kCell = 256;    // side of a grid cell
constexpr float kLevel = 0.7f;  // a face whose normal is this upright is floor or ceiling, else wall
constexpr float kStride = 8;    // longest step of a ball at once, so that it never jumps through a wall

Vec3 minus(const Vec3& a, const Vec3& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
Vec3 plus(const Vec3& a, const Vec3& b, float t = 1) {
    return {a.x + b.x * t, a.y + b.y * t, a.z + b.z * t};
}
float dot(const Vec3& a, const Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
Vec3 cross(const Vec3& a, const Vec3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

int cell(float v) {
    return static_cast<int>(std::floor(v / kCell));
}
uint64_t key(int x, int y) {
    return static_cast<uint64_t>(static_cast<uint32_t>(x)) << 32 | static_cast<uint32_t>(y);
}

// The point of the triangle nearest to p (Ericson, Real-Time Collision Detection, 5.1.5).
Vec3 nearest(const Vec3& p, const Vec3& a, const Vec3& b, const Vec3& c) {
    const Vec3 ab = minus(b, a), ac = minus(c, a), ap = minus(p, a);
    const float d1 = dot(ab, ap), d2 = dot(ac, ap);
    if (d1 <= 0 && d2 <= 0) return a;
    const Vec3 bp = minus(p, b);
    const float d3 = dot(ab, bp), d4 = dot(ac, bp);
    if (d3 >= 0 && d4 <= d3) return b;
    const float vc = d1 * d4 - d3 * d2;
    if (vc <= 0 && d1 >= 0 && d3 <= 0) return plus(a, ab, d1 / (d1 - d3));
    const Vec3 cp = minus(p, c);
    const float d5 = dot(ab, cp), d6 = dot(ac, cp);
    if (d6 >= 0 && d5 <= d6) return c;
    const float vb = d5 * d2 - d1 * d6;
    if (vb <= 0 && d2 >= 0 && d6 <= 0) return plus(a, ac, d2 / (d2 - d6));
    const float va = d3 * d6 - d5 * d4;
    if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) return plus(b, minus(c, b), (d4 - d3) / ((d4 - d3) + (d5 - d6)));
    const float share = 1 / (va + vb + vc);
    return plus(plus(a, ab, vb * share), ac, vc * share);
}

}  // namespace

World::World(const std::vector<Vec3>& corners) {
    add(corners);
}

void World::remove(int part) {
    removed_[static_cast<size_t>(part)] = true;
}

int World::add(const std::vector<Vec3>& corners) {
    const int part = static_cast<int>(removed_.size());
    removed_.push_back(false);
    for (size_t i = 0; i + 3 <= corners.size(); i += 3) {
        const Vec3 &a = corners[i], &b = corners[i + 1], &c = corners[i + 2];
        Vec3 normal = cross(minus(b, a), minus(c, a));
        const float length = std::sqrt(dot(normal, normal));
        if (length < 1e-4f) continue;  // a line, nothing to stand on or to run into
        normal = {normal.x / length, normal.y / length, normal.z / length};
        const uint32_t at = static_cast<uint32_t>(triangles_.size());
        triangles_.push_back({a, b, c, normal, part});
        for (int x = cell(std::min({a.x, b.x, c.x})); x <= cell(std::max({a.x, b.x, c.x})); ++x)
            for (int y = cell(std::min({a.y, b.y, c.y})); y <= cell(std::max({a.y, b.y, c.y})); ++y)
                cells_[key(x, y)].push_back(at);
    }
    return part;
}

// The triangles of all cells the box touches; one that lies in several comes more than once.
template <class F>
void World::visit(float min_x, float min_y, float max_x, float max_y, F&& f) const {
    for (int x = cell(min_x); x <= cell(max_x); ++x)
        for (int y = cell(min_y); y <= cell(max_y); ++y) {
            const auto found = cells_.find(key(x, y));
            if (found == cells_.end()) continue;
            for (const uint32_t at : found->second)
                if (!removed_[static_cast<size_t>(triangles_[at].part)]) f(triangles_[at]);
        }
}

Vec3 World::slide(const Vec3& from, const Vec3& move, const std::vector<float>& heights, float radius) const {
    const int strides = 1 + static_cast<int>(std::sqrt(move.x * move.x + move.y * move.y) / kStride);
    Vec3 at = from;
    for (int stride = 0; stride < strides; ++stride) {
        const Vec3 before = at;
        at.x += move.x / static_cast<float>(strides);
        at.y += move.y / static_cast<float>(strides);
        // Pushed out of one wall, a ball can end up in the next: a few rounds, as in a corner.
        for (int round = 0; round < 4; ++round) {
            bool pushed = false;
            visit(at.x - radius, at.y - radius, at.x + radius, at.y + radius, [&](const Triangle& t) {
                if (std::fabs(t.normal.z) > kLevel) return;
                for (const float height : heights) {
                    const Vec3 middle = {at.x, at.y, at.z + height};
                    const Vec3 away = minus(middle, nearest(middle, t.a, t.b, t.c));
                    if (dot(away, away) >= radius * radius - 0.001f) continue;
                    // A wall stops only what runs into it, not what is leaving it (the original tests the same).
                    if (away.x * move.x + away.y * move.y > 0.001f) continue;
                    float x = away.x, y = away.y, flat = std::sqrt(x * x + y * y);
                    if (flat < 0.001f) {  // the middle lies in the wall: back to the side it came from
                        const Vec3 old = minus({before.x, before.y, before.z + height}, t.a);
                        const float side = dot(old, t.normal) < 0 ? -1.0f : 1.0f;
                        x = side * t.normal.x;
                        y = side * t.normal.y;
                        flat = std::sqrt(x * x + y * y);
                        if (flat < 0.001f) continue;
                    }
                    const float need = std::sqrt(std::max(radius * radius - away.z * away.z, 0.0f));
                    const float push = need - std::sqrt(away.x * away.x + away.y * away.y);
                    at.x += x / flat * push;
                    at.y += y / flat * push;
                    pushed = true;
                }
            });
            if (!pushed) break;
        }
    }
    return at;
}

// A ball lowered (`below`) or raised onto the faces: the height its underside comes to rest at.
// ponytail: from the nearest point of each face; a steep edge of a slope can be a little off.
bool World::level_face(float x, float y, float limit, float radius, bool below, float& height) const {
    bool found = false;
    visit(x - radius, y - radius, x + radius, y + radius, [&](const Triangle& t) {
        if (std::fabs(t.normal.z) <= kLevel) return;
        // The nearest point as seen from above, then the height of the face there.
        const Vec3 point = nearest({x, y, 0}, {t.a.x, t.a.y, 0}, {t.b.x, t.b.y, 0}, {t.c.x, t.c.y, 0});
        const float dx = point.x - x, dy = point.y - y, away = dx * dx + dy * dy;
        if (away > radius * radius) return;
        float z = t.a.z - (t.normal.x * (point.x - t.a.x) + t.normal.y * (point.y - t.a.y)) / t.normal.z;
        if (below ? z > limit : z < limit) return;
        const float round = radius - std::sqrt(radius * radius - away);  // off its middle the ball ends higher
        z += below ? -round : round;
        if (!found || (below ? z > height : z < height)) height = z;
        found = true;
    });
    return found;
}

bool World::floor(float x, float y, float top, float radius, float& height) const {
    return level_face(x, y, top, radius, true, height);
}

bool World::ceiling(float x, float y, float bottom, float radius, float& height) const {
    return level_face(x, y, bottom, radius, false, height);
}

float World::ray(const Vec3& from, const Vec3& to) const {
    float first = 1;
    const Vec3 along = minus(to, from);
    visit(std::min(from.x, to.x), std::min(from.y, to.y), std::max(from.x, to.x), std::max(from.y, to.y),
          [&](const Triangle& t) {
              // Moeller and Trumbore.
              const Vec3 e1 = minus(t.b, t.a), e2 = minus(t.c, t.a), p = cross(along, e2);
              const float det = dot(e1, p);
              if (std::fabs(det) < 1e-6f) return;
              const Vec3 s = minus(from, t.a), q = cross(s, e1);
              const float u = dot(s, p) / det, v = dot(along, q) / det, hit = dot(e2, q) / det;
              if (u >= 0 && v >= 0 && u + v <= 1 && hit >= 0 && hit < first) first = hit;
          });
    return first;
}

}  // namespace sz
