// The script zBoss4 (zBoss4.dll): Maloar, the boss of m13_c. It holds its distance, strafes and shoots dark matter from
// the gun on its arm; came the player too close, or a shot at it once it is hurt, it shifts to one of four points and
// fires the beam from its mouth. At half its health the gun breaks and drops the Dark Matter rifle. This is its mind;
// battle.cpp looks and shoots for it. Values are those of [zBoss4] in SlaveZero.dat.
#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <vector>

#include "assets/level.h"
#include "assets/menu_data.h"
#include "game/ztank.h"

namespace sz {

class Maloar {
public:
    // What came of it since the last take().
    struct Deed {
        bool shot = false;     // a ball of dark matter
        bool recluse = false;  // one more small spider
        bool broke = false;    // the gun is gone, the rifle falls
        bool died = false;
        std::vector<const char*> sounds;  // keys of [zBoss4]
    };
    // A number in [low, high).
    using Chance = std::function<float(float, float)>;
    // Where a step from one place to another ends, walls and floor being in the way.
    using Walk = std::function<Vec3(const Vec3& from, const Vec3& to)>;

    Maloar() = default;
    Maloar(const Dat& dat, const Vec3& home, const std::array<Matrix, 4>& points);

    // Where the intro's scene left it.
    void place(const Vec3& position, float yaw) { position_ = position, yaw_ = yaw; }
    // A number of the level.
    void receive(uint32_t number);
    // For tests: less of it, the gun still breaks at half.
    void weaken(float left) { health = left, gun_ = left / 2; }
    // One step of four ticks. `player` are the player's feet.
    void step(const Vec3& player, const Walk& walk, const Chance& chance);
    // A step of the beam: `emitter` is its mouth, `target` the middle of the player.
    void aim(const Vec3& emitter, const Vec3& target);
    // What came of it; the next call gives only what is new.
    Deed take();
    void hit(float amount);
    // A shot of the player that is heard of left `from` heading `way` (of length one).
    void dodge(const Vec3& from, const Vec3& way);

    bool waits() const { return state_ == State::Dormant; }  // until its number
    bool dead() const { return state_ == State::Dead; }
    bool beam() const { return state_ == State::Beam; }
    bool winding() const { return state_ == State::Windup; }
    bool fires() const { return state_ == State::Antic || state_ == State::Fire; }  // the gun comes
    bool has_gun() const { return gun_ > 0; }
    float charged() const { return time_; }  // ticks into the animation
    const Vec3& position() const { return position_; }
    float yaw() const { return yaw_; }
    float head() const { return yaw_ + head_; }  // where the beam goes: degrees round, and up
    float pitch() const { return pitch_; }

    const char* animation() const;
    float time() const { return time_; }
    bool loops() const;

    float health = 0, full = 0;
    float shot_damage = 0, shot_speed = 0, shot_gravity = 0, scatter_across = 0, scatter_up = 0;
    float beam_damage = 0;
    int recluses = 0;  // how many it has at once
    uint32_t bar_on = 0, bar_off = 0, dies = 0;
    float bar_width = 0;  // of the full bar, 1: as wide as the screen

private:
    enum class State { Dormant, Idle, Walk, ShiftIn, ShiftOut, Windup, Beam, Antic, Fire, Dead, Strafe };

    void go(State state);
    bool attack(float away);
    void strafe(const Chance& chance);
    void rest();
    void shift();
    void turn(const Vec3& player);

    State state_ = State::Dormant;
    Vec3 position_, home_;
    std::array<Matrix, 4> points_;
    Lag lag_;
    float yaw_ = 0, head_ = 0, pitch_ = 0;
    float time_ = 0;                                                      // ticks into the state's animation
    float attack_wait_ = 0, strafe_wait_ = 0, move_wait_ = 0, burn_ = 0;  // ticks
    float forward_ = 0, side_ = 0;                                        // of a strafe, units a tick
    float gun_ = 0;                                                       // what is left of the gun on its arm
    const char* walking_ = "a_boss4_idle";                                // while it strafes or walks

    float move_delay_ = 0, approach_ = 0, tolerance_ = 0, leash_ = 0, speed_ = 0, turn_ = 0, close_ = 0, clear_ = 0;
    float phase_health_ = 0, delay_min_ = 0, delay_max_ = 0, range_ = 0;
    float beam_min_ = 0, beam_max_ = 0, turn_most_ = 0, turn_gain_ = 0, turn_brake_ = 0;
    uint32_t starts_ = 0, breeds_ = 0;
    Deed deed_;
};

}  // namespace sz
