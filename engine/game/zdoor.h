// The script zDoor: a door that opens when its number comes and closes when it comes again. It is in the way until it
// stands open. Its animations send the numbers of their "trigger_<number>" events. At "door_halt" it jams while it
// opens, and goes on when its number comes again. A round one (word 0) opens when it is shot and, without word 2,
// shuts again word 3 seconds after the last hit.
#pragma once
#include <cstdint>
#include <set>
#include <vector>

#include "assets/level.h"

namespace sz {

class ZDoor {
public:
    // `model` of the door; it has to outlive it. nullptr: the door only switches.
    ZDoor(const Instance& instance, const Model* model);
    void receive(uint32_t number);
    // Whether a shot opens it; a hit starts its time anew.
    bool touch() const { return touch_; }
    void shot();
    // Somebody stands in it: it does not shut on them.
    void hold() { left_ = delay_; }
    uint32_t hears() const { return number_; }
    // `ticks` later; the numbers of the events passed are added to `out`.
    void step(float ticks, std::vector<uint32_t>& out);
    // Every number its animations send.
    void can_send(std::set<uint32_t>& out) const;
    bool blocks() const { return !open_ || time_ < length(); }
    bool moving() const { return !stuck_ && time_ < length(); }
    bool stuck() const { return stuck_; }
    // What to draw: the place of the model and how far into which animation.
    Matrix place() const;
    // A door that is part of a thing that moves (zCruiser).
    void move(const Matrix& place) { place_ = place; }
    const char* animation() const { return open_ ? "door_open" : "door_close"; }
    float time() const { return time_; }

private:
    const Track* track(const char* animation) const;
    float length() const;

    const Model* model_ = nullptr;
    Matrix place_;
    uint32_t number_ = 0;
    bool open_ = false, silent_ = false, stuck_ = false;
    float time_ = 0;  // ticks into animation()
    bool touch_ = false, stays_ = false;
    float delay_ = 0, left_ = 0;  // ticks it stays open after a hit
};

}  // namespace sz
