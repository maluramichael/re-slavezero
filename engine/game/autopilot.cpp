#include "game/autopilot.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <deque>
#include <thread>
#include <unordered_set>

#include "game/wcamera.h"

namespace sz {
namespace {

constexpr float kDegrees = 180 / 3.14159265f;
constexpr float kCell = 32, kBand = 24;                        // nodes of the way net: one in such a box
constexpr float kRange = 320, kMuzzle = 45, kArmsReach = 120;  // the last: of Argilus
constexpr float kPunch = 40;                                   // without ammunition only the fist is left
constexpr float kTough = 30;                                   // worth a missile: a sentinel, a widow and up
constexpr int kTries = 40;                                     // plans for one prop
constexpr float kOnTheWay = 300;                               // this close, what is lying about is taken
constexpr int kKeyFire = 0x01, kKeyRocket = 0x02;              // VK_LBUTTON, VK_RBUTTON

// Not a shot left for the slug gun: a shell of the siege cannon takes ten.
bool no_slugs(const Arms& arms) {
    return arms.ammo[kSlug] < (arms.siege ? 10 : 1);
}

bool armed(const Arms& arms) {
    return !no_slugs(arms) || arms.ammo[kMissile] > 0 || (arms.plasma && arms.ammo[kEnergy] > 0);
}
// ponytail: thresholds tuned on the first mission; fetching far sooner drags it to pickups it cannot come back from.
bool is_hurt(const Arms& arms) {
    return arms.health < 50;
}
bool is_dry(const Arms& arms) {
    return arms.ammo[kSlug] < 25 && arms.ammo[kMissile] < 5;
}
// Little enough to open a building for more: later there may be nothing left to open it with.
bool is_low(const Arms& arms) {
    return arms.ammo[kSlug] < 60 && arms.ammo[kMissile] < 5;
}
// Out of the fight and off to the next health: against the titan, which takes 12 a hit, staying on is death.
constexpr float kFlee = 40;
constexpr float kWolfNear = 500;  // a wolf spider this close is fought with the energy gun
// The feet this far over rising acid: it sets off upwards, and goes until it is that far over it.
constexpr float kWet = 60, kDry = 150, kSoaked = 0;
// With little left it takes on with the fist whom the fist fells, and keeps the rounds for what only they break: the
// generators, 64 of the Avenger's each.
bool spares(const Battle& battle, const Enemy& enemy) {
    const Arms& arms = battle.arms();
    if (arms.ammo[kSlug] >= 80 || arms.ammo[kMissile] >= 5) return false;
    if (enemy.script != "zpiranha" && enemy.script != "zsentinel1") return false;
    // Not under the fire of a titan: there every second counts.
    for (const Enemy& other : battle.enemies())
        if (other.script == "ztitan" && other.dead < 0) return false;
    return std::any_of(battle.props().begin(), battle.props().end(), [](const Prop& prop) {
        return !prop.gone && prop.shootable && !prop.building && prop.full >= 50;
    });
}
float flat(const Vec3& a, const Vec3& b) {
    return std::hypot(a.x - b.x, a.y - b.y);
}
float turn_of(float degrees) {
    return std::remainder(degrees, 360.0f);
}
float heading(const Vec3& from, const Vec3& to) {
    return std::atan2(to.y - from.y, to.x - from.x) * kDegrees;
}
bool at_hand(const ZTrigger& trigger, const Vec3& feet) {
    return flat(feet, trigger.middle()) < 150 && std::fabs(feet.z - trigger.middle().z) < 100;
}
// The Train Array, on whose end the seventh mission ends, at hand. ponytail: known by its health alone, it is the only
// destructible that big.
const Prop* stronghold(const Battle& battle, const Vec3& feet) {
    for (const Prop& prop : battle.props())
        if (!prop.gone && prop.shootable && !prop.building && prop.full >= 1000 &&
            flat(feet, prop.middle()) < 2 * kRange)
            return &prop;
    return nullptr;
}
bool is_health(const Pickup& pickup) {
    return pickup.model == "p_health_full" || pickup.model == "p_health_partial";
}
// Whether taking it wastes next to nothing: then it is worth a few steps.
bool fits(const Pickup& pickup, const Arms& arms) {
    if (is_health(pickup)) return arms.health <= 80;
    if (pickup.model == "p_ammo_slug") return arms.ammo[kSlug] <= arms.ammo_max[kSlug] - 60;
    return pickup.model == "p_ammo_missile" && arms.ammo[kMissile] <= arms.ammo_max[kMissile] - 12;
}
// Whether something needed now is shut inside this building.
bool shuts_in(const Prop& prop, const Battle& battle) {
    for (const Pickup& pickup : battle.pickups()) {
        if (pickup.taken || !prop.holds(pickup.position, 1)) continue;
        if (is_health(pickup)
                ? is_hurt(battle.arms())
                : is_low(battle.arms()) && (pickup.model == "p_ammo_slug" || pickup.model == "p_ammo_missile"))
            return true;
    }
    return false;
}
bool near_pickup(const Vec3& feet, const Pickup& pickup) {
    return flat(feet, pickup.position) < 26 && pickup.position.z - feet.z > -30 && pickup.position.z - feet.z < 70;
}

}  // namespace

Autopilot::Autopilot(const Controls& controls) : yaw_count_(controls.yaw(1)), pitch_count_(controls.pitch(1)) {}

int Autopilot::node(const Vec3& at) {
    const auto part = [](float v, float size) {
        return static_cast<uint64_t>(static_cast<int>(std::floor(v / size)) + 0x8000) & 0xFFFF;
    };
    const uint64_t key = part(at.x, kCell) << 32 | part(at.y, kCell) << 16 | part(at.z, kBand);
    const auto found = cells_.emplace(key, static_cast<int>(nodes_.size()));
    if (found.second) nodes_.push_back({at, {}, false});
    return found.first->second;
}

namespace {

// Where sixteen ways of walking a short stretch and of jumping end up.
std::vector<Autopilot::Walk> walks_from(const World& world, const Vec3& start) {
    std::vector<Autopilot::Walk> walks;
    for (int way = 0; way < 16; ++way) {
        const float yaw = static_cast<float>(way) * 22.5f;
        for (const bool jump : {false, true}) {
            Player player(start, yaw);
            player.step(world, {});
            Keys keys;
            keys.forward = true;
            keys.jump = jump;
            for (int i = 0; i < 90; ++i) {
                player.step(world, keys);
                keys.jump = false;
                if (player.state() != Player::State::Air &&
                    (jump ? i > 1 : flat(player.position(), start) >= kCell || i >= 12))
                    break;
            }
            const Vec3 end = player.position();
            if (player.state() == Player::State::Air || end.z < start.z - 500 || flat(end, start) < 6) continue;
            walks.push_back({end, jump, yaw});
        }
    }
    return walks;
}

// SLAVEZERO_THREADS: the test runner plays several missions at once and gives each its share of the cores.
size_t planner_threads() {
    const char* share = std::getenv("SLAVEZERO_THREADS");
    const int threads = share ? std::atoi(share) : 0;
    return threads > 0 ? static_cast<size_t>(threads) : std::max(1u, std::thread::hardware_concurrency());
}

}  // namespace

// The walks are physics and nothing else: those of the nodes next in line are worked out ahead, on every core. What
// comes of them is the same as one by one.
void Autopilot::look_ahead(const World& world, const std::deque<int>& open) {
    static const size_t cores = planner_threads();
    std::vector<std::pair<const Vec3, std::vector<Walk>*>> work;
    for (size_t i = 0; i < open.size() && work.size() < 4 * cores; ++i) {
        const Node& node = nodes_[static_cast<size_t>(open[i])];
        if (!node.expanded && !ahead_.count(open[i])) work.emplace_back(node.at, &ahead_[open[i]]);
    }
    std::vector<std::thread> threads;
    const World& net = walkable(world);
    for (size_t t = 0; t < std::min(cores, work.size()); ++t)
        threads.emplace_back([&work, &world = net, t] {
            for (size_t i = t; i < work.size(); i += cores) *work[i].second = walks_from(world, work[i].first);
        });
    for (std::thread& thread : threads) thread.join();
}

void Autopilot::expand(const World& world, int from) {
    if (nodes_[static_cast<size_t>(from)].expanded) return;
    nodes_[static_cast<size_t>(from)].expanded = true;
    const auto found = ahead_.find(from);
    const std::vector<Walk> walks = found != ahead_.end()
                                        ? std::move(found->second)
                                        : walks_from(walkable(world), nodes_[static_cast<size_t>(from)].at);
    if (found != ahead_.end()) ahead_.erase(found);
    for (const Walk& walk : walks) {
        const int to = node(walk.end);
        if (to != from) nodes_[static_cast<size_t>(from)].edges.push_back({to, walk.jump, walk.yaw});
    }
}

// Drops and walls that stop one side only make places nobody gets out of: few others can be reached from there.
bool Autopilot::leads_on(const World& world, int from) {
    constexpr size_t kEnough = 250;
    if (nodes_[static_cast<size_t>(from)].leads_on == 0) {
        std::unordered_set<int> seen = {from};
        std::vector<int> open = {from};
        for (size_t i = 0; i < open.size() && open.size() < kEnough; ++i) {
            expand(world, open[i]);
            for (const Edge& edge : nodes_[static_cast<size_t>(open[i])].edges)
                if (seen.insert(edge.to).second) open.push_back(edge.to);
        }
        if (open.size() >= kEnough)
            nodes_[static_cast<size_t>(from)].leads_on = 1;
        else
            for (const int n : open) nodes_[static_cast<size_t>(n)].leads_on = -1;
    }
    return nodes_[static_cast<size_t>(from)].leads_on > 0;
}

namespace {

// What the picture is aimed with, without the trembling after a landing: chasing that would never settle.
Camera steady_camera(const World& world, const Player& player, const Vec3& feet) {
    return player.first_person() ? head_camera(feet, player.yaw(), player.pitch())
                                 : follow_camera(world, feet, player.yaw(), player.pitch());
}

}  // namespace

bool Autopilot::can_hit(const World& world, const Vec3& feet, size_t index, const Battle& battle) const {
    const Enemy& enemy = battle.enemies()[index];
    const Vec3 middle = enemy.mark();
    const float distance = flat(feet, middle);
    const auto found = range_.find(index);
    // A hyena flies off at the end of its path: shot at from farther.
    // With the Nemesis out, its guards fire from as far as the ship hangs.
    // A tank does from far out too: walked past under its fire, it costs more than it takes to break it.
    const bool far_out =
        enemy.script == "zhyena" || enemy.script == "ztank" || enemy.script == "zboss2" || enemy.script == "zboss5";
    // Revenant Prime rises round the roofs, from where it shoots: from as far as it shows.
    const float usual = battle.ship() || enemy.script == "zboss3" ? 6 * kRange : far_out ? 2 * kRange : kRange;
    const float range = found == range_.end() ? usual : found->second;
    if (distance > (armed(battle.arms()) && !spares(battle, enemy) ? range : kPunch)) return false;
    // Out of the reach of Argilus' hand, whose head is not to be looked up at from his feet either.
    if (enemy.script == "zboss1" && distance < 1.5f * kArmsReach) return false;
    if (std::fabs(middle.z - feet.z - 60) > distance * 1.7f + 40) return false;  // too steep to look at
    const Vec3 hand = {feet.x, feet.y, feet.z + kMuzzle}, head = {feet.x, feet.y, feet.z + 68};
    // The gun is beside the body, on the right arm, and the launcher on the left shoulder: at a corner the eye sees
    // what neither of them reaches.
    const float reach = 12 / std::max(distance, 1.0f);
    const Vec3 side = {(middle.y - feet.y) * reach, (feet.x - middle.x) * reach, 0};
    return world.ray(hand, middle) >= 1 && world.ray(head, middle) >= 1 &&
           world.ray({hand.x + side.x, hand.y + side.y, hand.z}, middle) >= 1 &&
           world.ray({hand.x - side.x, hand.y - side.y, hand.z}, middle) >= 1;
}

bool Autopilot::can_break(const World& world, const Vec3& feet, const Prop& prop, const Battle& battle) const {
    const Vec3 middle = prop.middle(), hand = {feet.x, feet.y, feet.z + kMuzzle};
    const auto found = prop_range_.find(&prop);
    // The Nemesis hangs far out: shot at from where it can be seen.
    const float range = found != prop_range_.end() ? found->second
                        : prop.moves               ? 6 * kRange
                        : prop.full >= 1000        ? 2 * kRange  // the Train Array: before it climbs onto it
                                                   : kRange;
    // Buildings are no one's way: it leaves them standing, unless one shuts in what it needs.
    if (prop.gone || !prop.shootable || (prop.building && !shuts_in(prop, battle)) || flat(feet, middle) > range ||
        std::fabs(middle.z - hand.z) > flat(feet, middle))
        return false;
    // From the gun beside the body as well, or a corner takes the shots.
    const float reach = 12 / std::max(flat(feet, middle), 1.0f);
    for (const float side : {0.0f, reach, -reach}) {
        const Vec3 from = {hand.x + (middle.y - feet.y) * side, hand.y + (feet.x - middle.x) * side, hand.z};
        const float share = world.ray(from, middle);
        if (!prop.holds({from.x + (middle.x - from.x) * share, from.y + (middle.y - from.y) * share,
                         from.z + (middle.z - from.z) * share},
                        3))
            return false;
    }
    // And the crosshair comes to rest on it. The middle of the walls' box may be open air, and the camera behind the
    // mech looks past things the gun does not have in its way: there it would stand and never fire.
    Camera camera = follow_camera(world, feet, heading(feet, middle), 0);
    for (int i = 0; i < 2; ++i)
        camera = follow_camera(world, feet, heading(camera.position, middle),
                               std::atan2(middle.z - camera.position.z, flat(camera.position, middle)) * kDegrees);
    const Vec3& eye = camera.position;
    const Vec3 past = {2 * middle.x - eye.x, 2 * middle.y - eye.y, 2 * middle.z - eye.z};
    const float share = std::min(world.ray(eye, past), battle.hull(eye, past));
    const Vec3 point = {eye.x + (past.x - eye.x) * share, eye.y + (past.y - eye.y) * share,
                        eye.z + (past.z - eye.z) * share};
    return share < 1 && prop.holds(point, 3);
}

// The nearest node, by number of edges, from which to hit an enemy or to take what is needed.
bool Autopilot::plan(const World& world, const Player& player, const Battle& battle) {
    out_ = nullptr;
    path_.clear();
    ahead_.clear();
    to_health_ = to_ammo_ = to_height_ = false;
    jumping_ = false;
    age_ = 0;
    const Arms& arms = battle.arms();
    const bool hurt = is_hurt(arms), dry = is_dry(arms);
    // From where it really stands, which the node of its box may not be.
    path_from_ = static_cast<int>(nodes_.size());
    nodes_.push_back({player.position(), {}, false});
    // The level leads away from its start: taking the enemies in that order leaves none behind a drop.
    const std::vector<Enemy>& enemies = battle.enemies();
    std::vector<size_t> order;
    for (size_t i = 0; i < enemies.size(); ++i)
        if (enemies[i].there() && !enemies[i].carried && !enemies[i].friendly) order.push_back(i);
    // Against Sangonar only he counts: a way back to what was left behind costs the fight.
    bool duel = false;
    for (const Boss2& b : battle.bosses2())
        if (!b.mind.waits() && !b.mind.dead()) {
            duel = true;
            order.clear();
            if (enemies[b.enemy].there()) order.push_back(b.enemy);
        }
    // Titans keep coming to the Train Array: with it at hand only it counts.
    if (stronghold(battle, player.position())) order.clear();
    // What is close by is finished first, or a way back to it may be missing later.
    const auto far = [&](size_t i) {
        const float near = flat(player.position(), enemies[i].position);
        return near < 400 ? near - 100000 : flat(start_, enemies[i].position);
    };
    std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return far(a) < far(b); });
    // What is needed first, lying free (0) or in a building (6), then an enemy, then something in the way, then a
    // trigger that may bring more enemies, then a lift to another floor (8), and last an enemy even down a pit.
    // With a convoy to bring through, the trigger beside its boats and the one their number switched on go before
    // anything else there is to do (12).
    const auto by_convoy = [&](const ZTrigger& trigger) {
        return trigger.called() ||
               (trigger.unused() && std::any_of(battle.boats().begin(), battle.boats().end(),
                                                [&](const Boat& b) { return trigger.holds(b.position); }));
    };
    // Thrifty: what lies close by is taken before going on (14), needed badly or not.
    // With nothing left to fight, an untouched trigger close by comes before breaking things (18): a drop to those
    // may have no way back. Next to the way out will do (20): its ball may be too small for any node, and from there
    // it walks in.
    // A dropship that waits on its legs: the trigger close by, which lets it go, comes before its guards (22).
    const bool ship_waits = std::any_of(battle.trains().begin(), battle.trains().end(),
                                        [](const Train& train) { return train.dropship && !train.rides; });
    for (const int wish : {16, 0, 14, 6, 12, 22, 1, 18, 2, 4, 20, 8, 3, 10}) {
        if (wish == 16 && !climbing_) continue;
        if (wish == 22 && !ship_waits) continue;
        if (wish == 18 && battle.alive() > 0) continue;
        // Nor does it then break things open or set off for triggers: it ends up across the shaft.
        if (duel && (wish == 2 || wish == 4 || wish == 8 || wish == 10)) continue;
        int highest = -1;  // of the places seen, should none be high enough
        if (wish == 12 && battle.boats().empty()) continue;
        if (wish == 0 && !hurt && !dry) continue;
        if (wish == 6 && !hurt && !is_low(arms)) continue;
        if ((wish == 2 || wish == 6) && !armed(arms)) continue;  // nothing to break it with
        std::unordered_map<int, std::pair<int, Edge>> came;      // node -> from, edge
        std::deque<int> open = {path_from_};
        came[path_from_] = {-1, {}};
        int found = -1;
        size_t rank = order.size();  // in `order`, of the enemy `found` gets at
        while (!open.empty() && (found < 0 || (wish % 2 && rank > 0))) {
            const int at = open.front();
            open.pop_front();
            const Vec3 feet = nodes_[static_cast<size_t>(at)].at;
            if (wish == 16 && at != path_from_) {
                if (feet.z > acid_ + kDry) found = at;
                if (highest < 0 || feet.z > nodes_[static_cast<size_t>(highest)].at.z) highest = at;
            }
            for (const Pickup& pickup : battle.pickups())
                if (found < 0 && wish == 0 && battle.wanted(pickup) && near_pickup(feet, pickup) &&
                    (is_health(pickup) ? hurt : dry) && tried_[&pickup] <= kTries && leads_on(world, at))
                    found = at;
            for (const Pickup& pickup : battle.pickups())
                if (found < 0 && wish == 14 && battle.wanted(pickup) && fits(pickup, arms) &&
                    flat(player.position(), pickup.position) < kOnTheWay && near_pickup(feet, pickup) &&
                    leads_on(world, at))
                    found = at;
            for (size_t i = 0; wish % 2 && at != path_from_ && nodes_[static_cast<size_t>(at)].sought < 8 && i < rank;
                 ++i)
                // Who the net only believes a way leads to is left for later: past the triggers, down a pit and all.
                if ((wish == 3 || lost_[order[i]] < 6) && can_hit(world, feet, order[i], battle) &&
                    (wish == 3 || leads_on(world, at))) {
                    found = at;
                    rank = i;
                }
            for (const Prop& prop : battle.props())
                if (found < 0 && (wish == 2 || (wish == 6 && prop.building)) && !left_alone_.count(&prop) &&
                    can_break(world, feet, prop, battle) && leads_on(world, at)) {
                    found = at;
                    // What it sets out for again and again and never breaks, it gives up.
                    if (++tried_[&prop] > kTries) left_alone_.insert(&prop);
                }
            for (const ZTrigger& trigger : battle.triggers())
                if (found < 0 && at != path_from_ && trigger.holds(feet) &&
                    ((wish == 4 && trigger.unused()) || (wish == 12 && by_convoy(trigger)) ||
                     ((wish == 18 || wish == 22) && trigger.unused() && flat(player.position(), feet) < kOnTheWay &&
                      std::fabs(player.position().z - feet.z) < 100 && leads_on(world, at))))
                    found = at;
            for (const ZTrigger& trigger : battle.triggers())
                if (found < 0 && (wish == 18 || wish == 20) && at != path_from_ && trigger.unused() &&
                    battle.way_out(trigger.sends()) && at_hand(trigger, feet))
                    found = at, out_ = &trigger;
            // Onto the trigger that opens a shut door: it may be one that fires every time.
            for (const ZTrigger& trigger : battle.triggers())
                for (const Door& door : battle.doors())
                    if (found < 0 && wish == 10 && at != path_from_ && opened_[&trigger] < 3 && door.part >= 0 &&
                        trigger.sends() == door.door.hears() && trigger.holds(feet))
                        found = at, ++opened_[&trigger];
            // Onto the trigger that sets a lift going.
            for (const ZTrigger& trigger : battle.triggers())
                for (const Lift& lift : battle.lifts())
                    if (found < 0 && wish == 8 && at != path_from_ && nodes_[static_cast<size_t>(at)].sought < 3 &&
                        !lift.play.moving() && trigger.sends() == lift.play.hears() && trigger.holds(feet))
                        found = at;
            if (!nodes_[static_cast<size_t>(at)].expanded && !ahead_.count(at)) {
                open.push_front(at);
                look_ahead(world, open);
                open.pop_front();
            }
            expand(world, at);
            for (const Edge& edge : nodes_[static_cast<size_t>(at)].edges)
                if (nodes_[static_cast<size_t>(edge.to)].failures < 3 &&
                    (nodes_[static_cast<size_t>(edge.to)].at.z > acid_ + kWet ||  // not into the acid, but out of it
                     nodes_[static_cast<size_t>(edge.to)].at.z > feet.z - 10) &&
                    (wish != 14 || flat(player.position(), nodes_[static_cast<size_t>(edge.to)].at) < 2 * kOnTheWay) &&
                    came.emplace(edge.to, std::make_pair(at, edge)).second)
                    open.push_back(edge.to);
        }
        if (found < 0 && highest >= 0 && nodes_[static_cast<size_t>(highest)].at.z > player.position().z + 40)
            found = highest;
        if (found < 0) continue;
        to_height_ = wish == 16;
        if (wish % 2 || wish == 8) ++nodes_[static_cast<size_t>(found)].sought;
        for (int n = found; n != path_from_; n = came[n].first) path_.push_back(came[n].second);
        std::reverse(path_.begin(), path_.end());
        breaking_ = wish == 2 || wish == 6;
        after_ = wish % 2 ? static_cast<int>(order[rank]) : -1;
        for (const Pickup& pickup : battle.pickups()) {
            const bool sought =
                wish == 0 && battle.wanted(pickup) && near_pickup(nodes_[static_cast<size_t>(found)].at, pickup);
            to_health_ |= sought && is_health(pickup);
            // One it sets out for again and again and never gets, it goes without.
            if (sought) ++tried_[&pickup];
        }
        to_ammo_ = dry && (wish == 0 || wish == 6);
        return true;
    }
    return false;
}

void Autopilot::forget_net() {
    open_.reset();
    nodes_.clear();
    cells_.clear();
    ahead_.clear();
    path_.clear();
}

const Door* Autopilot::door_ahead(const World& world, const Vec3& feet, const Vec3& to, const Battle& battle) {
    const Vec3 from = {feet.x, feet.y, feet.z + kMuzzle}, end = {to.x, to.y, to.z + kMuzzle};
    const float met = world.ray(from, end);
    const Vec3 at = {from.x + (end.x - from.x) * met, from.y + (end.y - from.y) * met, from.z + (end.z - from.z) * met};
    for (const Door& door : battle.doors())
        if (door.door.touch() && door.door.blocks() &&
            ((met < 1 && door.holds(at, 3)) || (door.door.moving() && flat(feet, door.middle()) < 80)))
            return &door;
    return nullptr;
}

void Autopilot::look(Pad& pad, const Player& player, float yaw, float pitch) const {
    const auto counts = [](float degrees, float each) {
        return static_cast<int>(std::lround(std::max(-25.0f, std::min(25.0f, degrees)) / each));
    };
    pad.dx = counts(turn_of(yaw - player.yaw()), yaw_count_);
    pad.dy = counts(pitch - player.pitch(), pitch_count_);
}

// Side to side, as long as there is ground.
void Autopilot::dodge(Pad& pad, const World& world, const Player& player, int steps) const {
    const Vec3 feet = player.position();
    const float radians = player.yaw() / kDegrees;
    const float side = (steps_ / steps) % 2 ? 1.0f : -1.0f;  // 1: right
    float floor = 0;
    const float x = feet.x + std::sin(radians) * side * 40, y = feet.y - std::cos(radians) * side * 40;
    if (world.floor(x, y, feet.z + 25, 4, floor) && floor > feet.z - 30) pad.held.insert(side > 0 ? 'D' : 'A');
}

void Autopilot::roofs(Pad& pad, const World& world, const Player& player, const Battle& battle, const Boss3& boss) {
    path_.clear();
    jumping_ = false;
    const Vec3 feet = player.position();
    const Revenant& mind = boss.mind;
    const auto on = [&](int roof) { return flat(feet, mind.tower(roof)); };
    int here = 0;
    for (int i = 1; i < Revenant::kRoofs; ++i)
        if (on(i) < on(here)) here = i;
    // Straight over, jumping when something is in the way.
    const auto run = [&](const Vec3& to) {
        const float yaw = heading(feet, to);
        look(pad, player, yaw, 0);
        if (std::fabs(turn_of(yaw - player.yaw())) < 30) pad.held.insert('W');
        still_ = flat(feet, last_) > 6 ? 0 : still_ + 1;
        if (still_ == 0) last_ = feet;
        if (still_ > 10 || player.state() == Player::State::Air) pad.held = {'W', 'E'}, leap_ = 6;
    };
    // No turning in a jump: it needs its heading to the other side. The crouch before it takes a few steps.
    if (leap_ > 0) {
        const bool air = player.state() == Player::State::Air;
        leap_ = air ? 1 : leap_ - 1;
        if (air || leap_ > 0) {
            pad.held = {'W', 'E'};
            return;
        }
    }
    // Under the storm, or on what is left of a fallen tower: over to the nearest roof that stays.
    const int doomed = mind.storming() ? mind.target() : -1;
    if (here == doomed || !mind.stands(here)) {
        int to = -1;
        for (int i = 0; i < Revenant::kRoofs; ++i)
            if (i != doomed && mind.stands(i) && (to < 0 || on(i) < on(to))) to = i;
        if (to >= 0) {
            run(mind.tower(to));
            return;
        }
    }
    // Hurt: to the nearest health on any tower that stays. A gun running low: to its ammunition on this roof, with the
    // plasma and the rockets both spent on any.
    const Arms& arms = battle.arms();
    const auto needed = [&](const Pickup& pickup) {
        return (pickup.model == "p_ammo_slug" && arms.ammo[kSlug] < 60) ||
               (pickup.model == "p_ammo_energy" && arms.ammo[kEnergy] < 20) ||
               (pickup.model == "p_ammo_missile" && arms.ammo[kMissile] < 10);
    };
    const bool spent = arms.ammo[kEnergy] < 5 && arms.ammo[kMissile] < 5;
    const Pickup* wanted = nullptr;
    for (const Pickup& pickup : battle.pickups()) {
        if (!battle.wanted(pickup) || std::fabs(pickup.position.z - feet.z) >= 250) continue;
        if (is_health(pickup) ? arms.health > 40
                              : !needed(pickup) || (!spent && flat(pickup.position, mind.tower(here)) >= 300))
            continue;
        bool stays = false;
        for (int i = 0; i < Revenant::kRoofs; ++i)
            stays |= i != doomed && mind.stands(i) && flat(pickup.position, mind.tower(i)) < 300;
        if (stays &&
            (!wanted || is_health(pickup) > is_health(*wanted) ||
             (is_health(pickup) == is_health(*wanted) && flat(feet, pickup.position) < flat(feet, wanted->position))))
            wanted = &pickup;
    }
    if (wanted) {
        run(wanted->position);
        return;
    }
    // Hurt and none lies free: a hut up there holds one, and gives it up shot to pieces.
    for (const Pickup& pickup : battle.pickups()) {
        if (arms.health > 40 || pickup.taken || !is_health(pickup)) continue;
        for (const Prop& prop : battle.props()) {
            const Vec3 middle = prop.middle();
            if (!prop.building || prop.gone || !prop.holds(pickup.position, 1) || flat(feet, middle) > 700) continue;
            const Camera camera = steady_camera(world, player, feet);
            const float yaw = heading(camera.position, middle);
            look(pad, player, yaw, std::atan2(middle.z - camera.position.z, flat(camera.position, middle)) * kDegrees);
            if (std::fabs(turn_of(yaw - player.yaw())) < 5) pad.held.insert({kKeyFire, kKeyRocket});
            dodge(pad, world, player, 60);
            return;
        }
    }
    int target = -1;
    for (const size_t index : boss.enemy)
        if (battle.enemies()[index].there() && can_hit(world, feet, index, battle) &&
            (target < 0 || flat(feet, battle.enemies()[index].position) <
                               flat(feet, battle.enemies()[static_cast<size_t>(target)].position)))
            target = static_cast<int>(index);
    if (target < 0) return;
    const Camera camera = steady_camera(world, player, feet);
    const Vec3 to = battle.enemies()[static_cast<size_t>(target)].mark();
    look(pad, player, heading(camera.position, to),
         std::atan2(to.z - camera.position.z, flat(camera.position, to)) * kDegrees);
    if (battle.aim(world, player).enemy >= 0) pad.held.insert({kKeyFire, kKeyRocket});
    if (player.overlay().weight == 0) pad.held.insert(kKeyFire);
    dodge(pad, world, player, 60);
}

bool Autopilot::deadly(const World& world, const Player& player, const Battle& battle, const Pad& pad) const {
    Player ahead = player;
    ahead.look(static_cast<float>(pad.dx) * yaw_count_, 0);
    Keys keys;
    keys.forward = pad.held.count('W') != 0, keys.back = pad.held.count('S') != 0;
    keys.left = pad.held.count('A') != 0, keys.right = pad.held.count('D') != 0;
    keys.jump = pad.held.count('E') != 0;
    // The full look is dear: only where the floor ends somewhere along the way.
    constexpr float kRadians = 3.14159265f / 180;
    const float yaw = ahead.yaw() * kRadians, c = std::cos(yaw), t = std::sin(yaw);
    const float on = static_cast<float>(keys.forward - keys.back), side = static_cast<float>(keys.left - keys.right);
    const float dx = c * on - t * side, dy = t * on + c * side, length = std::hypot(dx, dy);
    const Vec3 feet = player.position();
    bool edge = false;
    for (float d = 0; length > 0 && !edge && d <= (keys.jump || jumping_ ? 900 : 200); d += 30) {
        float under = 0;
        edge = !world.floor(feet.x + dx / length * d, feet.y + dy / length * d, feet.z + 60, 4, under) ||
               under < feet.z - 250;
    }
    if (!edge) return false;
    // A moment on the ground, or a jump from its crouch until it comes down; then the keys are let go, as after a
    // landing beside the spot aimed at. A drop from a lip shows either way.
    bool flown = false, holds = true;
    int released = 0;
    for (int i = 0; i < 200 && released < 15; ++i) {
        const bool air = ahead.state() == Player::State::Air;
        flown |= air;
        if (holds && !air && i >= 8 && (flown || !keys.jump || i >= 40)) holds = false, keys = {};
        released += !holds && !air;
        ahead.step(world, keys);
        for (const ZTrigger& trigger : battle.triggers())
            if (trigger.sends() == kPlayerFell && trigger.holds(ahead.position())) return true;
    }
    return false;
}

Pad Autopilot::step(const World& world, const Player& player, const Battle& battle) {
    Pad pad = decide(world, player, battle);
    const auto pit = [](const ZTrigger& t) { return t.sends() == kPlayerFell; };
    if (std::none_of(battle.triggers().begin(), battle.triggers().end(), pit)) return pad;
    const bool moves = pad.held.count('W') || pad.held.count('A') || pad.held.count('D') || pad.held.count('S');
    // In the air there is nothing left to hold back.
    if (!moves || player.state() == Player::State::Air || player.hanging() || !deadly(world, player, battle, pad))
        return pad;
    for (const int key : std::initializer_list<int>{'W', 'A', 'S', 'D', 'E'}) pad.held.erase(key);
    // The way led there, so it is one that does not work: or the next plan takes it again, for ever (m14). Only where
    // the BloodKnights are, so that the pilot's proven ways through the other missions stay as they are.
    if (!path_.empty() && std::any_of(battle.enemies().begin(), battle.enemies().end(),
                                      [](const Enemy& e) { return e.script == "zbloodknight"; }))
        ++nodes_[static_cast<size_t>(path_.front().to)].failures;
    path_.clear();  // another way from here
    jumping_ = false;
    hop_ = 0;
    return pad;
}

Pad Autopilot::decide(const World& world, const Player& player, const Battle& battle) {
    Pad pad;
    if (battle.fma().running()) return pad;  // watches; the scene does not count as time on the way
    if (steps_++ == 0) start_ = player.position();
    ++age_;
    if (battle.dead()) {
        path_.clear();
        return pad;
    }
    // Caught on a ledge: up, or let go if the way leads below.
    if (player.hanging()) {
        const bool below =
            !path_.empty() && nodes_[static_cast<size_t>(path_.front().to)].at.z < player.position().z - 40;
        pad.held.insert(below ? 'S' : 'W');
        return pad;
    }
    if (battle.alive() < alive_) hops_ = 0;  // it gets on
    alive_ = battle.alive();
    const Vec3 feet = player.position();
    const Arms& arms = battle.arms();
    const bool energy = arms.plasma && arms.ammo[kEnergy] >= arms.energy_round();
    for (const Boss3& b : battle.bosses3())
        if (b.mind.fighting()) {
            if (arms.plasma && !player.swapping() && arms.energy_in_hand != energy && steps_ % 2) pad.held.insert('C');
            roofs(pad, world, player, battle, b);
            return pad;
        }
    // Against Argilus the plasma comes first: the armour and 800 of health want the hardest there is.
    // So it does against a wolf spider at hand: it lets ghost spiders out as long as it lives.
    // A dropship in the air with its meter up, in sight: what the eleventh mission is about.
    const Train* dropship = nullptr;
    for (const Train& train : battle.trains()) {
        if (!train.dropship || !train.meter.shown || train.gone) continue;
        const Vec3 eye = {feet.x, feet.y, feet.z + 60}, to = train.middle();
        const float reach = std::max(std::hypot(flat(eye, to), to.z - eye.z), 1.0f);
        if (world.ray(eye, to) * reach > reach - 200) dropship = &train;  // its own balls are what the ray ends on
    }
    const bool boss = dropship || stronghold(battle, feet) ||
                      std::any_of(battle.bosses().begin(), battle.bosses().end(),
                                  [&](const Boss& b) { return battle.enemies()[b.enemy].there(); }) ||
                      std::any_of(battle.bosses2().begin(), battle.bosses2().end(),
                                  [&](const Boss2& b) { return battle.enemies()[b.enemy].there(); }) ||
                      std::any_of(battle.enemies().begin(), battle.enemies().end(), [&](const Enemy& e) {
                          return (e.script == "zshiva" && e.there()) || (e.script == "zwolfspider" && e.there() &&
                                                                         e.awake && flat(e.position, feet) < kWolfNear);
                      });
    if (arms.plasma && !player.swapping() && arms.energy_in_hand != (energy && (boss || no_slugs(arms))) && steps_ % 2)
        pad.held.insert('C');

    // Acid that rises: up while there is time, and no fighting on the way.
    // While Sangonar gets its beam ready or fires it, it does not climb as long as its feet are dry: a jump into the
    // open costs all its health in a second, and shooting while the beam gets ready stops it.
    bool stop_it = false;
    for (const Boss2& b : battle.bosses2()) acid_ = b.acid, stop_it = b.mind.winding() || b.mind.beam();
    climbing_ = feet.z < acid_ + (stop_it ? kSoaked : climbing_ ? kDry : kWet);

    // The nearest enemy it can hit from here.
    int target = -1;
    for (size_t i = 0; !jumping_ && player.state() != Player::State::Air && i < battle.enemies().size(); ++i)
        if (battle.enemies()[i].there() && !battle.enemies()[i].carried && !battle.enemies()[i].friendly &&
            can_hit(world, feet, i, battle) &&
            (target < 0 || flat(feet, battle.enemies()[i].position) <
                               flat(feet, battle.enemies()[static_cast<size_t>(target)].position)))
            target = static_cast<int>(i);

    // The ship lets out jammers as long as it flies: it comes before them.
    const Prop* ship = battle.ship();
    const bool boarding = ship && armed(arms) && !jumping_ && player.state() != Player::State::Air &&
                          arms.health >= kFlee && can_break(world, feet, *ship, battle) &&
                          (target < 0 || battle.enemies()[static_cast<size_t>(target)].script == "zjammer");
    if (boarding) breaking_ = true, target = -1;

    // Behind cover while the beam of Sangonar is coming, it stays there.
    for (const Boss2& b : battle.bosses2()) {
        const Vec3 from = b.mind.position();
        if (b.mind.beam() && target < 0 && !climbing_ && !jumping_ && player.state() != Player::State::Air &&
            world.ray({from.x, from.y, from.z + 60}, {feet.x, feet.y, feet.z + 35}) < 1)
            return pad;
    }

    if (climbing_ && !jumping_ && player.state() != Player::State::Air) {
        if (!to_height_ || path_.empty()) plan(world, player, battle);
    }
    if (climbing_ && to_height_) target = -1, breaking_ = false;

    if (target >= 0 && arms.health < kFlee && arms.health != no_help_) {
        if (!to_health_ || path_.empty()) plan(world, player, battle);
        if (to_health_)
            target = -1;
        else
            no_help_ = arms.health;
    }
    // The last rounds are for the building that has more of them inside: spent on an enemy, it stays shut for good.
    if (!is_dry(arms)) no_ammo_ = false;
    if (target >= 0 && is_dry(arms) && armed(arms) && !no_ammo_) {
        if (!to_ammo_ || (path_.empty() && !breaking_)) plan(world, player, battle);
        if (to_ammo_)
            target = -1;
        else
            no_ammo_ = true;
    }

    if (dropship && armed(arms) && !jumping_ && player.state() != Player::State::Air &&
        (target < 0 || flat(feet, battle.enemies()[static_cast<size_t>(target)].position) > 200)) {
        path_.clear();
        const Camera camera = steady_camera(world, player, feet);
        const Vec3 to = dropship->middle();
        const float yaw = heading(camera.position, to);
        look(pad, player, yaw, std::atan2(to.z - camera.position.z, flat(camera.position, to)) * kDegrees);
        if (std::fabs(turn_of(yaw - player.yaw())) < 8 && player.overlay().weight == 0)
            pad.held.insert({kKeyFire, kKeyRocket});
        dodge(pad, world, player, 60);
        return pad;
    }

    if (target >= 0) {
        const size_t index = static_cast<size_t>(target);
        const Enemy& enemy = battle.enemies()[index];
        path_.clear();
        if (index != target_ || enemy.health + enemy.armour < target_health_) firing_ = 0;
        target_ = index;
        target_health_ = enemy.health + enemy.armour;
        // Four seconds without a hit: something is in the way, go closer.
        if (++firing_ > 120) {
            // Sangonar flies: closer does not help, and unhit he gets his beam ready.
            if (enemy.script != "zboss2" && enemy.script != "zboss5") range_[index] = flat(feet, enemy.position) * 0.6f;
            firing_ = 0;
        }
        const Camera camera = steady_camera(world, player, feet);
        const Vec3 to = enemy.mark();
        const float yaw = heading(camera.position, to);
        look(pad, player, yaw, std::atan2(to.z - camera.position.z, flat(camera.position, to)) * kDegrees);
        const float distance = flat(feet, enemy.position);
        // Into the shell of the titan it would only waste what it has.
        if (!enemy.shielded && (battle.aim(world, player).enemy >= 0 || distance < 60)) {
            pad.held.insert(kKeyFire);
            // Missiles for what is tough, or with plenty of them; the rest goes down by the gun.
            const bool worth = distance > 90 && (enemy.health + enemy.armour >= kTough || arms.ammo[kMissile] > 30);
            if (worth || (no_slugs(arms) && !energy)) pad.held.insert(kKeyRocket);
        }
        // The arm takes its time: it comes up while the crosshair is still on the way.
        if (!enemy.shielded && armed(arms) && player.overlay().weight == 0) pad.held.insert(kKeyFire);
        // On a lift it stands still.
        if (!battle.carried()) dodge(pad, world, player);
        return pad;
    }

    // Nothing to shoot: on a lift it waits for the ride to end.
    if (battle.carried()) {
        path_.clear();
        jumping_ = false;
        rode_ = true;
        return pad;
    }
    // What stands in the way, if it is at hand.
    // The way net is of no use any more once something that stood in the way is gone.
    size_t gone = battle.changes();
    for (const Enemy& enemy : battle.enemies())
        gone += enemy.dead >= 0 && (enemy.script == "ztank" || enemy.script == "zapc" || enemy.script == "zfirefly");
    if (gone != broken_ || rode_) {
        broken_ = gone;
        rode_ = false;
        forget_net();
        jumping_ = false;
    }
    // Round doors open when they are shot: the way net goes through them.
    if (nodes_.empty()) {
        open_.reset();
        for (const Door& door : battle.doors()) {
            if (!door.door.touch() || door.part < 0) continue;
            if (!open_) open_ = std::make_unique<World>(world);
            open_->remove(door.part);
        }
    }
    if (breaking_) {
        for (const Prop& prop : battle.props()) {
            if (boarding && &prop != ship) continue;
            if (!armed(arms) || left_alone_.count(&prop) || !can_break(world, feet, prop, battle)) continue;
            const Camera camera = steady_camera(world, player, feet);
            const Vec3 to = prop.middle();
            look(pad, player, heading(camera.position, to),
                 std::atan2(to.z - camera.position.z, flat(camera.position, to)) * kDegrees);
            if (prop.holds(battle.aim(world, player).point, 3)) {
                pad.held.insert(arms.ammo[arms.energy_in_hand ? kEnergy : kSlug] >= arms.round() ? kKeyFire
                                                                                                 : kKeyRocket);
                // The ship takes all there is, and shoots back all the while.
                if (prop.moves || prop.full >= 1000) {
                    pad.held.insert(kKeyRocket);
                    dodge(pad, world, player);
                }
                missed_ = 0;
                if (shot_at_ == &prop && prop.health < prop_health_) hops_ = 0;  // it gets on
                if (shot_at_ != &prop || prop.health < prop_health_) firing_ = 0;
                shot_at_ = &prop;
                prop_health_ = prop.health;
                // A second and a half without a hit: something takes the shots, go closer.
                if (++firing_ > (prop.moves ? 150 : 45)) {
                    if (prop.full >= 1000)
                        hop_ = 30, ++stuck_, breaking_ = false;
                    else
                        prop_range_[&prop] = flat(feet, prop.middle()) * 0.6f;
                    firing_ = 0;
                }
            } else if (++missed_ > 90) {  // the crosshair never gets onto it: a small light high up
                missed_ = 0;
                // The Train Array is never left alone or given up on from closer: on top of it the crosshair lands on
                // its own deck, so off to somewhere else.
                if (prop.full >= 1000)
                    hop_ = 30, ++stuck_, breaking_ = false;
                else
                    left_alone_.insert(&prop);
            }
            return pad;
        }
        breaking_ = false;
    }

    // Come to the side of the way out: into it, from round about when something is in the way, as the post on a lift.
    if (out_ && path_.empty() && out_->unused() && at_hand(*out_, feet)) {
        const int turn = ++homing_ / 45;
        const Vec3 middle = out_->middle();
        const float round = static_cast<float>(turn) * 135 / kDegrees, off = turn ? 40.0f : 0.0f;
        look(pad, player, heading(feet, {middle.x + off * std::cos(round), middle.y + off * std::sin(round), middle.z}),
             0);
        pad.held = {'W'};
        if (turn % 2) pad.held.insert('E');
        return pad;
    }

    // Stuck where no way leads anywhere: off in a new direction, and look again from there.
    if (hop_ > 0) {
        const float yaw = 45.0f * static_cast<float>(stuck_);
        look(pad, player, yaw, 0);
        // On the roofs of Revenant Prime it faces the way first: a jump that still turns comes down elsewhere than the
        // pit guard foresaw, off the tower. Only there, the proven ways through the other missions stay as they are.
        if (!battle.bosses3().empty() && player.state() != Player::State::Air &&
            std::fabs(turn_of(yaw - player.yaw())) > 1)
            return pad;
        --hop_;
        pad.held = {'W', 'E'};
        return pad;
    }

    // On the way.
    if (!jumping_ && (path_.empty() || age_ > 600)) {
        if (player.state() == Player::State::Air) return pad;
        if (!plan(world, player, battle)) {
            // Ways it dropped as not working may have worked after all: once more with a new net.
            if (fresh_) {
                hop_ = 30;
                ++stuck_;  // turns the next hop another way
                given_up_ = ++hops_ > kHops && battle.alive() > 0;
            }
            fresh_ = true;
            forget_net();
            return pad;
        }
        fresh_ = false;
        last_ = feet;
        still_ = 0;
        if (path_.empty()) return pad;
    }
    const Edge edge = path_.front();
    const Vec3 from = nodes_[static_cast<size_t>(path_from_)].at;
    const Vec3 to = nodes_[static_cast<size_t>(edge.to)].at;
    const auto arrived = [&] {
        path_from_ = edge.to;
        path_.erase(path_.begin());
        jumping_ = false;
        still_ = 0;
    };

    // A shut round door on the way: a shot at it, and on once it stands open.
    if (const Door* door = jumping_ || !armed(arms) ? nullptr : door_ahead(world, feet, to, battle)) {
        const Camera camera = steady_camera(world, player, feet);
        const Vec3 at = door->middle();
        look(pad, player, heading(camera.position, at),
             std::atan2(at.z - camera.position.z, flat(camera.position, at)) * kDegrees);
        if (!door->door.moving() && door->holds(battle.aim(world, player).point, 3))
            pad.held.insert(arms.ammo[arms.energy_in_hand ? kEnergy : kSlug] >= arms.round() ? kKeyFire : kKeyRocket);
        still_ = 0;
        last_ = feet;
        return pad;
    }

    still_ = flat(feet, last_) > 6 ? 0 : still_ + 1;
    if (still_ == 0) last_ = feet;
    const auto forget = [&] {  // the way does not work from here
        ++nodes_[static_cast<size_t>(edge.to)].failures;
        if (after_ >= 0) ++lost_[static_cast<size_t>(after_)];
        auto& edges = nodes_[static_cast<size_t>(path_from_)].edges;
        edges.erase(std::remove_if(edges.begin(), edges.end(), [&](const Edge& e) { return e.to == edge.to; }),
                    edges.end());
        path_.clear();
        jumping_ = false;
        still_ = 0;
        return pad;
    };
    if (still_ > 45) return forget();

    if (edge.jump) {
        if (!jumping_) {
            // To the spot it was tried from, facing the same way.
            if (flat(feet, from) > 7) {
                const float yaw = heading(feet, from);
                look(pad, player, yaw, 0);
                if (std::fabs(turn_of(yaw - player.yaw())) < 20) pad.held.insert('W');
                return pad;
            }
            look(pad, player, edge.yaw, 0);
            if (std::fabs(turn_of(edge.yaw - player.yaw())) > 1) return pad;
            jumping_ = true;
            pad.held = {'W', 'E'};
            return pad;
        }
        look(pad, player, edge.yaw, 0);
        if (player.state() == Player::State::Air)
            pad.held.insert('W');
        else if (flat(feet, to) < 40 && std::fabs(feet.z - to.z) < 30)
            arrived();
        else
            return forget();  // it came down somewhere else
        return pad;
    }
    const float yaw = heading(feet, to);
    look(pad, player, yaw, 0);
    if (std::fabs(turn_of(yaw - player.yaw())) < 30) pad.held.insert('W');
    if (flat(feet, to) < 14) arrived();
    return pad;
}

}  // namespace sz
