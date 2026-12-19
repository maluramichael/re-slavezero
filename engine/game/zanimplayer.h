// The script zAnimPlayer, as far as the invisible blockers use it: a wall that plays "up" when its number comes and is
// gone. ponytail: the engine takes the wall away at once, the animation takes a quarter second and is not seen.
#pragma once
#include <cstdint>

#include "assets/level.h"

namespace sz {

struct ZAnimPlayer {
    explicit ZAnimPlayer(const Instance& instance) : hears(word(instance, 0)) {}
    uint32_t hears;
};

}  // namespace sz
