// The script zConvoy: the boats the player escorts in the fifth mission. Each follows its path, stops at its
// "path_halt" events until the go number of its hall comes, and passes the path's "trigger_<number>" events on. While
// the mech stands in the way of one, the whole convoy waits. A boat whose health is gone sinks and sends its number.
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "assets/level.h"
#include "game/zpath.h"

namespace sz {

struct Boat {
    static constexpr float kBack = 100;     // the player is this far off before it goes on (zConvoy.dll 0x10002140)
    static constexpr int kWaitSteps = 150;  // and 600 ticks have passed

    // `path`: its first one, `balls`: what of its model stops the player and takes shots, in its own coordinates.
    Boat(const Instance& instance, size_t object, const ZPath& first, std::vector<Ball> of_model);

    size_t moving = 0;           // index in Scene::moving()
    std::string model, engine;   // the sound it makes as long as it lives
    uint32_t go = 0, sinks = 0;  // the number it waits for at a halt and the one it sends when it sinks, 0: none
    int type = 0;                // 0 escort, 1 gunship, 2 transport
    float health = 0;
    Vec3 position;
    float yaw = 0;
    std::vector<Ball> balls;
    ZPath path;
    std::string next;  // the path that follows this one, empty: none
    float walked = 0;  // ticks on the path
    float share = 1;   // of its speed: it gathers and loses it when the player is in its way
    bool halted = false, sunk = false;
    int skips = 0;   // halts it goes through, one for each go number that came
    int driven = 0;  // steps, for what is animated on it

    bool moves() const { return !sunk && !halted && share > 0; }
    // Where its balls are with the boat at `at`.
    std::vector<Ball> placed(const Vec3& at) const;
};

class Convoy {
public:
    std::vector<Boat> boats;

    void receive(uint32_t number);
    // One step. `player`: the mech's feet, nullptr: nobody to mind. `paths`: those the first ones lead on to, by name.
    // The numbers of the events passed are added to `out`.
    void step(const Vec3* player, float radius, float height, const std::map<std::string, ZPath>& paths,
              std::vector<uint32_t>& out);
    void sink(size_t boat);

private:
    bool in_the_way(const Boat& boat, const Vec3& to, const Vec3& player, float radius, float height) const;
    int blocker_ = -1, wait_ = 0;  // the boat the player stands in front of, and the steps still to wait
};

}  // namespace sz
