// The script zLevel: the number it sends as the level starts, the one on which it loads the next mission, and that
// mission's name.
#pragma once
#include <string>

#include "assets/level.h"

namespace sz {

struct ZLevel {
    uint32_t starts = 0, ends = 0;  // 0: none
    std::string next;
};

inline ZLevel zlevel(const Instance& instance) {
    ZLevel level = {word(instance, 0), word(instance, 1), {}};
    for (size_t i = 8; i < instance.properties.size() && instance.properties[i]; ++i)
        level.next += static_cast<char>(instance.properties[i]);
    return level;
}

}  // namespace sz
