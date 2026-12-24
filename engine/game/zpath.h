// The script zPath: the route an enemy walks. It starts where the path object stands, whose animation gives the offsets
// from there and named events on the way.
#pragma once
#include <string>
#include <vector>

#include "assets/level.h"

namespace sz {

class ZPath {
public:
    ZPath() = default;  // no route
    // `model` of the path object; it has to outlive the route.
    ZPath(const Instance& path, const Model& model);
    explicit operator bool() const { return part_ != nullptr; }
    float length() const { return track_->length; }
    // Where the route is `ticks` after its start, in the world.
    Vec3 at(float ticks) const;
    // How whoever walks it is turned there: the keys tip the black widow up the walls (FollowPath, 0x42c060, gives the
    // object the whole matrix of the spline).
    Matrix turned(float ticks) const;
    void events(float from, float to, std::vector<std::string>& out) const { events_between(*track_, from, to, out); }

private:
    const Model* part_ = nullptr;
    const Track* track_ = nullptr;
    std::string animation_;
    Matrix place_;
};

}  // namespace sz
