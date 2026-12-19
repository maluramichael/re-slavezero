// The script zBuilding: a building takes shots until its health is gone, then it falls, leaves its ruin and sends its
// number. What it holds can be taken only then.
#pragma once
#include <cstdint>

#include "assets/level.h"

namespace sz {

struct ZBuilding {
    explicit ZBuilding(const Instance& instance)
        : health(static_cast<float>(word(instance, 0))), sends(word(instance, 1)), falls_to(word(instance, 2)) {}
    float health;
    uint32_t sends, falls_to;  // the number it sends when it falls and the one that brings it down, 0: none
};

}  // namespace sz
