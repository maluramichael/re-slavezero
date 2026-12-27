// Plays a fight by itself with what a person has: keys held down, mouse buttons and mouse moves. It finds its way by
// trying the player's own steps and jumps in the level, goes where it can hit an enemy, fires and strafes, and fetches
// health and ammunition when it runs low, in the middle of a fight too when it is about to lose it.
#pragma once
#include <cstdint>
#include <deque>
#include <memory>
#include <set>
#include <unordered_map>
#include <vector>

#include "game/battle.h"
#include "game/collision.h"
#include "game/controls.h"
#include "game/zplayer.h"

namespace sz {

// Before the next step: the virtual key codes held and the mouse move in counts.
struct Pad {
    std::set<int> held;
    int dx = 0, dy = 0;
};

class Autopilot {
public:
    explicit Autopilot(const Controls& controls);

    Pad step(const World& world, const Player& player, const Battle& battle);
    // Enemies are left, but none it can get at.
    bool given_up() const { return given_up_; }

    // Where one try at walking or jumping ends.
    struct Walk {
        Vec3 end;
        bool jump = false;
        float yaw = 0;
    };

private:
    Pad decide(const World& world, const Player& player, const Battle& battle);
    // Whether the keys and the turn of `pad`, held on, drop the player to their death.
    bool deadly(const World& world, const Player& player, const Battle& battle, const Pad& pad) const;
    struct Edge {
        int to = 0;
        bool jump = false;
        float yaw = 0;
    };
    struct Node {
        Vec3 at;
        std::vector<Edge> edges;
        bool expanded = false;
        int failures = 0;  // ways into it that did not work when walked
        int leads_on = 0;  // 1: the way goes on from here, -1: a pit or a yard without a way out, 0: not tried
        int sought = 0;    // times it was gone to for an enemy: one that never shows from there is given up
    };

    int node(const Vec3& at);
    void look_ahead(const World& world, const std::deque<int>& open);
    void expand(const World& world, int from);
    bool leads_on(const World& world, int from);
    // The world the way net is made in: that of the level, or a copy without the doors a shot opens.
    const World& walkable(const World& world) const { return open_ ? *open_ : world; }
    void forget_net();
    bool left_behind(const Vec3& at) const;
    // The shut door a shot opens between the feet and the next place on the way; nullptr: none.
    static const Door* door_ahead(const World& world, const Vec3& feet, const Vec3& to, const Battle& battle);
    bool plan(const World& world, const Player& player, const Battle& battle);
    // Against Revenant Prime there is no way to plan: off the roof the storm is for, and shooting at what shows.
    void roofs(Pad& pad, const World& world, const Player& player, const Battle& battle, const Boss3& boss);
    void look(Pad& pad, const Player& player, float yaw, float pitch) const;
    // `steps`: how long to one side.
    void dodge(Pad& pad, const World& world, const Player& player, int steps = 24) const;
    bool can_hit(const World& world, const Vec3& feet, size_t enemy, const Battle& battle) const;
    bool can_break(const World& world, const Vec3& feet, const Prop& prop, const Battle& battle) const;

    float yaw_count_, pitch_count_;  // degrees a count of the mouse turns
    std::unique_ptr<World> open_;    // see walkable()
    std::vector<Node> nodes_;
    std::unordered_map<uint64_t, int> cells_;
    std::unordered_map<int, std::vector<Walk>> ahead_;  // of nodes the search has not come to yet
    std::vector<Edge> path_;                            // edges still to go, the first from path_from_
    int path_from_ = -1;
    Vec3 last_;      // where it was when it last got on
    int still_ = 0;  // steps without getting on
    int age_ = 0;    // of the path, in steps
    int steps_ = 0;
    bool jumping_ = false, given_up_ = false, breaking_ = false, fresh_ = false, rode_ = false;
    static constexpr int kHops = 16;  // without anything killed in between, then it gives up
    int stuck_ = 0, hop_ = 0, homing_ = 0, leap_ = 0;
    const ZTrigger* out_ = nullptr;  // the way out it set out for, when no node is inside it
    int hops_ = 0;                   // of stuck_, since an enemy fell
    size_t alive_ = 0;
    Vec3 goal_said_;
    Vec3 start_;  // where the level began
    size_t target_ = 0;
    int after_ = -1;                                     // the enemy the path leads to, -1: something else
    std::unordered_map<size_t, int> lost_;               // by enemy: how often a way to it did not work
    size_t broken_ = 0;                                  // props gone when the way net was made
    std::vector<bool> shut_;  // which doors stood shut at the step before
    std::vector<std::pair<Vec3, Vec3>> behind_;  // of doors that shut: their middle and the way to the player's side
    int firing_ = 0;                                     // steps at the target without hurting it
    int missed_ = 0;                                     // steps with the crosshair beside what it wants to break
    std::unordered_map<const ZTrigger*, int> opened_;    // times it was gone to for the door it opens
    std::set<const Prop*> left_alone_;                   // what it could not get the crosshair onto
    std::unordered_map<const void*, int> tried_;         // times it set out to break a prop or for a pickup
    std::unordered_map<const Prop*, float> prop_range_;  // from how far to shoot at it, once shots got lost
    const Prop* shot_at_ = nullptr;
    float prop_health_ = 0;
    float target_health_ = 0;
    float acid_ = -1e9f;                       // how high the acid of a boss stands
    bool climbing_ = false;                    // it is at its feet: up
    bool to_height_ = false;                   // the way leads up out of it
    bool to_health_ = false;                   // the way leads to health
    bool to_ammo_ = false;                     // the way leads to ammunition or to what it is shut in
    bool no_ammo_ = false;                     // looked for some since it ran dry, and there is none
    float no_help_ = -1;                       // the health at which it found no way to any
    std::unordered_map<size_t, float> range_;  // how close it has to get, by enemy; smaller after misses
};

}  // namespace sz
