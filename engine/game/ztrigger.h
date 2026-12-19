// The script zTrigger: a ball in the level that sends its number when the player walks into it.
#pragma once
#include <cstdint>

#include "assets/level.h"

namespace sz {

class ZTrigger {
public:
    // `ball` of the object's model, in the world.
    ZTrigger(const Instance& instance, const Ball& ball);
    // Whether a player with these feet is in the ball.
    bool holds(const Vec3& feet) const;
    // Whether it has still to fire once: switched on and not one that fires for ever.
    bool unused() const { return enabled_ && !forever_ && left_ > 0; }
    // Every step with the player's feet; true: it fires now, with sends().
    bool touch(const Vec3& feet);
    // A number of the level: one switches it on, another one off.
    void receive(uint32_t number);
    uint32_t sends() const { return sends_; }

private:
    Ball ball_;
    bool forever_ = false, enabled_ = true, inside_ = false;
    uint32_t left_ = 0, sends_ = 0, on_ = 0, off_ = 0;
};

}  // namespace sz
