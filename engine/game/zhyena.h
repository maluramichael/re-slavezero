// The script zHyena: a gunship that waits out of sight for its number, flies its path once and is gone. Within its
// range it fires volleys of fire streaks; the script also knows torpedoes and bombs.
#pragma once
#include <cstdint>

#include "assets/level.h"

namespace sz {

struct ZHyena {
    static constexpr float kHealth = 1;  // a constant of the script

    enum class Weapon : uint32_t { Streaks, Torpedo, Bombs };

    // Fixed by the scripts (zHyena.dll 0x10002a70, zTorpedo.dll 0x100012b0, 0x100018b0). Speeds are units a step.
    static constexpr float kTorpedoDamage = 20, kTorpedoSpeed = 18, kTorpedoFall = -4.2f;
    static constexpr float kTorpedoSplash = 10, kTorpedoSplashRadius = 20;
    static constexpr float kAhead = 45;  // degrees about the heading within which it fires without being told to

    ZHyena() = default;
    explicit ZHyena(const Instance& instance)
        : arms(static_cast<Weapon>(word(instance, 11))),
          kit(static_cast<Weapon>(word(instance, 12))),
          range(static_cast<float>(word(instance, 14))),
          spread(static_cast<float>(word(instance, 15))),
          rise(static_cast<float>(word(instance, 16))) {}
    // What it fires. No gunship of the game's levels has anything but streaks here.
    Weapon arms = Weapon::Streaks;
    // Which sounds it loads; with other than streaks it also keeps its flaps shut and listens to its path's guns_on and
    // guns_off. Two gunships of m15_a have the torpedoes' here.
    Weapon kit = Weapon::Streaks;
    bool guns = false;           // between guns_on and guns_off: it fires wherever the player is
    float range = 0;             // fires within it, with the player in sight
    float spread = 0, rise = 0;  // of each streak around the player, aside and up or down
};

}  // namespace sz
