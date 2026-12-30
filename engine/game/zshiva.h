// The script zShiva: the white giant of the eighth mission, its mini boss. It waits for its number, comes in along its
// path, then goes after the player: its hand at arm's length, else in turn four guided rockets, a beam and a plasma
// bolt. A hard hit throws it back. This is its mind; battle.cpp moves it and fires for it.
#pragma once
#include <cstdint>
#include <string>

#include "assets/level.h"
#include "assets/menu_data.h"

namespace sz {

class ZShiva {
public:
    // What it can tell of the player.
    struct Sight {
        float distance = 1e9f;  // over the ground
        bool sees = false, ahead = false;
    };
    // What it does in one step.
    struct Deed {
        bool turn = false, walk = false;
        bool punch = false;      // the hand reaches the player
        bool charge = false;     // the beam gets ready
        bool plasma200 = false;  // a bolt leaves
        bool rockets = false;    // four rockets leave
        bool beam = false;       // the beam burns
    };

    // The values of SlaveZero.dat and of the level. Without a `model` the animations take no time.
    ZShiva() = default;
    ZShiva(const Instance& instance, const Dat& dat, const Model* model);

    // One step of four ticks. `dice`, from 0 to 1, picks the wait after an attack and how long the beam burns.
    Deed step(const Sight& sight, float dice);
    // It was hurt this much and lives.
    void hit(float amount);

    const char* animation() const;
    float time() const { return time_; }  // ticks into the animation
    bool loops() const { return state_ == State::Stand || state_ == State::Walk || state_ == State::Beam; }

    std::string section;
    float health = 0, punch_damage = 0, punch_range = 0, punch_force = 0;
    float beam_damage = 0, bolt_damage = 0, bolt_splash = 0, bolt_radius = 0, bolt_start = 0, bolt_max = 0;
    float rocket_damage = 0, rocket_splash = 0, rocket_radius = 0, rocket_speed = 0, rocket_life = 0;  // life: seconds
    float rocket_limit = 0;                                                                            // seconds
    float death_radius = 0, death_damage = 0, explode_below = 0;
    float most = 0, gain = 0, brake = 0;  // how the beam follows the player (as the turret of zTank)
    uint32_t wakes = 0, dies = 0, item = 0, bar_on = 0, bar_off = 0;
    float bar_width = 0;  // of the full bar, 1: as wide as the screen

private:
    enum class State { Stand, Walk, Punch, RocketAntic, Rockets, BoltAntic, Bolt, BeamAntic, Beam, Stumble };
    enum Attack { kRockets, kBeam, kBolt, kAttacks };
    void go(State state);
    float length() const;
    bool passed(const char* event) const;  // in the step just taken

    const Model* model_ = nullptr;
    State state_ = State::Stand;
    float time_ = 0, wait_ = 0, burns_ = 0;                                        // ticks
    float delay_min_ = 0, delay_max_ = 0, beam_min_ = 0, beam_max_ = 0, big_ = 0;  // seconds, and the big hit
    float near_[kAttacks] = {}, far_[kAttacks] = {}, chase_ = 0, approach_ = 0;    // distances
    int next_ = kRockets;
    bool thrown_ = false;  // the attack of this animation has happened
};

}  // namespace sz
