// The part of the script zDestructible that battle.h does not run itself: the health bar of a thing that has one, as
// szDestructible.dat describes it under the name the object carries (the generators of the first mission).
#pragma once
#include <string>

#include "assets/level.h"
#include "assets/menu_data.h"

namespace sz {

struct HealthMeter {
    uint32_t on = 0, off = 0;  // the numbers that show and hide it, 0: there is none
    std::string texture;       // its label
    bool shown = false;
};

HealthMeter health_meter(const Instance& instance, const Dat& dat);

}  // namespace sz
