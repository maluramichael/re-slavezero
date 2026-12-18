#include "game/wcamera.h"

#include <cmath>

namespace sz {

Camera follow_camera(const World& world, const Vec3& position, float yaw, float pitch, float shake) {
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
    return camera;
}

}  // namespace sz
