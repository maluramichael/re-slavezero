// The autopilot on the roofs of Revenant Prime (m09_c): the towers he brings down one by one.
#include <algorithm>
#include <cmath>

#include "game/autopilot.h"
#include "game/autopilot_aim.h"

namespace sz {

namespace {

// A leg is walked once the mech stands at its end, not while it still drops down to it.
bool arrived(const Player& player, const Vec3& spot) {
    return flat(player.position(), spot) < 15 && player.state() != Player::State::Air;
}

}  // namespace

Pad Autopilot::leg(const Player& player, const Vec3& spot, Vec3& last, int& still) const {
    Pad pad;
    if (flat(player.position(), spot) < 15) return pad;  // there, and coming down
    const float yaw = heading(player.position(), spot);
    look(pad, player, yaw, player.pitch());
    if (std::fabs(turn_of(yaw - player.yaw())) >= 30) return pad;
    pad.held.insert('W');
    still = flat(player.position(), last) > 6 ? 0 : still + 1;
    if (still == 0) last = player.position();
    if (still > 5) pad.held.insert('E');
    return pad;
}

namespace {

// Jumping from here with the keys held comes down on a roof, nearer to `to` than to `from`. A ledge it catches on the
// way it pulls itself up.
bool lands(const World& world, Player ahead, const Vec3& from, const Vec3& to) {
    const float height = ahead.position().z;
    Keys keys;
    keys.forward = keys.jump = true;  // held until it stands, as the pilot and its pit guard do
    for (int i = 0; i < 6 && ahead.state() != Player::State::Air; ++i) ahead.step(world, keys);
    if (ahead.state() != Player::State::Air) return false;
    // The keys go the step it lands, or it jumps again.
    for (int i = 0; i < 90 && ahead.state() == Player::State::Air; ++i) ahead.step(world, keys);
    for (int i = 0; i < 15; ++i) ahead.step(world, {});
    const Vec3 end = ahead.position();
    return ahead.state() != Player::State::Air && end.z > height - 100 && flat(end, to) < flat(end, from);
}

}  // namespace

bool Autopilot::plan_leap(const World& world, const Player& player, const Vec3& from, const Vec3& to) {
    const float straight = heading(player.position(), to);
    for (const float off : {0.0f, 8.0f, -8.0f, 16.0f, -16.0f, 24.0f, -24.0f}) {
        // In whole counts of the mouse: that is what it can turn to.
        const float counts = std::round(turn_of(straight + off - player.yaw()) / yaw_count_);
        const float yaw = player.yaw() + counts * yaw_count_;
        Player walker = player;
        // Turned on the spot first, at the pace of the mouse, as the run-up does it.
        for (int i = 0; i < 20; ++i) {
            const float left = turn_of(yaw - walker.yaw());
            Pad mouse;
            look(mouse, walker, yaw, 0);
            walker.look(static_cast<float>(mouse.dx) * yaw_count_, static_cast<float>(mouse.dy) * pitch_count_);
            if (std::fabs(left) <= std::fabs(yaw_count_)) break;
            walker.step(world, {});
        }
        const float dx = std::cos(yaw / kDegrees), dy = std::sin(yaw / kDegrees);
        Keys forward;
        forward.forward = true;
        for (int walk = 0; walk <= 45 && walker.state() != Player::State::Air; ++walk) {
            // Only with the end of the roof ahead is there anything to leap over.
            const Vec3 at = walker.position();
            float floor = 0;
            const bool edge = !world.floor(at.x + dx * 90, at.y + dy * 90, at.z + 25, 4, floor) || floor < at.z - 100;
            if (edge && lands(world, walker, from, to)) {
                walk_ = walk, leap_yaw_ = yaw;
                return true;
            }
            walker.step(world, forward);
        }
    }
    return false;
}

std::vector<Vec3> Autopilot::way_to_takeoff(const World& world, const Player& player, const Vec3& from,
                                            const Vec3& to) {
    constexpr float kLeg = 40;
    struct Spot {
        Player player;  // as it gets there
        Vec3 at;        // what it walks to
        size_t came;
    };
    const Vec3 start = player.position();
    std::vector<Spot> spots = {{player, start, 0}};
    std::set<std::pair<int, int>> seen;
    const auto cell = [&](const Vec3& at) {
        return std::make_pair(static_cast<int>(std::lround((at.x - start.x) / kLeg)),
                              static_cast<int>(std::lround((at.y - start.y) / kLeg)));
    };
    seen.insert(cell(start));
    for (size_t i = 0; i < spots.size() && spots.size() < 200; ++i)
        for (int way = 0; way < 8; ++way) {
            const float angle = static_cast<float>(way) * 45 / kDegrees;
            const float length = way % 2 ? 1.41421f * kLeg : kLeg;
            const Vec3 next = {spots[i].at.x + length * std::cos(angle), spots[i].at.y + length * std::sin(angle),
                               start.z};
            if (flat(next, from) > 320 || seen.count(cell(next))) continue;
            Player ahead = spots[i].player;
            Vec3 last = ahead.position();
            int still = 0;
            for (int step = 0; step < 60 && !arrived(ahead, next); ++step) {
                const Pad pad = leg(ahead, next, last, still);
                ahead.look(static_cast<float>(pad.dx) * yaw_count_, static_cast<float>(pad.dy) * pitch_count_);
                Keys keys;
                keys.forward = pad.held.count('W') != 0, keys.jump = pad.held.count('E') != 0;
                ahead.step(world, keys);
            }
            if (!arrived(ahead, next) ||
                ahead.position().z < start.z - 130)  // down off a hut is fine, down off the roof is not
                continue;
            seen.insert(cell(next));
            spots.push_back({ahead, next, i});
        }
    std::vector<size_t> order;
    for (size_t i = 1; i < spots.size(); ++i) order.push_back(i);
    std::sort(order.begin(), order.end(), [&](size_t a, size_t b) {
        return flat(to, spots[a].player.position()) < flat(to, spots[b].player.position());
    });
    for (const size_t i : order) {
        if (!plan_leap(world, spots[i].player, from, to)) continue;
        walk_ = -1;  // tried from there, not from here
        std::vector<Vec3> legs;
        for (size_t n = i; n != 0; n = spots[n].came) legs.push_back(spots[n].at);
        std::reverse(legs.begin(), legs.end());
        return legs;
    }
    return {};
}

// The run-up of a leap: turned on the spot first, as it was tried.
void Autopilot::run_up(Pad& pad, const Player& player) {
    tried_way_ = true;
    look(pad, player, leap_yaw_, 0);
    if (std::fabs(turn_of(leap_yaw_ - player.yaw())) > std::fabs(yaw_count_)) return;
    if (walk_-- > 0) {
        pad.held = {'W'};
    } else {
        pad.held = {'W', 'E'};
        leap_ = 6;
    }
}

// Under fire it keeps moving, side to side where the roof allows: standing still, every bolt hits.
void Autopilot::keep_moving(Pad& pad, const World& world, const Player& player) {
    const Vec3 feet = player.position();
    const auto goes = [&](int key) {
        Player ahead = player;
        Keys keys;
        keys.left = key == 'A', keys.right = key == 'D', keys.back = key == 'S', keys.forward = key == 'W';
        for (int i = 0; i < 12; ++i) ahead.step(world, keys);
        for (int i = 0; i < 8; ++i) ahead.step(world, {});
        const Vec3 end = ahead.position();
        return ahead.state() != Player::State::Air && end.z > feet.z - 30 && flat(end, feet) > 30;
    };
    if (roof_steps_ % 60 == 0) strafe_ = -strafe_;
    constexpr int kRight = 'D', kLeft = 'A';
    const int side = strafe_ > 0 ? kRight : kLeft, other = strafe_ > 0 ? kLeft : kRight;
    for (const int key : std::initializer_list<int>{side, other, 'S', 'W'})
        if (goes(key)) {
            if (key == other) strafe_ = -strafe_;
            pad.held.insert(key);
            return;
        }
}

bool Autopilot::leap_across(Pad& pad, const World& world, const Player& player, int pair, const Vec3& from,
                            const Vec3& to) {
    // A way is good from where it was tried: one that was left for something else is looked for again.
    if (pair != legs_pair_ || roof_steps_ != legs_step_ + 1) legs_.clear(), legs_pair_ = -1;
    const Vec3 feet = player.position();
    const bool air = player.state() == Player::State::Air;  // on a leg a jump is part of the way
    if (!legs_.empty() && arrived(player, legs_.front())) legs_.erase(legs_.begin()), leg_last_ = feet, leg_still_ = 0;
    const bool there = legs_pair_ == pair && legs_.empty();
    if (!air && (there || roof_steps_ % 8 == 0) && plan_leap(world, player, from, to)) {
        legs_pair_ = -1;
        run_up(pad, player);
        return true;
    }
    if (legs_.empty()) {
        if (air || roof_steps_ < search_at_) return false;
        legs_ = way_to_takeoff(world, player, from, to);
        if (legs_.empty()) {
            search_at_ = roof_steps_ + 30, legs_pair_ = -1;
            return false;
        }
        legs_pair_ = pair, leg_last_ = feet, leg_still_ = 0;
    }
    legs_step_ = roof_steps_;
    tried_way_ = true;
    pad = leg(player, legs_.front(), leg_last_, leg_still_);
    if (leg_still_ > 45) legs_.clear(), legs_pair_ = -1;
    return true;
}

namespace {

// The roof whose tower stands nearest to `at`.
int roof_of(const Revenant& mind, const Vec3& at) {
    int roof = 0;
    for (int i = 1; i < Revenant::kRoofs; ++i)
        if (flat(at, mind.tower(i)) < flat(at, mind.tower(roof))) roof = i;
    return roof;
}

// The roof under the storm, -1: none.
int doomed_roof(const Revenant& mind) {
    return mind.storming() ? mind.target() : -1;
}

bool stays(const Revenant& mind, int roof, int doomed) {
    return roof != doomed && mind.stands(roof);
}

bool needed(const Pickup& pickup, const Arms& arms) {
    return (pickup.model == "p_ammo_slug" && arms.ammo[kSlug] < 60) ||
           (pickup.model == "p_ammo_energy" && arms.ammo[kEnergy] < 20) ||
           (pickup.model == "p_ammo_missile" && arms.ammo[kMissile] < 10);
}

// Hurt: the nearest health on any tower that stays. A gun running low: its ammunition on this roof, with the plasma
// and the rockets both spent on any.
const Pickup* wanted_on_roofs(const Vec3& feet, const Battle& battle, const Revenant& mind) {
    const Arms& arms = battle.arms();
    const int here = roof_of(mind, feet), doomed = doomed_roof(mind);
    const bool spent = arms.ammo[kEnergy] < 5 && arms.ammo[kMissile] < 5;
    const Pickup* wanted = nullptr;
    for (const Pickup& pickup : battle.pickups()) {
        if (!battle.wanted(pickup) || std::fabs(pickup.position.z - feet.z) >= 250) continue;
        if (is_health(pickup) ? arms.health > 40
                              : !needed(pickup, arms) || (!spent && flat(pickup.position, mind.tower(here)) >= 300))
            continue;
        bool kept = false;
        for (int i = 0; i < Revenant::kRoofs; ++i)
            kept |= stays(mind, i, doomed) && flat(pickup.position, mind.tower(i)) < 300;
        if (kept &&
            (!wanted || is_health(pickup) > is_health(*wanted) ||
             (is_health(pickup) == is_health(*wanted) && flat(feet, pickup.position) < flat(feet, wanted->position))))
            wanted = &pickup;
    }
    return wanted;
}

}  // namespace

void Autopilot::roofs(Pad& pad, const World& world, const Player& player, const Battle& battle, const Boss3& boss) {
    path_.clear();
    jumping_ = false;
    const Vec3 feet = player.position();
    if (roof_steps_++ == 0) {
        leap_ = still_ = 0, last_ = feet;
        // What it learned of them on the way up, from how near to shoot, does not hold up here.
        for (const size_t index : boss.enemy) range_.erase(index);
    }
    // No turning in a jump: it needs its heading to the other side. The crouch before it takes a few steps.
    if (leap_ > 0) {
        const bool air = player.state() == Player::State::Air;
        leap_ = air ? 1 : leap_ - 1;
        if (air || leap_ > 0) {
            pad.held = {'W', 'E'};
            return;
        }
    }
    if (walk_ >= 0) return run_up(pad, player);
    const Revenant& mind = boss.mind;
    if (flee_roof(pad, world, player, mind) || fetch_on_roofs(pad, world, player, battle, mind) ||
        break_hut(pad, world, player, battle, mind))
        return;
    shoot_from_roof(pad, world, player, battle, boss);
}

// Straight over, jumping when something is in the way.
void Autopilot::run_to(Pad& pad, const Player& player, const Vec3& to) {
    const Vec3 feet = player.position();
    const float yaw = heading(feet, to);
    look(pad, player, yaw, 0);
    if (std::fabs(turn_of(yaw - player.yaw())) < 30) pad.held.insert('W');
    still_ = flat(feet, last_) > 6 ? 0 : still_ + 1;
    if (still_ == 0) last_ = feet;
    if (still_ > 10 || player.state() == Player::State::Air) pad.held = {'W', 'E'}, leap_ = 6;
}

bool Autopilot::cross(Pad& pad, const World& world, const Player& player, const Revenant& mind, int roof) {
    const int here = roof_of(mind, player.position());
    return leap_across(pad, world, player, here * Revenant::kRoofs + roof, mind.tower(here), mind.tower(roof));
}

// Under the storm, or on what is left of a fallen tower: over to the nearest roof that stays.
bool Autopilot::flee_roof(Pad& pad, const World& world, const Player& player, const Revenant& mind) {
    const Vec3 feet = player.position();
    const int here = roof_of(mind, feet), doomed = doomed_roof(mind);
    if (here != doomed && mind.stands(here)) return false;
    int to = -1;
    for (int i = 0; i < Revenant::kRoofs; ++i)
        if (stays(mind, i, doomed) && (to < 0 || flat(feet, mind.tower(i)) < flat(feet, mind.tower(to)))) to = i;
    if (to < 0) return false;
    // The nearest first, any other that stays when there is no way to that one.
    bool over = cross(pad, world, player, mind, to);
    for (int i = 0; i < Revenant::kRoofs && !over; ++i)
        over = i != to && i != here && stays(mind, i, doomed) && cross(pad, world, player, mind, i);
    // No way yet: it stays on its feet and looks again from where that takes it.
    if (!over) keep_moving(pad, world, player);
    return true;
}

bool Autopilot::fetch_on_roofs(Pad& pad, const World& world, const Player& player, const Battle& battle,
                               const Revenant& mind) {
    const Pickup* wanted = wanted_on_roofs(player.position(), battle, mind);
    if (!wanted) return false;
    const int roof = roof_of(mind, wanted->position);
    if (roof == roof_of(mind, player.position())) {
        run_to(pad, player, wanted->position);
        return true;
    }
    return cross(pad, world, player, mind, roof);
}

// Hurt and none lies free: a hut up there holds one, and gives it up shot to pieces.
bool Autopilot::break_hut(Pad& pad, const World& world, const Player& player, const Battle& battle,
                          const Revenant& mind) {
    if (battle.arms().health > 40) return false;
    const Vec3 feet = player.position();
    const int here = roof_of(mind, feet), doomed = doomed_roof(mind);
    for (const Pickup& pickup : battle.pickups()) {
        if (pickup.taken || !is_health(pickup)) continue;
        for (const Prop& prop : battle.props()) {
            const Vec3 middle = prop.middle();
            if (!prop.building || prop.gone || !prop.holds(pickup.position, 1)) continue;
            // From another roof its shots do not get there.
            const int roof = roof_of(mind, middle);
            if (roof != here) {
                if (stays(mind, roof, doomed) && cross(pad, world, player, mind, roof)) return true;
                continue;
            }
            const Camera camera = steady_camera(world, player, feet);
            const float yaw = heading(camera.position, middle);
            look(pad, player, yaw, std::atan2(middle.z - camera.position.z, flat(camera.position, middle)) * kDegrees);
            if (std::fabs(turn_of(yaw - player.yaw())) < 5) pad.held.insert({kKeyFire, kKeyRocket});
            keep_moving(pad, world, player);
            return true;
        }
    }
    return false;
}

// At the nearest of them it can hit; with none it keeps moving, the bolts fired before are still on their way.
void Autopilot::shoot_from_roof(Pad& pad, const World& world, const Player& player, const Battle& battle,
                                const Boss3& boss) {
    const Vec3 feet = player.position();
    int target = -1;
    for (const size_t index : boss.enemy)
        if (battle.enemies()[index].there() && can_hit(world, feet, index, battle) &&
            (target < 0 || flat(feet, battle.enemies()[index].position) <
                               flat(feet, battle.enemies()[static_cast<size_t>(target)].position)))
            target = static_cast<int>(index);
    if (target >= 0) {
        const Camera camera = steady_camera(world, player, feet);
        const Vec3 to = battle.enemies()[static_cast<size_t>(target)].mark();
        look(pad, player, heading(camera.position, to),
             std::atan2(to.z - camera.position.z, flat(camera.position, to)) * kDegrees);
        if (battle.aim(world, player).enemy >= 0) pad.held.insert({kKeyFire, kKeyRocket});
        if (player.overlay().weight == 0) pad.held.insert(kKeyFire);
    }
    keep_moving(pad, world, player);
}

}  // namespace sz
