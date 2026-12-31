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
    // A search of plan(): what it wishes for, the enemies in the order to fight them, and what it found.
    struct Wish {
        int kind = 0;  // see plan()
        const std::vector<size_t>* order = nullptr;
        bool hurt = false, dry = false;
        int found = -1;    // the node to go to, -1: none yet
        size_t rank = 0;   // in order, of the enemy that can be hit from found
        int highest = -1;  // of the places seen, should none be high enough
    };

    int node(const Vec3& at);
    void look_ahead(const World& world, const std::deque<int>& open);
    void expand(const World& world, int from);
    bool leads_on(const World& world, int from);
    // The world the way net is made in: that of the level, or a copy without the doors a shot opens.
    const World& walkable(const World& world) const { return open_ ? *open_ : world; }
    void forget_net();
    // The shut door a shot opens between the feet and the next place on the way; nullptr: none.
    static const Door* door_ahead(const World& world, const Vec3& feet, const Vec3& to, const Battle& battle);
    bool plan(const World& world, const Player& player, const Battle& battle);
    std::vector<size_t> fight_order(const Player& player, const Battle& battle, bool& duel) const;
    bool worth_seeking(const Wish& wish, const Battle& battle, bool duel, bool ship_waits) const;
    void search(const World& world, const Player& player, const Battle& battle, Wish& wish,
                std::unordered_map<int, std::pair<int, Edge>>& came);
    void seek_pickup(const World& world, const Player& player, const Battle& battle, int at, Wish& wish);
    void seek_enemy(const World& world, const Battle& battle, int at, Wish& wish);
    void seek_prop(const World& world, const Battle& battle, int at, Wish& wish);
    static bool by_convoy(const ZTrigger& trigger, const Battle& battle);
    void seek_trigger(const World& world, const Player& player, const Battle& battle, int at, Wish& wish);
    void seek_switch(const Battle& battle, int at, Wish& wish);
    void take_way(const Battle& battle, const Wish& wish, std::unordered_map<int, std::pair<int, Edge>>& came);
    // The steps of decide(), in its order.
    static const Train* dropship_in_sight(const World& world, const Vec3& feet, const Battle& battle);
    static bool boss_at_hand(const Battle& battle, const Vec3& feet);
    int nearest_target(const World& world, const Player& player, const Battle& battle) const;
    bool in_cover(const World& world, const Player& player, const Battle& battle) const;
    int needs_first(const World& world, const Player& player, const Battle& battle, int target);
    void shoot_dropship(Pad& pad, const World& world, const Player& player, const Train& dropship);
    void fire_at(Pad& pad, const World& world, const Player& player, const Battle& battle, size_t index, bool energy);
    void renew_net(const World& world, const Battle& battle);
    bool break_props(Pad& pad, const World& world, const Player& player, const Battle& battle, const Prop* only);
    void shoot_prop(Pad& pad, const World& world, const Player& player, const Battle& battle, const Prop& prop);
    void miss_prop(const Prop& prop);
    bool home_in(Pad& pad, const Player& player);
    bool hop_away(Pad& pad, const Player& player, const Battle& battle);
    bool on_the_way(const World& world, const Player& player, const Battle& battle);
    void follow_edge(Pad& pad, const World& world, const Player& player, const Battle& battle);
    bool shoot_door(Pad& pad, const World& world, const Player& player, const Battle& battle, const Vec3& to);
    void jump_edge(Pad& pad, const Player& player, const Edge& edge);
    void arrive(const Edge& edge);
    void drop_edge(const Edge& edge);
    // Against Revenant Prime there is no way to plan: off the roof the storm is for, and shooting at what shows.
    void roofs(Pad& pad, const World& world, const Player& player, const Battle& battle, const Boss3& boss);
    void run_to(Pad& pad, const Player& player, const Vec3& to);
    bool cross(Pad& pad, const World& world, const Player& player, const Revenant& mind, int roof);
    bool flee_roof(Pad& pad, const World& world, const Player& player, const Revenant& mind);
    bool fetch_on_roofs(Pad& pad, const World& world, const Player& player, const Battle& battle, const Revenant& mind);
    bool break_hut(Pad& pad, const World& world, const Player& player, const Battle& battle, const Revenant& mind);
    void shoot_from_roof(Pad& pad, const World& world, const Player& player, const Battle& battle, const Boss3& boss);
    // Sets walk_ and leap_yaw_ to a run-up from where the player stands whose jump comes down on a roof nearer to `to`
    // than to `from`: tried with the player's own physics. false: there is none from here.
    bool plan_leap(const World& world, const Player& player, const Vec3& from, const Vec3& to);
    void run_up(Pad& pad, const Player& player);
    void keep_moving(Pad& pad, const World& world, const Player& player);
    // Over to the roof at `to`, from here or from a spot it walks to first. `pair` names the two roofs. false: it knows
    // no such spot.
    bool leap_across(Pad& pad, const World& world, const Player& player, int pair, const Vec3& from, const Vec3& to);
    // Short legs over the roof round `from`, round what stands on it, to a spot with such a leap. Empty: none found.
    std::vector<Vec3> way_to_takeoff(const World& world, const Player& player, const Vec3& from, const Vec3& to);
    void look(Pad& pad, const Player& player, float yaw, float pitch) const;
    // One step of a leg over a roof: towards `spot`, jumping when pressing on does not get it anywhere. `last` and
    // `still` are where it last got on and the steps since.
    Pad leg(const Player& player, const Vec3& spot, Vec3& last, int& still) const;
    // `steps`: how long to one side.
    void dodge(Pad& pad, const World& world, const Player& player, int steps = 24) const;
    bool can_hit(const World& world, const Vec3& feet, size_t enemy, const Battle& battle) const;
    bool boards(const World& world, const Player& player, const Battle& battle, int target) const;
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
    int walk_ = -1;       // steps of the run-up still to go before a tried leap, -1: none
    float leap_yaw_ = 0;  // and the heading it was tried with
    float strafe_ = 1;    // the side it moves to on the roofs, 1: right
    // Steps on the roofs. Its own count and nothing carried over from the way up there: the fight goes the same when a
    // fresh pilot takes over a saved game at its start.
    int roof_steps_ = 0;
    std::vector<Vec3> legs_;  // still to walk to the takeoff for the pair of roofs legs_pair_
    Vec3 leg_last_;
    int legs_pair_ = -1, legs_step_ = 0, leg_still_ = 0, search_at_ = 0;
    bool tried_way_ = false;         // this step follows a way tried out with the player's physics: no pit guard
    const ZTrigger* out_ = nullptr;  // the way out it set out for, when no node is inside it
    int hops_ = 0;                   // of stuck_, since an enemy fell
    size_t alive_ = 0;
    Vec3 goal_said_;
    Vec3 start_;  // where the level began
    size_t target_ = 0;
    int after_ = -1;                                     // the enemy the path leads to, -1: something else
    std::unordered_map<size_t, int> lost_;               // by enemy: how often a way to it did not work
    size_t broken_ = 0;                                  // props gone when the way net was made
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
