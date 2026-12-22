// The script zSDS: a hatch in the ground that lets out enemies, a copy of one that stands hidden in the level, each
// time its number comes, until it is shot shut. Words 0 the number that opens it, 1 its health, 2 the number that
// stops it, 3 what comes out, from 4 the name of the enemy it copies, 12 the number it sends when it is destroyed.
// Read from zSDS.dll (docs/exploration.md).
#pragma once
#include <string>

#include "assets/level.h"
#include "game/zbuilding.h"

namespace sz {

struct ZSds {
    // Ticks into "sds_open": the enemy is made at the event "sds_enemyspawn" and let go at the end.
    static constexpr float kSpawn = 61, kRelease = 120;

    explicit ZSds(const Instance& instance)
        : opens(word(instance, 0)),
          stops(word(instance, 2)),
          sends(word(instance, 12)),
          enemy(ZBuilding::text(instance, 4)),
          // The parts of its model carry the two digits of the object's name.
          suffix(instance.object.size() > 5 ? lower(instance.object.substr(5)) : std::string()) {
        const uint32_t raw = word(instance, 1);
        std::memcpy(&health, &raw, sizeof(health));
    }

    uint32_t opens, stops, sends;
    float health = 0;
    std::string enemy, suffix;
};

}  // namespace sz
