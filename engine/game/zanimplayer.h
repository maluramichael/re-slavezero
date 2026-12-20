// The script zAnimPlayer, as far as the invisible blockers use it: a wall that plays "up" when its number comes and is
// gone. The wall itself is not drawn, so of the animation only the time it takes is seen: the walls stay that long.
#pragma once
#include <cstdint>

#include "assets/level.h"

namespace sz {

struct ZAnimPlayer {
    explicit ZAnimPlayer(const Instance& instance) : hears(word(instance, 0)) {}
    uint32_t hears;
};

}  // namespace sz
