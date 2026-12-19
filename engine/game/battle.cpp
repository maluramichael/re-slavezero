#include "game/battle.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <stdexcept>

#include "assets/zip.h"
#include "game/wcamera.h"
#include "game/zanimplayer.h"
#include "game/zbuilding.h"
#include "game/ztraffic.h"
#include "game/zwalker.h"

namespace sz {
namespace {

constexpr float kRadians = 3.14159265f / 180;
constexpr int kStepsPerSecond = 30;
constexpr float kPlayerRadius = 16, kPlayerHeight = 70, kMuzzle = 45;
constexpr float kEnemyTurn = 6;  // degrees a step
constexpr float kEnemyStepUp = 25, kEnemyDrop = 40;
constexpr float kReach = 2000;  // as far as the player aims
constexpr int kShotLife = 150;  // steps
constexpr int kStayDead = 90;   // steps until fire leaves the death screen (Stay Dead Time=3)
constexpr int kMessage = 90;    // steps a message stays
constexpr int kCorpse = 90;     // steps a destroyed vehicle or flyer stays
// The titan: how fast it walks and turns (both assumed), how far it sees, and how fast its rail flies, which in the
// original is there at once.
constexpr float kTitanSpeed = 2, kTitanTurn = 3, kTitanSight = 1000, kRailSpeed = 150;
// The titan's streaks rise this high (zTitanCluster Height in SlaveZero.dat) and fall this fast (assumed).
constexpr float kStreakFall = 0.5f;
// zAPC: five commandos a deploy_troops, 30 units out within 45 degrees of its front; the doors stay open 360 ticks.
constexpr int kSquad = 5;
constexpr float kSquadAway = 30, kSquadSpread = 45, kDoorsOpen = 360;
constexpr const char* kNextPath = "path_next_";

Vec3 minus(const Vec3& a, const Vec3& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
Vec3 plus(const Vec3& a, const Vec3& b, float t = 1) {
    return {a.x + b.x * t, a.y + b.y * t, a.z + b.z * t};
}
float dot(const Vec3& a, const Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
float length(const Vec3& a) {
    return std::sqrt(dot(a, a));
}
float flat(const Vec3& a, const Vec3& b) {
    return std::hypot(a.x - b.x, a.y - b.y);
}
// Degrees from -180 to 180.
float turn_of(float degrees) {
    return std::remainder(degrees, 360.0f);
}

// The values come from the player's own SlaveZero.dat: there is nothing to put in their place.
float number(const Dat& dat, const char* section, const char* key) {
    const auto found = dat.find(section);
    if (found != dat.end()) {
        const auto value = found->second.find(key);
        if (value != found->second.end()) return static_cast<float>(std::atof(value->second.c_str()));
    }
    throw std::runtime_error(std::string("SlaveZero.dat misses [") + section + "] " + key);
}

// Word `index` of an object's values, as a float or a whole number.
float field(const Instance& instance, size_t index, float fallback) {
    float value = 0;
    if ((index + 1) * 4 > instance.properties.size()) return fallback;
    std::memcpy(&value, instance.properties.data() + index * 4, 4);
    return value > 0 && value < 1e5f ? value : fallback;
}
// The zpath object an object names; nullptr: it names none.
const Instance* path_of(const Instance& instance, const std::function<const Instance*(const std::string&)>& find) {
    const std::vector<uint8_t>& p = instance.properties;
    for (size_t at = 0; at + 4 <= p.size(); at += 4) {
        std::string name;
        for (size_t i = at; i < p.size() && std::isprint(p[i]); ++i) name += static_cast<char>(std::tolower(p[i]));
        if (name.size() < 4) continue;
        const Instance* found = find(name);
        if (found && found->script == "zpath") return found;
    }
    return nullptr;
}

// The length of an animation in ticks, the longest of all parts that have it.
float length_of(const Model& model, const char* animation) {
    const auto found = model.tracks.find(animation);
    float out = found == model.tracks.end() ? 0 : found->second.length;
    for (const Model& child : model.children) out = std::max(out, length_of(child, animation));
    return out;
}

bool is_enemy(const std::string& script) {
    return script == "zpiranha" || script == "zsentinel1" || script == "ztank" || script == "zapc" ||
           script == "zfirefly" || script == "zhyena" || script == "ztitan";
}

bool is_pickup(const std::string& script) {
    return script == "zpickup" || script == "zironroar" || script == "zplasma200" || script == "zstonedog";
}

// How far along from -> to the standing cylinder of `radius` and `height` with its middle at `middle` is met, 0 to 1;
// more than 1: not at all.
float meets(const Vec3& from, const Vec3& to, const Vec3& middle, float radius, float height) {
    const Vec3 along = minus(to, from);
    const float square = along.x * along.x + along.y * along.y;
    float t = square > 0 ? ((middle.x - from.x) * along.x + (middle.y - from.y) * along.y) / square : 0;
    t = std::max(0.0f, std::min(1.0f, t));
    const Vec3 at = plus(from, along, t);
    return flat(at, middle) <= radius && std::fabs(at.z - middle.z) <= height / 2 ? t : 2.0f;
}

}  // namespace

Dat battle_tables(const std::string& game) {
    ZipArchive tables(game + "/Data/dat.zip");
    Dat dat = read_dat(tables.read("SlaveZero.dat"));
    const Dat destructibles = read_dat(tables.read("szDestructible.dat"));
    dat.insert(destructibles.begin(), destructibles.end());
    return dat;
}

bool battle_moves(const Instance& instance) {
    const std::string& s = instance.script;
    // Triggers are never drawn: their script hides them. Of the animation players only the unseen ones are walls that
    // go away, the others stay part of the picture.
    return is_enemy(s) || is_pickup(s) || s == "zdestructible" || s == "ztrigger" || s == "zdoor" || s == "zbuilding" ||
           s == "zwalker" || s == "ztraffic" || (s == "zanimplayer" && (instance.flags & kInstanceHidden) != 0);
}

const std::vector<std::string>& Battle::shot_models() {
    static const std::vector<std::string> kModels = {"w_avenger_bullet01", "w_ironroar_bullet",   "w_plasma200_bullet",
                                                     "w_shrieker_bullet",  "w_dmat_bullet",       "w_stonedog_bullet",
                                                     "w_m99_bullet",       "w_firestreak_bullet", "w_titan_firestreak"};
    return kModels;
}

Battle::Battle(const Dat& dat, const std::vector<Instance>& moving, const std::function<Box(const std::string&)>& box,
               const std::function<const Instance*(const std::string&)>& find, const std::vector<Instance>& placed,
               const std::function<const Model*(const std::string&)>& model) {
    if (model) messages_ = Messages(placed, model);
    for (const Instance& instance : placed)
        // A second object of the script lies in every level and waits for no number.
        if (instance.script == "zlevel" && zlevel(instance).ends != 0) level_ = zlevel(instance);
    if (level_.starts) messages_.send(level_.starts);
    // Speeds in the file are units a step of the original's thirty a second.
    avenger_ = {number(dat, "zAvenger", "BulletDamage"), number(dat, "zAvenger", "BulletSpeed")};
    avenger_.delay = number(dat, "zAvenger", "FireDelayS");
    iron_roar_ = {number(dat, "zIronRoar", "BulletDamage"), number(dat, "zIronRoar", "BulletSpeed")};
    iron_roar_.delay = number(dat, "zIronRoar", "FireDelay");
    plasma_ = {number(dat, "zPlasma200", "ShotDamage"), number(dat, "zPlasma200", "ShotStartSpeed")};
    plasma_.delay = number(dat, "zPlasma200", "FireDelay");
    plasma_.top_speed = number(dat, "zPlasma200", "ShotMaxSpeed");
    plasma_.acceleration = 0.2f;
    shrieker_ = {number(dat, "zShrieker", "MissileDamage"), number(dat, "zShrieker", "MissileSpeed")};
    shrieker_.delay = number(dat, "zShrieker", "FireDelay");
    shrieker_.splash = number(dat, "zShrieker", "MissileSplatterDamage");
    shrieker_.splash_radius = number(dat, "zShrieker", "MissileSplatterRadius");

    // Only a level that has the gun needs its values.
    for (const Instance& instance : moving) {
        if (instance.script != "zstonedog") continue;
        stone_dog_ = {number(dat, "zStoneDog", "MissileDamageDumb"), number(dat, "zStoneDog", "missilespeed")};
        stone_dog_.delay = number(dat, "zStoneDog", "FireDelay");
        stone_dog_.splash = number(dat, "zStoneDog", "MissileSplatterDamage");
        stone_dog_.splash_radius = number(dat, "zStoneDog", "MissileSplatterRadius");
        break;
    }

    punch_damage_ = number(dat, "zPlayer", "Punch Hand Damage");
    punch_range_ = number(dat, "zPlayer", "Punch Hand Range");
    stomp_damage_ = number(dat, "zPlayer", "Stomp Damage");
    stomp_radius_ = number(dat, "zPlayer", "Stomp Radius");
    const char* kMax[kAmmoKinds] = {"Max Slug Ammo", "Max Energy Ammo", "Max Missile Ammo"};
    const char* kPickup[kAmmoKinds] = {"Num Slug Pickup", "Num Energy Pickup", "Num Missile Pickup"};
    for (int i = 0; i < kAmmoKinds; ++i) {
        arms_.ammo_max[i] = static_cast<int>(number(dat, "zPlayer", kMax[i]));
        ammo_pickup_[i] = static_cast<int>(number(dat, "zPlayer", kPickup[i]));
    }

    for (size_t i = 0; i < moving.size(); ++i) {
        const Instance& instance = moving[i];
        if (instance.script == "zdoor") {
            doors_.push_back({i, ZDoor(instance, model ? model(instance.name) : nullptr), {}, -1});
            continue;
        }
        if (instance.script == "zdestructible" || instance.script == "zbuilding" || instance.script == "zanimplayer") {
            Prop prop;
            prop.moving = i;
            if (instance.script == "zdestructible") {
                prop.health = static_cast<float>(word(instance, 0));
                prop.shootable = word(instance, 1) != 0;
                prop.sends = word(instance, 2);
                prop.falls_to = word(instance, 3);
                prop.meter = health_meter(instance, dat);
            } else if (instance.script == "zbuilding") {
                const ZBuilding building(instance);
                prop.health = building.health;
                prop.sends = building.sends;
                prop.falls_to = building.falls_to;
                prop.building = true;
            } else {
                prop.shootable = false;
                prop.falls_to = ZAnimPlayer(instance).hears;
            }
            prop.health = std::max(prop.health, 1.0f);
            prop.full = prop.health;
            props_.push_back(prop);
            continue;
        }
        const Matrix& m = instance.matrix;
        const Vec3 position = {m.m[12], m.m[13], m.m[14]};
        const float yaw = std::atan2(m.m[1], m.m[0]) / kRadians;
        if (instance.script == "zwalker" || instance.script == "ztraffic") {
            Mover mover;
            mover.model = instance.name;
            mover.walker = instance.script == "zwalker";
            mover.position = position;
            mover.yaw = yaw;
            ZPath route;
            const Instance* path = path_of(instance, find);
            const Model* way = path && model ? model(path->name) : nullptr;
            if (way) route = ZPath(*path, *way);
            if (route) mover.position = route.at(0);
            movers_.push_back(mover);
            routes_.push_back(route);
            continue;
        }
        if (is_pickup(instance.script)) pickups_.push_back({instance.name, position, yaw, false});
        if (!is_enemy(instance.script)) continue;
        Enemy enemy;
        enemy.model = instance.name;
        enemy.name = instance.object;
        enemy.script = instance.script;
        enemy.position = position;
        enemy.yaw = yaw;
        const Box size = box(instance.name);
        enemy.radius = std::max(std::max(size.high.x - size.low.x, size.high.y - size.low.y) / 2, 8.0f);
        enemy.height = std::max(size.high.z - size.low.z, 16.0f);

        Mind mind;
        const auto read = [&](const char* section, const char* key) { return number(dat, section, key); };
        // The words of each script that hold the number it waits for and the one it sends when it dies.
        size_t wakes = 0, dies = 0;
        if (instance.script == "zpiranha") {
            wakes = 14, dies = 15;
            // The second value picks the sort, as the script does.
            const uint32_t sort = word(instance, 1);
            const char* s = sort == 0   ? "zPiranha (Industrial)"
                            : sort == 1 ? "zPiranha (Police)"
                                        : "zPiranha (Military)";
            enemy.health = read(s, "Health");
            mind.gun = {read(s, "Shot Damage"), read(s, "Shot Speed")};
            mind.shot = "w_dmat_bullet";
            mind.delay_min = read(s, "Shot Delay Min");
            mind.delay_max = read(s, "Shot Delay Max");
            mind.death_radius = read(s, "Death Radius");
            mind.death_damage = read(s, "Death Radius Damage");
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
        } else if (instance.script == "zsentinel1") {
            wakes = 23, dies = 24;
            const char* s = "zSentinel1 (Industrial)";
            enemy.health = read(s, "Health");
            mind.gun = {read(s, "Missile Damage"), read(s, "Missile Start Speed")};
            mind.gun.splash = read(s, "Missile Splatter Damage");
            mind.gun.splash_radius = read(s, "Missile Splatter Radius");
            mind.gun.top_speed = read(s, "Missile Max Speed");
            mind.gun.acceleration = read(s, "Missile Acceleration");
            mind.shot = "w_stonedog_bullet";
            mind.delay_min = read(s, "Shot Delay2 Min");
            mind.delay_max = read(s, "Shot Delay2 Max");
            mind.burst_delay_min = std::max(read(s, "Shot Delay Min"), 0.3f);
            mind.burst_delay_max = read(s, "Shot Delay Max");
            mind.burst_min = static_cast<int>(read(s, "Num Shots Min"));
            mind.burst_max = static_cast<int>(read(s, "Num Shots Max"));
            mind.death_radius = read(s, "Death Radius");
            mind.death_damage = read(s, "Death Radius Damage");
            mind.punch_range = read(s, "Hand Attack Range");
            mind.punch_damage = read(s, "Punch Damage");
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
        } else if (instance.script == "ztank") {
            wakes = 11, dies = 22;
            enemy.health = read("zTank", "Health");
            mind.gun = {read("zTank", "Shot Damage"), read("zTank", "Shot Speed")};
            mind.gun.gravity = read("zTank", "Shot Gravity");
            mind.shot = "w_m99_bullet";
            mind.delay_min = read("zTank", "Shot Delay Min");
            mind.delay_max = read("zTank", "Shot Delay Max");
            mind.sight = field(instance, 21, 600);
            mind.keep_far = field(instance, 17, 200);
            mind.keep_near = 100;  // the file has no distance: assumed
            mind.speed = read("zTank", "Pursuit Speed Min") / kStepsPerSecond;
            mind.idle = mind.forward = mind.backward = mind.fire = mind.death = "idle";
        } else if (instance.script == "zapc") {
            wakes = 14;
            enemy.health = read("zAPC", "Health");
            // The file has no delay and no speed for its gun: assumed.
            mind.gun = {read("zAPC", "Shot Damage"), 6};
            mind.shot = "w_dmat_bullet";
            mind.delay_min = 0.5f;
            mind.delay_max = 1.5f;
            mind.sight = field(instance, 10, 400);
            mind.keep_far = 200;
            mind.keep_near = 80;
            mind.speed = 2;
            mind.idle = mind.forward = mind.backward = mind.fire = mind.death = "hover";
        } else if (instance.script == "ztitan") {
            mind.titan = ZTitan(instance, dat, model ? model(instance.name) : nullptr);
            enemy.health = mind.titan.health;
            enemy.meter.on = mind.titan.bar_on;
            enemy.meter.off = mind.titan.bar_off;
            enemy.meter.texture = "i_hud_boss0";
            mind.shot = "w_titan_firestreak";
            mind.death_radius = mind.titan.death_radius;
            mind.death_damage = mind.titan.death_damage;
            mind.idle = "a_titan_idle";
            mind.forward = "a_titan_walkforward";
            mind.death = "a_titan_death";
        } else if (instance.script == "zhyena") {
            wakes = 17;
            mind.hyena = ZHyena(instance);
            enemy.health = ZHyena::kHealth;
            enemy.away = true;
            // A streak's speed is units a tick.
            mind.gun = {ZHyena::kStreakDamage, read("zFirestreak", "startspeed") * 4};
            mind.shot = "w_firestreak_bullet";
            mind.delay_min = read("zHyena", "Shot Delay Min");
            mind.delay_max = read("zHyena", "Shot Delay Max");
            mind.burst_max = static_cast<int>(read("zHyena", "Num Fire Streaks"));
            mind.sight = mind.hyena.range;
            mind.flies = true;
            mind.idle = mind.forward = mind.backward = mind.fire = mind.death = "idle";
        } else {
            wakes = 4, dies = 5;
            enemy.health = read("zFireFly", "Health");
            mind.gun = {read("zFireFly", "Shot Damage"), read("zFireFly", "Shot Speed")};
            mind.shot = "w_dmat_bullet";
            mind.delay_min = read("zFireFly", "Shot Delay Min");
            mind.delay_max = read("zFireFly", "Shot Delay Max");
            mind.burst_delay_min = read("zFireFly", "Shot Delay2 Min");
            mind.burst_delay_max = read("zFireFly", "Shot Delay2 Max");
            mind.burst_min = static_cast<int>(read("zFireFly", "Num Shots Min"));
            mind.burst_max = static_cast<int>(read("zFireFly", "Num Shots Max"));
            mind.death_radius = read("zFireFly", "Death Radius");
            mind.death_damage = read("zFireFly", "Death Radius Damage");
            mind.sight = field(instance, 2, 300);
            mind.keep_far = 150;
            mind.keep_near = field(instance, 3, 100);
            mind.speed = read("zFireFly", "Pursuit Speed Min") / kStepsPerSecond;
            mind.flies = true;
            mind.idle = mind.forward = mind.backward = mind.fire = mind.death = "firefly_idle";
        }
        const bool boss = instance.script == "ztitan";
        enemy.waits = boss ? mind.titan.wakes : word(instance, wakes);
        mind.last_words = boss ? mind.titan.dies : dies ? word(instance, dies) : 0;
        enemy.full = enemy.health;
        const Instance* path = path_of(instance, find);
        const Model* route = path && model ? model(path->name) : nullptr;
        if (route) mind.path = ZPath(*path, *route);
        // Who has a path waits at its start; where the level file puts them is outside the level.
        if (mind.path) enemy.position = mind.path.at(0);
        mind.animation = mind.idle;
        enemies_.push_back(enemy);
        minds_.push_back(mind);
    }
    for (size_t i = 0; i < movers_.size(); ++i) {
        size_t before = 0, all = 0;
        for (size_t j = 0; j < movers_.size(); ++j) {
            if (length(minus(routes_[j] ? routes_[j].at(0) : Vec3{}, routes_[i] ? routes_[i].at(0) : Vec3{})) > 1)
                continue;
            before += j < i;
            ++all;
        }
        movers_[i].number = before;
        movers_[i].of_path = std::max<size_t>(all, 1);
    }

    // The paths the first ones lead on to, and who sits in the APCs that deploy troops on the way.
    const size_t placed_enemies = enemies_.size();
    for (size_t i = 0; i < placed_enemies; ++i) {
        std::vector<std::string> events;
        std::vector<std::string> seen;
        if (minds_[i].path) minds_[i].path.events(0, 1e9f, events);
        for (size_t e = 0; e < events.size(); ++e) {
            if (events[e].rfind(kNextPath, 0) != 0) continue;
            const std::string name = lower(events[e].substr(std::strlen(kNextPath)));
            if (std::find(seen.begin(), seen.end(), name) != seen.end()) continue;
            seen.push_back(name);
            const Instance* path = find(name);
            const Model* route = path && model ? model(path->name) : nullptr;
            if (!route) continue;
            const ZPath next(*path, *route);
            if (!next) continue;
            chained_[name] = next;
            next.events(0, 1e9f, events);
        }
        if (enemies_[i].script != "zapc") continue;
        const auto deploys = std::count(events.begin(), events.end(), "deploy_troops");
        const Model* apc = model ? model(enemies_[i].model) : nullptr;
        if (apc) {
            minds_[i].opens = length_of(*apc, "open");
            minds_[i].closes = length_of(*apc, "close");
        }
        for (long long n = 0; n < deploys * kSquad; ++n) {
            Enemy enemy;
            enemy.model = "a_commando";
            enemy.name = enemies_[i].name + "_commando" + std::to_string(n);
            enemy.script = "zcommando";
            const Box size = box(enemy.model);
            enemy.radius = std::max(std::max(size.high.x - size.low.x, size.high.y - size.low.y) / 2, 4.0f);
            enemy.height = std::max(size.high.z - size.low.z, 16.0f);
            enemy.health = enemy.full = 0.1f;  // the script has none: the first hit fells them
            enemy.away = true;
            Mind mind;
            mind.gun = {number(dat, "zCommando", "Shot Damage"), number(dat, "zCommando", "Shot Speed")};
            mind.shot = "w_dmat_bullet";
            // Bursts of 3 to 9 shots, 30 ticks apart, then 120 to 600 ticks of rest.
            mind.delay_min = 1;
            mind.delay_max = 5;
            mind.burst_delay_min = mind.burst_delay_max = 0.25f;
            mind.burst_min = 3;
            mind.burst_max = 9;
            mind.keep_far = 150;
            mind.keep_near = 75;
            mind.sight = 600;   // the script looks for the player as far as the walls let it: assumed
            mind.speed = 1.5f;  // assumed
            mind.idle = "commando_idle";
            mind.forward = mind.backward = "commando_walk";
            mind.fire = "commando_shooting";
            mind.death = "commando_fallback";
            mind.animation = mind.idle;
            minds_[i].inside.push_back(enemies_.size());
            enemies_.push_back(enemy);
            minds_.push_back(mind);
        }
    }
}

// The same numbers in every run: a fight can be repeated.
float Battle::between(float low, float high) {
    random_ = random_ * 1664525u + 1013904223u;
    return low + (high - low) * static_cast<float>(random_ >> 16) / 65535.0f;
}

size_t Battle::alive() const {
    // A hyena that flew off is no longer to be fought, one that has not come yet is.
    return static_cast<size_t>(std::count_if(enemies_.begin(), enemies_.end(),
                                             [](const Enemy& e) { return e.dead < 0 && !(e.away && !e.waits); }));
}

Aim Battle::aim(const World& world, const Player& player) const {
    const Camera camera = player_camera(world, player, player.position());
    const Vec3 from = camera.position, end = plus(from, camera.forward, kReach);
    float nearest = world.ray(from, end) * kReach;
    Aim aim;
    for (size_t i = 0; i < enemies_.size(); ++i) {
        const Enemy& enemy = enemies_[i];
        if (!enemy.there()) continue;
        const Vec3 to = minus(enemy.middle(), from);
        const float along = dot(to, camera.forward);
        if (along < 0 || along > nearest) continue;
        if (length(plus(to, camera.forward, -along)) > std::max(enemy.radius, enemy.height / 2) + 4) continue;
        nearest = along;
        aim.enemy = static_cast<int>(i);
    }
    aim.point =
        aim.enemy >= 0 ? enemies_[static_cast<size_t>(aim.enemy)].middle() : plus(from, camera.forward, nearest);
    return aim;
}

void Battle::shoot(const std::string& model, const Vec3& from, const Vec3& to, const Gun& gun, bool mine) {
    const Vec3 way = minus(to, from);
    const float distance = std::max(length(way), 1.0f);
    Shot shot;
    shot.model = model;
    shot.position = from;
    shot.speed = gun.speed;
    shot.top_speed = gun.top_speed;
    shot.acceleration = gun.acceleration;
    shot.gravity = gun.gravity;
    shot.velocity = {way.x / distance * gun.speed, way.y / distance * gun.speed, way.z / distance * gun.speed};
    // A lobbed shell starts upwards by what it will fall on the way.
    if (gun.gravity < 0) shot.velocity.z -= gun.gravity * distance / gun.speed / 2;
    shot.damage = gun.damage;
    shot.splash = gun.splash;
    shot.splash_radius = gun.splash_radius;
    shot.mine = mine;
    shots_.push_back(shot);
}

void Battle::damage(size_t index, float amount, const Player& player) {
    Enemy& enemy = enemies_[index];
    Mind& mind = minds_[index];
    const bool boss = enemy.script == "ztitan";
    if (!enemy.there() || (boss && mind.titan.shelled())) return;
    enemy.awake = true;
    enemy.health -= amount;
    if (enemy.health > 0) {
        if (boss && !enemy.coming) mind.titan.hit(true);
        return;
    }
    enemy.dead = 0;
    enemy.velocity = {};
    enemy.coming = false;
    if (mind.last_words) messages_.send(mind.last_words);
    mind.animation = mind.death;
    mind.time = 0;
    mind.loop = false;
    if (flat(enemy.position, player.position()) < mind.death_radius + kPlayerRadius &&
        std::fabs(enemy.position.z - player.position().z) < kPlayerHeight)
        arms_.health -= mind.death_damage;
}

// The player's weapons, melee and stomp.
void Battle::arm(const World& world, Player& player, const Keys& keys) {
    hand_wait_ = std::max(hand_wait_ - 1, 0);
    rocket_wait_ = std::max(rocket_wait_ - 1, 0);
    stomp_wait_ = std::max(stomp_wait_ - 1, 0);
    if (keys.switch_weapon && !switch_held_ && arms_.plasma) arms_.energy_in_hand = !arms_.energy_in_hand;
    switch_held_ = keys.switch_weapon;

    const float radians = player.yaw() * kRadians;
    const Vec3 ahead = {std::cos(radians), std::sin(radians), 0}, side = {std::sin(radians), -std::cos(radians), 0};
    const Vec3 feet = player.position();
    const auto steps = [](float seconds) {
        return std::max(1, static_cast<int>(std::ceil(seconds * kStepsPerSecond - 0.001f)));
    };

    if (keys.stomp && stomp_wait_ == 0 && player.state() != Player::State::Air) {
        player.act("slave0_stomp", 120);
        stomp_wait_ = 45;
        for (size_t i = 0; i < enemies_.size(); ++i)
            if (flat(enemies_[i].position, feet) < stomp_radius_ + enemies_[i].radius &&
                std::fabs(enemies_[i].position.z - feet.z) < kEnemyStepUp)
                damage(i, stomp_damage_, player);
    }
    if (keys.fire && hand_wait_ == 0) {
        // Something right in front: the fist, without ammunition.
        for (size_t i = 0; i < enemies_.size(); ++i) {
            const Enemy& enemy = enemies_[i];
            const Vec3 to = minus(enemy.position, feet);
            const float distance = std::hypot(to.x, to.y);
            if (!enemy.there() || distance > punch_range_ + enemy.radius || std::fabs(to.z) > kPlayerHeight ||
                to.x * ahead.x + to.y * ahead.y < distance * 0.5f)
                continue;
            static const char* const kPunches[] = {"slave0_hand_to_hand_1", "slave0_hand_to_hand_2",
                                                   "slave0_hand_to_hand_3", "slave0_hand_to_hand_4"};
            player.act(kPunches[punches_++ % 4], 68);
            hand_wait_ = 17;
            damage(i, punch_damage_, player);
            break;
        }
    }
    const Vec3 shoulder = {feet.x + side.x * 9, feet.y + side.y * 9, feet.z + kMuzzle + 12};
    const Vec3 hand = {feet.x + side.x * 9, feet.y + side.y * 9, feet.z + kMuzzle};
    const bool fire = keys.fire && hand_wait_ == 0, rocket = keys.rockets && rocket_wait_ == 0;
    if (!fire && !rocket) return;
    const Aim target = aim(world, player);
    // Ahead of a moving enemy, by the time the shot takes.
    const auto lead = [&](const Vec3& from, const Gun& gun) {
        if (target.enemy < 0) return target.point;
        const Enemy& enemy = enemies_[static_cast<size_t>(target.enemy)];
        return plus(target.point, enemy.velocity, length(minus(target.point, from)) / std::max(gun.speed, 1.0f));
    };
    if (fire) {
        const Ammo kind = arms_.energy_in_hand ? kEnergy : kSlug;
        const Gun& gun = arms_.energy_in_hand ? plasma_ : arms_.iron_roar ? iron_roar_ : avenger_;
        if (arms_.ammo[kind] > 0) {
            --arms_.ammo[kind];
            shoot(arms_.energy_in_hand ? "w_plasma200_bullet"
                  : arms_.iron_roar    ? "w_ironroar_bullet"
                                       : "w_avenger_bullet01",
                  hand, lead(hand, gun), gun, true);
            hand_wait_ = steps(gun.delay);
        }
    }
    if (rocket && arms_.ammo[kMissile] > 0) {
        --arms_.ammo[kMissile];
        const Gun& launcher = arms_.stone_dog ? stone_dog_ : shrieker_;
        shoot(arms_.stone_dog ? "w_stonedog_bullet" : "w_shrieker_bullet", shoulder, lead(shoulder, launcher), launcher,
              true);
        rocket_wait_ = steps(launcher.delay);
    }
}

// The scripts' orders to all: whoever waits for a number that came sets out.
void Battle::hear(const Player& player) {
    const Vec3 feet = player.position();
    for (const uint32_t number : messages_.step(dead() ? nullptr : &feet)) {
        if (number == 0) continue;
        if (number == level_.ends) next_level_ = level_.next;
        if (outcome_ == Outcome::Playing && number == kMissionWon) outcome_ = Outcome::Won;
        if (outcome_ == Outcome::Playing && number == kMissionLost) outcome_ = Outcome::Lost;
        for (Prop& prop : props_) {
            if (prop.meter.on == number) prop.meter.shown = true;
            if (prop.meter.off == number) prop.meter.shown = false;
        }
        for (Prop& prop : props_)
            if (prop.falls_to == number) prop.health = 0;
        for (Enemy& enemy : enemies_) {
            if (enemy.meter.on == number) enemy.meter.shown = true;
            if (enemy.meter.off == number) enemy.meter.shown = false;
        }
        for (Door& door : doors_) door.door.receive(number);
        for (size_t i = 0; i < enemies_.size(); ++i) {
            Enemy& enemy = enemies_[i];
            if (enemy.waits != number || enemy.dead >= 0) continue;
            enemy.waits = 0;
            enemy.awake = true;
            enemy.away = false;
            enemy.coming = static_cast<bool>(minds_[i].path);
            minds_[i].walked = 0;
        }
    }
}

// Whether a step along the path would run into the player or another enemy.
bool Battle::in_the_way(const Player& player, size_t index, const Vec3& to) const {
    const Enemy& enemy = enemies_[index];
    const auto hits = [&](const Vec3& feet, float radius, float height) {
        const float apart = flat(to, feet);
        return apart < enemy.radius + radius && apart < flat(enemy.position, feet) &&
               std::fabs(to.z - feet.z) < std::max(enemy.height, height);
    };
    if (!dead() && hits(player.position(), kPlayerRadius, kPlayerHeight)) return true;
    for (size_t i = 0; i < enemies_.size(); ++i) {
        const Enemy& other = enemies_[i];
        if (i != index && other.there() && !other.waits && hits(other.position, other.radius, other.height))
            return true;
    }
    return false;
}

// Along the path, in the time its animation gives; walkers keep to the floor where there is one. As FollowPath of the
// original, the time stands still while something is in the way.
void Battle::walk(const World& world, const Player& player, size_t index) {
    Enemy& enemy = enemies_[index];
    Mind& mind = minds_[index];
    const float from = mind.walked;
    const bool arrived = from + 4 >= mind.path.length();
    Vec3 to = mind.path.at(from + 4);
    float height = 0;
    if (!mind.flies && world.floor(to.x, to.y, to.z + kEnemyStepUp, 4, height) && height > to.z - kEnemyDrop)
        to.z = height;
    const Vec3 step = minus(to, enemy.position);
    bool moves = flat(to, enemy.position) > 0.1f;
    const bool waits = moves && in_the_way(player, index, to);
    moves = moves && !waits;
    const char* animation = mind.act ? mind.act : moves ? mind.forward : mind.idle;
    if (mind.animation != animation) {
        mind.animation = animation;
        mind.time = 0;
    }
    if (waits) {
        enemy.velocity = {};
        return;
    }
    mind.walked = from + 4;
    if (moves) enemy.yaw = std::atan2(step.y, step.x) / kRadians;
    enemy.velocity = length(step) < 50 ? step : Vec3{};  // a jump out of hiding is no speed
    enemy.position = to;
    std::vector<std::string> events;
    mind.path.events(from, arrived ? 1e9f : mind.walked, events);
    enemy.coming = !arrived;
    for (const std::string& event : events) {
        if (const uint32_t number = event_number(event)) messages_.send(number);
        if (event == "path_halt") enemy.coming = false;
        if (event == "deploy_troops" && !mind.inside.empty()) mind.unloading = 0;
        if (event.rfind(kNextPath, 0) == 0) mind.next = lower(event.substr(std::strlen(kNextPath)));
    }
    if (!arrived) return;
    const auto next = chained_.find(mind.next);
    mind.next.clear();
    if (next == chained_.end()) return;
    mind.path = next->second;
    mind.walked = 0;
    enemy.coming = true;
}

// zAPC told to deploy: the doors open, five commandos get out, a while later the doors shut.
void Battle::unload(const World& world, size_t index) {
    Mind& mind = minds_[index];
    if (mind.unloading < 0) return;
    const float before = mind.unloading;
    mind.unloading += 4;
    if (before <= mind.opens && mind.unloading > mind.opens) {
        const Enemy& apc = enemies_[index];
        for (int i = 0; i < kSquad && !mind.inside.empty(); ++i) {
            Enemy& out = enemies_[mind.inside.back()];
            mind.inside.pop_back();
            out.yaw = apc.yaw + between(-kSquadSpread, kSquadSpread);
            out.position = {apc.position.x + std::cos(out.yaw * kRadians) * kSquadAway,
                            apc.position.y + std::sin(out.yaw * kRadians) * kSquadAway, apc.position.z};
            float height = 0;
            if (world.floor(out.position.x, out.position.y, apc.position.z + kEnemyStepUp, 4, height))
                out.position.z = height;
            out.away = false;
            out.awake = true;
        }
    }
    const float shut = mind.opens + kDoorsOpen;
    mind.act = mind.unloading < shut ? "open" : "close";
    mind.loop = false;
    if (mind.unloading < shut + mind.closes) return;
    mind.unloading = -1;
    mind.act = nullptr;
    mind.loop = true;
}

// Along its path and away; with the player in range and in sight it fires a volley.
void Battle::fly(const World& world, const Player& player, size_t index) {
    Enemy& enemy = enemies_[index];
    Mind& mind = minds_[index];
    if (!mind.path) return;
    const Vec3 target = {player.position().x, player.position().y, player.position().z + kPlayerHeight / 2};
    const bool sees =
        !dead() && length(minus(target, enemy.middle())) < mind.sight && world.ray(enemy.middle(), target) >= 1;
    mind.forward = mind.idle = sees ? "attack" : "idle";
    walk(world, player, index);
    enemy.away = mind.walked >= mind.path.length();
    if (enemy.away || !sees || --mind.wait > 0) return;
    for (int i = 0; i < mind.burst_max; ++i) {
        const Vec3 at = {target.x + between(-mind.hyena.spread, mind.hyena.spread), target.y,
                         target.z + between(-mind.hyena.rise, mind.hyena.rise)};
        shoot(mind.shot, enemy.middle(), at, mind.gun, false);
    }
    mind.wait = static_cast<int>(between(mind.delay_min, mind.delay_max) * kStepsPerSecond);
}

// ponytail: straight at the player once seen; the original has cover, kneeling and dodging.
void Battle::think(const World& world, const Player& player, size_t index) {
    Enemy& enemy = enemies_[index];
    Mind& mind = minds_[index];
    mind.time += 4;
    if (enemy.dead >= 0) {
        ++enemy.dead;
        float below = 0;  // a shot gunship drops out of the air
        if (enemy.script == "zhyena" && world.floor(enemy.position.x, enemy.position.y, enemy.position.z, 4, below))
            enemy.position.z = std::max(below, enemy.position.z - static_cast<float>(enemy.dead));
        return;
    }
    if (enemy.away) return;
    if (enemy.script == "zhyena") return fly(world, player, index);
    if (enemy.script == "ztitan") return titan(world, player, index);
    unload(world, index);
    const Vec3 target = {player.position().x, player.position().y, player.position().z + kPlayerHeight / 2};
    const Vec3 eye = {enemy.position.x, enemy.position.y, enemy.position.z + enemy.height * 0.8f};
    const float distance = flat(enemy.position, player.position());
    const bool sees = !dead() && length(minus(target, eye)) < mind.sight && world.ray(eye, target) >= 1;
    if (sees && !enemy.waits) enemy.awake = true;
    const auto show = [&](const char* wanted) {
        const char* animation = mind.act ? mind.act : wanted;
        if (mind.animation == animation) return;
        mind.animation = animation;
        mind.time = 0;
    };
    if (!enemy.awake || dead()) {
        enemy.velocity = {};
        show(mind.idle);
        return;
    }
    if (enemy.coming) {
        walk(world, player, index);
        return;
    }

    const float wanted = std::atan2(target.y - eye.y, target.x - eye.x) / kRadians;
    enemy.yaw += std::max(-kEnemyTurn, std::min(kEnemyTurn, turn_of(wanted - enemy.yaw)));

    // Closer while too far, back while too close. Out of sight it holds where it is: without the original's way
    // finding it would only walk into corners.
    const float way = !sees ? 0.0f : distance > mind.keep_far ? 1.0f : distance < mind.keep_near ? -0.5f : 0.0f;
    Vec3 move = {std::cos(wanted * kRadians) * mind.speed * way, std::sin(wanted * kRadians) * mind.speed * way, 0};
    // Flyers circle while they are there.
    if (mind.flies && way == 0) {
        const float around = (index % 2 ? 90.0f : -90.0f) + wanted;
        move = {std::cos(around * kRadians) * mind.speed, std::sin(around * kRadians) * mind.speed, 0};
    }
    const Vec3 before = enemy.position;
    const float body = std::min(enemy.radius, 16.0f);
    if (move.x != 0 || move.y != 0) {
        const Vec3 to = world.slide(enemy.position, move, {body + 2}, body);
        float height = 0;
        float below = 0;
        if (mind.flies && world.floor(to.x, to.y, enemy.position.z, 4, below)) {  // never out over the void
            enemy.position.x = to.x;
            enemy.position.y = to.y;
        } else if (!mind.flies && world.floor(to.x, to.y, enemy.position.z + kEnemyStepUp, 4, height) &&
                   height > enemy.position.z - kEnemyDrop) {
            enemy.position = {to.x, to.y, height};
        }
    }
    if (mind.flies) {
        const float level = player.position().z + 70;
        const float rise = std::max(-mind.speed, std::min(mind.speed, level - enemy.position.z));
        const Vec3 next = {enemy.position.x, enemy.position.y, enemy.position.z + rise};
        if (world.ray(enemy.position, {next.x, next.y, next.z + (rise > 0 ? body : -body)}) >= 1) enemy.position = next;
    }
    enemy.velocity = minus(enemy.position, before);
    show(way > 0 ? mind.forward : way < 0 ? mind.backward : mind.fire);

    mind.punch_wait = std::max(mind.punch_wait - 1, 0);
    if (mind.punch_range > 0 && distance < mind.punch_range && std::fabs(eye.z - target.z) < kPlayerHeight) {
        if (mind.punch_wait == 0) {
            arms_.health -= mind.punch_damage;
            mind.punch_wait = kStepsPerSecond;
        }
    }
    if (!sees) return;
    if (--mind.wait > 0) return;
    // The shot takes a moment after the enemy turned to the player.
    if (std::fabs(turn_of(wanted - enemy.yaw)) > 30) return;
    shoot(mind.shot, eye, target, mind.gun, false);
    if (mind.burst > 1) {
        --mind.burst;
        mind.wait = static_cast<int>(between(mind.burst_delay_min, mind.burst_delay_max) * kStepsPerSecond);
    } else {
        mind.burst = static_cast<int>(
            std::lround(between(static_cast<float>(mind.burst_min), static_cast<float>(mind.burst_max))));
        mind.wait = static_cast<int>(between(mind.delay_min, mind.delay_max) * kStepsPerSecond);
    }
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
    const Vec3 before = enemy.position;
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

    if (deed.lock) mind.locked = target;
    if (deed.sabre) arms_.health -= mind.titan.sabre_damage;
    if (deed.rail) {
        const Vec3 way = minus(mind.locked, eye);
        const float far = std::max(length(way), 1.0f);
        shoot("w_firestreak_bullet", eye, plus(eye, way, 1000 / far), {mind.titan.rail_damage, kRailSpeed}, false);
    }
    if (!deed.streaks) return;
    // Five streaks high up and down around the player.
    const float kAround[5][2] = {{0, 0}, {1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    for (const float* around : kAround) {
        const float spread = 2 * mind.titan.streak_radius;
        const Vec3 to = {target.x + around[0] * spread, target.y + around[1] * spread, feet.z};
        const float up = std::sqrt(2 * kStreakFall * 150);
        const float steps = (up + std::sqrt(up * up + 2 * kStreakFall * std::max(eye.z - to.z, 0.0f))) / kStreakFall;
        Shot shot;
        shot.model = mind.shot;
        shot.position = eye;
        shot.velocity = {(to.x - eye.x) / steps, (to.y - eye.y) / steps, up};
        shot.speed = length(shot.velocity);
        shot.gravity = -kStreakFall;
        shot.damage = mind.titan.streak_damage;
        shot.splash = mind.titan.streak_splash;
        shot.splash_radius = mind.titan.streak_radius;
        shots_.push_back(shot);
    }
}

// Walkers and cars along their paths.
void Battle::drive(const World& world, const Player& player, size_t index) {
    Mover& mover = movers_[index];
    const ZPath& route = routes_[index];
    if (mover.dead >= 0) {
        ++mover.dead;
        return;
    }
    if (!route) return;
    const Vec3 before = mover.position;
    if (mover.walker) {
        const bool hurries = !dead() && flat(mover.position, player.position()) < ZWalker::kClose &&
                             world.ray({mover.position.x, mover.position.y, mover.position.z + 20},
                                       {player.position().x, player.position().y, player.position().z + 45}) >= 1;
        mover.driven += 4 * (hurries ? ZWalker::kRun : 1);
        mover.position = route.at(ZWalker::along(mover.driven, route.length()));
    } else {
        mover.driven += 4;
        mover.position = route.at(ZTraffic::along(mover.driven, route.length(), mover.number, mover.of_path));
    }
    const Vec3 step = minus(mover.position, before);
    // The jump back to the start of a round is no heading.
    if (flat(mover.position, before) > 0.05f && length(step) < 50) mover.yaw = std::atan2(step.y, step.x) / kRadians;
}

void Battle::fly_shots(const World& world, const Player& player) {
    const Vec3 body = {player.position().x, player.position().y, player.position().z + kPlayerHeight / 2};
    for (Shot& shot : shots_) {
        if (shot.acceleration > 0 && shot.speed < shot.top_speed) {
            const float faster = std::min(shot.speed + shot.acceleration, shot.top_speed);
            const float share = faster / shot.speed;
            shot.velocity = {shot.velocity.x * share, shot.velocity.y * share, shot.velocity.z * share};
            shot.speed = faster;
        }
        shot.velocity.z += shot.gravity;
        const Vec3 next = plus(shot.position, shot.velocity);
        const float wall = world.ray(shot.position, next);
        float first = wall;
        int hit = -1;  // the enemy, or any value from 0 for the player
        if (shot.mine) {
            for (size_t i = 0; i < enemies_.size(); ++i) {
                if (!enemies_[i].there()) continue;
                const float at =
                    meets(shot.position, next, enemies_[i].middle(), enemies_[i].radius + 2, enemies_[i].height + 4);
                if (at <= 1 && at <= first) {
                    first = at;
                    hit = static_cast<int>(i);
                }
            }
        } else if (!dead()) {
            const float at = meets(shot.position, next, body, kPlayerRadius, kPlayerHeight);
            if (at <= 1 && at <= first) {
                first = at;
                hit = 0;
            }
        }
        ++shot.age;
        bool struck = false;  // a walker: any hit destroys it
        for (Mover& mover : movers_) {
            if (!shot.mine || !mover.walker || mover.dead >= 0) continue;
            const float at =
                meets(shot.position, next, {mover.position.x, mover.position.y, mover.position.z + 20}, 14, 44);
            if (at > 1 || at > first) continue;
            mover.dead = 0;
            struck = true;
            break;
        }
        if (struck) {
            shot.gone = true;
            continue;
        }
        if (hit < 0 && wall >= 1) {
            shot.position = next;
            shot.gone = shot.age > kShotLife;
            continue;
        }
        const Vec3 end = plus(shot.position, shot.velocity, std::min(first, 1.0f));
        if (hit >= 0) {
            if (shot.mine)
                damage(static_cast<size_t>(hit), shot.damage, player);
            else
                arms_.health -= shot.damage;
        }
        if (shot.splash_radius > 0) {
            if (shot.mine) {
                for (size_t i = 0; i < enemies_.size(); ++i)
                    if (static_cast<int>(i) != hit &&
                        length(minus(enemies_[i].middle(), end)) < shot.splash_radius + enemies_[i].radius)
                        damage(i, shot.splash, player);
            } else if (hit < 0 && length(minus(body, end)) < shot.splash_radius) {
                arms_.health -= shot.splash;
            }
        }
        if (shot.mine) {
            for (Prop& prop : props_) {
                if (prop.gone || !prop.shootable) continue;
                if (hit < 0 && prop.holds(end, 3))
                    prop.health -= shot.damage;
                else if (shot.splash_radius > 0 && prop.holds(end, shot.splash_radius))
                    prop.health -= shot.splash;
            }
        }
        shot.gone = true;
    }
    shots_.erase(std::remove_if(shots_.begin(), shots_.end(), [](const Shot& s) { return s.gone; }), shots_.end());
}

// Vehicles stand in the player's way as long as they live, wherever they have got to.
void Battle::place_balls(World& world) const {
    std::vector<Ball> balls;
    for (size_t i = 0; i < enemies_.size(); ++i) {
        const Enemy& enemy = enemies_[i];
        if (enemy.dead >= 0) continue;
        const Matrix place = standing(enemy.position, enemy.yaw);
        for (const Ball& ball : minds_[i].balls) balls.push_back({transform(ball.at, place), ball.radius});
    }
    world.set_balls(std::move(balls));
}

// Takes away the walls of what is gone or open, and puts back those of what closes.
void Battle::shift(World& world) {
    for (Prop& prop : props_) {
        if (prop.gone || prop.health > 0 || prop.part < 0) continue;
        prop.gone = true;
        world.remove(prop.part);
        if (!prop.ruin.empty()) world.add(prop.ruin);
        if (prop.sends) messages_.send(prop.sends);
        ++changes_;
    }
    for (Door& door : doors_) {
        door.door.step(4);
        if (door.door.blocks() == (door.part >= 0)) continue;
        if (door.part >= 0) {
            world.remove(door.part);
            door.part = -1;
        } else {
            door.part = world.add(door.walls);
        }
        ++changes_;
    }
}

void Battle::enter(World& world, const std::function<std::vector<Vec3>(size_t)>& solid,
                   const std::function<std::vector<Ball>(const std::string&)>& balls,
                   const std::function<std::vector<Vec3>(size_t)>& ruin) {
    for (size_t i = 0; balls && i < enemies_.size(); ++i) {
        const std::string& script = enemies_[i].script;
        if (script == "ztank" || script == "zapc" || script == "zfirefly") minds_[i].balls = balls(enemies_[i].model);
    }
    place_balls(world);
    for (Prop& prop : props_) {
        const std::vector<Vec3> corners = solid(prop.moving);
        prop.low = {1e9f, 1e9f, 1e9f};
        prop.high = {-1e9f, -1e9f, -1e9f};
        for (const Vec3& v : corners) {
            prop.low = {std::min(prop.low.x, v.x), std::min(prop.low.y, v.y), std::min(prop.low.z, v.z)};
            prop.high = {std::max(prop.high.x, v.x), std::max(prop.high.y, v.y), std::max(prop.high.z, v.z)};
        }
        prop.part = world.add(corners);
        if (ruin) prop.ruin = ruin(prop.moving);
    }
    for (Door& door : doors_) {
        door.walls = solid(door.moving);
        door.part = world.add(door.walls);
    }
    // Some paths start just under the street: who waits there stands on it.
    for (size_t i = 0; i < enemies_.size(); ++i) {
        Enemy& enemy = enemies_[i];
        float height = 0;
        if (minds_[i].path && !minds_[i].flies &&
            world.floor(enemy.position.x, enemy.position.y, enemy.position.z + kEnemyStepUp, 4, height) &&
            height > enemy.position.z - kEnemyDrop)
            enemy.position.z = height;
    }
}

void Battle::say(const char* key) {
    message_ = key;
    message_steps_ = kMessage;
}

bool Battle::wanted(const Pickup& pickup) const {
    if (pickup.taken) return false;
    for (const Prop& prop : props_)
        if (prop.building && !prop.gone && prop.holds(pickup.position, 1)) return false;  // still shut inside
    if (pickup.model == "p_health_partial" || pickup.model == "p_health_full") return arms_.health < 100;
    if (pickup.model == "p_ammo_slug") return arms_.ammo[kSlug] < arms_.ammo_max[kSlug];
    if (pickup.model == "p_ammo_energy") return arms_.ammo[kEnergy] < arms_.ammo_max[kEnergy];
    if (pickup.model == "p_ammo_missile") return arms_.ammo[kMissile] < arms_.ammo_max[kMissile];
    return true;  // a weapon
}

// ponytail: walking over takes it, weapons too; the original picks a weapon up with a key.
void Battle::collect(const Player& player) {
    const Vec3& feet = player.position();
    for (Pickup& pickup : pickups_) {
        if (flat(pickup.position, feet) > 28 || pickup.position.z - feet.z < -30 || pickup.position.z - feet.z > 70 ||
            !wanted(pickup))
            continue;
        pickup.taken = true;
        say(pickup.model.c_str());
        const auto more = [&](Ammo kind) {
            arms_.ammo[kind] = std::min(arms_.ammo[kind] + ammo_pickup_[kind], arms_.ammo_max[kind]);
        };
        if (pickup.model == "p_health_partial") arms_.health = std::min(arms_.health + 20, 100.0f);
        if (pickup.model == "p_health_full") arms_.health = 100;
        if (pickup.model == "p_ammo_slug") more(kSlug);
        if (pickup.model == "p_ammo_energy") more(kEnergy);
        if (pickup.model == "p_ammo_missile") more(kMissile);
        if (pickup.model == "w_ironroar_gun") arms_.iron_roar = true;
        if (pickup.model == "w_stonedog_gun") arms_.stone_dog = true;
        if (pickup.model == "w_plasma200_gun") arms_.plasma = true;
    }
}

void Battle::step(World& world, Player& player, const Keys& keys) {
    ++steps_;
    if (message_steps_ > 0) message_steps_--;
    if (message_steps_ == 0) message_.clear();
    if (dead() && ++dead_ > kStayDead && keys.fire && outcome_ == Outcome::Playing) outcome_ = Outcome::Lost;
    if (!dead()) {
        arm(world, player, keys);
        collect(player);
    }
    hear(player);
    for (size_t i = 0; i < enemies_.size(); ++i) think(world, player, i);
    for (size_t i = 0; i < movers_.size(); ++i) drive(world, player, i);
    place_balls(world);
    fly_shots(world, player);
    shift(world);
    if (!dead() && arms_.health <= 0) {
        arms_.health = 0;
        dead_ = 0;
        player.act("slave0_death", static_cast<float>(kStayDead * 4));
    }
}

std::vector<Visual> Battle::visuals() const {
    std::vector<Visual> out;
    for (size_t i = 0; i < enemies_.size(); ++i) {
        const Enemy& enemy = enemies_[i];
        const Mind& mind = minds_[i];
        out.push_back({enemy.position, enemy.yaw, mind.animation, mind.time, mind.loop,
                       !enemy.away && (enemy.dead < 0 || mind.corpse || enemy.dead < kCorpse)});
    }
    for (const Pickup& pickup : pickups_) out.push_back({pickup.position, pickup.yaw, "", 0, true, !pickup.taken});
    for (const Mover& mover : movers_) {
        const float time = 4.0f * static_cast<float>(mover.dead >= 0 ? mover.dead : steps_);
        out.push_back({mover.position, mover.yaw,
                       !mover.walker     ? ""
                       : mover.dead >= 0 ? "walker_death"
                                         : "walker_walk",
                       mover.walker ? time : 0, mover.dead < 0, mover.dead < kCorpse});
    }
    return out;
}

}  // namespace sz
