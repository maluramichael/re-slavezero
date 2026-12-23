// The script zAnimPlayer: plays an animation of its model when its number comes and sends a number at every
// "trigger_<number>" event of it. At "anim_halt" it stands still until the number comes again.
// What it sends and, for a lift of battle.h, where it takes its object. The invisible blockers among them, walls that
// are gone after "up", are Props of battle.h.
#pragma once
#include <cstdint>
#include <set>
#include <string>
#include <vector>

#include "assets/level.h"

namespace sz {

class ZAnimPlayer {
public:
    static constexpr size_t kHears = 0;  // the word with the number it waits for

    // `model` is the object's; it has to outlive the player.
    ZAnimPlayer(const Instance& instance, const Model& model);
    void receive(uint32_t number);
    // `ticks` later; the numbers of the events passed are added to `out`.
    void step(float ticks, std::vector<uint32_t>& out);
    // Every number its animation sends.
    void can_send(std::set<uint32_t>& out) const;
    uint32_t hears() const { return hears_; }
    // Goes on, or starts with the next step().
    bool moving() const { return !gone_ && (running_ || signals_ > 0); }
    const std::string& animation() const { return animation_; }
    float time() const;  // ticks into the animation
    // Where its object stands now: its place moved by what the animation does to it.
    Matrix place() const;

private:
    // Up to before `to`, or to the next halt.
    void play(float to, std::vector<uint32_t>& out);

    const Model* model_;
    const Track* track_ = nullptr;
    Matrix place_;
    std::string animation_;
    uint32_t hears_, mode_;
    int signals_ = 0;  // that came while it stood still and are not used up
    float time_ = 0;   // the next tick to play
    bool running_ = false, gone_ = false, silent_ = false;
};

}  // namespace sz
