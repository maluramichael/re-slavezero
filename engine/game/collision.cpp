#include "game/collision.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace sz {
namespace {

constexpr float kCell = 256;    // side of a grid cell
constexpr float kLevel = 0.7f;  // a face whose normal is this upright is floor or ceiling, else wall
// Far beyond the real levels: a face outside would fill the grid with more cells than there is memory.
constexpr float kFar = 1e7f, kWidest = 1 << 18;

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

// A broken level can put a face, a start or a ball anywhere, also nowhere (not a number): the end of the grid then.
int cell(float v) {
    return static_cast<int>(std::floor((v > -kFar ? std::min(v, kFar) : -kFar) / kCell));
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
        Vec3 normal = cross(minus(c, a), minus(b, a));  // out of the face: level corners go clockwise
        const float length = std::sqrt(dot(normal, normal));
        if (length < 1e-4f) continue;  // a line, nothing to stand on or to run into
        normal = {normal.x / length, normal.y / length, normal.z / length};
        const uint32_t at = static_cast<uint32_t>(triangles_.size());
        const float low_x = std::min({a.x, b.x, c.x}), high_x = std::max({a.x, b.x, c.x});
        const float low_y = std::min({a.y, b.y, c.y}), high_y = std::max({a.y, b.y, c.y});
        // Also what is no number fails here.
        if (!(low_x >= -kFar && high_x <= kFar && low_y >= -kFar && high_y <= kFar && high_x - low_x <= kWidest &&
              high_y - low_y <= kWidest))
            throw std::runtime_error("broken level: a face too large or too far out");
        triangles_.push_back({a, b, c, normal, part, low_x, low_y, high_x, high_y});
        for (int x = cell(low_x); x <= cell(high_x); ++x)
            for (int y = cell(low_y); y <= cell(high_y); ++y) cells_[key(x, y)].push_back(at);
    }
    ends_.push_back(triangles_.size());
    return part;
}

// Straight up and down the cells stay what they were.
void World::raise(int part, float dz) {
    const size_t p = static_cast<size_t>(part);
    for (size_t i = p == 0 ? 0 : ends_[p - 1]; i < ends_[p]; ++i) {
        triangles_[i].a.z += dz;
        triangles_[i].b.z += dz;
        triangles_[i].c.z += dz;
    }
}

// The triangles of all cells the box touches; one that lies in several comes more than once. Those whose own box is
// more than `margin` away from it are left out: no test below could accept them, and most of a cell is like that.
template <class F>
void World::visit(float min_x, float min_y, float max_x, float max_y, float margin, F&& f) const {
    for (int x = cell(min_x); x <= cell(max_x); ++x)
        for (int y = cell(min_y); y <= cell(max_y); ++y) {
            const auto found = cells_.find(key(x, y));
            if (found == cells_.end()) continue;
            for (const uint32_t at : found->second) {
                const Triangle& t = triangles_[at];
                if (t.low_x > max_x + margin || t.high_x < min_x - margin || t.low_y > max_y + margin ||
                    t.high_y < min_y - margin)
                    continue;
                if (!removed_[static_cast<size_t>(t.part)]) f(t);
            }
        }
}

// Is the ball inside this wall? As the original asks it: its middle nearer to the plane than its radius, and over
// the triangle grown by the radius on every side, so that corners reach out square and not round.
bool World::in_wall(const Vec3& middle, const Vec3& move, float radius, const Triangle& t) const {
    if (std::fabs(t.normal.z) > kLevel || dot(move, t.normal) >= -0.0001f) return false;  // only what it runs into
    const float away = dot(minus(middle, t.a), t.normal);
    if (std::fabs(away) >= radius) return false;
    const Vec3 on = plus(middle, t.normal, -away);
    const Vec3* corners[] = {&t.a, &t.b, &t.c};
    for (int i = 0; i < 3; ++i) {
        const Vec3 &from = *corners[i], &to = *corners[(i + 1) % 3], &other = *corners[(i + 2) % 3];
        Vec3 out = cross(minus(to, from), t.normal);
        const float length = std::sqrt(dot(out, out));
        if (dot(out, minus(other, from)) > 0) out = {-out.x, -out.y, -out.z};
        if (dot(minus(on, from), out) > radius * length) return false;
    }
    // A sharp corner of a triangle would reach out arbitrarily far; the original's polygons have few of those.
    const Vec3 gap = minus(on, nearest(on, t.a, t.b, t.c));
    return dot(gap, gap) <= 2 * radius * radius;
}

// As the original moves: a step that would end inside a wall is not made but turned along the wall, up to three
// times. Nothing is pushed up to a wall, so a body stops up to one step short of it.
Vec3 World::slide(const Vec3& from, const Vec3& move, const std::vector<float>& heights, float radius) const {
    const int strides = 1 + static_cast<int>(std::sqrt(move.x * move.x + move.y * move.y) / (2 * radius));
    Vec3 at = from;
    for (int stride = 0; stride < strides; ++stride) {
        Vec3 step = {move.x / static_cast<float>(strides), move.y / static_cast<float>(strides), 0};
        for (int pass = 0; pass < 3; ++pass) {
            float nx = 0, ny = 0;  // out of what is in the way
            const float x = at.x + step.x, y = at.y + step.y;
            // in_wall() reaches past the ball: the radius along the normal and 1.42 radii around the corners.
            visit(x - radius, y - radius, x + radius, y + radius, 2 * radius + 1, [&](const Triangle& t) {
                for (const float height : heights)
                    if (nx == 0 && ny == 0 && in_wall({x, y, at.z + height}, step, radius, t)) {
                        const float flat = std::hypot(t.normal.x, t.normal.y);
                        nx = t.normal.x / flat;
                        ny = t.normal.y / flat;
                    }
            });
            for (const Ball& ball : balls_)
                for (const float height : heights) {
                    const Vec3 d = {x - ball.at.x, y - ball.at.y, at.z + height - ball.at.z};
                    const float flat = std::hypot(d.x, d.y), reach = radius + ball.radius;
                    if (nx != 0 || ny != 0 || flat <= 0 || dot(d, d) >= reach * reach ||
                        step.x * d.x + step.y * d.y >= 0)
                        continue;
                    nx = d.x / flat;
                    ny = d.y / flat;
                }
            if (nx == 0 && ny == 0) {
                at.x = x;
                at.y = y;
                break;
            }
            const float into = step.x * nx + step.y * ny;
            step.x -= into * nx;
            step.y -= into * ny;
        }
    }
    return at;
}

// The level face under (`below`) or over a disc: a face counts as soon as the disc reaches it from the side, at its
// full height. The original does the same, it tests a sphere against each polygon grown by the radius.
bool World::level_face(float x, float y, float limit, float radius, bool below, float& height, int only) const {
    bool found = false;
    visit(x - radius, y - radius, x + radius, y + radius, 1, [&](const Triangle& t) {
        if (std::fabs(t.normal.z) <= kLevel || (only >= 0 && t.part != only)) return;
        // The nearest point as seen from above, then the height of the face there.
        const Vec3 point = nearest({x, y, 0}, {t.a.x, t.a.y, 0}, {t.b.x, t.b.y, 0}, {t.c.x, t.c.y, 0});
        const float dx = point.x - x, dy = point.y - y, away = dx * dx + dy * dy;
        if (away > radius * radius) return;
        float z = t.a.z - (t.normal.x * (point.x - t.a.x) + t.normal.y * (point.y - t.a.y)) / t.normal.z;
        if (below ? z > limit : z < limit) return;
        if (!found || (below ? z > height : z < height)) height = z;
        found = true;
    });
    return found;
}

bool World::floor(float x, float y, float top, float radius, float& height) const {
    return level_face(x, y, top, radius, true, height);
}

bool World::floor_of(int part, float x, float y, float top, float radius, float& height) const {
    return level_face(x, y, top, radius, true, height, part);
}

bool World::ceiling(float x, float y, float bottom, float radius, float& height) const {
    return level_face(x, y, bottom, radius, false, height);
}

float World::ray(const Vec3& from, const Vec3& to, Vec3* normal, bool* fixed) const {
    float first = 1;
    const Vec3 along = minus(to, from);
    visit(std::min(from.x, to.x), std::min(from.y, to.y), std::max(from.x, to.x), std::max(from.y, to.y), 1,
          [&](const Triangle& t) {
              // Moeller and Trumbore.
              const Vec3 e1 = minus(t.b, t.a), e2 = minus(t.c, t.a), p = cross(along, e2);
              const float det = dot(e1, p);
              if (std::fabs(det) < 1e-6f) return;
              const Vec3 s = minus(from, t.a), q = cross(s, e1);
              const float u = dot(s, p) / det, v = dot(along, q) / det, hit = dot(e2, q) / det;
              if (u < 0 || v < 0 || u + v > 1 || hit < 0 || hit >= first) return;
              first = hit;
              if (normal) *normal = t.normal;
              if (fixed) *fixed = t.part == 0;
          });
    return first;
}

}  // namespace sz
