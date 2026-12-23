// The scripts zExplosion, zSpecialEffect, zEffect and zPatch: an explosion, the effect of a hit or a scorch mark is a
// template whose parts flash, set off further explosions and pour out particles, as its animation events and
// Data/dat.zip: Emitters.dat say. Nothing here is kept between two pictures: what is to be seen follows from the
// template and the time since it went off.
#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "assets/level.h"
#include "scene/scene.h"

namespace sz {

// An explosion or a hit effect going on in the level, or a mark left on it.
struct Blast {
    std::string model;  // of the explosion, e_explosion_default
    Vec3 at;
    float floor = 0;    // nothing of it flies below this height
    uint32_t seed = 0;  // its dice
    int steps = 0;      // since it went off
    Vec3 normal;        // of the surface it lies on: its x axis points there; zero: as the template lies
};

// A beam or a piece of rocket smoke: a zEffect of a strip one unit long, stretched from one point to another, with
// the glares of its template at both ends. It shows in full for `hold` ticks and then loses `fade` of its opacity
// every tick.
struct Streak {
    const char* model;  // w_m99_rail, w_titan_railcore, w_rockettrail_medium
    Vec3 from, to;
    bool turns;  // its flat side round its length to the viewer: the object flag 0x100000 (0x428d50)
    float hold, fade;
    int steps = 0;

    float opacity() const {
        const float over = static_cast<float>(steps * 4) - hold;
        return over > 0 ? 1 - over * fade : 1;
    }
};

// When each explosion that a blast of this template sets off begins, in ticks: its own at 0 and one for every event
// "explosion_<name>" below it. Each of them sounds (zExplosion hands its sound on).
std::vector<float> explosion_times(const std::string& blast,
                                   const std::function<const Model*(const std::string&)>& find);

class ZExplosion {
public:
    static constexpr int kSteps = 240;  // after eight seconds nothing of any blast is left

    using Find = std::function<const Model*(const std::string&)>;  // Scene::model()

    explicit ZExplosion(const std::string& game);  // throws std::runtime_error

    // Every model a blast of this template draws, for Scene::load().
    std::vector<const Model*> parts(const std::string& blast, const Find& find) const;
    // What of the blast is to be seen now, added to `out`.
    void puffs(const Blast& blast, const Camera& camera, const Find& find, std::vector<Puff>& out) const;
    void puffs(const Streak& streak, const Camera& camera, const Find& find, std::vector<Puff>& out) const;

private:
    // One section of Emitters.dat; times in ticks.
    struct Emitter {
        std::string object;  // the template of a particle
        bool waits = false;  // for emit_start, otherwise it pours from the start
        bool cone = false, kite = true, align = false;
        float interval = 120, interval_part = 0;  // between two particles, and how much of it is chance
        float width = 0, height = 0, depth = 0;   // of the box they start in, half
        float speed = 3, speed_part = 0;          // six of them are one unit a tick
        float yaw_min = 0, yaw_max = 0;           // radians, of a fan
        float cone_height = 0, cone_min = 0, cone_max = 0;
        float emitter_life = -1, life = 12, fade = 0, gravity = 0;
        float texture_fps = 15, anim_speed = 1;
    };
    struct Scope;
    void walk(const Scope& scope, const Model& part, std::vector<const Model*>& chain, int depth) const;

    std::map<std::string, Emitter> emitters_;  // by the name of the emitter's part
};

}  // namespace sz
