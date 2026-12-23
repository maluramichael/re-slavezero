// The script zWarningLights: an alarm lamp that its number switches on and off. The red and green sort of the script
// is in no level up to the sixth mission.
#pragma once
#include <cstdint>

#include "assets/level.h"

namespace sz {

struct ZWarningLights {
    ZWarningLights(const Instance& instance, size_t object) : moving(object), number(word(instance, 1)) {}
    size_t moving = 0;  // index in Scene::moving()
    uint32_t number = 0;
    bool on = false;
    int steps = 0;  // since it switched

    void receive(uint32_t got) {
        if (got != number) return;
        on = !on;
        steps = 0;
    }
    const char* animation() const { return on ? "alarm_on" : "alarm_off"; }
};

}  // namespace sz
