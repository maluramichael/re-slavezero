// The script zDoor: a door that opens when its number comes and closes when it comes again. It is in the way until it
// stands open.
#pragma once
#include <cstdint>

#include "assets/level.h"

namespace sz {

class ZDoor {
public:
    // `model` of the door; it has to outlive it. nullptr: the door only switches.
    ZDoor(const Instance& instance, const Model* model);
    void receive(uint32_t number);
    void step(float ticks);
    bool blocks() const { return !open_ || time_ < length(); }
    bool moving() const { return time_ < length(); }
    // What to draw: the place of the model and how far into which animation.
    Matrix place() const;
    const char* animation() const { return open_ ? "door_open" : "door_close"; }
    float time() const { return time_; }

private:
    float length() const;

    const Model* model_ = nullptr;
    Matrix place_;
    uint32_t number_ = 0;
    bool open_ = false;
    float time_ = 0;  // ticks into animation()
};

}  // namespace sz
