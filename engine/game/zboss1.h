// The script zBoss1 (zBoss1.dll): Argilus, the boss of m03_c. A scene brings it into its pool; from then on it stands
// there, turns after the player, hits who comes close and, as the numbers of the level ask, fires a beam or a ring.
// Armour on head, body and legs takes the hits before its health does. This is its mind; battle.cpp turns it and fires
// for it. Values are those of [zBoss1] in SlaveZero.dat.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "assets/level.h"
#include "assets/menu_data.h"

namespace sz {

class Argilus {
public:
    enum Part { kHead, kBody, kLegs };
    // What it does in one step.
    struct Deed {
        bool turns = false;
        bool hand = false;  // the blow lands
        bool ring = false;  // the ring sets out
        bool beam = false;  // the beam burns
    };

    Argilus() = default;
    // `model` of the boss, for the lengths of its animations and their events; without one they take no time.
    Argilus(const Dat& dat, const Model* model);

    // Its scene is over: it fights from now on.
    void start() { go(State::Idle); }
    bool waits() const { return state_ == State::Waiting; }
    bool dead() const { return state_ == State::Dead; }
    // The number of the beam or the ring; dropped while it does something else.
    void receive(uint32_t number);
    // One step of four ticks with the player this far over the ground. Sounds are the keys of [zBoss1] to play.
    Deed step(float distance, std::vector<const char*>& sounds);
    // Its scene has played this far: the sounds of the chains and the roar.
    void intro(float time, std::vector<const char*>& sounds) const;
    // A hit on this part. What it sends the level is added to `sends`.
    void hit(Part part, float amount, std::vector<const char*>& sounds, std::vector<uint32_t>& sends);

    const char* animation() const;
    float time() const { return time_; }  // ticks into the animation
    bool loops() const { return state_ == State::Idle; }
    float length() const;
    // Ticks since the ring set out, below 0: there is none.
    float ring() const { return ring_; }
    // Ticks into the ring attack, below 0: not in it.
    float charge() const { return state_ == State::Wave ? time_ : -1; }
    bool broken(Part part) const { return armour_[part] <= 0; }
    // What is left of all three.
    float armour() const;

    float health = 0, full = 0, hand_damage = 0, beam_damage = 0, wave_damage = 0;
    float turn_most = 0, turn_gain = 0, turn_brake = 0;  // degrees a second, and each second
    uint32_t bar_on = 0, bar_off = 0;                    // the numbers of the level
    float bar_width = 0;                                 // of the full bar, 1: as wide as the screen

private:
    enum class State { Waiting, Idle, Hand, Antic, Recoil, Firing, Follow, Wave, Enraging, Dead };
    void go(State state);
    bool passed(const char* event) const;  // in the step just taken

    const Model* model_ = nullptr;
    State state_ = State::Waiting;
    float time_ = 0, fired_ = 0, ring_ = -1;
    bool enraged_ = false;
    float armour_[3] = {};
    float enrage_at_ = 0, hand_range_ = 0, beam_ticks_ = 0;
    uint32_t beam_ = 0, wave_ = 0, enrage_sends_ = 0, death_sends_ = 0;
};

}  // namespace sz
