// The script zTitan: the mini boss of the first mission. It waits below the street for its number, comes up along its
// path and fights: a rail shot fixed a moment before it goes, a sabre at arm's length, and after a hit a shell nothing
// gets through, from which it lobs fire streaks. Over the floor it falls and lands. This is its mind; battle.cpp moves
// it and fires for it.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "assets/level.h"
#include "assets/menu_data.h"

namespace sz {

class ZTitan {
public:
    // What it can tell of the player.
    struct Sight {
        float distance = 1e9f;             // over the ground
        bool sees = false, ahead = false;  // ahead: within the swing of the gun
    };
    // What it does in one step.
    struct Deed {
        bool turn = false, walk = false;
        bool lock = false;   // the rail gun points where it will shoot
        bool rail = false;   // and now it shoots
        bool sabre = false;  // the blade reaches the player
        bool streaks = false;
    };

    // The values of SlaveZero.dat and of the level. Without a `model` the animations take no time.
    ZTitan() = default;
    ZTitan(const Instance& instance, const Dat& dat, const Model* model);

    // One step of four ticks. `dice`, from 0 to 1, picks the wait after a rail shot.
    Deed step(const Sight& sight, float dice);
    // Nothing below its feet: it falls until land().
    void fall();
    bool falls() const { return state_ == State::Fall; }
    void land();
    // It was hurt and lives.
    void hit(bool sees);
    // In its shell nothing hurts it.
    bool shelled() const;

    const char* animation() const;
    // The parts of its model that are not drawn in this animation, `time` ticks into it: the two glows of its gun and
    // blade, the blade's streak and the fire of its launcher. The script (zTitan.dll 0x10002aa0) hides them at every
    // new animation and shows the ones that animation uses.
    static std::vector<std::string> unseen(const std::string& animation, float time);
    float time() const { return time_; }  // ticks into the animation
    bool loops() const { return state_ == State::Stand || state_ == State::Walk || state_ == State::Fall; }

    // Falls from this height on, this much faster every step, up to a speed in units a step.
    float fall_height = 0, fall_faster = 0, fall_most = 0;
    float health = 0, rail_damage = 0, sabre_damage = 0, sabre_range = 0;
    float streak_damage = 0, streak_splash = 0, streak_radius = 0, streak_height = 0, death_radius = 0,
          death_damage = 0;
    uint32_t wakes = 0, dies = 0, bar_on = 0, bar_off = 0;  // the numbers of the level
    float bar_width = 0;                                    // of the full bar, 1: as wide as the screen
    float aim_off = 0, aim_high = 0;  // how far the rail gun may point beside and above or below the player, each way

private:
    enum class State { Stand, Walk, Aim, Recoil, Sabre, Flinch, Shell, Streaks, Fall, Land };
    void go(State state);
    float length() const;
    bool passed(const char* event) const;  // in the step just taken

    const Model* model_ = nullptr;
    State state_ = State::Stand;
    float time_ = 0;
    float rail_wait_ = 0, streak_wait_ = 0, flinch_wait_ = 0;  // ticks
    float delay_min_ = 0, delay_max_ = 0, streak_delay_ = 0;   // seconds
    float range_ = 0, chase_ = 0, keep_ = 0;
};

}  // namespace sz
