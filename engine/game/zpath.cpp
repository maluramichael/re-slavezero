#include "game/zpath.h"

namespace sz {

ZPath::ZPath(const Instance& path, const Model& model) : part_(animated_part(model)), place_(path.matrix) {
    if (!part_) return;
    animation_ = part_->tracks.begin()->first;
    track_ = &part_->tracks.begin()->second;
}

ZPath::ZPath(const Matrix& place, const Model& part, const std::string& animation)
    : animation_(animation), place_(place) {
    const auto track = part.tracks.find(animation);
    if (track == part.tracks.end()) return;
    part_ = &part;
    track_ = &track->second;
}

const Model* part_named(const Model& model, const std::string& name) {
    if (model.name == name) return &model;
    for (const Model& child : model.children)
        if (const Model* found = part_named(child, name)) return found;
    return nullptr;
}

Vec3 ZPath::at(float ticks) const {
    const Vec3 offset = rotate(part_pose(*part_, animation_, ticks, false).offset, place_);
    return {place_.m[12] + offset.x, place_.m[13] + offset.y, place_.m[14] + offset.z};
}

Matrix ZPath::turned(float ticks) const {
    PartPose pose = part_pose(*part_, animation_, ticks, false);
    pose.offset = {};
    Matrix place = place_;
    place.m[12] = place.m[13] = place.m[14] = 0;
    return multiply(part_place(Model{}, pose), place);
}

}  // namespace sz
