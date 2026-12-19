#include "game/zpath.h"

namespace sz {

ZPath::ZPath(const Instance& path, const Model& model) : part_(animated_part(model)), place_(path.matrix) {
    if (!part_) return;
    animation_ = part_->tracks.begin()->first;
    track_ = &part_->tracks.begin()->second;
}

Vec3 ZPath::at(float ticks) const {
    const Vec3 offset = rotate(part_pose(*part_, animation_, ticks, false).offset, place_);
    return {place_.m[12] + offset.x, place_.m[13] + offset.y, place_.m[14] + offset.z};
}

}  // namespace sz
