// The parts of the script zDestructible that battle.h does not run itself: the health bar of a thing that has one, as
// szDestructible.dat describes it under the name the object carries (the generators of the first mission), and the
// moment its wreck hurts what stands around it.
#pragma once
#include <functional>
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

// The ambient light its script answers to message 0x40a (0x00RRGGBB): "Red Ambient Value", "Blue Ambient Value" and
// "Green Ambient Value" of its entry as the first, second and third answer, 0.2 where it lacks one or there is none.
uint32_t ambient(const Instance& instance, const Dat& dat);

// Whether explosions near it hurt it too: "Accept Splatter Damage" of its entry, yes without one.
bool takes_splash(const Instance& instance, const Dat& dat);

// The damage that goes out from it once it is destroyed: its values name radius and damage, but only a wreck whose
// animation "death" has the event radius_damage deals it, at that moment. Of the original's models those are the
// generators.
struct WreckBlast {
    float radius = 0, damage = 0;
    int step = 0;  // after its end, 0: never
};
WreckBlast wreck_blast(const Instance& instance, const std::function<const Model*(const std::string&)>& model);

}  // namespace sz
