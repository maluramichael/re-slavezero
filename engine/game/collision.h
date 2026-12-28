// The walls and floors of a level for what moves on them.
#pragma once
#include <cstdint>
#include <unordered_map>
#include <vector>

#include "assets/level.h"

namespace sz {

class World {
public:
    // Three corners per triangle, clockwise seen from the front, as Scene::solid() gives them.
    explicit World(const std::vector<Vec3>& corners);

    // Walls that can go again; remove() takes the number add() gave.
    int add(const std::vector<Vec3>& corners);
    void remove(int part);
    // Lifts a part by `dz`: a platform that goes up or down.
    void raise(int part, float dz);
    // As floor(), over the faces of this part alone.
    bool floor_of(int part, float x, float y, float top, float radius, float& height) const;
    // What stops slide() besides the walls, until the next call: the vehicles where they are now.
    void set_balls(std::vector<Ball> balls) { balls_ = std::move(balls); }

    // Moves balls of `radius` at `heights` above `from` by `move` sideways, sliding along the walls they would run
    // into, and returns where `from` ends up; the height stays.
    Vec3 slide(const Vec3& from, const Vec3& move, const std::vector<float>& heights, float radius) const;
    // Height of the highest floor at or below `top` under a disc around (x, y); false: none.
    bool floor(float x, float y, float top, float radius, float& height) const;
    // Height of the lowest ceiling at or above `bottom` over the same disc.
    bool ceiling(float x, float y, float bottom, float radius, float& height) const;
    // How far along from -> to the first face lies, 0 to 1; 1: nothing in the way. Of that face: its normal and
    // whether it belongs to the level itself, not to something that can go.
    float ray(const Vec3& from, const Vec3& to, Vec3* normal = nullptr, bool* fixed = nullptr) const;

private:
    struct Triangle {
        Vec3 a, b, c, normal;
        int part;
        float low_x, low_y, high_x, high_y;  // the box around it as seen from above, which raise() does not move
    };
    bool in_wall(const Vec3& middle, const Vec3& move, float radius, const Triangle& t) const;
    template <class F>
    void visit(float min_x, float min_y, float max_x, float max_y, float margin, F&& f) const;
    bool level_face(float x, float y, float limit, float radius, bool below, float& height, int only = -1) const;

    std::vector<Triangle> triangles_;
    std::vector<Ball> balls_;
    std::unordered_map<uint64_t, std::vector<uint32_t>> cells_;
    std::vector<bool> removed_;  // by part; part 0 is the level
    std::vector<size_t> ends_;   // by part: one past its last triangle
};

}  // namespace sz
