// The script zTrain (zTrain.dll: Setup 0x100012b0, tick 0x10001c30, collision 0x10001640): a train or a car of one on
// its path. It waits until it has a go, rides to the end and is gone; "path_halt" on the way stops it until the next.
// Riding it kills what it runs over, shot apart it blows up.
//
// zManta.dll (Setup 0x100012b0, tick 0x100020d0, events 0x10001d70) is the same on another path: a carrier that is not
// seen until its number comes and hauls a titan along a second path, whose events wake it. ponytail: its guns are left
// out, in the seventh mission it only ever fires within a range of one unit.
//
// zDropShip.dll (Setup 0x100012b0, tick 0x10001dc0, events 0x10001ba0): the troop ship of the eleventh mission. It
// stands on its legs until its number comes, flies its path, lets a trooper out whenever another number comes and
// stays at the end of the path.
//
// zZeppelin.dll (Setup 0x100012b0, tick 0x10001aa0) is an advertising airship: it rides its path from the start, sounds
// what its words 8 to 15 name and shows the next of six liveries every "Advertisement Time". ponytail: shots pass
// through it, the original lets it be shot down.
#pragma once
#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

#include "game/messages.h"
#include "game/zdestructible.h"
#include "game/zpath.h"

namespace sz {

struct Train {
    size_t moving = 0;  // in Scene::moving()
    std::string model;
    uint32_t go = 0;      // word 0: each time this number comes, one more go
    uint32_t sends = 0;   // word 11: broadcast when it is shot apart
    long long goes = 0;   // word 1
    float walked = 0;     // ticks along the path; word 10 is where it starts, so that the cars of one train follow
    float health = 0;     // word 16
    float full = 1;       // the health it starts with
    HealthMeter meter;    // words 14 and 15 show and hide it (the endoskeletons of the twelfth mission)
    std::string name;     // of the object, for who goes after it
    bool hunted = false;  // an enemy goes after it, so their shots hit it too
    bool rides = false;   // its engine runs
    bool halted = false;  // at a "path_halt"
    bool gone = false;    // at the end of its path, or shot apart
    bool struck = false;  // shot apart just now: its explosion is due
    ZPath path;
    Matrix at = {};                  // where it stands and how it is turned
    std::vector<Ball> balls;         // of its model, in its own space
    const char* section = "zTrain";  // of SlaveZero.dat
    float blast_damage = 0, blast_radius = 0;
    bool manta = false;    // not seen before it rides, runs nothing over
    bool airship = false;  // cannot be shot, runs nothing over
    bool dropship = false;
    bool vulnerable = true;       // until "path_invulnerable"
    uint32_t drop = 0;            // the number that lets a trooper out (dropship, word 18)
    bool dropping = false;        // one is due
    std::string trooper;          // the object the troopers are copies of
    size_t troopers = 0;          // the first of those copies among the enemies
    const Model* body = nullptr;  // of the dropship: its parts a_m11_emit01 to 04 are where they come out
    std::string drone;            // the sound it names itself
    std::string cargo_name;       // the object it hauls, empty: none
    int cargo = -1;               // its enemy
    ZPath haul;                   // the cargo's way
    float hauled = -1;            // ticks along it, -1: not set out yet
    bool carries = true;          // until "cargo_deployed": it takes the cargo with it when it goes down

    Train(const Instance& instance, size_t object, const ZPath& way) : moving(object), model(instance.name), path(way) {
        go = word(instance, 0);
        goes = static_cast<int32_t>(word(instance, 1));
        walked = static_cast<float>(static_cast<int32_t>(word(instance, 10)));
        sends = word(instance, 11);
        if (instance.properties.size() >= 68) std::memcpy(&health, instance.properties.data() + 64, 4);
        full = std::max(health, 1.0f);
        meter.on = word(instance, 14), meter.off = word(instance, 15);
        meter.texture = "i_hud_endoskeleton";  // zTrain.dll 0x100012b0
        meter.width = real(instance, 16) / 100;
        name = instance.object;
        at = path ? path.turned(walked) : instance.matrix;
        const Vec3 start =
            path ? path.at(walked) : Vec3{instance.matrix.m[12], instance.matrix.m[13], instance.matrix.m[14]};
        at.m[12] = start.x, at.m[13] = start.y, at.m[14] = start.z;
    }

    // Words 8 the number that starts it, 9 to 16 its path, 18 to 25 the cargo, 26 to 33 the cargo's path, 34 the
    // number it sends when it is shot down.
    static Train carrier(const Instance& instance, size_t object, const ZPath& way, const ZPath& cargo_way,
                         const std::string& cargo) {
        Train out(instance, object, way);
        out.manta = true;
        out.section = "zManta (Sovkhan)";  // the field that would pick the rebels' is never set
        out.go = word(instance, 8);
        out.goes = 0;
        out.walked = 1;
        out.sends = word(instance, 34);
        out.meter = {};
        out.haul = cargo_way;
        out.cargo_name = cargo;
        return out;
    }

    // Words 0 the number that starts it, 1 the one it sends when it is shot apart, 2 its path, 10 the trooper, 18 the
    // number that lets one out, 19 and 20 those that show and hide its meter, 21 the width of its bar, 22 its
    // label.
    static Train troopship(const Instance& instance, size_t object, const ZPath& way, const std::string& label,
                           const std::string& trooper) {
        Train out(instance, object, way);
        out.dropship = true;
        out.section = "zDropShip";
        out.goes = 0;
        out.walked = 0;
        out.sends = word(instance, 1);
        out.drop = word(instance, 18);
        out.meter.on = word(instance, 19), out.meter.off = word(instance, 20);
        out.meter.texture = label;
        out.meter.width = real(instance, 21) / 100;
        out.trooper = trooper;
        out.at = instance.matrix;
        return out;
    }

    static Train zeppelin(const Instance& instance, size_t object, const ZPath& way, const std::string& sound) {
        Train out(instance, object, way);
        out.airship = true;
        out.section = "zZeppelin";
        out.go = out.sends = 0;
        out.meter = {};
        out.goes = 1;
        out.walked = 1;
        out.health = 0;
        out.drone = sound;
        return out;
    }

    bool seen() const { return !gone && (!manta || rides); }
    Vec3 position() const { return {at.m[12], at.m[13], at.m[14]}; }

    // Where to aim at it: between the balls of its model.
    Vec3 middle() const {
        Vec3 sum = {};
        for (const Ball& ball : balls) sum = {sum.x + ball.at.x, sum.y + ball.at.y, sum.z + ball.at.z};
        if (balls.empty()) return position();
        const float share = 1.0f / static_cast<float>(balls.size());
        return transform({sum.x * share, sum.y * share, sum.z * share}, at);
    }

    std::vector<Ball> placed() const {
        std::vector<Ball> out;
        out.reserve(balls.size());
        for (const Ball& ball : balls) out.push_back({transform(ball.at, at), ball.radius});
        return out;
    }

    void receive(uint32_t number) {
        if (number == go && !gone && !(manta && rides)) ++goes;
        if (dropship && number == drop && !gone) dropping = true;
    }

    // One step of `ticks`; the numbers of the path's "trigger_<n>" events it passed go into `out`.
    void step(float ticks, std::vector<uint32_t>& out) {
        if (gone || !path || (dropship && walked >= path.length())) return;
        if (!rides || halted) {
            if (goes <= 0) return;
            --goes;
            rides = true;
            halted = false;
        }
        const float from = walked;
        walked = std::min(from + ticks, path.length());
        std::vector<std::string> events;
        path.events(from, walked, events);
        for (const std::string& event : events) {
            if (const uint32_t number = event_number(event)) out.push_back(number);
            if (event == "cargo_deployed") carries = false;
            if (event == "path_vulnerable") vulnerable = true;
            if (event == "path_invulnerable") vulnerable = false;
            if (event == "path_drop_sentinel1") dropping = true;
            if (event != "path_halt") continue;
            if (goes > 0)
                --goes;
            else
                halted = true;
        }
        const Vec3 to = path.at(walked);
        at = path.turned(walked);
        at.m[12] = to.x, at.m[13] = to.y, at.m[14] = to.z;
        gone = walked >= path.length() && !dropship;
    }

    bool moves() const { return rides && !halted && !gone && !(dropship && walked >= path.length()); }
};

}  // namespace sz
