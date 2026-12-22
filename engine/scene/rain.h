// The visible rain of a weather object (zweather): drops that fall through what the camera sees, and only there. The
// mission says how many there are, how fast they fall and how far away.
#pragma once
#include <cstdint>
#include <vector>

#include "assets/level.h"

namespace sz {

struct Camera;
struct Puff;

struct RainSetting {
    int drops = 0;           // in the air at most
    int more = 1;            // of them a step at most, until there are as many
    float from = 0, to = 0;  // distance from the camera
    float fall = 0;          // units a step
};

class Rain {
public:
    void start(const RainSetting& setting);
    // No new drops; those in the air fall on.
    void stop() { on_ = false; }
    bool on() const { return on_; }
    // A thirtieth of a second.
    void step(const Camera& camera);
    // The view is that many times as wide as the original's: more drops, as dense as before. 1 at the start.
    void widen(float times) { wide_ = times; }
    // The drops, `share` of the way from the last step to this one. `model` is the drop.
    void puffs(const Model& model, float share, std::vector<Puff>& out) const;
    size_t drops() const { return drops_.size(); }

private:
    struct Drop {
        Vec3 at;
        float speed = 0;                 // upwards, so below 0
        float right_x = 1, right_y = 0;  // it faces the way the camera did when it appeared
        int stays = 0;                   // steps it lasts at least
    };

    float dice(float low, float high);
    void surround(const Camera& camera);
    Drop drop(const Camera& camera);
    // Puts a drop the view has left back in on the other side. false: it has reached the ground.
    bool keep(Drop& drop, const Camera& camera);

    bool on_ = false;
    float wide_ = 1;
    RainSetting setting_;
    std::vector<Drop> drops_;
    Vec3 low_, high_;   // around what the camera sees between `from` and `to`, moved on by a step of the camera
    Vec3 middle_;       // of that, without the step
    int settling_ = 0;  // steps until the way of the camera counts
    uint32_t seed_ = 5631;
};

}  // namespace sz
