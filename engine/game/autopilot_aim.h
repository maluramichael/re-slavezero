// What the files of the autopilot measure and aim with.
#pragma once
#include <cmath>

#include "game/battle.h"
#include "game/collision.h"
#include "game/vec.h"
#include "game/wcamera.h"
#include "game/zplayer.h"

namespace sz {

constexpr float kDegrees = 180 / 3.14159265f;
constexpr int kKeyFire = 0x01, kKeyRocket = 0x02;  // VK_LBUTTON, VK_RBUTTON

inline float heading(const Vec3& from, const Vec3& to) {
    return std::atan2(to.y - from.y, to.x - from.x) * kDegrees;
}
inline bool is_health(const Pickup& pickup) {
    return pickup.model == "p_health_full" || pickup.model == "p_health_partial";
}

// What the picture is aimed with, without the trembling after a landing: chasing that would never settle.
inline Camera steady_camera(const World& world, const Player& player, const Vec3& feet) {
    return player.first_person() ? head_camera(feet, player.yaw(), player.pitch())
                                 : follow_camera(world, feet, player.yaw(), player.pitch());
}

}  // namespace sz
