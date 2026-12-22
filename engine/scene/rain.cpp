#include "scene/rain.h"

#include <algorithm>
#include <cmath>

#include "scene/scene.h"

namespace sz {
namespace {

// Half the width and height of the picture one unit in front of the camera.
constexpr float kHalfWidth = 1, kHalfHeight = 0.75f;
// A drop further than this beside the middle comes back in on the other side, between the two.
constexpr float kLeaves = 1.2f, kReturns = 0.8f;
constexpr int kStays = 3;
// Of 255, measured on the drops of m14_a in footage of the original, its gamma taken off (docs/exploration.md).
constexpr uint8_t kLight = 102;

float dot(const Vec3& a, const Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

// The point `x` to the right, `y` up and `z` ahead of the camera.
Vec3 seen(const Camera& camera, float x, float y, float z) {
    return {camera.position.x + camera.right.x * x + camera.up.x * y + camera.forward.x * z,
            camera.position.y + camera.right.y * x + camera.up.y * y + camera.forward.y * z,
            camera.position.z + camera.right.z * x + camera.up.z * y + camera.forward.z * z};
}

}  // namespace

void Rain::start(const RainSetting& setting) {
    setting_ = setting;
    if (!on_) settling_ = 2;
    on_ = true;
}

float Rain::dice(float low, float high) {
    seed_ ^= seed_ << 13;
    seed_ ^= seed_ >> 17;
    seed_ ^= seed_ << 5;
    return low + (high - low) * static_cast<float>(seed_ >> 16) / 65535.0f;
}

void Rain::surround(const Camera& camera) {
    const Vec3 middle = seen(camera, 0, 0, (setting_.from + setting_.to) / 2);
    Vec3 way;
    if (settling_ > 0)
        --settling_;
    else
        way = {middle.x - middle_.x, middle.y - middle_.y, middle.z - middle_.z};
    middle_ = middle;
    low_ = {1e11f, 1e11f, 1e11f};
    high_ = {-1e11f, -1e11f, -1e11f};
    for (const float z : {setting_.from, setting_.to})
        for (const float x : {-kHalfWidth * wide_, kHalfWidth * wide_})
            for (const float y : {-kHalfHeight, kHalfHeight}) {
                const Vec3 corner = seen(camera, x * z, y * z, z);
                low_ = {std::min(low_.x, corner.x), std::min(low_.y, corner.y), std::min(low_.z, corner.z)};
                high_ = {std::max(high_.x, corner.x), std::max(high_.y, corner.y), std::max(high_.z, corner.z)};
            }
    low_ = {low_.x + way.x, low_.y + way.y, low_.z + way.z};
    high_ = {high_.x + way.x, high_.y + way.y, high_.z + way.z};
}

Rain::Drop Rain::drop(const Camera& camera) {
    Drop out;
    out.at.z = high_.z + dice(setting_.fall, setting_.fall * 2);
    out.speed = -setting_.fall * dice(kReturns, kLeaves);
    out.at.x = dice(low_.x, high_.x);
    out.at.y = dice(low_.y, high_.y);
    const float length = std::hypot(camera.right.x, camera.right.y);
    if (length > 0) {
        out.right_x = camera.right.x / length;
        out.right_y = camera.right.y / length;
    }
    out.stays = kStays;
    return out;
}

bool Rain::keep(Drop& drop, const Camera& camera) {
    if (drop.at.z < low_.z - setting_.fall) return drop.stays > 0;
    const Vec3 to = {drop.at.x - camera.position.x, drop.at.y - camera.position.y, drop.at.z - camera.position.z};
    float x = dot(to, camera.right), y = dot(to, camera.up), z = dot(to, camera.forward);
    if (z <= setting_.from) {
        // Passed by the camera, or behind it: far away again, at the top of the picture.
        z = setting_.to - 0.5f;
        x = dice(-kHalfWidth * wide_ * setting_.to / 2, kHalfWidth * wide_ * setting_.to / 2);
        y = kHalfHeight * setting_.to;
    } else if (std::abs(x) > z * kLeaves * wide_) {
        x = (x < 0 ? z : -z) * wide_ * dice(kReturns, kLeaves);
    } else {
        return true;
    }
    drop.at = seen(camera, x, y, z);
    return true;
}

void Rain::step(const Camera& camera) {
    const auto wider = [this](int drops) { return static_cast<int>(static_cast<float>(drops) * wide_); };
    const int missing = on_ ? wider(setting_.drops) - static_cast<int>(drops_.size()) : 0;
    const int fresh = std::min(missing, wider(setting_.more));
    if (fresh > 0) surround(camera);
    size_t kept = 0;
    for (Drop drop : drops_) {
        drop.at.z += drop.speed;
        if (drop.stays > 0) --drop.stays;
        if (keep(drop, camera)) drops_[kept++] = drop;
    }
    drops_.resize(kept);
    for (int i = 0; i < fresh; ++i) drops_.push_back(drop(camera));
}

void Rain::puffs(const Model& model, float share, std::vector<Puff>& out) const {
    for (const Drop& drop : drops_) {
        Puff puff;
        puff.model = &model;
        puff.light = kLight;
        float* m = puff.place.m;
        // The drop is flat along its x axis: that one points where the camera looks.
        m[0] = -drop.right_y;
        m[1] = drop.right_x;
        m[4] = -drop.right_x;
        m[5] = -drop.right_y;
        m[12] = drop.at.x;
        m[13] = drop.at.y;
        m[14] = drop.at.z - drop.speed * (1 - share);
        out.push_back(puff);
    }
}

}  // namespace sz
