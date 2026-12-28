// The autopilot on the roofs of Revenant Prime (m09_c): the towers he brings down one by one.
#include <cmath>

#include "game/autopilot.h"
#include "game/autopilot_aim.h"

namespace sz {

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

}  // namespace sz
