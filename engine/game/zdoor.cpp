#include "game/zdoor.h"

#include <algorithm>

namespace sz {

// ponytail: the script can also open on a touch (word 0) and close by itself after a while (words 2 and 3); the first
// mission's doors do neither.
ZDoor::ZDoor(const Instance& instance, const Model* model)
    : model_(model), place_(instance.matrix), number_(word(instance, 1)) {
    time_ = length();  // shut: at the end of closing
}

float ZDoor::length() const {
    const Model* part = model_ ? animated_part(*model_) : nullptr;
    if (!part) return 0;
    const auto track = part->tracks.find(animation());
    return track == part->tracks.end() ? 0 : track->second.length;
}

void ZDoor::receive(uint32_t number) {
    if (number == 0 || number != number_) return;
    // While it opens it does not listen; while it closes it turns round where it is.
    if (open_ && time_ < length()) return;
    const float done = length() > 0 ? time_ / length() : 1;
    open_ = !open_;
    time_ = open_ ? (1 - done) * length() : 0;
}

void ZDoor::step(float ticks) {
    time_ = std::min(time_ + ticks, length());
}

// The animation of the model's own part, which Scene::pose() leaves to the caller.
Matrix ZDoor::place() const {
    Matrix out = place_;
    if (!model_) return out;
    const Vec3 offset = rotate(part_pose(*model_, animation(), time_, false).offset, place_);
    out.m[12] += offset.x;
    out.m[13] += offset.y;
    out.m[14] += offset.z;
    return out;
}

}  // namespace sz
