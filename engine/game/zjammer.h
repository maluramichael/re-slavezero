// The script zJammer: the jumping soldier. While it fights it runs a few steps to and fro, leaps aside on its jets or
// takes off, hovers and sinks again; a hit makes it leap too. This is its mind; battle.cpp moves it.
#pragma once
#include <functional>

#include "assets/level.h"

namespace sz {

class ZJammer {
public:
    using Roll = std::function<float()>;  // 0 to below 1
    // What it can tell of the player.
    struct Sight {
        bool aimed = false;     // the gun on its back has the player
        float distance = 1e9f;  // over the ground
    };
    // What it does in one step.
    struct Deed {
        Vec3 move;       // in its own directions: ahead, left, up
        float turn = 0;  // degrees to the left it turns of its own
    };

    ZJammer() = default;
    // `military` picks the higher climb, `runs` word 3 of the level (it may move by itself), `keep` word 5 (nearer than
    // that it backs off). `body` is its model, whose part a_jammer_live_path holds the ways of its leaps; without it
    // they do not move it.
    ZJammer(bool military, bool runs, float keep, const Model* body);

    // One step of four ticks.
    Deed step(const Sight& sight, const Roll& roll);
    // It was hurt and lives.
    void hurt(const Roll& roll);
    // The path of the level: the event path_flying, and its end.
    void flies();
    void arrived();
    // Something stands where a leap goes.
    void stop();
    // In the air with nothing holding it: it falls until land().
    bool airborne() const { return airborne_; }
    bool sinks() const { return airborne_ && hover_ <= 0 && !leaping(); }
    void land();

    const char* animation() const;
    // Whether it turns to the player meanwhile: not while it runs or leaps.
    bool faces() const { return state_ == State::Fight || state_ == State::Hit; }
    bool loops() const { return state_ == State::Fight || state_ == State::Run; }
    float time() const { return time_; }  // ticks into the animation

private:
    enum class State { Fight, Run, StrafeLeft, StrafeRight, TakeOff, Climb, Hit };
    bool leaping() const { return state_ != State::Fight && state_ != State::Run && state_ != State::Hit; }
    void go(State state);
    void leap(const Roll& roll);
    const char* way() const;  // the animation of a_jammer_live_path, nullptr: none
    Vec3 along(float time) const;

    const Model* ways_ = nullptr;
    State state_ = State::Fight;
    bool military_ = false, runs_ = false, airborne_ = false, twice_ = false, back_ = false, shaken_ = false;
    float keep_ = 0, turn_ = 0;
    float time_ = 0, dodge_ = 0, hover_ = 0, flinch_ = 0;  // ticks
};

}  // namespace sz
