#include "game/zcruiser.h"

#include <algorithm>

namespace sz {

ZCruiser::ZCruiser(const Instance& path, const Model& route, uint32_t flies_on, uint32_t dies_on)
    : route_(animated_part(route)), start_(path.matrix), flies_on_(flies_on), dies_on_(dies_on) {
    animation_ = route_->tracks.begin()->first;
    track_ = &route_->tracks.begin()->second;
}

void ZCruiser::receive(uint32_t number) {
    // Its death is a stretch to fly too: down.
    if (number == dies_on_) alive_ = false;
    if (number == dies_on_ || number == flies_on_) ++stretches_;
}

void ZCruiser::step(float ticks, std::vector<std::string>& out) {
    if (!flying_) {
        if (stretches_ == 0 || gone()) return;
        --stretches_;
        flying_ = true;
    }
    const bool ends = time_ + ticks >= track_->length;
    events_between(*track_, time_, ends ? 1e9f : time_ + ticks, out);
    time_ = std::min(time_ + ticks, track_->length);
    if (ends || std::find(out.begin(), out.end(), "path_halt") != out.end()) flying_ = false;
}

Matrix ZCruiser::place() const {
    // The path turns the ship round as it goes: the turn comes from the same animation as the way.
    const PartPose pose = part_pose(*route_, animation_, time_, false);
    Matrix place = multiply(part_place(Model{}, {pose.turn, {}}), start_);
    const Vec3 way = rotate(pose.offset, start_);
    place.m[12] = start_.m[12] + way.x;
    place.m[13] = start_.m[13] + way.y;
    place.m[14] = start_.m[14] + way.z;
    return place;
}

}  // namespace sz
