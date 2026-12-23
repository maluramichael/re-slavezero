// The script zHyena: a gunship that waits out of sight for its number, flies its path once and is gone. Within its
// range it fires volleys of fire streaks.
#pragma once
#include <cstdint>

#include "assets/level.h"

namespace sz {

struct ZHyena {
    // Constants of the scripts zHyena (health) and zFirestreak (damage of one streak).
    static constexpr float kHealth = 1, kStreakDamage = 2;

    enum class Weapon : uint32_t { Streaks, Torpedo, Bombs };

    ZHyena() = default;
    explicit ZHyena(const Instance& instance)
        : arms(static_cast<Weapon>(word(instance, 9))),
          range(static_cast<float>(word(instance, 14))),
          spread(static_cast<float>(word(instance, 15))),
          rise(static_cast<float>(word(instance, 16))) {}
    // ponytail: whatever it carries, it fires streaks; the torpedoes of m07_a and the bombs of m07_b are not built.
    Weapon arms = Weapon::Streaks;
    float range = 0;             // fires within it, with the player in sight
    float spread = 0, rise = 0;  // of each streak around the player, aside and up or down
};

}  // namespace sz
