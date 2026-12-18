// The camera behind the player, as the original's wCamera.dll places it.
#pragma once
#include "game/collision.h"
#include "scene/scene.h"

namespace sz {

// `position` are the player's feet, yaw and pitch those of Player.
Camera follow_camera(const World& world, const Vec3& position, float yaw, float pitch, float shake = 0);

}  // namespace sz
