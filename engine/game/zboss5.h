// The script zBoss5 (zBoss5.dll): the SovKhan, the boss of m15_c and the last enemy of the game. It walks round the
// tower in the middle of its arena, turns to the player and then shoots its arm gun, a salvo of homing rockets or a
// long beam from its mouth, strikes the ground if the player is near, and calls the dark matter storm when it is nearly
// done. Only its head takes hits. This is its mind; battle.cpp shoots for it. Values are those of [zBoss5] in
// SlaveZero.dat.
#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "assets/level.h"
#include "assets/menu_data.h"
#include "game/zpath.h"
#include "game/ztank.h"

namespace sz {

class SovKhan {
public:
    // What came of it since the last take().
    struct Deed {
        bool slug = false;                // one round of its arm gun
        bool rocket = false;              // one rocket out of the next launcher
        bool wave = false;                // the blow on the ground
        std::vector<const char*> sounds;  // keys of [zBoss5]
        std::vector<uint32_t> sends;      // numbers of the level
    };
    // A number in [low, high).
    using Chance = std::function<float(float, float)>;

    SovKhan() = default;
    // `body` is its model, `place` where the level has it; both have to outlive this.
    SovKhan(const Dat& dat, const Model& body, const Instance& place);

    // A number of the level.
    void receive(uint32_t number);
    // One step of four ticks. `player` are the player's feet.
    void step(const Vec3& player, const Chance& chance);
    // A step of the beam: `emitter` is its mouth, `target` the middle of the player.
    void aim(const Vec3& emitter, const Vec3& target);
    // What came of it; the next call gives only what is new.
    Deed take();
    void hit(float amount);
    // For tests: less of it.
    void weaken(float left);

    bool waits() const { return state_ == State::Waits; }  // until its number
    bool dead() const { return state_ == State::Dead; }
    bool beam() const { return state_ == State::Fire && mode_ == Mode::Beam; }
    bool fires() const { return state_ == State::Fire && mode_ == Mode::Gun; }  // the gun runs
    int stage() const { return stage_; }                                        // 0 to 2
    const Vec3& position() const { return position_; }
    float yaw() const { return yaw_ + turned_; }
    float head() const { return yaw() + head_; }  // where the beam goes: degrees round, and up
    float pitch() const { return pitch_; }

    const char* animation() const;
    float time() const { return time_; }
    bool loops() const { return state_ == State::Walk || state_ == State::Fire; }

    float health = 0, full = 0;
    float slug_damage = 0, slug_speed = 0, slug_gravity = 0, scatter_across = 0, scatter_up = 0;
    float rocket_damage = 0, rocket_splash = 0, rocket_radius = 0, rocket_speed = 0;
    float rocket_yaw = 0, rocket_pitch = 0, rocket_limit = 0, rocket_life = 0;  // degrees; ticks
    float beam_damage = 0;
    float wave_damage = 0, wave_radius = 0;
    float foot_damage = 0, foot_range = 0;
    uint32_t bar_on = 0, bar_off = 0, dies = 0;
    float bar_width = 0;  // of the full bar, 1: as wide as the screen

private:
    enum class State { Waits, Walk, About, Ready, TurnIn, Antic, Fire, TurnOut, Dead };
    enum class Mode { None, Gun, Rockets, Beam, Wave, Storm };

    void go(State state);
    float ticks(const char* animation) const;
    void walk(const Vec3& player);
    Mode pick(const Vec3& player, const Chance& chance);
    void begin(Mode mode, const Chance& chance);
    void fire(const Chance& chance);
    void done(const Chance& chance);

    const Model* body_ = nullptr;
    ZPath paths_[3];  // of the three stages
    State state_ = State::Waits;
    Mode mode_ = Mode::None;
    Vec3 position_, center_;
    Lag turn_, lift_;
    float yaw_ = 0, turned_ = 0, turn_to_ = 0, head_ = 0, pitch_ = 0;
    float time_ = 0;                  // ticks into the state's animation
    float round_ = 0;                 // how far round its path, 0 to 1
    float way_ = 1;                   // 1: forward along the path
    float wait_ = 0, shot_wait_ = 0;  // ticks
    float last_shot_ = 0;             // health below which it only burns
    float storm_[2] = {};             // health below which the storm comes, 0: has come
    float phase_[2] = {};             // what it takes to end each of the first two stages
    float delay_[2] = {}, shot_delay_[2] = {}, rocket_delay_[2] = {}, beam_time_[2] = {}, storm_time_[2] = {};
    float shots_[2] = {}, rockets_[2] = {};
    float turn_most_ = 0, turn_gain_ = 0, turn_brake_ = 0, wave_near_ = 0, tolerance_ = 0, stage_from_ = 0;
    uint32_t starts_ = 0, podium_in_ = 0, podium_out_ = 0, phase_sends_[2] = {}, storm_sends_ = 0;
    int left_ = 0, stage_ = 0;  // shots left of this salvo
    bool in_podium_ = false, struck_ = false;
    Deed deed_;
};

}  // namespace sz
