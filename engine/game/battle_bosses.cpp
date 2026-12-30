#include "game/battle.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

#include "game/battle_internal.h"
#include "game/zhover.h"
#include "game/ztraffic.h"
#include "game/zwalker.h"

namespace sz {
namespace {

// The titan: how fast it walks and turns (both assumed), how far it sees, and how far its rail gun swings beside and
// up and down (Max Rail Yaw and Max Rail Pitch, their defaults in zTitan.dll).
constexpr float kTitanSpeed = 2, kTitanTurn = 3, kTitanSight = 1000, kTitanAim = 55;
constexpr float kStreakSpeed = 1.5f;
// Its five targets (zTitan.dll 0x10005c90): a circle around the player, so high above the feet as they answer to
// message 0x402 (zPlayer.dll).
constexpr float kClusterCircle = 80, kClusterHeight = 40;
constexpr float kRingReach = 40;

}  // namespace

void Battle::boss_sounds(const std::vector<const char*>& keys, const Vec3& at) {
    for (const char* key : keys) {
        std::string name = named("zBoss1", key);
        // Only these two have a name in the code alone.
        if (name.empty() && std::strcmp(key, "Hand Attack Sound") == 0) name = "b_boss1_attack_hand";
        if (name.empty() && std::strcmp(key, "Hand Hit Sound") == 0) name = "b_boss1_attack_hand_hit";
        noise(name, at);
    }
}

// zBoss1.dll (0x10004480): it never leaves its place, only turns. The beam goes where the body faces, which lags
// behind the player, and straight at their height; the ring passes over the floor once.
void Battle::argilus(const World& world, const Player& player, Boss& boss) {
    Enemy& enemy = enemies_[boss.enemy];
    Mind& mind = minds_[boss.enemy];
    boss.beam = false;
    if (boss.mind.waits()) {
        const Matrix* place = messages_.fma().stayed(enemy.name);
        if (!place) return;
        enemy.position = {place->m[12], place->m[13], place->m[14]};
        enemy.yaw = std::atan2(place->m[1], place->m[0]) / kRadians;
        enemy.away = false;
        enemy.awake = true;
        boss.mind.start();
    }
    const Vec3 feet = player.position();
    const Vec3 body = {feet.x, feet.y, feet.z + kPlayerHeight / 2};
    std::vector<const char*> sounds;
    const Argilus::Deed deed = boss.mind.step(dead() ? 1e9f : flat(enemy.position, feet), sounds);
    const Vec3 torso = {enemy.position.x, enemy.position.y, enemy.position.z + 200};
    boss_sounds(sounds, torso);
    boss.yaw_wanted = std::atan2(feet.y - enemy.position.y, feet.x - enemy.position.x) / kRadians;
    if (deed.turns && !dead()) {
        boss.turn.turn(enemy.yaw, boss.yaw_wanted, boss.mind.turn_most / 120, boss.mind.turn_gain / 3600,
                       boss.mind.turn_brake / 3600);
        if (std::fabs(turn_of(boss.yaw_wanted - enemy.yaw)) > 1)
            noise(named("zBoss1", "Turn Sound"), torso, false, kBossLoop);
    }
    mind.animation = boss.mind.animation();
    mind.time = boss.mind.time();
    mind.loop = boss.mind.loops();
    if (deed.hand && !dead()) arms_.health -= boss.mind.hand_damage;  // no look at the range, as there
    boss.cooldown -= 4;
    if (deed.beam) {
        Matrix part;
        const auto at = [&](const char* name) {
            return boss.body && part_world(*boss.body, standing(enemy.position, enemy.yaw), name, mind.animation,
                                           mind.time, mind.loop, {}, {}, part)
                       ? transform({}, part)
                       : torso;
        };
        const Vec3 arm = at("a_boss1_live_arm_rt_bicep");
        boss.emitter = at("a_boss1_live_gun_emitter");
        const Vec3 to = minus(body, arm);
        const float yaw = (std::atan2(to.y, to.x) / kRadians + turn_of(enemy.yaw - boss.yaw_wanted)) * kRadians;
        const float pitch = std::atan2(to.z, std::hypot(to.x, to.y));
        const Vec3 far = plus(arm, {std::cos(yaw) * std::cos(pitch), std::sin(yaw) * std::cos(pitch), std::sin(pitch)},
                              ZTank::kRange);
        boss.end = plus(arm, minus(far, arm), world.ray(arm, far));
        const float met = meets(arm, boss.end, body, kPlayerRadius, kPlayerHeight);
        if (met <= 1 && !dead()) {
            boss.end = plus(arm, minus(boss.end, arm), met);
            if (boss.cooldown <= 0) {
                arms_.health -= boss.mind.beam_damage;
                boss.cooldown = 12;
            }
        }
        boss.beam = true;
        noise(named("zBoss1", "Fire1 Loop Sound"), boss.emitter, false, kBossLoop + 1);
        noise(named("zBoss1", "Fire1 Sizzle Sound"), boss.end, false, kBossLoop + 2);
    }
    const float ring = boss.mind.ring();
    if (ring > 0 && !dead()) {
        const float far = flat(enemy.position, feet), edge = ring * 5;  // 400 units in 80 ticks
        if (far > edge - 20 && far <= edge && std::fabs(feet.z - enemy.position.z) < kRingReach)
            arms_.health -= boss.mind.wave_damage;
    }
}

void Battle::revenant(const Player& player, Boss3& boss) {
    const Revenant::Deed deed = boss.mind.take();
    for (int b = 0; b < Revenant::kBodies; ++b) {
        Enemy& enemy = enemies_[boss.enemy[b]];
        Mind& mind = minds_[boss.enemy[b]];
        enemy.position = boss.mind.position(b);
        enemy.yaw = boss.mind.yaw(b);
        enemy.health = boss.mind.health;
        enemy.away = !boss.mind.shown(b);
        enemy.awake = !enemy.away;
        if (boss.mind.dead()) enemy.dead = enemy.dead < 0 ? 0 : enemy.dead + 1;
        mind.animation = boss.mind.animation(b);
        mind.time = boss.mind.time(b);
        mind.loop = boss.mind.loops(b);
    }
    for (const uint32_t number : deed.sends) messages_.send(number);
    for (const auto& sound : deed.sounds) noise(named("zBoss3", sound.first), boss.mind.position(sound.second));
    if (deed.joined) explode("e_boss3_joinfx", boss.mind.position(Revenant::kDelta), -1e9f);
    for (const int b : deed.fired) {
        const char* part = b == Revenant::kAlpha ? "a_alpha_gun_emitter" : "a_beta_gun_emitter";
        const Vec3 from = emitter(boss.enemy[b], part, 350);
        Gun gun;
        gun.damage = boss.mind.shot_damage;
        gun.plasma(boss.mind.shot_speed, boss.mind.shot_speed, 0);
        const float across = boss.mind.scatter_across, up = boss.mind.scatter_up;
        const Vec3 at = {player.position().x + between(-across, across), player.position().y,
                         player.position().z + kPlayerHeight / 2 + between(-up, up)};
        shoot("w_boss3_plasmarepeater_bullet", from, at, gun, false);
        noise(named("zBoss3", "Plasma Fire Sound"), from);
    }
}

// zBoss2.dll (0x10004d40, 0x100042d0, 0x10002a80, 0x10004660): where its mind has it, plasma and rockets from the
// emitters of its model, and the beam from above its middle.
void Battle::sangonar(const World& world, const Player& player, Boss2& boss) {
    Enemy& enemy = enemies_[boss.enemy];
    Mind& mind = minds_[boss.enemy];
    boss.beam = false;
    boss.cooldown -= 4;
    if (boss.mind.waits()) return;
    const Vec3 feet = player.position();
    const Vec3 body = {feet.x, feet.y, feet.z + kPlayerHeight / 2};
    const auto chance = [this](float low, float high) { return between(low, high); };
    // Of the pools it is the one of the shaft it is in: the nearest.
    float closest = 1e9f, surface = -1e9f;
    for (const auto& [pool, rim] : boss.pools) {
        const Matrix& place = lifts_[pool].play.place();
        const float away = flat(boss.mind.position(), {place.m[12], place.m[13], place.m[14]});
        if (away < closest) closest = away, surface = place.m[14] + rim;
    }
    boss.acid = surface;
    // A dead player is not followed up the shaft.
    boss.mind.step(dead() ? boss.mind.position() : feet, surface, chance);
    enemy.position = boss.mind.position();
    enemy.away = !boss.mind.shown();
    enemy.awake = true;
    const float wanted = std::atan2(feet.y - enemy.position.y, feet.x - enemy.position.x) / kRadians;
    const Vec3 from = {enemy.position.x, enemy.position.y, enemy.position.z + 60};
    const float rise = std::atan2(body.z - from.z, flat(from, body)) / kRadians;
    if (boss.mind.turns() && !dead()) {
        if (boss.mind.beam())
            boss.turn.turn(enemy.yaw, wanted, boss.mind.turn_most / 120, boss.mind.turn_gain / 3600,
                           boss.mind.turn_brake / 3600);
        else
            enemy.yaw += std::clamp(turn_of(wanted - enemy.yaw), -4.0f, 4.0f);  // ApplyTurn: a degree a tick
    }
    if (!boss.mind.beam()) boss.pitch = rise, boss.turn = {};
    mind.animation = boss.mind.animation();
    mind.time = boss.mind.time();
    mind.loop = boss.mind.loops();

    const Sangonar::Deed deed = boss.mind.take();
    for (const char* key : deed.sounds) noise(named("zBoss2", key), from);
    for (const uint32_t number : deed.sends) messages_.send(number);
    if (deed.splash && surface > -1e8f) explode(kWaterBlast, {from.x, from.y, surface}, surface - 1);
    if (!boss.mind.shown() || boss.mind.dead()) return;
    noise(named("zBoss2", "JetsSound"), from, false, kBossLoop);
    if (dead()) return;
    if (deed.bolt) {
        Gun gun;
        gun.plasma(boss.mind.bolt_speed, boss.mind.bolt_top, kPlasmaClimb);
        gun.damage = boss.mind.bolt_damage;
        gun.splash = boss.mind.bolt_splash;
        gun.splash_radius = boss.mind.bolt_radius;
        const float* const wide = boss.mind.bolt_scatter;
        shoot("w_boss2_plasma_bullet", emitter(boss.enemy, "a_boss2_live_plasma200_emitter", 80),
              {body.x + between(-wide[0], wide[0]), body.y, body.z + between(-wide[1], wide[1])}, gun, false);
    }
    if (deed.salvo) {
        Gun gun;
        gun.bullet(boss.mind.rocket_speed);
        gun.damage = boss.mind.rocket_damage;
        for (int i = 1; i <= 4; ++i) {
            const std::string part = "a_boss2_live_rocket_emitter0" + std::to_string(i);
            shoot("w_boss2_rocket_bullet", emitter(boss.enemy, part.c_str(), 100), body, gun, false);
            shots_.back().seek = {boss.mind.rocket_yaw, boss.mind.rocket_pitch,
                                  static_cast<int>(boss.mind.rocket_limit / 4), 0,
                                  static_cast<int>(boss.mind.rocket_life / 4)};
        }
    }
    if (boss.mind.charging()) noise(named("zBoss2", "MegaChargeSound"), from, false, kBossLoop + 1);
    if (!boss.mind.beam()) return;
    boss.pitch = rise + (boss.pitch - rise) * 0.772f;  // (15 of 16 parts stay, each of four ticks)
    const float yaw = enemy.yaw * kRadians, pitch = boss.pitch * kRadians;
    const Vec3 reach =
        plus(from, {std::cos(yaw) * std::cos(pitch), std::sin(yaw) * std::cos(pitch), std::sin(pitch)}, 1000);
    boss.muzzle = from;
    boss.end = plus(from, minus(reach, from), world.ray(from, reach));
    const float met = meets(from, boss.end, body, kPlayerRadius, kPlayerHeight);
    if (met <= 1) {
        boss.end = plus(from, minus(boss.end, from), met);
        if (boss.cooldown <= 0) {
            arms_.health -= boss.mind.beam_damage;
            boss.cooldown = 12;
        }
    }
    boss.beam = true;
    noise(named("zBoss2", "MegaFireSound"), from, false, kBossLoop + 2);
}

// zBoss4.dll (0x100032d0): its mind walks and picks, here it is seen to, shoots and burns.
void Battle::maloar(const World& world, const Player& player, Boss4& boss) {
    Enemy& enemy = enemies_[boss.enemy];
    Mind& mind = minds_[boss.enemy];
    boss.beam = false;
    boss.cooldown -= 4;
    if (enemy.dead >= 0) return;
    // The intro's actor brings it out of the jail, and there it stays.
    if (!boss.placed) {
        if (const Matrix* place = messages_.fma().stayed(enemy.name)) {
            boss.mind.place({place->m[12], place->m[13], place->m[14]},
                            std::atan2(place->m[1], place->m[0]) / kRadians);
            boss.placed = true;
        }
    }
    const auto show = [&] {
        enemy.position = boss.mind.position();
        enemy.yaw = boss.mind.yaw();
        mind.animation = boss.mind.animation();
        mind.time = boss.mind.time();
        mind.loop = boss.mind.loops();
    };
    if (boss.mind.waits()) {
        if (boss.placed) show();
        return;
    }
    enemy.awake = true;
    if (dead()) return show();
    const Vec3 feet = player.position();
    const Vec3 body = {feet.x, feet.y, feet.z + kPlayerHeight / 2};
    constexpr float kGirth = 35;
    boss.mind.step(
        feet,
        [&](const Vec3& from, const Vec3& to) {
            Vec3 at = world.slide(from, minus(to, from), {kGirth + 2}, kGirth);
            float floor = 0;
            if (world.floor(at.x, at.y, from.z + kEnemyStepUp, 4, floor)) at.z = floor;
            return at;
        },
        [this](float low, float high) { return between(low, high); });
    show();

    const Maloar::Deed deed = boss.mind.take();
    const Vec3 middle = enemy.above(enemy.aim_at);
    for (const char* key : deed.sounds) noise(named("zBoss4", key), middle);
    if (deed.broke) {
        enemy.hides.push_back("a_b4__dmat_gun");
        give_up(mind.drop, enemy.position);
    }
    if (deed.shot) {
        Gun gun;
        gun.bullet(boss.mind.shot_speed);
        gun.damage = boss.mind.shot_damage;
        const Vec3 from = emitter(boss.enemy, "a_b4_dmat_shotemitter", 120);
        const float across = boss.mind.scatter_across, up = boss.mind.scatter_up;
        shoot("w_dmat_bullet", from, {body.x + between(-across, across), body.y, body.z + between(-up, up)}, gun,
              false);
        shots_.back().gravity = boss.mind.shot_gravity * Player::kTicks;  // and no lead for it
    }
    if (deed.recluse) {
        for (const size_t slot : boss.recluses) {
            if (enemies_[slot].there()) continue;
            Vec3 at = emitter(boss.enemy, "a_b4_dmat_shotemitter", 120);
            float floor = 0;
            // ponytail: straight onto the floor; the original lets it fall there.
            if (world.floor(at.x, at.y, at.z, 4, floor)) at.z = floor;
            release(slot, at);
            constexpr uint32_t kDrops[] = {0, 5, 8, 3, 4};
            minds_[slot].drop = carried_item(kDrops[static_cast<int>(between(0, 4.999f))]);
            minds_[slot].since_shot = 1000;
            break;
        }
    }
    if (!boss.mind.beam()) return;
    const Vec3 from = emitter(boss.enemy, "facebeam_emitter", 160);
    boss.mind.aim(from, body);
    const float yaw = boss.mind.head() * kRadians, pitch = boss.mind.pitch() * kRadians;
    const Vec3 reach =
        plus(from, {std::cos(yaw) * std::cos(pitch), std::sin(yaw) * std::cos(pitch), std::sin(pitch)}, 10000);
    Vec3 end = plus(from, minus(reach, from), world.ray(from, reach));
    // It stops at the first it meets: the player or one of its own spiders (0x10003050).
    float first = dead() ? 2 : meets(from, end, body, kPlayerRadius, kPlayerHeight);
    size_t spider = enemies_.size();
    for (const size_t slot : boss.recluses) {
        const Enemy& other = enemies_[slot];
        if (!other.there()) continue;
        const float met = meets(from, end, other.middle(), other.radius, other.height);
        if (met < first) first = met, spider = slot;
    }
    if (first <= 1) {
        end = plus(from, minus(end, from), first);
        if (boss.cooldown <= 0) {
            if (spider < enemies_.size())
                damage(spider, boss.mind.beam_damage, player, -1);
            else
                arms_.health -= boss.mind.beam_damage;
            boss.cooldown = 12;
        }
    }
    boss.muzzle = from;
    boss.end = end;
    boss.beam = true;
    noise(named("zBoss4", "Mouth Loop Sound"), middle, false, kBossLoop);
}

// zBoss5.dll (0x10003030): its mind walks and picks, here it is seen to, shoots, kicks and burns.
void Battle::sovkhan(const World& world, const Player& player, Boss5& boss) {
    Enemy& enemy = enemies_[boss.enemy];
    Mind& mind = minds_[boss.enemy];
    boss.beam = false;
    boss.cooldown -= 4;
    if (enemy.dead >= 0 || boss.mind.waits()) return;
    enemy.awake = true;
    const Vec3 feet = player.position();
    const Vec3 body = {feet.x, feet.y, feet.z + kPlayerHeight / 2};
    if (!dead()) boss.mind.step(feet, [this](float low, float high) { return between(low, high); });
    enemy.position = boss.mind.position();
    enemy.yaw = boss.mind.yaw();
    mind.animation = boss.mind.animation();
    mind.time = boss.mind.time();
    mind.loop = boss.mind.loops();
    // Its head is what is aimed at and all that can be hurt.
    enemy.aim_at = emitter(boss.enemy, "a_boss5_head", 390).z - enemy.position.z;
    enemy.height = enemy.aim_at + 40;
    if (dead()) return;

    const SovKhan::Deed deed = boss.mind.take();
    const Vec3 middle = enemy.mark();
    for (const char* key : deed.sounds) noise(named("zBoss5", key), middle);
    for (const uint32_t number : deed.sends) messages_.send(number);
    // Under its feet there is no living (0x10004160).
    if (std::strcmp(boss.mind.animation(), "boss5_walk_forward") == 0)
        for (const char* foot : {"a_boss5_lf_foot_emit", "a_boss5_rt_foot_emit"})
            if (length(minus(body, emitter(boss.enemy, foot, 0))) < boss.mind.foot_range)
                arms_.health -= boss.mind.foot_damage;
    if (deed.slug) {
        Gun gun;
        gun.bullet(boss.mind.slug_speed);
        gun.damage = boss.mind.slug_damage;
        const float across = boss.mind.scatter_across, up = boss.mind.scatter_up;
        shoot("w_boss5_slug_bullet", emitter(boss.enemy, "a_boss5_weapon_emitter", 250),
              {body.x + between(-across, across), body.y, body.z + between(-up, up)}, gun, false);
        shots_.back().gravity = boss.mind.slug_gravity * Player::kTicks;  // and no lead for it
    }
    if (deed.rocket) {
        Gun gun;
        gun.bullet(boss.mind.rocket_speed);
        gun.damage = boss.mind.rocket_damage;
        gun.splash = boss.mind.rocket_splash;
        gun.splash_radius = boss.mind.rocket_radius;
        const std::string launcher = "a_boss5_rocket_emitter" + std::to_string(1 + boss.rockets++ % 4);
        shoot("w_boss5_homingmissle_bullet", emitter(boss.enemy, launcher.c_str(), 300), body, gun, false);
        shots_.back().seek = {boss.mind.rocket_yaw, boss.mind.rocket_pitch,
                              static_cast<int>(boss.mind.rocket_limit / 4), 0,
                              static_cast<int>(boss.mind.rocket_life / 4)};
    }
    if (deed.wave) {
        const Vec3 at = emitter(boss.enemy, "boss5_siesmicwave_anchor", 0);
        explode("w_boss5_siesmicwave", at, -1e9f);
        // ponytail: hurts at once all round; the original also throws the mech back.
        if (length(minus(body, at)) < boss.mind.wave_radius) arms_.health -= boss.mind.wave_damage;
    }
    if (boss.mind.fires()) noise(named("zBoss5", "FM1 Sound"), middle, false, kBossLoop);
    if (!boss.mind.beam()) return;
    const Vec3 from = emitter(boss.enemy, "a_boss5_mouthbeam_emitter", 330);
    boss.mind.aim(from, body);
    const float yaw = boss.mind.head() * kRadians, pitch = boss.mind.pitch() * kRadians;
    const Vec3 reach =
        plus(from, {std::cos(yaw) * std::cos(pitch), std::sin(yaw) * std::cos(pitch), std::sin(pitch)}, 1000);
    Vec3 end = plus(from, minus(reach, from), world.ray(from, reach));
    const float met = meets(from, end, body, kPlayerRadius, kPlayerHeight);
    if (met <= 1) {
        end = plus(from, minus(end, from), met);
        if (boss.cooldown <= 0) {
            arms_.health -= boss.mind.beam_damage;
            boss.cooldown = 12;
        }
    }
    boss.muzzle = from;
    boss.end = end;
    boss.beam = true;
    noise(named("zBoss5", "FM4 Loop Sound"), middle, false, kBossLoop + 1);
}

// As zTitan.dll (0x10005ed0): a titan above the floor falls, one that waited in the air when its number comes.
// Whether it is in the air. Over nothing at all it stays where it is.
bool Battle::drop(const World& world, size_t index) {
    Enemy& enemy = enemies_[index];
    Mind& mind = minds_[index];
    float floor = 0;
    if (!world.floor(enemy.position.x, enemy.position.y, enemy.position.z + kEnemyStepUp, 4, floor)) return false;
    if (!mind.titan.falls() && enemy.position.z - floor <= mind.titan.fall_height) return false;
    mind.titan.fall();
    mind.falling = std::min(mind.falling + mind.titan.fall_faster, mind.titan.fall_most);
    enemy.position.z = std::max(enemy.position.z - mind.falling, floor);
    if (enemy.position.z - floor > mind.titan.fall_height) return true;
    enemy.position.z = floor;
    mind.falling = 0;
    mind.titan.land();
    noise(named(mind.section, "Land Sound"), enemy.position);
    return false;
}

// The titan's mind is ZTitan; here it moves, and its weapons fly.
void Battle::titan(const World& world, const Player& player, size_t index) {
    Enemy& enemy = enemies_[index];
    Mind& mind = minds_[index];
    if (enemy.coming) return walk(world, player, index);
    if (!enemy.awake || dead()) {
        enemy.velocity = {};
        return;
    }
    const Vec3 before = enemy.position;
    drop(world, index);
    const Vec3 feet = player.position();
    const Vec3 target = {feet.x, feet.y, feet.z + kPlayerHeight / 2};
    const Vec3 eye = {enemy.position.x, enemy.position.y, enemy.position.z + enemy.height * 0.6f};
    const float wanted = std::atan2(target.y - eye.y, target.x - eye.x) / kRadians;
    ZTitan::Sight sight;
    sight.distance = flat(enemy.position, feet);
    sight.sees = length(minus(target, eye)) < kTitanSight && world.ray(eye, target) >= 1;
    sight.ahead = std::fabs(turn_of(wanted - enemy.yaw)) < 55;  // zTitan Max Rail Yaw
    const ZTitan::Deed deed = mind.titan.step(sight, between(0, 1));

    if (deed.turn) enemy.yaw += std::max(-kTitanTurn, std::min(kTitanTurn, turn_of(wanted - enemy.yaw)));
    if (deed.walk) {
        const Vec3 move = {std::cos(wanted * kRadians) * kTitanSpeed, std::sin(wanted * kRadians) * kTitanSpeed, 0};
        const Vec3 to = world.slide(enemy.position, move, {18}, 16);
        float height = 0;
        if (world.floor(to.x, to.y, enemy.position.z + kEnemyStepUp, 4, height) &&
            height > enemy.position.z - kEnemyDrop)
            enemy.position = {to.x, to.y, height};
    }
    enemy.velocity = minus(enemy.position, before);
    enemy.shielded = mind.titan.shelled();
    mind.animation = mind.titan.animation();
    mind.time = mind.titan.time();
    mind.loop = mind.titan.loops();

    if (deed.lock) {
        // As zTitan.dll (0x10003320): from the emitter of the gun at the player as they stand now, a little beside.
        mind.muzzle = emitter(index, "a_titan_gun_emitter", enemy.height * 0.6f);
        const Vec3 at = {target.x + between(-mind.titan.aim_off, mind.titan.aim_off), target.y,
                         target.z + between(-mind.titan.aim_high, mind.titan.aim_high)};
        const Vec3 to = minus(at, mind.muzzle);
        const float swing = turn_of(std::atan2(to.y, to.x) / kRadians - enemy.yaw);
        const float yaw = (enemy.yaw + std::max(-kTitanAim, std::min(kTitanAim, swing))) * kRadians;
        const float raise = std::atan2(to.z, std::hypot(to.x, to.y)) / kRadians;
        const float up = std::max(-kTitanAim, std::min(kTitanAim, raise)) * kRadians;
        mind.aimed = {std::cos(yaw) * std::cos(up), std::sin(yaw) * std::cos(up), std::sin(up)};
        noise(named(mind.section, "Rail Charge Sound"), eye);
    }
    if (deed.sabre) {
        arms_.health -= mind.titan.sabre_damage;
        noise(named(mind.section, "Hand Attack Sound"), eye);
    }
    if (deed.rail) noise(named(mind.section, "Rail Fire Sound"), eye);
    if (deed.streaks) noise(named(mind.section, "Rocket Fire Sound"), eye);
    if (deed.rail) rail(world, player, mind.muzzle, mind.aimed, mind.titan.rail_damage, "w_titan_railcore");
    if (!deed.streaks) return;
    // Five streaks from the rocket emitter, their targets on a circle in the plane of its second and third axis.
    const Matrix tube = part_of(index, "a_titan_rocket_emitter", enemy.height * 0.6f);
    const Vec3 from = transform({}, tube);
    const Vec3 centre = {feet.x, feet.y, feet.z + kClusterHeight};
    for (int streak = 0; streak < 5; ++streak) {
        const float around = static_cast<float>(streak * 72) * kRadians;
        const float side = kClusterCircle * std::sin(around), up = kClusterCircle * std::cos(around);
        const Vec3 to = {centre.x + tube.m[4] * side + tube.m[8] * up, centre.y + tube.m[5] * side + tube.m[9] * up,
                         centre.z + tube.m[6] * side + tube.m[10] * up};
        Shot shot;
        shot.model = mind.shot;
        shot.position = from;
        const Vec3 way = minus(to, from);
        shot.arc.from = from;
        shot.arc.length = std::max(length(way), 1.0f);
        const float part = kStreakSpeed / shot.arc.length;
        shot.arc.way = {way.x * part, way.y * part, way.z * part};
        shot.arc.height = mind.titan.streak_height;
        shot.damage = mind.titan.streak_damage;
        shot.splash = mind.titan.streak_splash;
        shot.splash_radius = mind.titan.streak_radius;
        shot.as = "titan streak";
        shot.tail = shot.position;
        shots_.push_back(shot);
    }
}

// Along its path to where it fights, then to and fro on it (zRaider.dll 0x100035b0, 0x10002440).
void Battle::raid(const World& world, const Player& player, size_t index) {
    Enemy& enemy = enemies_[index];
    Mind& mind = minds_[index];
    if (enemy.coming) return walk(world, player, index);
    if (!enemy.awake || dead()) {
        enemy.velocity = {};
        return;
    }
    const Vec3 feet = player.position();
    const Vec3 target = {feet.x, feet.y, feet.z + kPlayerHeight / 2};
    ZRaider::Sight sight;
    sight.distance = length(minus(target, enemy.middle()));
    sight.sees = world.ray(enemy.middle(), target) >= 1;
    const float end = mind.path ? mind.path.length() : 0;
    if (end > 0) {
        const auto off = [&](float walked) { return length(minus(mind.path.at(std::clamp(walked, 0.0f, end)), feet)); };
        const float here = off(mind.walked), on = off(mind.walked + 40), back = off(mind.walked - 40);
        sight.way = on < here - 1 && on <= back ? 1 : back < here - 1 ? -1 : 0;
    }
    const ZRaider::Deed deed = mind.raider.step(sight);
    const float wanted = std::atan2(target.y - enemy.position.y, target.x - enemy.position.x) / kRadians;
    enemy.yaw += std::max(-kEnemyTurn, std::min(kEnemyTurn, turn_of(wanted - enemy.yaw)));
    const Vec3 before = enemy.position;
    if (end > 0 && deed.advance != 0) {
        mind.walked = std::clamp(mind.walked + deed.advance, 0.0f, end);
        enemy.position = mind.path.at(mind.walked);
    }
    enemy.velocity = minus(enemy.position, before);
    mind.animation = mind.raider.animation();
    mind.time = mind.raider.time();
    mind.loop = !mind.raider.fires();
    for (int i = 0; i < deed.rockets; ++i) {
        const float aside = mind.raider.aside, high = mind.raider.high;
        const Vec3 at = {target.x + between(-aside, aside), target.y + between(-aside, aside),
                         target.z + between(-high, high)};
        shoot(mind.shot, enemy.middle(), at, mind.gun, false);
        noise({named(mind.section, "Fire Sound"), enemy.middle(), false, 0,
               pitched(mind.section, "Fire Pitch Min", "Fire Pitch Max")});
    }
}

// The mind of zShiva is ZShiva; here it moves, and its weapons fly (zShiva.dll 0x10003440, 0x100035f0, 0x10005920).
void Battle::giant(const World& world, const Player& player, size_t index) {
    Enemy& enemy = enemies_[index];
    Mind& mind = minds_[index];
    if (enemy.coming) return walk(world, player, index);
    if (!enemy.awake || dead()) {
        enemy.velocity = {};
        return;
    }
    const Vec3 before = enemy.position;
    settle(world, index);
    const Vec3 feet = player.position();
    const Vec3 target = {feet.x, feet.y, feet.z + kPlayerHeight / 2};
    const Vec3 eye = enemy.above(enemy.height * 0.7f);
    const float wanted = std::atan2(target.y - eye.y, target.x - eye.x) / kRadians;
    ZShiva::Sight sight;
    sight.distance = flat(enemy.position, feet);
    sight.sees = length(minus(target, eye)) < kTitanSight && world.ray(eye, target) >= 1;
    sight.ahead = std::fabs(turn_of(wanted - enemy.yaw)) < 55;  // assumed, as the titan's
    const ZShiva::Deed deed = mind.shiva.step(sight, between(0, 1));

    if (deed.turn) enemy.yaw += std::max(-kTitanTurn, std::min(kTitanTurn, turn_of(wanted - enemy.yaw)));
    if (deed.walk) {
        const Vec3 move = {std::cos(wanted * kRadians) * kTitanSpeed, std::sin(wanted * kRadians) * kTitanSpeed, 0};
        const Vec3 to = world.slide(enemy.position, move, {18}, 16);
        float height = 0;
        if (world.floor(to.x, to.y, enemy.position.z + kEnemyStepUp, 4, height) &&
            height > enemy.position.z - kEnemyDrop)
            enemy.position = {to.x, to.y, height};
    }
    enemy.velocity = minus(enemy.position, before);
    mind.animation = mind.shiva.animation();
    mind.time = mind.shiva.time();
    mind.loop = mind.shiva.loops();
    mind.debounce -= Player::kTicks;

    const auto heard = [&](const char* key) { noise(named(mind.section, key), eye); };
    // ponytail: the fist only hurts; the original also throws the player back ("Punch Force").
    if (deed.punch) arms_.health -= mind.shiva.punch_damage;
    if (deed.charge) {
        heard("P400 Charge Sound");
        mind.aimed = {enemy.yaw, 0, 0};
        mind.tank.raised = 0;
    }
    if (deed.plasma200) {
        shoot("w_plasma200_bullet", eye, target, mind.gun, false);
        heard("P200 Fire Sound");
    }
    if (deed.rockets) {
        const float side = (enemy.yaw + 90) * kRadians;
        for (int i = 0; i < 4; ++i) {
            const float aside = (i % 2 ? 1.0f : -1.0f) * 18, up = i / 2 ? 14.0f : 0.0f;
            const Vec3 from = {eye.x + std::cos(side) * aside, eye.y + std::sin(side) * aside, eye.z + up};
            shoot("w_shivaswarm_bullet", from, target, mind.other, false);
            // How far it turns a step is not in the files: assumed. It gives up and dies as its section says.
            shots_.back().seek = {5, 5, static_cast<int>(mind.shiva.rocket_limit * kStepsPerSecond), 0,
                                  static_cast<int>(mind.shiva.rocket_life * kStepsPerSecond)};
        }
        noise({named(mind.section, "Rocket Fire Sound"), eye, false, 0,
               pitched(mind.section, "Rocket Fire Pitch Min", "Rocket Fire Pitch Max")});
    }
    if (!deed.beam) return;
    const Vec3 to = minus(target, eye);
    mind.tank.yaw.turn(mind.aimed.x, wanted, mind.tank.most, mind.tank.gain, mind.tank.brake);
    mind.tank.pitch.turn(mind.tank.raised, std::atan2(to.z, std::hypot(to.x, to.y)) / kRadians, mind.tank.most,
                         mind.tank.gain, mind.tank.brake);
    const float yaw = mind.aimed.x * kRadians, up = mind.tank.raised * kRadians;
    const Vec3 reach_end =
        plus(eye, {std::cos(yaw) * std::cos(up), std::sin(yaw) * std::cos(up), std::sin(up)}, ZTank::kRange);
    const float wall = world.ray(eye, reach_end);
    const float at = meets(eye, reach_end, target, kPlayerRadius, kPlayerHeight);
    const bool hit = at <= 1 && at <= wall;
    const Vec3 ends = plus(eye, minus(reach_end, eye), std::min(hit ? at : wall, 1.0f));
    streaks_.push_back({"w_plasma400_railcore", eye, ends, false, 4, 0.5f});
    noise(named(mind.section, "P400 Fire Sound"), eye, false, kEngineLoop + static_cast<int>(index));
    if (!hit || mind.debounce > 0) return;
    arms_.health -= mind.shiva.beam_damage;
    mind.debounce = 12;  // ticks, of the script
    heard("P400 Hit Sound");
}

}  // namespace sz
