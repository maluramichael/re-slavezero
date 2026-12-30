// The script zBoss2 (zBoss2.dll): Sangonar, the boss of m06_a. It flies in the shaft the acid fills, on three paths, up
// and down with the player, fires plasma and homing rockets as the numbers of the level ask and a beam of its own
// accord. Having taken its share of a phase it dives into the acid and comes out again. This is its mind; battle.cpp
// shoots for it. Values are those of [zBoss2] in SlaveZero.dat.
#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "assets/level.h"
#include "assets/menu_data.h"
#include "game/zpath.h"

namespace sz {

class Sangonar {
public:
    // What came of it since the last take().
    struct Deed {
        bool bolt = false;                // a plasma bolt
        bool salvo = false;               // four rockets
        bool splash = false;              // into the acid or out of it
        std::vector<const char*> sounds;  // keys of [zBoss2]
        std::vector<uint32_t> sends;
    };
    // A number in [low, high).
    using Chance = std::function<float(float, float)>;

    Sangonar() = default;
    // `model` of the boss, for the lengths of its animations and the path of its dive; without one they take no time.
    Sangonar(const Dat& dat, const Model* model, const ZPath& first, const ZPath& second, const ZPath& third);

    // A number of the level.
    void receive(uint32_t number);
    // One step of four ticks. `player` are the player's feet, `surface` the height of the acid.
    void step(const Vec3& player, float surface, const Chance& chance);
    // What came of it; the next call gives only what is new.
    Deed take();
    void hit(float amount, const Chance& chance);

    bool waits() const { return phase_ == 0; }  // not there until its number
    bool dead() const { return phase_ == 4; }
    bool gone() const { return dead() && death_ <= 0; }
    // Under the acid between two dives: not to be seen or hit.
    bool shown() const { return phase_ != 0 && state_ != State::Under && !gone(); }
    const Vec3& position() const { return position_; }
    // The megabeam burns: battle.cpp aims it.
    bool beam() const { return fire_ == kSuper && anim_ == Anim::SuperFire; }
    bool charging() const { return fire_ == kSuper && anim_ == Anim::SuperCharge; }
    // Getting the beam ready: enough hits now and it does not come.
    bool winding() const { return fire_ == kSuper && anim_ != Anim::SuperFire; }
    // Whether it turns after the player, and whether it has to take the slow turn of the beam for it.
    bool turns() const;
    float charged() const { return time_; }  // ticks into the charge

    const char* animation() const;
    float time() const { return time_; }
    bool loops() const;

    float health = 0;
    float bolt_damage = 0, bolt_splash = 0, bolt_radius = 0, bolt_speed = 0, bolt_top = 0, bolt_scatter[2] = {};
    float rocket_damage = 0, rocket_speed = 0, rocket_yaw = 0, rocket_pitch = 0, rocket_limit = 0, rocket_life = 0;
    float beam_damage = 0, turn_most = 0, turn_gain = 0, turn_brake = 0;  // degrees a second, and each second
    float bar_width = 0;                                                  // of the full bar, 1: as wide as the screen
    uint32_t bar_on = 0, bar_off = 0;

private:
    enum class State { Hover, Climb, Under, Path, Super };
    enum class Anim {
        Hover,
        FlyUp,
        Burst,
        Dive,
        Death,
        PlasmaReady,
        PlasmaFire,
        RocketReady,
        RocketFire,
        BothReady,
        BothFire,
        SuperReady,
        SuperCharge,
        SuperFire,
        HitLight,
        HitHeavy
    };
    enum Fire { kNone = 0, kPlasma = 1, kRockets = 2, kBoth = 3, kRocketsAt = 4, kSuper = 5 };

    void go(Anim anim);
    float length() const;
    void follow(const ZPath& path, float ticks);
    void dive();
    void to_path(int phase);
    void set_fire(int fire, const Chance& chance);
    void stop_fire();
    void plasma(const Chance& chance);
    void attack(int start, const Chance& chance);
    bool climb_with(const Vec3& player, float margin);
    void ended();

    const Model* model_ = nullptr;
    ZPath paths_[3];
    int phase_ = 0, fire_ = kNone, asked_ = kNone;
    State state_ = State::Hover;
    Anim anim_ = Anim::Hover;
    float time_ = 0, walked_ = 0;  // ticks into the animation and along the path
    float wait_ = 0, mega_ = 0, delay_ = 0, hurt_wait_ = 0, hurt_sound_ = 0, interrupt_ = 0, death_ = 0, at_phase_ = 0;
    int shots_ = 0, rockets_at_ = 0;
    bool struck_ = false, out_ = false;  // flinching; out of the acid
    Vec3 position_, from_;
    Deed deed_;

    float height_ = 0, height_end_ = 0, heavy_ = 0, shots_min_ = 0, shots_max_ = 0, delay_min_ = 0, delay_max_ = 0;
    float mega_wait_ = 0, charge_ = 0, burn_ = 0, interrupt_most_ = 0;
    float phase_wait_[3] = {}, phase_damage_[3] = {};
    uint32_t starts_ = 0, shots_on_[3] = {}, shots_off_[3] = {}, again_ = 0, third_ = 0, third_path_ = 0;
    uint32_t fire_number_[4] = {};
};

}  // namespace sz
