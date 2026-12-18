#include "game/autopilot.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>
#include <unordered_set>

#include "game/wcamera.h"

namespace sz {
namespace {

constexpr float kDegrees = 180 / 3.14159265f;
constexpr float kCell = 32, kBand = 24;  // nodes of the way net: one in such a box
constexpr float kRange = 320, kMuzzle = 45;
constexpr int kKeyFire = 0x01, kKeyRocket = 0x02;  // VK_LBUTTON, VK_RBUTTON

float flat(const Vec3& a, const Vec3& b) {
    return std::hypot(a.x - b.x, a.y - b.y);
}
float turn_of(float degrees) {
    return std::remainder(degrees, 360.0f);
}
float heading(const Vec3& from, const Vec3& to) {
    return std::atan2(to.y - from.y, to.x - from.x) * kDegrees;
}
bool is_health(const Pickup& pickup) {
    return pickup.model == "p_health_full" || pickup.model == "p_health_partial";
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

// Where sixteen ways of walking a short stretch and of jumping end up.
void Autopilot::expand(const World& world, int from) {
    if (nodes_[static_cast<size_t>(from)].expanded) return;
    nodes_[static_cast<size_t>(from)].expanded = true;
    const Vec3 start = nodes_[static_cast<size_t>(from)].at;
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
            const int to = node(end);
            if (to != from) nodes_[static_cast<size_t>(from)].edges.push_back({to, jump, yaw});
        }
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
    const Vec3 middle = enemy.middle();
    const float distance = flat(feet, middle);
    const auto found = range_.find(index);
    if (distance > (found == range_.end() ? kRange : found->second)) return false;
    if (std::fabs(middle.z - feet.z - 60) > distance * 1.7f + 40) return false;  // too steep to look at
    const Vec3 hand = {feet.x, feet.y, feet.z + kMuzzle}, head = {feet.x, feet.y, feet.z + 68};
    return world.ray(hand, middle) >= 1 && world.ray(head, middle) >= 1;
}

bool Autopilot::can_break(const World& world, const Vec3& feet, const Prop& prop) {
    const Vec3 middle = prop.middle(), hand = {feet.x, feet.y, feet.z + kMuzzle};
    if (prop.gone || flat(feet, middle) > kRange || std::fabs(middle.z - hand.z) > flat(feet, middle)) return false;
    const float share = world.ray(hand, middle);
    return prop.holds({hand.x + (middle.x - hand.x) * share, hand.y + (middle.y - hand.y) * share,
                       hand.z + (middle.z - hand.z) * share},
                      3);
}

// The nearest node, by number of edges, from which to hit an enemy or to take what is needed.
bool Autopilot::plan(const World& world, const Player& player, const Battle& battle) {
    path_.clear();
    jumping_ = false;
    age_ = 0;
    const Arms& arms = battle.arms();
    // ponytail: thresholds tuned on m01_a; fetching sooner drags it to pickups it cannot come back from.
    const bool hurt = arms.health < 30, dry = arms.ammo[kSlug] < 25 && arms.ammo[kMissile] < 5;
    // From where it really stands, which the node of its box may not be.
    path_from_ = static_cast<int>(nodes_.size());
    nodes_.push_back({player.position(), {}, false});
    // The level leads away from its start: taking the enemies in that order leaves none behind a drop.
    const std::vector<Enemy>& enemies = battle.enemies();
    std::vector<size_t> order;
    for (size_t i = 0; i < enemies.size(); ++i)
        if (enemies[i].dead < 0) order.push_back(i);
    // What is close by is finished first, or a way back to it may be missing later.
    const auto far = [&](size_t i) {
        const float near = flat(player.position(), enemies[i].position);
        return near < 400 ? near - 100000 : flat(start_, enemies[i].position);
    };
    std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return far(a) < far(b); });
    const auto reaches = [&](const Vec3& feet, size_t i) {
        const Enemy& enemy = enemies[i];
        if (can_hit(world, feet, i, battle)) return true;
        // Or where one that waits would be seen.
        const Vec3 spot = {enemy.way.x, enemy.way.y, enemy.way.z + enemy.height * 0.8f};
        return enemy.coming && !enemy.awake && flat(feet, spot) < 380 && std::fabs(feet.z - enemy.way.z) < 200;
    };
    // What is needed first, then an enemy, then something in the way, and last an enemy even down a pit.
    for (const int wish : {0, 1, 2, 3}) {
        if (wish == 0 && !hurt && !dry) continue;
        std::unordered_map<int, std::pair<int, Edge>> came;  // node -> from, edge
        std::deque<int> open = {path_from_};
        came[path_from_] = {-1, {}};
        int found = -1;
        size_t rank = order.size();  // in `order`, of the enemy `found` gets at
        while (!open.empty() && (found < 0 || (wish % 2 && rank > 0))) {
            const int at = open.front();
            open.pop_front();
            const Vec3 feet = nodes_[static_cast<size_t>(at)].at;
            for (const Pickup& pickup : battle.pickups())
                if (found < 0 && wish == 0 && battle.wanted(pickup) && near_pickup(feet, pickup) &&
                    (is_health(pickup) ? hurt : dry) && leads_on(world, at))
                    found = at;
            for (size_t i = 0; wish % 2 && at != path_from_ && i < rank; ++i)
                if (reaches(feet, order[i]) && (wish == 3 || leads_on(world, at))) {
                    found = at;
                    rank = i;
                }
            for (const Prop& prop : battle.props())
                if (found < 0 && wish == 2 && can_break(world, feet, prop) && leads_on(world, at)) found = at;
            expand(world, at);
            for (const Edge& edge : nodes_[static_cast<size_t>(at)].edges)
                if (nodes_[static_cast<size_t>(edge.to)].failures < 3 &&
                    came.emplace(edge.to, std::make_pair(at, edge)).second)
                    open.push_back(edge.to);
        }
        if (found < 0) continue;
        for (int n = found; n != path_from_; n = came[n].first) path_.push_back(came[n].second);
        std::reverse(path_.begin(), path_.end());
        breaking_ = wish == 2;
        return true;
    }
    return false;
}

void Autopilot::look(Pad& pad, const Player& player, float yaw, float pitch) const {
    const auto counts = [](float degrees, float each) {
        return static_cast<int>(std::lround(std::max(-25.0f, std::min(25.0f, degrees)) / each));
    };
    pad.dx = counts(turn_of(yaw - player.yaw()), yaw_count_);
    pad.dy = counts(pitch - player.pitch(), pitch_count_);
}

Pad Autopilot::step(const World& world, const Player& player, const Battle& battle) {
    Pad pad;
    if (steps_++ == 0) start_ = player.position();
    ++age_;
    if (battle.dead()) {
        path_.clear();
        return pad;
    }
    const Vec3 feet = player.position();
    const Arms& arms = battle.arms();
    const bool energy = arms.plasma && arms.ammo[kEnergy] > 0;
    const bool armed = arms.ammo[kSlug] > 0 || arms.ammo[kMissile] > 0 || energy;
    if (energy && arms.energy_in_hand != (arms.ammo[kSlug] == 0) && steps_ % 2) pad.held.insert('C');

    // The nearest enemy it can hit from here.
    int target = -1;
    for (size_t i = 0; armed && !jumping_ && player.state() != Player::State::Air && i < battle.enemies().size(); ++i)
        if (battle.enemies()[i].dead < 0 && can_hit(world, feet, i, battle) &&
            (target < 0 || flat(feet, battle.enemies()[i].position) <
                               flat(feet, battle.enemies()[static_cast<size_t>(target)].position)))
            target = static_cast<int>(i);

    if (target >= 0) {
        const size_t index = static_cast<size_t>(target);
        const Enemy& enemy = battle.enemies()[index];
        path_.clear();
        if (index != target_ || enemy.health < target_health_) firing_ = 0;
        target_ = index;
        target_health_ = enemy.health;
        // Four seconds without a hit: something is in the way, go closer.
        if (++firing_ > 120) {
            range_[index] = flat(feet, enemy.position) * 0.6f;
            firing_ = 0;
        }
        const Camera camera = steady_camera(world, player, feet);
        const Vec3 to = enemy.middle();
        const float yaw = heading(camera.position, to);
        look(pad, player, yaw, std::atan2(to.z - camera.position.z, flat(camera.position, to)) * kDegrees);
        const float distance = flat(feet, enemy.position);
        if (battle.aim(world, player).enemy >= 0 || distance < 60) {
            pad.held.insert(kKeyFire);
            if (distance > 90 || (arms.ammo[kSlug] == 0 && !energy)) pad.held.insert(kKeyRocket);
        }
        // Side to side, as long as there is ground.
        const float radians = player.yaw() / kDegrees;
        const float side = (steps_ / 24) % 2 ? 1.0f : -1.0f;  // 1: right
        float floor = 0;
        const float x = feet.x + std::sin(radians) * side * 40, y = feet.y - std::cos(radians) * side * 40;
        if (world.floor(x, y, feet.z + 25, 4, floor) && floor > feet.z - 30) pad.held.insert(side > 0 ? 'D' : 'A');
        return pad;
    }

    // Nothing to shoot: what stands in the way, if it is at hand.
    // The way net is of no use any more once something that stood in the way is gone.
    size_t gone = battle.broken();
    for (const Enemy& enemy : battle.enemies())
        gone += enemy.dead >= 0 && (enemy.script == "ztank" || enemy.script == "zapc" || enemy.script == "zfirefly");
    if (gone != broken_) {
        broken_ = gone;
        nodes_.clear();
        cells_.clear();
        path_.clear();
        jumping_ = false;
    }
    if (breaking_) {
        for (const Prop& prop : battle.props()) {
            if (!armed || !can_break(world, feet, prop)) continue;
            const Camera camera = steady_camera(world, player, feet);
            const Vec3 to = prop.middle();
            look(pad, player, heading(camera.position, to),
                 std::atan2(to.z - camera.position.z, flat(camera.position, to)) * kDegrees);
            if (prop.holds(battle.aim(world, player).point, 3))
                pad.held.insert(arms.ammo[kSlug] > 0 ? kKeyFire : kKeyRocket);
            return pad;
        }
        breaking_ = false;
    }

    // On the way.
    if (!jumping_ && (path_.empty() || age_ > 600)) {
        if (player.state() == Player::State::Air) return pad;
        if (!plan(world, player, battle)) {
            // Ways it dropped as not working may have worked after all: once more with a new net.
            if (fresh_) given_up_ = battle.alive() > 0;
            fresh_ = true;
            nodes_.clear();
            cells_.clear();
            path_.clear();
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

    still_ = flat(feet, last_) > 6 ? 0 : still_ + 1;
    if (still_ == 0) last_ = feet;
    const auto forget = [&] {  // the way does not work from here
        ++nodes_[static_cast<size_t>(edge.to)].failures;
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
