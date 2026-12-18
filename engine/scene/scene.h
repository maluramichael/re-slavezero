// A mission as one still 3D picture: all regions, placed templates, textures and light maps, seen by a free camera.
#pragma once
#include <string>
#include <vector>

#include "assets/level.h"
#include "assets/menu_data.h"
#include "gfx/renderer.h"

namespace sz {

// Unit vectors in the world (z up). The original opens the view 90 degrees wide: the focal length is half the wider
// side of the picture.
struct Camera {
    Vec3 position, right, up, forward;
};

// Degrees. yaw 0 looks along +x, positive to the left; pitch positive up; roll positive tips the right side up.
Camera camera_at(const Vec3& position, float yaw, float pitch, float roll = 0);
// From the place of a camera object of the game (row 0 forward, row 2 up).
Camera camera_from(const Matrix& place);

class Scene {
public:
    // `mission` without ".zip"; `region` without ".reg" draws only that one; `actor` is a template that moves, drawn
    // where pose() puts it. Throws std::runtime_error.
    Scene(const std::string& game, const std::string& mission, const std::string& region = "",
          const std::string& actor = "");

    // Puts the actor into the world, `time` ticks (1/120 s) into one of its animations.
    void pose(const Matrix& place, const std::string& animation, float time, bool loop);

    // Gives the textures to the renderer; once, before draw() with the same renderer.
    void upload(Renderer& renderer);
    void draw(Renderer& renderer, const Camera& camera, int width, int height) const;

    // The first placed object of this name, nullptr: none.
    const Instance* find(const std::string& name) const;
    size_t faces() const { return faces_.size(); }
    // Names of placed templates that no file holds; their objects are missing in the picture.
    const std::vector<std::string>& missing() const { return missing_; }
    // Walls and floors, three corners per triangle, hidden ones included.
    const std::vector<Vec3>& solid() const { return solid_; }
    // Middle of everything that does not move.
    Vec3 middle() const;

private:
    struct Point {
        Vec3 at;
        float u, v, lu, lv;
    };
    struct Face {
        size_t first, count;  // in points_
        Vec3 normal, middle;
        int texture, light;  // index in images_, -1: no light map
        Surface surface;
        bool two_sided, sky;
    };
    struct Loader;

    std::vector<Instance> instances_;
    std::vector<Point> points_;
    std::vector<Face> faces_;
    std::vector<Texture> images_;
    std::vector<int> handles_;  // of images_, in the renderer
    std::vector<std::string> missing_;
    std::vector<Vec3> solid_;
    Model actor_;
    size_t actor_face_ = 0;  // its first face in faces_
};

}  // namespace sz
