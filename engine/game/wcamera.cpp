#include "game/wcamera.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace sz {

Camera follow_camera(const World& world, const Vec3& position, float yaw, float pitch, float shake, float lean) {
    const Vec3 pivot = {position.x, position.y, position.z + 60};
    Camera camera = camera_at(pivot, yaw, pitch);
    // Behind the pivot, closer when looking down, and off it by a fifth of the pitch.
    const float back = pitch < 0 ? (90 + pitch) / 90 * 60 + 20 : 80;
    const float rise = std::fabs(pitch) * 0.2f;
    const Vec3 offset = {camera.up.x * rise - camera.forward.x * back, camera.up.y * rise - camera.forward.y * back,
                         camera.up.z * rise - camera.forward.z * back};
    const float length = std::sqrt(offset.x * offset.x + offset.y * offset.y + offset.z * offset.z);
    // A wall in the way brings it closer; 0.9 units stay clear of it.
    const float share = world.ray(pivot, {pivot.x + offset.x, pivot.y + offset.y, pivot.z + offset.z}) - 0.9f / length;
    camera.position = {pivot.x + offset.x * share + camera.right.x * shake,
                       pivot.y + offset.y * share + camera.right.y * shake, pivot.z + offset.z * share + shake};
    // Only the picture leans, about its middle: neither the place of the camera nor what it aims at moves.
    if (lean != 0) {
        const Camera leaning = camera_at(camera.position, yaw, pitch, -lean);
        camera.right = leaning.right;
        camera.up = leaning.up;
    }
    return camera;
}

// The eye moves with the head as the mech looks up and down: measured in the original, angle, ahead, above the feet.
// ponytail: the standing mech's; its head also bobs with the other animations, which this leaves out.
Camera head_camera(const Vec3& position, float yaw, float pitch, float shake) {
    constexpr float kEye[][3] = {{-70, 21.8f, 48.2f}, {-55, 16.9f, 45.5f}, {-43, 12.1f, 46.4f}, {-31, 12.5f, 52.5f},
                                 {-19, 10.2f, 58.1f}, {-7, 5.6f, 62.1f},   {0, 2.4f, 63.4f},    {9, 1.2f, 63.5f},
                                 {21, -5.1f, 63.0f},  {33, -10.1f, 60.0f}, {45, -13.3f, 55.2f}, {57, -14.3f, 49.6f},
                                 {70, -12.3f, 43.4f}};
    size_t i = 1;
    while (i + 1 < std::size(kEye) && kEye[i][0] < pitch) ++i;
    const float share = std::clamp((pitch - kEye[i - 1][0]) / (kEye[i][0] - kEye[i - 1][0]), 0.0f, 1.0f);
    const float ahead = kEye[i - 1][1] + (kEye[i][1] - kEye[i - 1][1]) * share;
    const float above = kEye[i - 1][2] + (kEye[i][2] - kEye[i - 1][2]) * share;
    const Vec3 level = camera_at(position, yaw, 0).forward;
    // The view turns 1.4 times as far as the mech's aim, as in the original.
    Camera camera =
        camera_at({position.x + level.x * ahead, position.y + level.y * ahead, position.z + above}, yaw, pitch * 1.4f);
    camera.position.x += camera.right.x * shake;
    camera.position.y += camera.right.y * shake;
    camera.position.z += shake;
    return camera;
}

Camera player_camera(const World& world, const Player& player, const Vec3& at, float share) {
    return player.first_person()
               ? head_camera(at, player.yaw(), player.pitch(), player.shake())
               : follow_camera(world, at, player.yaw(), player.pitch(), player.shake(), player.lean(share));
}

}  // namespace sz
