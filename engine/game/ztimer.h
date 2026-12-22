// The script zTimer: once started it plays the animation of its model and sends a number at every "trigger_<number>"
// event of it.
#pragma once
#include <cstdint>
#include <set>
#include <vector>

#include "assets/level.h"

namespace sz {

class ZTimer {
public:
    // `track` is the animation of the object's model; it has to outlive the timer.
    ZTimer(const Instance& instance, const Track& track);
    // One that runs once on `starts`: a director of zfma.h.
    ZTimer(const Track& track, uint32_t starts) : track_(&track), starts_(starts), stops_(0), mode_(0) {}
    void receive(uint32_t number);
    // `ticks` later; the numbers of the events passed are added to `out`.
    void step(float ticks, std::vector<uint32_t>& out);
    // Every number its animation sends.
    void can_send(std::set<uint32_t>& out) const;

private:
    const Track* track_;
    uint32_t starts_, stops_, mode_;
    float time_ = 0;
    bool running_ = false, gone_ = false;
};

}  // namespace sz
