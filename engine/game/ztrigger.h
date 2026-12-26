// The script zTrigger: a ball in the level, or a flat line across a way, that sends its number when the player walks
// into it.
#pragma once
#include <cstdint>

#include "assets/level.h"

namespace sz {

class ZTrigger {
public:
    // `ball` of the object's model, in the world.
    ZTrigger(const Instance& instance, const Ball& ball);
    // A line has no ball: the corners of its mesh, in the world.
    ZTrigger(const Instance& instance, const Vec3& low, const Vec3& high);
    // Whether a player with these feet is in the ball or in the line.
    bool holds(const Vec3& feet) const;
    // A number has switched it on and no one has stood on it since: the way on the script waits for.
    bool called() const { return on_ != 0 && enabled_ && unused(); }
    // Whether it has still to fire once: switched on and not one that fires for ever.
    bool unused() const { return enabled_ && !forever_ && left_ > 0; }
    // Every step with the player's feet; true: it fires now, with sends().
    bool touch(const Vec3& feet);
    // A number of the level: one switches it on, another one off.
    void receive(uint32_t number);
    uint32_t sends() const { return sends_; }
    // Where it is, for one who walks into it.
    Vec3 middle() const {
        return ball_.radius > 0 ? ball_.at
                                : Vec3{(low_.x + high_.x) / 2, (low_.y + high_.y) / 2, (low_.z + high_.z) / 2};
    }

private:
    Ball ball_;  // radius 0: a line, between low_ and high_
    Vec3 low_, high_;
    bool forever_ = false, enabled_ = true, inside_ = false;
    uint32_t left_ = 0, sends_ = 0, on_ = 0, off_ = 0;
};

}  // namespace sz
