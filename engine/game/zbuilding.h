// The script zBuilding: a building takes shots until its health is gone, then it falls, leaves its ruin and sends its
// number. What it holds can be taken only then.
#pragma once
#include <cctype>
#include <cstdint>
#include <cstring>
#include <string>

#include "assets/level.h"

namespace sz {

struct ZBuilding {
    explicit ZBuilding(const Instance& instance)
        : health(static_cast<float>(word(instance, 0))),
          sends(word(instance, 1)),
          falls_to(word(instance, 2)),
          sound(text(instance, 3)),
          explosion(text(instance, 11)) {
        const uint32_t reach = word(instance, 19), hurts = word(instance, 20);  // floats
        std::memcpy(&radius, &reach, sizeof(radius));
        std::memcpy(&damage, &hurts, sizeof(damage));
    }
    float health;
    uint32_t sends, falls_to;      // the number it sends when it falls and the one that brings it down, 0: none
    std::string sound;             // of its explosion
    std::string explosion;         // the template of it, empty: none
    float radius = 0, damage = 0;  // and whom it hurts

    // A name in eight words of the object's values.
    static std::string text(const Instance& instance, size_t first) {
        const std::vector<uint8_t>& data = instance.properties;
        std::string out;
        for (size_t at = first * 4; at < data.size() && at < first * 4 + 32 && data[at]; ++at)
            out += static_cast<char>(std::tolower(data[at]));
        return out;
    }
};

}  // namespace sz
