// The camera behind the player, as the original's wCamera.dll places it.
#pragma once
#include "game/collision.h"
#include "game/zplayer.h"
#include "scene/scene.h"

namespace sz {

// `position` are the player's feet, yaw and pitch those of Player.
Camera follow_camera(const World& world, const Vec3& position, float yaw, float pitch, float shake = 0);

// Out of the mech's head, as the original's first person view.
Camera head_camera(const Vec3& position, float yaw, float pitch, float shake = 0);
// The one the player has chosen, with the mech's feet at `at`.
Camera player_camera(const World& world, const Player& player, const Vec3& at);

}  // namespace sz
