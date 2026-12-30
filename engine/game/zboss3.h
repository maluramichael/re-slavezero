// The script zBoss3 (zBoss3.dll): Revenant Prime, the boss of m09_c, in three controllers. Alpha and Beta fly past,
// leave, then take turns rising round the roof the player stands on and firing. Worn down far enough for the number of
// roofs left, they merge into Delta, whose Dark Matter Storm brings a tower down, and part again. All three share the
// health. This is their mind; battle.cpp shoots for them. Values are those of [zBoss3] in SlaveZero.dat.
#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "assets/level.h"
#include "assets/menu_data.h"
#include "game/zpath.h"

namespace sz {

class Revenant {
public:
    enum { kAlpha, kBeta, kDelta, kBodies };
    static constexpr int kRoofs = 4;
    // What a body does: the states of the original's switch.
    enum class State {
        Waits,   // for its number
        Intro,   // the fly past
        Escape,  // to its way out
        Leave,
        Gone,       // until the second phase
        Popup,      // up behind a building, or from below on the way to the merge
        Descend,    // after parting
        Hidden,     // until the other one hands the turn over
        Dive,       // Alpha after parting, then it attacks again
        Merge,      // into Delta
        Merged,     // the two while Delta is there
        Unmerge,    // apart
        Aim,        // Delta turns to the tower
        Antic,      // and raises the storm
        Storm,      //
        StormAway,  // Delta between two storms
    };
    // What came of it since the last take().
    struct Deed {
        std::vector<uint32_t> sends;
        std::vector<int> fired;                           // bodies whose gun fired
        std::vector<std::pair<const char*, int>> sounds;  // a key of [zBoss3] and the body it is heard from
        bool joined = false;                              // the flash of the merge, where Delta appears
    };
    // A number in [low, high).
    using Chance = std::function<float(float, float)>;
    using Find = std::function<const Instance*(const std::string&)>;
    using Models = std::function<const Model*(const std::string&)>;

    Revenant() = default;
    // The three controllers of the level, by their word 0: Alpha, Beta, Delta. `find` looks the paths and spots up.
    Revenant(const Dat& dat, const std::array<const Instance*, kBodies>& bodies, const Find& find, const Models& model);

    // A number of the level.
    void receive(uint32_t number, const Chance& chance);
    // One step of four ticks.
    void step(const Chance& chance);
    void hit(int body, float amount);
    Deed take();
    // Every number it can send.
    void can_send(std::set<uint32_t>& out) const;

    bool dead() const { return health <= 0; }
    bool shown(int body) const { return !dead() && !bodies_[body].hidden; }
    State state(int body) const { return bodies_[body].state; }
    const Matrix& place(int body) const { return bodies_[body].place; }
    Vec3 position(int body) const;
    float yaw(int body) const;
    const char* animation(int body) const { return bodies_[body].animation; }
    float time(int body) const { return bodies_[body].time; }
    bool loops(int body) const { return bodies_[body].loops; }
    // For the autopilot: the roof the player was last on, the one the storm is for, how many stand.
    int roof() const { return roof_; }
    int target() const { return target_; }
    int standing_roofs() const { return roofs_; }
    bool stands(int roof) const { return !fallen_[roof]; }
    // The second phase is on.
    bool fighting() const { return !dead() && bodies_[kAlpha].state >= State::Popup; }
    Vec3 tower(int roof) const { return towers_[roof]; }
    // The storm is on its way to the tower of target().
    bool storming() const;

    float health = 0;  // of the second phase, shared
    float shot_damage = 0, shot_speed = 0, scatter_across = 0, scatter_up = 0;
    float bar_width = 0;               // of the full bar, 1: as wide as the screen
    uint32_t bar_on = 0, bar_off = 0;  // of Delta's bar
    std::string patch;                 // where a bolt ends on a wall

private:
    struct Body {
        State state = State::Waits;
        const Model* model = nullptr;
        const Model* rail = nullptr;  // its part a_*_path, whose tracks are the flights from where it stands
        Matrix place, start;          // and of the instance, for the merge point
        ZPath path;                   // what it flies along now
        const char* animation = "";
        float time = 0, walked = 0, first = 0;  // ticks into the animation, on the path, and the phase health
        bool loops = true, hidden = false, merging = false;
        float multiplier = 1;
        uint32_t wakes = 0, goes = 0, second = 0;  // words 1, 26 and 27
        ZPath intro, leave, apart;
        Vec3 out, emitter_at;  // where it escapes to
        Matrix emitter;        // where it rises to merge
    };

    void play(Body& body, const char* animation, bool loops);
    void fly(Body& body, const ZPath& path, State state);
    // From where it stands, along the track of its rail.
    void fly_own(Body& body, const char* track, State state);
    bool walk(Body& body);  // true: at the end of its path
    void events(int index, float from, float to, const Chance& chance);
    void popup(int index, const Chance& chance);
    void pass(int from, const Chance& chance);
    void capture(int index);
    bool enough() const { return roofs_ <= 0 || health >= thresholds_[roofs_]; }
    void think(int index, const Chance& chance);
    void storm_ends();

    std::array<Body, kBodies> bodies_;
    Matrix spots_[kRoofs][kRoofs];
    Vec3 towers_[kRoofs];
    float thresholds_[kRoofs + 1] = {};
    float phase_health_ = 0, merge_multiplier_ = 1;
    float storm_time_ = 0, storm_delay_ = 0, final_time_ = 0, final_delay_ = 0, storm_left_ = 0, delay_left_ = 0;
    uint32_t storm_sends_[kRoofs] = {}, on_roof_[kRoofs] = {}, merged_sends_ = 0, unmerged_sends_ = 0, death_sends_ = 0;
    bool storm_sent_ = false, fallen_[kRoofs] = {};
    int roofs_ = kRoofs, roof_ = 0, last_roof_ = 0, target_ = 0, last_spot_ = -1;
    Deed deed_;
};

}  // namespace sz
