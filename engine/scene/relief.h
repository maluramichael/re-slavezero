// Bump mapping of the original with the way its d3d.dll prefers (style 1, environment bump mapping): the place where a
// texture of light is read is the direction a corner faces, pushed by the slopes of a height map.
#pragma once
#include <cstdint>
#include <vector>

#include "assets/level.h"
#include "assets/menu_data.h"

namespace sz {

// The slopes of all levels of a height map for Renderer::add_slopes().
std::vector<int8_t> slopes_of(const Texture& heights);

// The place in the texture of light for a corner with this normal, seen along these axes of the camera.
void shine_at(const Vec3& normal, const Vec3& right, const Vec3& up, float& u, float& v);

}  // namespace sz
