// The script zCruiser (zCruiser.dll 0x10001400, 0x10001890): the Nemesis of m03_b. It waits at the start of its path,
// flies a stretch of it for every time its trigger number comes and stops at path_halt. Its death number stops the
// jammers it lets out and sends it on along the path, which leads into the deep. Names and numbers are those of
// [zCruiser] in SlaveZero.dat.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "assets/level.h"

namespace sz {

class ZCruiser {
public:
    // `route` is the model of the path object, `track` its animation; both have to outlive the cruiser.
    ZCruiser(const Instance& path, const Model& route, uint32_t flies_on, uint32_t dies_on);
    void receive(uint32_t number);
    // `ticks` later; the names of the events passed are added to `out`.
    void step(float ticks, std::vector<std::string>& out);
    // Where it stands now: the place of the ship and of all that is fixed to it.
    Matrix place() const;
    bool alive() const { return alive_; }
    bool flying() const { return flying_; }
    // At the end of its path: nothing of it is left to see.
    bool gone() const { return time_ >= track_->length; }

private:
    const Model* route_;
    const Track* track_;
    std::string animation_;
    Matrix start_;
    uint32_t flies_on_, dies_on_;
    float time_ = 0;
    int stretches_ = 0;  // it has yet to fly
    bool flying_ = false, alive_ = true;
};

}  // namespace sz
