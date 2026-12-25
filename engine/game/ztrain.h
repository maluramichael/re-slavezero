// The script zTrain (zTrain.dll: Setup 0x100012b0, tick 0x10001c30, collision 0x10001640): a train or a car of one on
// its path. It waits until it has a go, rides to the end and is gone; "path_halt" on the way stops it until the next.
// Riding it kills what it runs over, shot apart it blows up.
//
// zManta.dll (Setup 0x100012b0, tick 0x100020d0, events 0x10001d70) is the same on another path: a carrier that is not
// seen until its number comes and hauls a titan along a second path, whose events wake it. ponytail: its guns are left
// out, in the seventh mission it only ever fires within a range of one unit.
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
    bool rides = false;   // its engine runs
    bool halted = false;  // at a "path_halt"
    bool gone = false;    // at the end of its path, or shot apart
    bool struck = false;  // shot apart just now: its explosion is due
    ZPath path;
    Matrix at = {};                  // where it stands and how it is turned
    std::vector<Ball> balls;         // of its model, in its own space
    const char* section = "zTrain";  // of SlaveZero.dat
    float blast_damage = 0, blast_radius = 0;
    bool manta = false;      // not seen before it rides, runs nothing over
    bool airship = false;    // cannot be shot, runs nothing over
    std::string drone;       // the sound it names itself
    std::string cargo_name;  // the object it hauls, empty: none
    int cargo = -1;          // its enemy
    ZPath haul;              // the cargo's way
    float hauled = -1;       // ticks along it, -1: not set out yet
    bool carries = true;     // until "cargo_deployed": it takes the cargo with it when it goes down

    Train(const Instance& instance, size_t object, const ZPath& way) : moving(object), model(instance.name), path(way) {
        go = word(instance, 0);
        goes = static_cast<int32_t>(word(instance, 1));
        walked = static_cast<float>(static_cast<int32_t>(word(instance, 10)));
        sends = word(instance, 11);
        if (instance.properties.size() >= 68) std::memcpy(&health, instance.properties.data() + 64, 4);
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
        out.haul = cargo_way;
        out.cargo_name = cargo;
        return out;
    }

    static Train zeppelin(const Instance& instance, size_t object, const ZPath& way, const std::string& sound) {
        Train out(instance, object, way);
        out.airship = true;
        out.section = "zZeppelin";
        out.go = out.sends = 0;
        out.goes = 1;
        out.walked = 1;
        out.health = 0;
        out.drone = sound;
        return out;
    }

    bool seen() const { return !gone && (!manta || rides); }
    Vec3 position() const { return {at.m[12], at.m[13], at.m[14]}; }

    std::vector<Ball> placed() const {
        std::vector<Ball> out;
        out.reserve(balls.size());
        for (const Ball& ball : balls) out.push_back({transform(ball.at, at), ball.radius});
        return out;
    }

    void receive(uint32_t number) {
        if (number == go && !gone && !(manta && rides)) ++goes;
    }

    // One step of `ticks`; the numbers of the path's "trigger_<n>" events it passed go into `out`.
    void step(float ticks, std::vector<uint32_t>& out) {
        if (gone || !path) return;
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
            if (event != "path_halt") continue;
            if (goes > 0)
                --goes;
            else
                halted = true;
        }
        const Vec3 to = path.at(walked);
        at = path.turned(walked);
        at.m[12] = to.x, at.m[13] = to.y, at.m[14] = to.z;
        gone = walked >= path.length();
    }

    bool moves() const { return rides && !halted && !gone; }
};

}  // namespace sz
