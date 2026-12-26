// The script zEmbryo: a tank with a slave embryo, the freight of the eighth mission. On its number it sets off along
// its path. It can be shot to pieces; then it sends its number, and on those of the train the mission is lost.
// zEmbryo.dll (0x100012b0): word 0 the number that sends it off, 1 its path, 9 its health, 11 the number it sends when
// it goes to pieces, 12 nothing: it is gone at the end of its path.
#pragma once
#include <cstdint>
#include <cstring>

#include "assets/level.h"

namespace sz {

struct ZEmbryo {
    ZEmbryo() = default;
    explicit ZEmbryo(const Instance& instance)
        : starts(word(instance, 0)), dies(word(instance, 11)), stays(word(instance, 12) != 0) {
        const uint32_t bits = word(instance, 9);
        std::memcpy(&health, &bits, 4);
    }
    uint32_t starts = 0, dies = 0;
    float health = 0;
    bool stays = false;
};

}  // namespace sz
