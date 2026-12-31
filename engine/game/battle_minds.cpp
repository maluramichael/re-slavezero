#include "game/battle.h"

#include <algorithm>
#include <cstring>
#include <iterator>

#include "game/battle_internal.h"
#include "game/zbuilding.h"

namespace sz {
namespace {

// The streaks of zHyena, zFireFly and zAPC: what a hit does is fixed (zFirestreak.dll 0x100014b0), Shot Damage of
// their sections never counts.
constexpr float kFireStreakDamage = 2;
// zAPC (0x10002e60): five streaks at once, the next volley 120 to 600 ticks later.
constexpr int kVolley = 5;
// The speeds zTurret.dll (0x10002940) hands its plasma, units a tick.
constexpr float kTurretStart = 13, kTurretTop = 30;

// Word `index` of an object's values, as a float or a whole number.
float field(const Instance& instance, size_t index, float fallback) {
    float value = 0;
    if ((index + 1) * 4 > instance.properties.size()) return fallback;
    std::memcpy(&value, instance.properties.data() + index * 4, 4);
    return value > 0 && value < 1e5f ? value : fallback;
}

}  // namespace

Battle::Words Battle::read_mind(const Dat& dat, const Instance& instance, const FindModel& model, Enemy& enemy,
                                Mind& mind) {
    const std::string& s = instance.script;
    if (s == "zpiranha") return read_piranha(dat, instance, enemy, mind);
    if (s == "zsentinel1") return read_sentinel(dat, instance, enemy, mind);
    if (s == "zjammer") return read_jammer(dat, instance, model, enemy, mind);
    if (s == "zblackwidow") return read_black_widow(dat, instance, enemy, mind);
    if (s == "ztank") return read_tank(dat, instance, enemy, mind);
    if (s == "zapc") return read_apc(dat, instance, enemy, mind);
    if (s == "zarbiter") return read_arbiter(dat, instance, enemy, mind);
    if (s == "ztitan") return read_titan(dat, instance, model, enemy, mind);
    if (s == "zraider") return read_raider(dat, instance, model, enemy, mind);
    if (s == "zslave1") return read_slave(dat, instance, enemy, mind);
    if (s == "zbloodknight") return read_blood_knight(dat, instance, enemy, mind);
    if (s == "zumberknight") return read_umber_knight(dat, instance, enemy, mind);
    if (s == "zshiva") return read_shiva(dat, instance, model, enemy, mind);
    if (s == "zembryo") return read_embryo(instance, enemy, mind);
    // zTurret.dll (0x100012b0): word 0 is nothing for a plasma turret, else a flak gun.
    if (s == "zturret")
        return word(instance, 0) != 0 ? read_flak(dat, instance, enemy, mind)
                                      : read_plasma_turret(dat, instance, enemy, mind);
    if (s == "zhyena") return read_hyena(dat, instance, enemy, mind);
    if (s != "zwolfspider") return read_firefly(dat, instance, enemy, mind);
    // A wolf spider takes a firefly's values first: what its own leave out stays so, its gun and that it flies.
    read_firefly(dat, instance, enemy, mind);
    return read_wolf_spider(dat, instance, enemy, mind);
}

Battle::Words Battle::read_piranha(const Dat& dat, const Instance& instance, Enemy& enemy, Mind& mind) {
    mind.besieges = word(instance, 42);
    if (word(instance, 33) == 0) mind.quarry = lower(ZBuilding::text(instance, 34));
    // The second value picks the sort, as the script does.
    const uint32_t sort = word(instance, 1);
    const char* s = sort == 0 ? "zPiranha (Industrial)" : sort == 1 ? "zPiranha (Police)" : "zPiranha (Military)";
    mind.section = s;
    enemy.health = number(dat, s, "Health");
    mind.gun.damage = number(dat, s, "Shot Damage");
    mind.gun.bullet(number(dat, s, "Shot Speed"));
    mind.shot = "w_ironroar_bullet";
    mind.delay_min = number(dat, s, "Shot Delay Min");
    mind.delay_max = number(dat, s, "Shot Delay Max");
    mind.death_radius = number(dat, s, "Death Radius");
    mind.death_damage = number(dat, s, "Death Radius Damage");
    mind.sight = field(instance, 44, 400);
    mind.keep_far = field(instance, 12, 300);
    mind.keep_near = field(instance, 13, 100);
    mind.speed = 3;
    mind.corpse = true;
    mind.idle = "a_pirahna_idle00";
    mind.forward = "a_pirahna_run";
    mind.backward = "a_pirahna_walk_backward";
    mind.fire = "a_pirahna_shoot_idle";
    mind.death = "a_pirahna_death1";
    return {14, 15};
}

Battle::Words Battle::read_sentinel(const Dat& dat, const Instance& instance, Enemy& enemy, Mind& mind) {
    mind.besieges = word(instance, 11);
    // zSentinel1.dll (0x10003bd0): with word 2 zero it goes after the object word 3 names, as zPiranha.dll does with
    // words 33 and 34: the endoskeletons of the twelfth mission.
    if (word(instance, 2) == 0) mind.quarry = lower(ZBuilding::text(instance, 3));
    // Word 1 picks the military one, its values and its sounds (zSentinel1.dll 0x100014bf, 0x10001ca0).
    const bool military = word(instance, 1) != 0;
    const char* s = military ? "zSentinel1 (Military)" : "zSentinel1 (Industrial)";
    mind.section = s;
    enemy.health = number(dat, s, "Health");
    mind.gun.damage = number(dat, s, "Missile Damage");
    // "Acceleration" is the time to the top speed, in seconds (zSentinel1.dll 0x1000158a).
    // The military one asks for "Missile Speed", which the file lacks: 2 holds (0x100018c3).
    mind.gun.rocket(military ? 2.0f : number(dat, s, "Missile Start Speed"), number(dat, s, "Missile Max Speed"),
                    number(dat, s, "Missile Acceleration") * Player::kTicks * kStepsPerSecond);
    mind.gun.splash = number(dat, s, "Missile Splatter Damage");
    mind.gun.splash_radius = number(dat, s, "Missile Splatter Radius");
    mind.shot = "w_shrieker_bullet";
    // "Shot Delay" is the pause between two salvos (0x10005a15), "Shot Delay2" the one between the shots of a salvo
    // (0x10005572). The floor stands for putting the gun away and drawing it again.
    mind.delay_min = std::max(number(dat, s, "Shot Delay Min"), 0.3f);
    mind.delay_max = number(dat, s, "Shot Delay Max");
    mind.burst_delay_min = number(dat, s, "Shot Delay2 Min");
    mind.burst_delay_max = number(dat, s, "Shot Delay2 Max");
    mind.burst_min = count_of(number(dat, s, "Num Shots Min"));
    mind.burst_max = count_of(number(dat, s, "Num Shots Max"));
    mind.death_radius = number(dat, s, "Death Radius");
    mind.death_damage = number(dat, s, "Death Radius Damage");
    mind.punch_range = number(dat, s, "Hand Attack Range");
    mind.punch_damage = number(dat, s, "Punch Damage");
    mind.sight = field(instance, 13, 800);
    mind.keep_far = field(instance, 21, 200);
    mind.keep_near = field(instance, 22, 100);
    mind.speed = 3;
    mind.corpse = true;
    mind.idle = "regulator_idle_01";
    mind.forward = "regulator_run";
    mind.backward = "regulator_walkback";
    mind.fire = "regulator_weapon_fire";
    mind.death = "regulator_death1";
    return {23, 24};
}

Battle::Words Battle::read_jammer(const Dat& dat, const Instance& instance, const FindModel& model, Enemy& enemy,
                                  Mind& mind) {
    // Word 2 says how it takes its path, word 3 whether it moves by itself, word 4 from how far on it chases.
    // ponytail: it does not chase.
    mind.jammer = ZJammer(word(instance, 0) == 1, word(instance, 3) != 0, field(instance, 5, 100),
                          model ? model(instance.name) : nullptr);
    // Word 0 picks the military one: those the Nemesis lets out.
    const char* s = word(instance, 0) == 1 ? "zJammer (Military)" : "zJammer (Industrial)";
    mind.section = s;
    enemy.health = number(dat, s, "Health");
    mind.gun.damage = number(dat, s, "Shot Damage");
    mind.gun.plasma(number(dat, s, "Shot Start Speed"), number(dat, s, "Shot Max Speed"), kPlasmaClimb);
    mind.gun.splash = number(dat, s, "Plasma Splatter Damage");
    mind.gun.splash_radius = number(dat, s, "Plasma Splatter Radius");
    mind.shot = "w_plasma200_bullet";
    mind.delay_min = number(dat, s, "Shot Delay Min");
    mind.delay_max = number(dat, s, "Shot Delay Max");
    mind.range = field(instance, 17, 300);
    mind.spread = field(instance, 18, 0);
    mind.rise = field(instance, 19, 0);
    mind.sight = 600;      // it sees as far as the walls let it: assumed
    mind.keep_far = 1e9f;  // it does not chase (word 3 is 0)
    mind.keep_near = 0;
    mind.speed = 0;
    mind.idle = "a_jammer_idle_ground";
    mind.forward = mind.backward = "a_jammer_runforward";
    mind.fire = "a_jammer_idle_ground";
    mind.death = "a_jammer_ground_death1";
    return {6, 7};
}

Battle::Words Battle::read_black_widow(const Dat& dat, const Instance& instance, Enemy& enemy, Mind& mind) {
    // Word 4 says how she takes her path, the events path_loose, path_strict and path_reactive change it.
    mind.climbs = static_cast<int>(word(instance, 4));
    // Word 1 makes her a recluse, with its own settings (zBlackWidow.dll 0x100016e0).
    const char* s = word(instance, 1) != 0 && dat.count("zBlackWidow (Recluse)") ? "zBlackWidow (Recluse)"
                                                                                 : "zBlackWidow (Industrial)";
    mind.section = s;
    enemy.health = number(dat, s, "Health");
    mind.gun.damage = number(dat, s, "Shot Damage");
    mind.gun.bullet(number(dat, s, "Shot Speed"));
    mind.shot = "w_ironroar_bullet";
    // The script asks for "BW Shot Delay ..." which the file lacks: its own values hold.
    mind.delay_min = 2, mind.delay_max = 6;
    mind.burst_delay_min = 0.25f, mind.burst_delay_max = 0.5f;
    mind.burst_min = count_of(number(dat, s, "Num Shots Min"));
    mind.burst_max = count_of(number(dat, s, "Num Shots Max"));
    mind.keep_far = field(instance, 6, 300);
    mind.keep_near = field(instance, 7, 100);
    mind.range = field(instance, 30, 300);
    mind.spread = field(instance, 31, 0);
    mind.rise = field(instance, 32, 0);
    mind.sight = 600;  // assumed, as for the jammer
    mind.speed = number(dat, s, "Pursuit Speed Min") / kStepsPerSecond;
    mind.corpse = true;
    mind.idle = "blackwidow_idle";
    mind.forward = "blackwidow_ag_crawl";
    mind.backward = "blackwidow_agr_crawl_back";
    mind.fire = "blackwidow_idle";
    mind.death = "blackwidow_death2";
    return {8, 9};
}

Battle::Words Battle::read_tank(const Dat& dat, const Instance& instance, Enemy& enemy, Mind& mind) {
    mind.section = "zTank";
    enemy.health = number(dat, "zTank", "Health");
    // The script reads Shot Speed and Shot Gravity too and does not use them: its beam hits at once.
    mind.gun = {number(dat, "zTank", "Shot Damage")};
    mind.tank = ZTank(field(instance, 18, 360), field(instance, 19, 360), field(instance, 20, 2800));
    mind.delay_min = number(dat, "zTank", "Shot Delay Min");
    mind.delay_max = number(dat, "zTank", "Shot Delay Max");
    mind.sight = field(instance, 21, 600);
    mind.keep_far = field(instance, 17, 200);
    mind.keep_near = 100;  // the file has no distance: assumed
    mind.speed = number(dat, "zTank", "Pursuit Speed Min") / kStepsPerSecond;
    mind.idle = mind.forward = mind.backward = mind.fire = mind.death = "idle";
    return {11, 22};
}

Battle::Words Battle::read_apc(const Dat& dat, const Instance& instance, Enemy& enemy, Mind& mind) {
    mind.section = "zAPC";
    enemy.health = number(dat, "zAPC", "Health");
    // It names no speed to its streaks (zAPC.dll 0x10002e60), they have their own. Words 11 and 12: how far beside the
    // player each of a volley goes, along the world's x and y.
    mind.gun.damage = kFireStreakDamage;
    mind.gun.bullet(number(dat, "zFirestreak", "startspeed"));
    mind.shot = "w_titan_firestreak";
    mind.delay_min = 1;
    mind.delay_max = 5;
    mind.volley = kVolley;
    mind.spread = field(instance, 11, 0);
    mind.rise = field(instance, 12, 0);
    mind.sight = field(instance, 10, 400);
    mind.keep_far = 200;
    mind.keep_near = 80;
    mind.speed = 2;
    mind.idle = mind.forward = mind.backward = mind.fire = mind.death = "hover";
    return {14, 0};
}

// zArbiter.dll (0x100012b0): word 0 the sort, 4 to 7 its distances, 8 the number that wakes it, 9 the one it sends
// when it dies, 19 how far it sees, 20 what it gives up.
Battle::Words Battle::read_arbiter(const Dat& dat, const Instance& instance, Enemy& enemy, Mind& mind) {
    const char* s = word(instance, 0) == 0 ? "zArbiter (Police)" : "zArbiter (Military)";
    mind.section = s;
    enemy.health = number(dat, s, "Health");
    enemy.armour = number(dat, s, "Shield Health");
    mind.gun.damage = number(dat, s, "Shot Damage");
    mind.gun.bullet(number(dat, s, "Shot Speed"));
    mind.gun.splash = mind.gun.damage;
    mind.gun.splash_radius = number(dat, s, "Shot Damage Radius");
    mind.shot = "w_arbiter_bullet";
    mind.delay_min = number(dat, s, "Shot Delay Min");
    mind.delay_max = number(dat, s, "Shot Delay Max");
    mind.burst_delay_min = number(dat, s, "Shot Delay2 Min");
    mind.burst_delay_max = number(dat, s, "Shot Delay2 Max");
    mind.burst_min = mind.burst_max = 3;
    mind.death_radius = number(dat, s, "Death Radius");
    mind.death_damage = number(dat, s, "Death Radius Damage");
    mind.sight = field(instance, 19, 400);
    // ponytail: which of the four distances is which is assumed; the original also strafes on paths of its own model
    // and dashes behind its shield, here it closes in fast from far and hits with the shield.
    mind.keep_far = field(instance, 6, 300);
    mind.keep_near = field(instance, 7, 100);
    mind.speed = number(dat, s, "Forward Max Speed");
    mind.dash = number(dat, s, "Charge Max Speed");
    mind.dash_from = number(dat, s, "Shield Charge Min Distance");
    mind.punch_range = enemy.radius + 20;
    mind.punch_damage = number(dat, s, "Shield Damage");
    mind.idle = "a_arbiter_idle";
    mind.forward = "a_arbiter_run";
    mind.backward = "a_arbiter_slideback";
    mind.fire = "a_arbiter_fireweap_idle";
    static const char* const kFalls[] = {"a_arbiter_death", "a_arbiter_death2", "a_arbiter_death3"};
    mind.death = kFalls[enemies_.size() % 3];
    return {8, 9};
}

Battle::Words Battle::read_titan(const Dat& dat, const Instance& instance, const FindModel& model, Enemy& enemy,
                                 Mind& mind) {
    mind.section = "zTitan (Police)";
    mind.titan = ZTitan(instance, dat, model ? model(instance.name) : nullptr);
    enemy.health = mind.titan.health;
    enemy.meter.on = mind.titan.bar_on;
    enemy.meter.off = mind.titan.bar_off;
    enemy.meter.width = mind.titan.bar_width;
    enemy.meter.texture = "i_hud_boss0";
    mind.shot = "w_titan_firestreak";
    mind.death_radius = mind.titan.death_radius;
    mind.death_damage = mind.titan.death_damage;
    mind.idle = "a_titan_idle";
    mind.forward = "a_titan_walkforward";
    mind.death = "a_titan_death";
    return {};
}

Battle::Words Battle::read_raider(const Dat& dat, const Instance& instance, const FindModel& model, Enemy& enemy,
                                  Mind& mind) {
    mind.raider = ZRaider(instance, dat, model ? model(instance.name) : nullptr);
    const ZRaider& raider = mind.raider;
    mind.section = word(instance, 0) == 0 ? "zRaider (Police)" : "zRaider (Military)";
    enemy.health = raider.health;
    enemy.away = true;
    mind.gun.damage = raider.damage;
    mind.gun.rocket(raider.start_speed, raider.max_speed, raider.climb_ticks);
    mind.gun.splash = raider.splash;
    mind.gun.splash_radius = raider.splash_radius;
    mind.shot = "w_shrieker_bullet";
    mind.flies = true;
    mind.idle = mind.forward = mind.backward = "a_raider_fly_forward";
    mind.death = "a_raider_death";
    return {};
}

// zSlave1.dll (0x100012b0): 40 words, see docs/exploration.md.
Battle::Words Battle::read_slave(const Dat& dat, const Instance& instance, Enemy& enemy, Mind& mind) {
    const char* s = "zSlave1";
    mind.section = s;
    ZSlave& slave = mind.slave;
    slave.second = word(instance, 0) != 0;
    enemy.health = number(dat, s, slave.second ? "Slave2 Health" : "Slave1 Health");
    const Words words = {word(instance, 1) != 0 ? 10u : 0u, 11};
    slave.guns[0] = static_cast<int>(std::min(word(instance, 2), 4u));
    slave.guns[1] = static_cast<int>(std::min(word(instance, 3), 4u));
    slave.rockets = static_cast<int>(word(instance, 4));
    slave.doom = word(instance, 39);
    for (size_t k = 1; k <= 6; ++k) slave.ranges[k] = field(instance, 31 + k, 1000);
    mind.sight = *std::max_element(std::begin(slave.ranges), std::end(slave.ranges));
    const bool moves = word(instance, 6) != 0;
    mind.keep_far = field(instance, 8, 150);
    mind.keep_near = field(instance, 9, 50);
    mind.dash_from = mind.keep_far;
    mind.speed = moves ? 0.383f * Player::kTicks : 0;
    mind.dash = moves ? 3.5f : 0;  // assumed: the chase follows a scent in the original
    mind.punch_range = number(dat, s, "Hand Attack Range");
    mind.punch_damage = number(dat, s, "Punch Damage");
    mind.death_radius = number(dat, s, "Death Radius");
    mind.death_damage = number(dat, s, "Death Radius Damage");
    mind.corpse = true;
    mind.idle = slave.second ? "slave2_idle01" : "slave1_idle01";
    mind.forward = slave.second ? "slave2_walk" : "slave1_walk";
    mind.backward = slave.second ? "slave2_walk_backwards" : "slave1_walk_backwards";
    mind.run = slave.second ? "slave2_run" : "slave1_run";
    mind.death = slave.second ? "slave2_death" : "slave1_death";
    return words;
}

// zBloodKnight.dll (0x100012b0): word 0 nothing for one that hides until the number in word 5 comes, word 1 how it
// takes its path (1 loose), words 2 to 4 whether, from how far on and up to where it runs after the player, word 6 the
// number it sends when it dies. It never fires: it jumps on the mech.
Battle::Words Battle::read_blood_knight(const Dat& dat, const Instance& instance, Enemy& enemy, Mind& mind) {
    const char* s = "zBloodKnight";
    mind.section = s;
    enemy.health = number(dat, s, "Health");
    const Words words = {word(instance, 0) == 0 ? 5u : 0u, 6};
    enemy.away = word(instance, 0) == 0;
    mind.parasite.loose = word(instance, 1) == 1;
    if (word(instance, 2) != 0) mind.keep_far = field(instance, 3, 100);
    mind.keep_near = field(instance, 4, 100);
    mind.speed = between(number(dat, s, "Pursuit Speed Min"), number(dat, s, "Pursuit Speed Max")) / kStepsPerSecond;
    mind.ghost.rest_min = number(dat, s, "Jump Delay Min") * Player::kTicks * kStepsPerSecond;
    mind.ghost.rest_max = number(dat, s, "Jump Delay Max") * Player::kTicks * kStepsPerSecond;
    mind.ghost.attach = number(dat, s, "Weld Timeout") * Player::kTicks * kStepsPerSecond;
    mind.ghost.rest = between(mind.ghost.rest_min, mind.ghost.rest_max);
    mind.idle = "a_bloodknight_idle";
    mind.forward = mind.backward = "a_bloodknight_run_forward";
    mind.death = "a_bloodknight_idle";  // it goes to pieces at once
    return words;
}

// zUmberKnight.dll (0x100012b0): 32 words, see docs/exploration.md.
Battle::Words Battle::read_umber_knight(const Dat& dat, const Instance& instance, Enemy& enemy, Mind& mind) {
    const char* s = word(instance, 0) == 0 ? "zUmberKnight (Military)" : "zUmberKnight (Sovkhan)";
    mind.section = s;
    enemy.health = number(dat, s, "Health");
    mind.gun.damage = number(dat, s, "Shot Damage");
    mind.gun.bullet(number(dat, s, "Shot Speed"));
    mind.gun.gravity = number(dat, s, "Shot Gravity") * Player::kTicks;
    mind.gun.splash = 10.5f, mind.gun.splash_radius = 50;  // the script's own
    mind.shot = "w_siegecannon_bullet";
    mind.delay_min = number(dat, s, "Shot Delay Min");
    mind.delay_max = number(dat, s, "Shot Delay Max");
    const uint32_t way = word(instance, 20);  // 1, 2 and 4: it waits and then follows its path
    const Words words = {way == 1 || way == 2 || way == 4 ? 18u : 0u, 19};
    mind.range = mind.sight = field(instance, 12, 1000);
    mind.spread = field(instance, 13, 10);
    mind.rise = field(instance, 14, 10);
    if (word(instance, 15) != 0) mind.knight.chase = field(instance, 16, 200);
    mind.knight.turn = number(dat, s, "Turn Rate") * Player::kTicks;
    mind.speed = 3;  // assumed, as a piranha's
    mind.corpse = true;
    mind.idle = "a_umber_idle";
    mind.forward = mind.backward = "a_umber_run";
    mind.fire = "a_umber_fireweap";
    mind.death = "a_umber_death";
    return words;
}

Battle::Words Battle::read_shiva(const Dat& dat, const Instance& instance, const FindModel& model, Enemy& enemy,
                                 Mind& mind) {
    mind.shiva = ZShiva(instance, dat, model ? model(instance.name) : nullptr);
    const ZShiva& shiva = mind.shiva;
    mind.section = word(instance, 0) == 0 ? "zShiva (Military)" : "zShiva (Sovkhan)";
    enemy.health = shiva.health;
    enemy.away = true;
    enemy.meter.on = shiva.bar_on;
    enemy.meter.off = shiva.bar_off;
    enemy.meter.width = shiva.bar_width;
    enemy.meter.texture = "i_hud_shiva";
    mind.gun.damage = shiva.bolt_damage;
    mind.gun.plasma(shiva.bolt_start, shiva.bolt_max, kPlasmaClimb);
    mind.gun.splash = shiva.bolt_splash;
    mind.gun.splash_radius = shiva.bolt_radius;
    mind.other.damage = shiva.rocket_damage;
    mind.other.bullet(shiva.rocket_speed);
    mind.other.splash = shiva.rocket_splash;
    mind.other.splash_radius = shiva.rocket_radius;
    mind.tank = ZTank(shiva.most, shiva.gain, shiva.brake);
    mind.death_radius = shiva.death_radius;
    mind.death_damage = shiva.death_damage;
    mind.idle = "a_shiva_idle";
    mind.forward = "a_shiva_walk";
    mind.death = "a_shiva_death01";
    return {};
}

Battle::Words Battle::read_embryo(const Instance& instance, Enemy& enemy, Mind& mind) {
    mind.embryo = ZEmbryo(instance);
    enemy.health = mind.embryo.health;
    enemy.friendly = true;
    enemy.away = true;
    mind.flies = true;  // its path holds it, no floor
    mind.corpse = true;
    return {};
}

// It lobs bursts of bullets and one hit breaks it.
Battle::Words Battle::read_flak(const Dat& dat, const Instance& instance, Enemy& enemy, Mind& mind) {
    mind.section = "zTurret";
    enemy.health = number(dat, "zTurret", "Flak Turret Health");
    mind.gun.damage = number(dat, "zTurret", "Flak Shot Damage");
    mind.gun.bullet(number(dat, "zTurret", "Flak Shot Speed"));
    mind.gun.gravity = number(dat, "zTurret", "Flak Shot Gravity") * Player::kTicks;  // a tick, as the speed
    mind.shot = "e_spark_a";
    mind.delay_min = mind.delay_max = number(dat, "zTurret", "Flak Shot Delay");
    mind.burst_delay_min = mind.burst_delay_max = number(dat, "zTurret", "Flak Shot Delay2");
    mind.burst = mind.burst_min = mind.burst_max = count_of(number(dat, "zTurret", "Flak Num Shots"));
    mind.tank = ZTank(field(instance, 1, 360), field(instance, 2, 120), field(instance, 3, 360));
    mind.sight = field(instance, 4, 550);
    mind.range = field(instance, 5, 500);
    mind.up = true;
    mind.idle = mind.forward = mind.backward = mind.fire = mind.death = kFlakIdle;
    return {};
}

// The plasma turrets of the Nemesis: one that is part of another thing does not occur yet.
Battle::Words Battle::read_plasma_turret(const Dat& dat, const Instance& instance, Enemy& enemy, Mind& mind) {
    mind.section = "zTurret";
    enemy.health = number(dat, "zTurret", "Plasma Turret Health");
    mind.gun.damage = number(dat, "zTurret", "Plasma Shot Damage");
    mind.gun.plasma(kTurretStart, kTurretTop, kPlasmaClimb);
    mind.gun.splash = number(dat, "zTurret", "Plasma Splatter Damage");
    mind.gun.splash_radius = number(dat, "zTurret", "Plasma Splatter Radius");
    mind.shot = "w_plasma200_bullet";
    mind.delay_min = mind.delay_max = number(dat, "zTurret", "Plasma Shot Delay");
    mind.burst_delay_min = mind.burst_delay_max = number(dat, "zTurret", "Plasma Shot Delay2");
    mind.burst_min = mind.burst_max = count_of(number(dat, "zTurret", "Plasma Num Shots"));
    mind.tank = ZTank(field(instance, 1, 360), field(instance, 2, 120), field(instance, 3, 360));
    mind.sight = field(instance, 4, 550);
    mind.range = word(instance, 17) ? 0 : field(instance, 5, 500);
    mind.toggles = word(instance, 15);
    mind.up = word(instance, 14) == 0;
    enemy.shielded = !mind.up;
    mind.idle = mind.forward = mind.backward = mind.fire = mind.up ? kTurretUp : kTurretDown;
    mind.death = "a_plasmaturret_dead";
    mind.corpse = true;
    mind.loop = false;
    return {};
}

Battle::Words Battle::read_hyena(const Dat& dat, const Instance& instance, Enemy& enemy, Mind& mind) {
    mind.section = "zHyena";
    mind.hyena = ZHyena(instance);
    enemy.health = ZHyena::kHealth;
    enemy.away = true;
    mind.gun.damage = kFireStreakDamage;
    mind.gun.bullet(number(dat, "zFirestreak", "startspeed"));
    mind.shot = "w_firestreak_bullet";
    mind.delay_min = number(dat, "zHyena", "Shot Delay Min");
    mind.delay_max = number(dat, "zHyena", "Shot Delay Max");
    mind.burst_max = count_of(number(dat, "zHyena", "Num Fire Streaks"));
    if (mind.hyena.arms == ZHyena::Weapon::Torpedo) {
        mind.gun = {};
        mind.gun.damage = ZHyena::kTorpedoDamage;
        mind.gun.speed = ZHyena::kTorpedoSpeed;
        mind.gun.gravity = ZHyena::kTorpedoFall;
        mind.gun.splash = ZHyena::kTorpedoSplash;
        mind.gun.splash_radius = ZHyena::kTorpedoSplashRadius;
        mind.shot = "w_torpedo_bullet";
    } else if (mind.hyena.arms == ZHyena::Weapon::Bombs) {
        mind.gun.damage = number(dat, "zHyena", "Bomb Damage");
        mind.gun.bullet(number(dat, "zHyena", "Bomb Speed"));
        mind.gun.gravity = number(dat, "zHyena", "Bomb Gravity") * Player::kTicks;  // a tick, as the speed
        mind.shot = "w_hyena_bomb_bullet";
    }
    mind.sight = mind.hyena.range;
    mind.besieges = mind.hyena.group;
    mind.flies = true;
    mind.idle = mind.forward = mind.backward = mind.fire = mind.death = "idle";
    return {17, 0};
}

Battle::Words Battle::read_firefly(const Dat& dat, const Instance& instance, Enemy& enemy, Mind& mind) {
    mind.section = "zFireFly";
    enemy.health = number(dat, "zFireFly", "Health");
    // The script reads Shot Speed and does not hand it over (zFireFly.dll 0x10003560): its streaks have their own.
    mind.gun.damage = kFireStreakDamage;
    mind.gun.bullet(number(dat, "zFirestreak", "startspeed"));
    mind.shot = "w_firestreak_bullet";
    mind.delay_min = number(dat, "zFireFly", "Shot Delay Min");
    mind.delay_max = number(dat, "zFireFly", "Shot Delay Max");
    mind.burst_delay_min = number(dat, "zFireFly", "Shot Delay2 Min");
    mind.burst_delay_max = number(dat, "zFireFly", "Shot Delay2 Max");
    mind.burst_min = count_of(number(dat, "zFireFly", "Num Shots Min"));
    mind.burst_max = count_of(number(dat, "zFireFly", "Num Shots Max"));
    mind.death_radius = number(dat, "zFireFly", "Death Radius");
    mind.death_damage = number(dat, "zFireFly", "Death Radius Damage");
    mind.sight = field(instance, 2, 300);
    mind.keep_far = 150;
    mind.keep_near = field(instance, 3, 100);
    mind.speed = number(dat, "zFireFly", "Pursuit Speed Min") / kStepsPerSecond;
    mind.flies = true;
    mind.idle = mind.forward = mind.backward = mind.fire = mind.death = "firefly_idle";
    return {4, 5};
}

// zWolfSpider.dll (0x100012b0): word 0 the sort, 4 and 5 the distances it keeps, 6 the number that wakes it, 7 the one
// it sends at its death, 16 how near the player has to be for it to let out ghost spiders. It has no weapon of its own.
Battle::Words Battle::read_wolf_spider(const Dat& dat, const Instance& instance, Enemy& enemy, Mind& mind) {
    const char* s = word(instance, 0) ? "zWolfSpider (Sovkhan)" : "zWolfSpider (Industrial)";
    mind.section = s;
    enemy.health = number(dat, s, "Health");
    // Its table's speeds times 0.012255 a tick.
    mind.speed = (number(dat, s, "Run Speed Min") + number(dat, s, "Run Speed Max")) / 2 * 1.4706f / kStepsPerSecond;
    mind.delay_min = number(dat, s, "Shot Delay Min");
    mind.delay_max = number(dat, s, "Shot Delay Max");
    mind.burst_max = count_of(number(dat, s, "Max Ghosts Spiders"));
    mind.range = field(instance, 16, 300);
    mind.sight = 600;
    mind.keep_far = field(instance, 4, 300);
    mind.keep_near = field(instance, 5, 100);
    mind.corpse = true;
    mind.idle = mind.fire = "a_wolfspider_idle";
    mind.forward = "a_wolfspider_walk_forward";
    mind.backward = "a_wolfspider_walk_background";  // sic
    mind.death = "a_wolfspider_death1";
    return {6, 7};
}

}  // namespace sz
