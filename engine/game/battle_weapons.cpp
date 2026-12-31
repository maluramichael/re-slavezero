#include "game/battle.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <map>
#include <string>
#include <vector>

#include "game/battle_internal.h"
#include "game/wcamera.h"

namespace sz {
namespace {

constexpr float kReach = 2000;  // as far as the player aims
// The steps between two takes of the Dark Matter rifle's charge, and after how many it is full.
constexpr int kChargeEvery = 15, kChargeSteps = 120;
// Noise::channel: a new sound on it cuts off the last one.
constexpr int kHit = 3, kWhiff = 4, kShotChannel = 5;
constexpr float kPlayedEyes = 40;   // above the feet, from where a camera scene has the mech aim
constexpr float kPlayedSpread = 6;  // how far a shot of a camera scene goes past its target, each way
constexpr float kMuzzleTicks = 16;  // the guns' animation "fire" is 15 long

int steps_in(float seconds) {
    return std::max(1, static_cast<int>(std::ceil(seconds * kStepsPerSecond - 0.001f)));
}

}  // namespace

Aim Battle::aim(const World& world, const Player& player) const {
    const Camera camera = player_camera(world, player, player.position());
    const Vec3 from = camera.position, end = plus(from, camera.forward, kReach);
    float nearest = std::min(world.ray(from, end), hull(from, end)) * kReach;
    Aim aim;
    for (size_t i = 0; i < enemies_.size(); ++i) {
        const Enemy& enemy = enemies_[i];
        if (!enemy.there() || enemy.carried) continue;
        const Vec3 to = minus(enemy.middle(), from);
        const float along = dot(to, camera.forward);
        if (along < 0 || along > nearest) continue;
        if (length(plus(to, camera.forward, -along)) > std::max(enemy.radius, enemy.height / 2) + 4) continue;
        nearest = along;
        aim.enemy = static_cast<int>(i);
    }
    const bool locked = aim.enemy >= 0 && enemies_[static_cast<size_t>(aim.enemy)].aim_at == 0;
    aim.point = locked ? enemies_[static_cast<size_t>(aim.enemy)].middle() : plus(from, camera.forward, nearest);
    return aim;
}

Vec3 Battle::shot_origin(const World& world, const Player& player, bool rocket) const {
    FmaPose body;
    body.place = player.place(player.position());
    body.animation = player.animation();
    body.time = player.animation_time();
    body.loop = player.animation_loops();
    body.from = player.fade();
    return barrel(world, body, player.overlay(), rocket);
}

Vec3 Battle::barrel(const World& world, const FmaPose& body, const Overlay& over, bool rocket) const {
    const Matrix& at = body.place;
    const Vec3 core = {at.m[12], at.m[13], at.m[14] + kMuzzle};
    Matrix part;
    if (!mech_ || !part_world(*mech_, at, rocket ? "a_slave0_live_point_rocket" : "a_slave0_live_point_weap_master",
                              body.animation, body.time, body.loop, body.from, over, part))
        return {core.x + at.m[1] * 9, core.y - at.m[0] * 9, core.z + (rocket ? 12 : 0)};
    const auto found = tips_.find(arms_.gun());
    const Vec3 tip = found == tips_.end() ? Vec3{} : found->second;
    const int shoulder = arms_.zulu ? 3 : arms_.valhalla ? 2 : arms_.stone_dog ? 1 : 0;
    const Vec3 out = transform(rocket ? mouths_[shoulder] : tip, part);
    // Up against a wall the barrel pokes through it: then the shot starts on this side.
    const float share = world.ray(core, out);
    return share < 1 ? plus(core, minus(out, core), share * 0.9f) : out;
}

// The event "punch" of the animation (zPlayer.dll 0x10008a70, 0x100049a0): whom the fist was thrown at is hurt, if it
// is still there and still in reach, whichever way the mech has turned. Otherwise there are only the sparks.
void Battle::punch_lands(const Player& player) {
    if (punching_ < 0) return;
    const size_t index = static_cast<size_t>(punching_);
    const Enemy& enemy = enemies_[index];
    punching_ = -1;
    const float radians = player.yaw() * kRadians;
    const Vec3 ahead = {std::cos(radians), std::sin(radians), 0}, feet = player.position();
    if (!enemy.there() || flat(enemy.position, feet) > punch_range_ + enemy.radius) {
        const Vec3 fist = plus({feet.x, feet.y, feet.z + kMuzzle}, ahead, punch_range_);
        explode("w_slave_punchsparks", fist, -1e9f, {-ahead.x, -ahead.y, 0});
        return;
    }
    noise({named("zPlayer", "Punch " + std::to_string(chance(1, 4)) + " Hit"), feet, true, 0,
           pitched("zPlayer", "PunchPitchMin", "PunchPitchMax"), kHit});
    explode("w_slave_punchsparks", plus(enemy.middle(), ahead, -enemy.radius), -1e9f, {-ahead.x, -ahead.y, 0});
    damage(index, punch_damage_, player);
}

// The event "stomp": one of the fist's hit sounds and nothing else, zPlayer (0x10009170) places its landing sound
// there without playing it.
void Battle::stomp_lands(const Player& player) {
    if (!stomping_) return;
    stomping_ = false;
    const Vec3 feet = player.position();
    noise({named("zPlayer", "Punch " + std::to_string(chance(1, 4)) + " Hit"), feet, true, 0, 0, kHit});
    explode("e_slavestomp_wave", {feet.x, feet.y, feet.z + 0.5f}, -1e9f, {0, 0, 1});
    for (size_t i = 0; i < enemies_.size(); ++i)
        if (flat(enemies_[i].position, feet) < stomp_radius_ + enemies_[i].radius &&
            std::fabs(enemies_[i].position.z - feet.z) < kEnemyStepUp)
            damage(i, stomp_damage_, player);
}

void Battle::change_guns(Player& player, const Vec3& at) {
    if (!player.stowed()) return;
    arms_.energy_in_hand = !arms_.energy_in_hand;
    if (!arms_.empty_handed()) noise(named(in_hand(), "ReadySound"), at, true);
    player.draw_gun(arms_.empty_handed() ? nullptr : gun_pose(), !two_handed());
}

// The player's weapons, melee and stomp.
void Battle::arm(const World& world, Player& player, const Keys& keys) {
    hand_wait_ = std::max(hand_wait_ - 1, 0);
    rocket_wait_ = std::max(rocket_wait_ - 1, 0);
    stomp_wait_ = std::max(stomp_wait_ - 1, 0);
    punched_ = std::max(punched_ - 1, 0);
    // As in the original also with a single gun: then the hand is empty until the next time.
    if (keys.switch_weapon && !switch_held_) player.stow_gun();
    change_guns(player, player.position());
    const bool ready = !player.swapping();
    switch_held_ = keys.switch_weapon;

    const Vec3 feet = player.position();
    if (keys.stomp && stomp_wait_ == 0 && player.state() != Player::State::Air) stomp(player);
    if (keys.fire && hand_wait_ == 0 && ready) punch(player, feet);
    // The trigger first brings the arm up, the shot waits for it.
    const Ammo kind = arms_.energy_in_hand ? kEnergy : kSlug;
    const bool dmat = arms_.energy_in_hand && arms_.dmat;
    if (!dmat || !ready) charge_ = charge_steps_ = 0;  // a charge is lost with the gun
    // The Dark Matter rifle takes what there is, and a charge it holds needs nothing more.
    const int needs = !dmat ? arms_.round() : charge_ ? 0 : 1;
    const bool trigger = (keys.fire || player.owes_shot()) && punched_ == 0 && ready && !arms_.empty_handed() &&
                         arms_.ammo[kind] >= needs;
    const bool up = trigger && raise(player);
    hum(up, feet);
    if (ready) click_dry(keys, arms_.ammo[kind] < needs, feet);
    if (keys.rockets && !rocket_held_) split_missiles();
    fire_held_ = keys.fire;
    rocket_held_ = keys.rockets;
    if (dmat && up && hand_wait_ == 0) charge(keys.fire, kind);
    const bool fire = dmat ? charge_ > 0 && !keys.fire && ready : up && hand_wait_ == 0;
    const bool rocket = keys.rockets && rocket_wait_ == 0 && ready;
    if (fire || rocket) let_fly(world, player, fire, rocket);
}

// A trigger pulled without ammunition; `short_of`: for the gun in the hand.
void Battle::click_dry(const Keys& keys, bool short_of, const Vec3& feet) {
    if (keys.fire && !fire_held_ && punched_ == 0 && !arms_.empty_handed() && short_of)
        noise(named(in_hand(), "DrySound"), feet, true);
    if (keys.rockets && !rocket_held_ && arms_.shoulder && arms_.ammo[kMissile] == 0)
        noise(named(arms_.missiles(), "DrySound"), feet, true);
}

void Battle::stomp(Player& player) {
    player.act("slave0_stomp", 120);
    stomp_wait_ = 45;
    stomping_ = true;
    if (!mech_) stomp_lands(player);  // without the animations there is no event to wait for
}

// The trigger again takes a Valhalla missile apart before its distance.
void Battle::split_missiles() {
    std::vector<Shot> pieces;
    for (Shot& shot : shots_)
        if (shot.split > 0) split(shot, pieces);
    shots_.insert(shots_.end(), pieces.begin(), pieces.end());
}

// Something right in front: the fist, without ammunition.
void Battle::punch(Player& player, const Vec3& feet) {
    const float radians = player.yaw() * kRadians;
    const Vec3 ahead = {std::cos(radians), std::sin(radians), 0};
    for (size_t i = 0; i < enemies_.size(); ++i) {
        const Enemy& enemy = enemies_[i];
        const Vec3 to = minus(enemy.position, feet);
        const float distance = std::hypot(to.x, to.y);
        if (!enemy.there() || distance > punch_range_ + enemy.radius || std::fabs(to.z) > kPlayerHeight ||
            to.x * ahead.x + to.y * ahead.y < distance * 0.5f)
            continue;
        static const char* const kPunches[] = {"slave0_hand_to_hand_1", "slave0_hand_to_hand_2",
                                               "slave0_hand_to_hand_3", "slave0_hand_to_hand_4"};
        player.act(kPunches[chance(0, 3)], 68);
        hand_wait_ = 17;
        punched_ = 17;
        noise({named("zPlayer", "Punch 1 Whiff"), feet, true, 0, pitched("zPlayer", "PunchPitchMin", "PunchPitchMax"),
               kWhiff});
        punching_ = static_cast<int>(i);
        if (!mech_) punch_lands(player);  // without the animations there is no event to wait for
        return;
    }
}

// zDmatRifle.dll (0x100019b0, 0x10002050): held, it takes ten energy now and every half second while its
// "dmat_recharge" of four seconds plays; let go, it fires a ball as strong as what it has taken.
void Battle::charge(bool held, Ammo kind) {
    if (charge_ == 0 || (held && charge_steps_ % kChargeEvery == 0 && charge_steps_ < kChargeSteps)) {
        const int taken = std::min(arms_.energy_round(), arms_.ammo[kind]);
        arms_.ammo[kind] -= taken;
        charge_ += taken;
    }
    ++charge_steps_;
}

// A shot of the gun in hand and a rocket of the launcher, at what is aimed at.
void Battle::let_fly(const World& world, Player& player, bool fire, bool rocket) {
    const Aim target = aim(world, player);
    // Ahead of a moving enemy, by the time the shot takes.
    const auto lead = [&](const Vec3& from, const Gun& gun) {
        if (target.enemy < 0) return target.point;
        const Enemy& enemy = enemies_[static_cast<size_t>(target.enemy)];
        return plus(target.point, enemy.velocity, gun.steps_to(length(minus(target.point, from))));
    };
    if (fire) {
        const bool dmat = arms_.energy_in_hand && arms_.dmat;  // its charge was taken already
        if (!dmat) arms_.ammo[arms_.energy_in_hand ? kEnergy : kSlug] -= arms_.round();
        const Vec3 hand = shot_origin(world, player, false);  // out of the aim, before the recoil starts
        fire_hand(player, hand, lead(hand, held_gun()));
    }
    if (!rocket || arms_.ammo[kMissile] <= 0) return;
    --arms_.ammo[kMissile];
    const Vec3 shoulder = shot_origin(world, player, true);
    fire_rocket(shoulder, lead(shoulder, rocket_gun()));
    // zGuidedRocket.dll: it turns after its target, at most "MissileClipYaw" a step, for "MissileLifespan".
    if (arms_.zulu && target.enemy >= 0) {
        const float turn = number(dat_, "zZulu", "MissileClipYaw");
        shots_.back().seek = {turn,
                              turn,
                              static_cast<int>(number(dat_, "zZulu", "MissileTurnTimeLimit") * kStepsPerSecond),
                              0,
                              static_cast<int>(number(dat_, "zZulu", "MissileLifespan") * kStepsPerSecond),
                              target.enemy};
    }
}

const Battle::Gun& Battle::rocket_gun() const {
    return arms_.zulu ? zulu_ : arms_.valhalla ? valhalla_ : arms_.stone_dog ? stone_dog_ : shrieker_;
}

const char* Battle::in_hand() const {
    if (arms_.energy_in_hand)
        return arms_.dmat    ? "zDmatRifle"
               : arms_.beam  ? "zPlasma400"
               : arms_.rail  ? "zPlasmaRailCannon"
               : arms_.burst ? "zPlasmaBurst"
                             : "zPlasma200";
    return arms_.siege ? "zSiegeCannon" : arms_.cyclone ? "zCyclone" : arms_.iron_roar ? "zIronRoar" : "zAvenger";
}

bool Battle::raise(Player& player) {
    return player.hold_gun(gun_pose(), !two_handed());
}

const char* Battle::gun_pose() const {
    if (heavy()) return "slave0_fireweap_type3_idle";
    return two_handed() ? "slave0_fireweap_type2_idle" : "slave0_fireweap_type1_idle";
}

// The Iron Roar, the Cyclone and the PS-400 sound as long as they fire, the others once a shot.
void Battle::hum(bool firing, const Vec3& at) {
    const bool beam = arms_.energy_in_hand && arms_.beam;
    const bool charges = arms_.energy_in_hand && arms_.dmat;
    firing = firing && (beam || charges || (!arms_.energy_in_hand && (arms_.iron_roar || arms_.cyclone)));
    const char* section = charges ? "zDmatRifle" : beam ? "zPlasma400" : arms_.cyclone ? "zCyclone" : "zIronRoar";
    if (firing)
        noise(named(section, beam ? "FireSound" : "FireSoundLoop"), at, true, kGunLoop);
    else if (firing_ && !charges)
        noise(named(section, "FireSoundOutro"), at, true);
    firing_ = firing;
}

void Battle::fire_hand(Player& player, const Vec3& hand, const Vec3& to) {
    const Gun& gun = held_gun();
    // The arm's recoil, as zPlayer picks it by the gun: the Avenger and the plasma gun one of two (here in
    // turn, the original draws), the Iron Roar its own. Only the gun in hand has one, the rockets do not.
    if (heavy())
        player.shoot(arms_.energy_in_hand ? "slave0_fireweap_type3_fire_p" : "slave0_fireweap_type3_fire_s");
    else if (two_handed())
        player.shoot(arms_.energy_in_hand ? "slave0_fireweap_type2_fire_p" : "slave0_fireweap_type2_fire_s");
    else
        player.shoot(recoils_++ % 2 ? "slave0_fireweap_type1_fire1" : "slave0_fireweap_type1_fire2");
    if (arms_.energy_in_hand && arms_.beam) {
        // Its loop is hum()'s.
    } else if (arms_.energy_in_hand) {
        noise({named(in_hand(), arms_.dmat ? "FireSoundOutro" : "FireSound"), hand, true, 0,
               pitched(in_hand(), "FireSoundPitchMin", "FireSoundPitchMax")});
    } else if (!arms_.iron_roar && !arms_.cyclone) {
        // What the tables of the Avenger and the siege cannon call a loop is one sound a shot, cut off by the next
        // (zAvenger, zSiegeCannon.dll 0x10001640).
        noise({named(in_hand(), "FireSoundLoop"), hand, true, 0, 0, kShotChannel});
    }
    if (arms_.energy_in_hand && arms_.dmat) {
        Gun charged = gun;
        const float steps = static_cast<float>(charge_) / static_cast<float>(arms_.energy_round());
        charged.damage *= steps;
        charged.splash *= steps;
        charge_ = charge_steps_ = 0;
        shoot("w_dmat_bullet", hand, to, charged, true);
    } else if (arms_.energy_in_hand && arms_.burst)
        burst(hand, to);
    else
        shoot(arms_.energy_in_hand ? (arms_.beam   ? "w_plasma400_railcore"
                                      : arms_.rail ? "w_plasmarail_core"
                                                   : "w_plasma200_bullet")
              : arms_.siege        ? "w_siegecannon_bullet"
              : arms_.cyclone      ? "w_cyclone_bullet"
              : arms_.iron_roar    ? "w_ironroar_bullet"
                                   : "w_avenger_bullet01",
              hand, to, gun, true);
    hand_wait_ = steps_in(gun.delay);
    fired_ = steps_;
}

void Battle::burst(const Vec3& hand, const Vec3& to) {
    constexpr float kSpread = 3.5f * kRadians, kOff = 3;  // dat "Spread Angle", and the start off the muzzle
    const Vec3 way = minus(to, hand);
    const float span = std::max(length(way), 1.0f);
    const Vec3 ahead = {way.x / span, way.y / span, way.z / span};
    const float flat_part = std::max(std::hypot(ahead.x, ahead.y), 0.001f);
    const Vec3 right = {ahead.y / flat_part, -ahead.x / flat_part, 0};
    const Vec3 up = {-ahead.z * ahead.x / flat_part, -ahead.z * ahead.y / flat_part, flat_part};
    const float roll = static_cast<float>(chance(-30, 30));
    for (int i = 0; i < 6; ++i) {
        const float angle = (roll + static_cast<float>(60 * i)) * kRadians;
        const float c = std::cos(angle), s = std::sin(angle);
        const Vec3 aside = {right.x * c + up.x * s, right.y * c + up.y * s, right.z * c + up.z * s};
        const Vec3 along = {right.x * -s + up.x * c, right.y * -s + up.y * c, right.z * -s + up.z * c};
        const Vec3 one = plus(plus({}, ahead, std::cos(kSpread)), aside, std::sin(kSpread));
        const Vec3 from = plus(plus(hand, one, kOff), along, static_cast<float>(chance(0, 16)));
        shoot("w_plasmaburst_bullet", from, plus(from, one, span), burst_, true);
    }
    shoot("w_plasmaburst_cbullet", hand, to, burst_, true);
}

void Battle::fire_rocket(const Vec3& shoulder, const Vec3& to) {
    const char* section = arms_.missiles();
    noise({named(section, "FireSound"), shoulder, true, 0, pitched(section, "FireSoundPitchMin", "FireSoundPitchMax")});
    const Gun& launcher = rocket_gun();
    const char* model = arms_.zulu        ? "w_zulu_bullet"
                        : arms_.valhalla  ? "w_valhalla_bullet"
                        : arms_.stone_dog ? "w_stonedog_bullet"
                                          : "w_shrieker_bullet";
    shoot(model, shoulder, to, launcher, true);
    // A direct hit before it splits has no splash of its own.
    if (arms_.valhalla) {
        shots_.back().split = number(dat_, "zValhalla", "SplitDistance");
        shots_.back().splash = shots_.back().splash_radius = 0;
    }
    rocket_wait_ = steps_in(launcher.delay);
}

Overlay Battle::played_overlay(const Player& player, const FmaPose& body) {
    Overlay out = player.overlay();
    out.tilt = 0;
    out.head.clear();  // it neither tips nor glances aside
    if (!body.aims) return out;
    const Matrix& at = body.place;
    const Vec3 to = minus(body.aim, {at.m[12], at.m[13], at.m[14] + kPlayedEyes});
    out.tilt = std::atan2(to.z, std::hypot(to.x, to.y)) / kRadians;
    out.side = std::atan2(to.y * at.m[0] - to.x * at.m[1], to.x * at.m[0] + to.y * at.m[1]) / kRadians;
    return out;
}

// As zPlayer.dll (0x1000ace0, 0x1000ae80): a gun takes the place of the one of its kind, in the hand or on the back.
// The first of its kind goes on the back, into the hand only with nothing there. In a scene none of them sounds (word
// +0x98 of the player is 0 meanwhile).
void Battle::give(const std::string& gun) {
    if (gun == "w_shrieker_gun" || gun == "w_stonedog_gun" || gun == "w_valhalla_gun" || gun == "w_zulu_gun") {
        arms_.zulu = gun == "w_zulu_gun";
        arms_.stone_dog = gun == "w_stonedog_gun";
        arms_.valhalla = gun == "w_valhalla_gun";
        arms_.shoulder = true;
        return;
    }
    const bool burst = gun == "w_plasmaburst_gun", rail = gun == "w_plasmarail_gun", beam = gun == "w_plasma400_gun";
    const bool dmat = gun == "w_dmat_gun";
    const bool energy = burst || rail || beam || dmat || gun == "w_plasma200_gun";
    const bool roar = gun == "w_ironroar_gun", cyclone = gun == "w_cyclone_gun", siege = gun == "w_siegecannon_gun";
    if (!energy && !roar && !cyclone && !siege && gun != "w_avenger_gun") return;
    const bool has = energy ? arms_.plasma : arms_.slug_gun;
    if (arms_.empty_handed() && !has) arms_.energy_in_hand = energy;
    if (energy) {
        arms_.plasma = true;
        arms_.burst = burst;
        arms_.rail = rail;
        arms_.beam = beam;
        arms_.dmat = dmat;
    } else {
        arms_.slug_gun = true;
        arms_.iron_roar = roar;
        arms_.cyclone = cyclone;
        arms_.siege = siege;
    }
}

// As zPlayer.dll (0x100028f0, messages 0x415 and 0x416): health and ammunition come back too, and a gun that was alone
// on the back is in the hand.
void Battle::restore() {
    arms_ = own_;
    if (arms_.empty_handed()) arms_.energy_in_hand = !arms_.energy_in_hand;
    removed_ = false;
}

void Battle::play_orders(Player& player) {
    for (const std::string& order : messages_.take_orders()) {
        const bool gives = order.rfind("give_weapon_", 0) == 0;
        int ammo[kAmmoKinds];
        const bool loads = std::sscanf(order.c_str(), "give_ammo %d %d %d", &ammo[0], &ammo[1], &ammo[2]) == kAmmoKinds;
        const bool removes = order == "remove_weapons", restores = order == "restore_weapons" && removed_;
        const bool switches = order == "switch_weapon";
        if (!gives && !loads && !removes && !restores && !switches) continue;
        begin_arms(player);
        if (gives) give(lower(order.substr(12)));
        for (int i = 0; i < kAmmoKinds && loads; ++i) arms_.ammo[i] = std::min(ammo[i], arms_.ammo_max[i]);
        if (removes) {
            if (!removed_) own_ = arms_;
            removed_ = true;
            arms_.slug_gun = arms_.iron_roar = arms_.cyclone = arms_.siege = false;
            arms_.stone_dog = arms_.valhalla = arms_.zulu = false;
            arms_.plasma = arms_.burst = arms_.rail = arms_.beam = arms_.dmat = false;
            arms_.energy_in_hand = false;
            arms_.shoulder = false;
            std::fill(std::begin(arms_.ammo), std::end(arms_.ammo), 0);
        }
        if (restores) restore();
        if (switches && (*arms_.gun() || *arms_.stowed())) player.stow_gun();
    }
}

void Battle::begin_arms(Player& player) {
    if (played_) return;
    played_ = true;
    player.drop_gun();
    hand_wait_ = rocket_wait_ = 0;
}

// Fire in a scene goes without ammunition, but takes what there is (the weapons' scripts, message 0x5e1, and
// zPlayer.dll 0x1000c230).
void Battle::play_arms(const World& world, Player& player) {
    const std::vector<FmaPose> played = fma().actors();
    const auto body =
        std::find_if(played.begin(), played.end(), [](const FmaPose& pose) { return pose.target == kFmaPlayer; });
    if (body == played.end()) return;
    change_guns(player, {body->place.m[12], body->place.m[13], body->place.m[14]});
    if (body->fires || body->rockets) begin_arms(player);
    if (!played_) return;
    hand_wait_ = std::max(hand_wait_ - 1, 0);
    rocket_wait_ = std::max(rocket_wait_ - 1, 0);
    const Matrix& at = body->place;
    const bool ready = !player.swapping();
    const bool up = body->fires && ready && !arms_.empty_handed() && raise(player);
    hum(up, {at.m[12], at.m[13], at.m[14]});
    const Overlay over = played_overlay(player, *body);
    const auto to = [&](const Vec3& from) {
        if (!body->aims) return plus(from, {at.m[0], at.m[1], at.m[2]}, 1000);
        const auto off = [&] { return between(-kPlayedSpread, kPlayedSpread); };
        return Vec3{body->aim.x + off(), body->aim.y + off(), body->aim.z + off()};
    };
    if (up && hand_wait_ == 0) {
        int& left = arms_.ammo[arms_.energy_in_hand ? kEnergy : kSlug];
        left = std::max(left - 1, 0);
        const Vec3 hand = barrel(world, *body, over, false);
        fire_hand(player, hand, to(hand));
    }
    if (body->rockets && ready && arms_.shoulder && rocket_wait_ == 0) {
        arms_.ammo[kMissile] = std::max(arms_.ammo[kMissile] - 1, 0);
        const Vec3 shoulder = barrel(world, *body, over, true);
        fire_rocket(shoulder, to(shoulder));
    }
}

// ponytail: weapons a scene took and did not give back stay gone in the original; no level does that, and a saved game
// could not say so.
void Battle::end_arms(Player& player) {
    played_ = false;
    if (removed_) restore();
    if (!player.swapping()) player.drop_gun();  // a change of guns goes on
    hand_wait_ = rocket_wait_ = 0;
    shots_.erase(std::remove_if(shots_.begin(), shots_.end(), [](const Shot& s) { return s.played; }), shots_.end());
}

int Battle::carried_item(uint32_t number) {
    // ponytail: items 11 and 17 are missing, they come with later missions.
    static const std::map<uint32_t, const char*> kItems = {
        {1, "w_ironroar_gun"},   {2, "w_shrieker_gun"},  {3, "p_ammo_slug"},        {4, "p_ammo_missile"},
        {5, "p_health_partial"}, {6, "p_health_full"},   {7, "w_plasma200_gun"},    {8, "p_ammo_energy"},
        {9, "w_avenger_gun"},    {10, "w_cyclone_gun"},  {12, "w_plasmaburst_gun"}, {13, "w_plasmarail_gun"},
        {14, "w_plasma400_gun"}, {15, "w_valhalla_gun"}, {16, "w_stonedog_gun"},    {18, "w_dmat_gun"}};
    const auto found = kItems.find(number);
    if (found == kItems.end()) return -1;
    Pickup pickup;
    pickup.model = found->second;
    pickup.taken = pickup.held = true;
    pickups_.push_back(pickup);
    return static_cast<int>(pickups_.size()) - 1;
}

void Battle::give_up(int index, const Vec3& at) {
    if (index < 0) return;
    Pickup& pickup = pickups_[static_cast<size_t>(index)];
    if (!pickup.held) return;
    pickup.position = at;
    pickup.taken = pickup.held = false;
    pickup.falls = true;
}

float Battle::muzzle() const {
    const float ticks = static_cast<float>(steps_ - fired_) * 4;
    return ticks < kMuzzleTicks ? ticks : -1;
}

bool Battle::wanted(const Pickup& pickup) const {
    if (pickup.taken || pickup.girder) return false;
    for (const Prop& prop : props_)
        // Still shut inside, but not what lies on a roof: the box of a tower takes that in too.
        if (prop.building && !prop.gone && !pickup.outside && prop.holds(pickup.position, 1)) return false;
    if (pickup.model == "p_health_partial" || pickup.model == "p_health_full") return arms_.health < 100;
    if (pickup.model == "p_ammo_slug") return arms_.ammo[kSlug] < arms_.ammo_max[kSlug];
    if (pickup.model == "p_ammo_energy") return arms_.ammo[kEnergy] < arms_.ammo_max[kEnergy];
    if (pickup.model == "p_ammo_missile") return arms_.ammo[kMissile] < arms_.ammo_max[kMissile];
    // The mech never holds less than the Avenger: a better one only is taken (the original's "upgrades only").
    return pickup.model != "w_avenger_gun";  // the other weapons
}

// ponytail: walking over takes it, weapons too; the original picks a weapon up with a key.
void Battle::collect(const Player& player) {
    const Vec3& feet = player.position();
    for (Pickup& pickup : pickups_) {
        if (flat(pickup.position, feet) > 28 || pickup.position.z - feet.z < -30 || pickup.position.z - feet.z > 70 ||
            !wanted(pickup))
            continue;
        pickup.taken = true;
        const bool health = pickup.model.rfind("p_health", 0) == 0;
        noise(named("zPickup", health ? "PickupHealthSound" : "PickupSound"), pickup.position, true);
        say(pickup.model.c_str());
        const auto more = [&](Ammo kind) {
            arms_.ammo[kind] = std::min(arms_.ammo[kind] + ammo_pickup_[kind], arms_.ammo_max[kind]);
        };
        if (pickup.model == "p_health_partial") arms_.health = std::min(arms_.health + 20, 100.0f);
        if (pickup.model == "p_health_full") arms_.health = 100;
        if (pickup.model == "p_ammo_slug") more(kSlug);
        if (pickup.model == "p_ammo_energy") more(kEnergy);
        if (pickup.model == "p_ammo_missile") more(kMissile);
        // What comes into the hand or onto the shoulder is loaded to be heard (message 0x5dc of the weapons' scripts),
        // what goes on the back is not. Neither launcher ever plays its StowSound: their scripts do not know 0x5dd.
        const std::string held = arms_.gun();
        // As zPlayer::CompletePickUp (0x1000b510): a gun from the floor takes its kind's place, also a better one's.
        if (pickup.model == "w_ironroar_gun") arms_.iron_roar = true, arms_.cyclone = arms_.siege = false;
        if (pickup.model == "w_cyclone_gun") arms_.cyclone = true, arms_.iron_roar = arms_.siege = false;
        if (pickup.model == "w_siegecannon_gun") arms_.siege = true, arms_.iron_roar = arms_.cyclone = false;
        if (pickup.model == "w_plasma200_gun" || pickup.model == "w_plasmaburst_gun" ||
            pickup.model == "w_plasmarail_gun" || pickup.model == "w_plasma400_gun")
            arms_.dmat = false;
        if (pickup.model == "w_dmat_gun")
            arms_.plasma = arms_.dmat = true, arms_.burst = arms_.rail = arms_.beam = false;
        if (pickup.model == "w_plasma200_gun") arms_.plasma = true, arms_.burst = arms_.rail = arms_.beam = false;
        if (pickup.model == "w_plasmaburst_gun") arms_.plasma = arms_.burst = true, arms_.rail = arms_.beam = false;
        if (pickup.model == "w_plasmarail_gun") arms_.plasma = arms_.rail = true, arms_.burst = arms_.beam = false;
        if (pickup.model == "w_plasma400_gun") arms_.plasma = arms_.beam = true, arms_.burst = arms_.rail = false;
        if (arms_.gun() != held) noise(named(in_hand(), "ReadySound"), feet, true);
        if (pickup.model == "w_shrieker_gun" || pickup.model == "w_stonedog_gun" || pickup.model == "w_valhalla_gun" ||
            pickup.model == "w_zulu_gun") {
            give(pickup.model);
            noise(named(arms_.missiles(), "ReadySound"), feet, true);
        }
    }
}

}  // namespace sz
