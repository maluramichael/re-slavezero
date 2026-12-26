// The script zRaider: a flying gunner of the eighth mission. It waits out of sight for its number, comes in along its
// path and then goes to and fro on it, the way that brings it nearer the player, slowing down to turn round and to stop
// for a pair of rockets. This is its mind; battle.cpp moves it and fires for it.
#pragma once
#include <cstdint>
#include <string>

#include "assets/level.h"
#include "assets/menu_data.h"

namespace sz {

class ZRaider {
public:
    // What it can tell of the player.
    struct Sight {
        float distance = 1e9f;
        bool sees = false;
        int way = 0;  // which way along its path brings it nearer: 1 on, -1 back, 0 neither
    };
    // What it does in one step.
    struct Deed {
        float advance = 0;  // ticks of its path, negative: back
        int rockets = 0;    // that leave now
    };

    // The values of SlaveZero.dat and of the level. Without a `model` the animations take no time.
    ZRaider() = default;
    ZRaider(const Instance& instance, const Dat& dat, const Model* model);

    Deed step(const Sight& sight);
    bool fires() const { return fires_; }
    const char* animation() const { return fires_ ? "a_raider_firerockets_fire" : "a_raider_fly_forward"; }
    float time() const { return time_; }  // ticks into the animation

    std::string section;
    float health = 0, damage = 0, splash = 0, splash_radius = 0;
    float start_speed = 0, max_speed = 0, climb_ticks = 0;  // of its rockets, units a tick
    float aside = 0, high = 0;                              // how far a rocket may go past the player, each way
    static constexpr float kExplodeBelow = -5;  // shot under this health it bursts at once, else it falls first
    uint32_t wakes = 0, dies = 0, item = 0;
    bool enters = false;  // it comes in along its path before it fights

private:
    const Model* model_ = nullptr;
    float time_ = 0, wait_ = 0, delay_ = 0;  // ticks
    float pace_ = 0, gain_ = 0;              // 0 to 1 of the path's speed, and how much of it a step adds
    float range_ = 0;
    int way_ = 1;
    bool fires_ = false;
};

}  // namespace sz
