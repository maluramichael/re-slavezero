#include "game/battle.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>

#include "game/battle_internal.h"
#include "game/zbuilding.h"
#include "game/zhover.h"
#include "game/ztraffic.h"
#include "game/zwalker.h"

namespace sz {
namespace {

constexpr int kBrood = 2;  // of one hatch at a time: the one before may still live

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

bool is_enemy(const std::string& script) {
    return script == "zjammer" || script == "zblackwidow" || script == "zpiranha" || script == "zsentinel1" ||
           script == "ztank" || script == "zapc" || script == "zfirefly" || script == "zhyena" || script == "ztitan" ||
           script == "zturret" || script == "zwolfspider" || script == "zarbiter" || script == "zraider" ||
           script == "zshiva" || script == "zembryo" || script == "zslave1" || script == "zumberknight" ||
           script == "zbloodknight";
}

bool is_pickup(const std::string& script) {
    return script == "zpickup" || script == "zavenger" || script == "zironroar" || script == "zplasma200" ||
           script == "zplasmaburstcannon" || script == "zshrieker" || script == "zstonedog" || script == "zvalhalla" ||
           script == "zcyclone" || script == "zplasmarailcannon" || script == "zplasma400" ||
           script == "zsiegecannon" || script == "zzulumems";
}

}  // namespace

int held_frame(const Instance& instance) {
    // SetTextureAnimation(object, 0, 0, frame) of each script: no speed, so the frame stays.
    const std::string& s = instance.script;
    const auto sort = [&](size_t at) { return word(instance, at) != 0 ? 1 : 0; };
    if (s == "zpiranha") return static_cast<int>(std::min(word(instance, 1), 2u));  // industrial, police, military
    if (s == "zsentinel1") return sort(1);
    if (s == "zjammer" || s == "ztitan" || s == "zwolfspider" || s == "zarbiter" || s == "zraider" || s == "zshiva")
        return sort(0);                                                         // zArbiter: assumed
    if (s == "zblackwidow") return word(instance, 1) == 0 ? sort(2) : -1;       // a recluse's run
    if (s == "zped") return static_cast<int>(std::min(word(instance, 8), 5u));  // its looks (0x100011f0)
    for (const char* first : {"zapc", "zcommando", "zconvoy", "zhover", "zhyena", "zspotlight", "ztank", "ztraffic",
                              "ztrain", "zturret", "zwalker"})
        if (s == first) return 0;
    return -1;
}

bool battle_moves(const Instance& instance) {
    const std::string& s = instance.script;
    // Triggers are never drawn: their script hides them.
    return is_enemy(s) || is_pickup(s) || s == "zdestructible" || s == "ztrigger" || s == "zdoor" || s == "zbuilding" ||
           s == "zwalker" || s == "ztraffic" || s == "zhover" || s == "zanimplayer" || s == "zsds" || s == "zconvoy" ||
           s == "zwarninglights" || s == "ztrain" || s == "zdropship" || s == "zmanta" || s == "zzeppelin" ||
           s == "zboss3" || s == "zboss4" || s == "zboss5" || s == "zdarktarget";
}

namespace {

constexpr size_t kDestructibleMode = 20, kDestructibleSound = 12, kDestructibleBlast = 43, kDestructibleHum = 4,
                 kDestructibleGroup = 32;  // words of its values

// The place of the part a weapon's script calls "emitter", in the weapon's own space, and in `end` how far the weapon
// reaches along -z, where the barrel of a held gun lies. The flashes reach further than the barrel and do not count.
Vec3 emitter_of(const Model& weapon, float& end) {
    Vec3 emitter;
    end = 0;
    const std::function<void(const Model&, const Matrix&)> walk = [&](const Model& model, const Matrix& place) {
        if (model.name.find("flash") != std::string::npos || model.name.find("muzzle") != std::string::npos) return;
        if (model.name.find("emitter") != std::string::npos) emitter = transform({}, place);
        for (const Vec3& vertex : model.vertices) end = std::min(end, transform(vertex, place).z);
        for (const Model& child : model.children) walk(child, multiply(child.matrix, place));
    };
    walk(weapon, Matrix{});
    return emitter;
}

}  // namespace

namespace {

// The route along a zpath object, by its model; empty: there is no such path or model.
ZPath route_of(const Instance* path, const std::function<const Model*(const std::string&)>& model) {
    const Model* way = path && model ? model(path->name) : nullptr;
    return way ? ZPath(*path, *way) : ZPath();
}

// The word of each script that names what it gives up when it dies, 0: none.
size_t item_word(const std::string& script) {
    static const std::pair<const char*, size_t> kWords[] = {
        {"zblackwidow", 33},  {"zsentinel1", 43}, {"zpiranha", 49}, {"zslave1", 38},     {"zumberknight", 30},
        {"zbloodknight", 30}, {"zjammer", 20},    {"zarbiter", 20}, {"zwolfspider", 20},
    };
    for (const auto& [name, at] : kWords)
        if (script == name) return at;
    return 0;
}

// A boss's body as an enemy: named in lower case, with its health full.
Enemy boss_body(const Instance& instance, float health) {
    Enemy enemy;
    enemy.model = instance.name;
    enemy.name = lower(instance.object);
    enemy.script = instance.script;
    enemy.health = enemy.full = health;
    return enemy;
}

// The health bar a boss's mind shows, with this picture.
template <class BossMind>
void show_meter(Enemy& enemy, const BossMind& mind, const char* texture) {
    enemy.meter.on = mind.bar_on;
    enemy.meter.off = mind.bar_off;
    enemy.meter.width = mind.bar_width;
    enemy.meter.texture = texture;
}

}  // namespace

Battle::Battle(const Dat& dat, const std::vector<Instance>& moving, const std::function<Box(const std::string&)>& box,
               const std::function<const Instance*(const std::string&)>& find, const std::vector<Instance>& placed,
               const std::function<const Model*(const std::string&)>& model,
               const std::function<float(const std::string&)>& seconds) {
    dat_ = dat;
    find_model_ = model;
    if (model) messages_ = Messages(placed, model, seconds);
    if (model) mech_ = model("a_slave0_live");
    if (model) find_muzzles();
    read_level(placed);
    light_fires(placed, moving);
    read_guns(moving);
    read_player();
    place_moving(moving, box, find);
    read_base_meters(placed);
    for (const Instance& instance : moving)
        if (instance.script == "zrocket") rockets_[lower(instance.object)] = {};
    hide_broods();
    if (find_model_) {
        add_argilus(moving);
        add_sangonar(moving, find);
        add_maloar(moving, find);
        add_sovkhan(moving);
    }
    add_revenant(moving, find);
    for (Prop& prop : props_) prop.place = moving[prop.moving].matrix;
    board(moving, find);
    spread_movers();
    const size_t placed_enemies = enemies_.size();
    hide_freight(placed_enemies);
    fill_apcs(placed_enemies, box, find);
}

void Battle::find_muzzles() {
    float end = 0;
    for (const char* name : {"w_avenger_gun", "w_ironroar_gun", "w_cyclone_gun", "w_plasma200_gun", "w_plasmaburst_gun",
                             "w_plasmarail_gun", "w_plasma400_gun", "w_siegecannon_gun", "w_dmat_gun"})
        if (const Model* gun = find_model_(name)) {
            const Vec3 emitter = emitter_of(*gun, end);
            tips_[name] = {emitter.x, emitter.y, end};
        }
    const char* const launchers[] = {"w_shrieker_gun", "w_stonedog_gun", "w_valhalla_gun", "w_zulu_gun"};
    for (int i = 0; i < 4; ++i)
        if (const Model* launcher = find_model_(launchers[i])) mouths_[i] = emitter_of(*launcher, end);
}

void Battle::read_level(const std::vector<Instance>& placed) {
    for (const Instance& instance : placed) {
        if (instance.script != "zlevel") continue;
        // Others of the script lie about: one waits for no number, one of the third mission names no section
        // ("Mission04"), so that only "m<digit>..." counts. The fourth mission writes it large.
        ZLevel level = zlevel(instance);
        level.next = lower(level.next);
        if (level.ends != 0 && level.next.size() > 1 && level.next[0] == 'm' && std::isdigit(level.next[1]))
            level_ = level;
    }
    // [Main Options] of SlaveZero.dat names the level behind a name, as the original looks it up: M05_B goes on to
    // an M05_C that does not exist, which stands for m06_a there. Only section names: the app knows "m00" itself.
    for (const auto& entry : dat_["Main Options"])
        if (level_.next.find('_') != std::string::npos && lower(entry.first) == level_.next)
            level_.next = lower(entry.second);
    for (const Instance& instance : placed) {
        if (instance.script != "zmessage") continue;
        texts_.push_back({ZBuilding::text(instance, 0), word(instance, 8), word(instance, 9) != 0});
    }
    if (level_.starts) messages_.send(level_.starts);
}

// zSpecialEffect.dll: one that lies in the level goes on for as long as the level does, as the fire pot of m14_c.
void Battle::light_fires(const std::vector<Instance>& placed, const std::vector<Instance>& moving) {
    for (const auto* list : {&placed, &moving})
        for (const Instance& instance : *list)
            if (instance.script == "zspecialeffect")
                fires_.push_back({instance.name,
                                  {instance.matrix.m[12], instance.matrix.m[13], instance.matrix.m[14]},
                                  -1e9f,
                                  static_cast<uint32_t>(fires_.size()),
                                  kFireWarm,
                                  {}});
}

void Battle::read_guns(const std::vector<Instance>& moving) {
    avenger_.damage = number(dat_, "zAvenger", "BulletDamage");
    avenger_.bullet(number(dat_, "zAvenger", "BulletSpeed"));
    avenger_.delay = number(dat_, "zAvenger", "FireDelayS");
    iron_roar_.damage = number(dat_, "zIronRoar", "BulletDamage");
    iron_roar_.bullet(number(dat_, "zIronRoar", "BulletSpeed"));
    iron_roar_.delay = number(dat_, "zIronRoar", "FireDelay");
    // zCyclone.dll (0x10001310) and zPlasmaRailCannon.dll (0x10001300). Both cast a ray in the original.
    // ponytail: here both are bullets so fast (100 a tick, the Cyclone's "BulletSpeed") that nothing gets away. The
    // made-up tables of some tests have no section for them.
    if (dat_.count("zCyclone")) {
        cyclone_.damage = number(dat_, "zCyclone", "BulletDamage");
        cyclone_.bullet(number(dat_, "zCyclone", "BulletSpeed"));
        cyclone_.delay = number(dat_, "zCyclone", "FireDelay");
    }
    if (dat_.count("zPlasmaRailCannon")) {
        rail_gun_.damage = number(dat_, "zPlasmaRailCannon", "Damage");
        rail_gun_.bullet(100);
        rail_gun_.delay = number(dat_, "zPlasmaRailCannon", "FireDelay");
    }
    // zSiegeCannon.dll (0x10001330): a heavy shell that falls on its way ("BulletGravity" a tick, as the speed)
    // and blows up where it lands.
    if (dat_.count("zSiegeCannon")) {
        siege_.damage = number(dat_, "zSiegeCannon", "BulletDamage");
        siege_.bullet(number(dat_, "zSiegeCannon", "BulletSpeed"));
        siege_.gravity = number(dat_, "zSiegeCannon", "BulletGravity") * Player::kTicks;
        siege_.delay = number(dat_, "zSiegeCannon", "FireDelay");
        siege_.splash = number(dat_, "zSiegeCannon", "Explosion Damage");
        siege_.splash_radius = number(dat_, "zSiegeCannon", "Explosion Radius");
    }
    // zZuluMEMS.dll (0x10001400, 0x10002360): guided rockets that start at 2 and reach their speed in 60 ticks.
    // ponytail: one rocket a shot at what is aimed at; the original marks up to 14 targets while the key is held
    // and then lets one loose at each.
    if (dat_.count("zZulu")) {
        zulu_.damage = number(dat_, "zZulu", "MissileDamageGuided");
        zulu_.rocket(2, number(dat_, "zZulu", "MissileSpeed"), 60);
        zulu_.delay = number(dat_, "zZulu", "FireDelay");
        zulu_.splash = number(dat_, "zZulu", "MissileSplatterDamage");
        zulu_.splash_radius = number(dat_, "zZulu", "MissileSplatterRadius");
    }
    // zPlasma400.dll (0x10001310): while it burns, "BeamDamage" every "DamageDelay" ticks.
    // ponytail: here a bullet too, one every second step with the damage of that time.
    if (dat_.count("zPlasma400")) {
        constexpr float kEvery = 2 * Player::kTicks;
        beam_gun_.damage = number(dat_, "zPlasma400", "BeamDamage") * kEvery /
                           std::max(number(dat_, "zPlasma400", "DamageDelay"), 1.0f);
        beam_gun_.bullet(100);
        beam_gun_.delay = kEvery / (Player::kTicks * kStepsPerSecond);
    }
    // zDmatRifle.dll (0x10001540): damage and blast of one step of its charge.
    if (dat_.count("zDmatRifle")) {
        dmat_.damage = number(dat_, "zDmatRifle", "BulletDamage");
        dmat_.bullet(number(dat_, "zDmatRifle", "BulletSpeed"));
        dmat_.delay = number(dat_, "zDmatRifle", "FireDelay");
        dmat_.splash = number(dat_, "zDmatRifle", "Explostion Damage");  // sic
        dmat_.splash_radius = number(dat_, "zDmatRifle", "Explostion Radius");
    }
    plasma_.damage = number(dat_, "zPlasma200", "ShotDamage");
    plasma_.plasma(number(dat_, "zPlasma200", "ShotStartSpeed"), number(dat_, "zPlasma200", "ShotMaxSpeed"),
                   kPlasmaClimb);
    plasma_.delay = number(dat_, "zPlasma200", "FireDelay");
    // zPlasmaBurstCannon.dll (0x10001660); the bolts fly as zPlasmaBullet's. The made-up tables of some tests have no
    // section for it.
    if (dat_.count("zPlasmaBurst")) {
        burst_.damage = number(dat_, "zPlasmaBurst", "ShotDamage");
        burst_.plasma(number(dat_, "zPlasmaBurst", "ShotStartSpeed"), number(dat_, "zPlasmaBurst", "ShotMaxSpeed"),
                      kPlasmaClimb);
        burst_.delay = number(dat_, "zPlasmaBurst", "FireDelay");
    }
    // Both launchers' scripts hold the start and the time themselves (zShrieker.dll 0x10001600, zStoneDog.dll
    // 0x100021d0).
    shrieker_.damage = number(dat_, "zShrieker", "MissileDamage");
    shrieker_.rocket(2, number(dat_, "zShrieker", "MissileSpeed"), 80);
    shrieker_.delay = number(dat_, "zShrieker", "FireDelay");
    shrieker_.splash = number(dat_, "zShrieker", "MissileSplatterDamage");
    shrieker_.splash_radius = number(dat_, "zShrieker", "MissileSplatterRadius");

    // Only a level that has the gun needs its values.
    for (const Instance& instance : moving) {
        if (instance.script != "zstonedog") continue;
        stone_dog_.damage = number(dat_, "zStoneDog", "MissileDamageDumb");
        stone_dog_.rocket(2, number(dat_, "zStoneDog", "missilespeed"), 70);
        stone_dog_.delay = number(dat_, "zStoneDog", "FireDelay");
        stone_dog_.splash = number(dat_, "zStoneDog", "MissileSplatterDamage");
        stone_dog_.splash_radius = number(dat_, "zStoneDog", "MissileSplatterRadius");
        break;
    }

    // zValhalla (0x10001350): a missile of constant speed that comes apart into falling pieces. Carried into a level
    // without one lying about, so read always.
    if (dat_.count("zValhalla")) {
        const float speed = number(dat_, "zValhalla", "MissileSpeed");
        valhalla_.damage = number(dat_, "zValhalla", "MissileDamage");
        valhalla_.rocket(speed, speed, 1);
        valhalla_.delay = number(dat_, "zValhalla", "FireDelay");
        valhalla_.splash = number(dat_, "zValhalla", "SplitExplosionDamage");
        valhalla_.splash_radius = number(dat_, "zValhalla", "SplitExplosionRadius");
        pieces_ = valhalla_;
        pieces_.damage = number(dat_, "zValhalla", "SubMissileDamage");
        pieces_.gravity = number(dat_, "zValhalla", "SubMissileGravity") * Player::kTicks * Player::kTicks;
    }
}

void Battle::read_player() {
    punch_damage_ = number(dat_, "zPlayer", "Punch Hand Damage");
    punch_range_ = number(dat_, "zPlayer", "Punch Hand Range");
    stomp_damage_ = number(dat_, "zPlayer", "Stomp Damage");
    stomp_radius_ = number(dat_, "zPlayer", "Stomp Radius");
    const char* kMax[kAmmoKinds] = {"Max Slug Ammo", "Max Energy Ammo", "Max Missile Ammo"};
    const char* kPickup[kAmmoKinds] = {"Num Slug Pickup", "Num Energy Pickup", "Num Missile Pickup"};
    for (int i = 0; i < kAmmoKinds; ++i) {
        arms_.ammo_max[i] = static_cast<int>(number(dat_, "zPlayer", kMax[i]));
        ammo_pickup_[i] = static_cast<int>(number(dat_, "zPlayer", kPickup[i]));
    }
}

void Battle::place_moving(const std::vector<Instance>& moving, const SizeOf& box, const FindInstance& find) {
    int buildings = 0;
    for (size_t i = 0; i < moving.size(); ++i) {
        const Instance& instance = moving[i];
        const std::string& s = instance.script;
        if (s == "zdoor") {
            doors_.push_back({i, ZDoor(instance, find_model_ ? find_model_(instance.name) : nullptr), {}, -1});
            doors_.back().aperture = word(instance, 4) == 1;
        } else if (s == "zanimplayer" && (instance.flags & kInstanceHidden) == 0) {
            place_lift(instance, i);
        } else if (s == "zconvoy" || s == "ztrain" || s == "zzeppelin" || s == "zdropship" || s == "zmanta") {
            place_vehicle(instance, i, find);
        } else if (s == "zwarninglights") {
            warning_lights_.emplace_back(instance, i);
        } else if (s == "zsds") {
            place_hatch(instance, i);
        } else if (s == "zdestructible" || s == "zbuilding" || s == "zanimplayer") {
            place_prop(instance, i, buildings);
        } else if (s == "zwalker" || s == "ztraffic" || s == "zhover") {
            place_mover(instance, box, find);
        } else {
            const Matrix& m = instance.matrix;
            if (is_pickup(s))
                pickups_.push_back(
                    {instance.name, {m.m[12], m.m[13], m.m[14]}, std::atan2(m.m[1], m.m[0]) / kRadians, false});
            if (is_enemy(s)) place_enemy(instance, box, find);
        }
    }
}

void Battle::place_lift(const Instance& instance, size_t index) {
    if (const Model* found = find_model_ ? find_model_(instance.name) : nullptr)
        lifts_.push_back({index,
                          ZAnimPlayer(instance, *found),
                          {},
                          -1,
                          ZBuilding::text(instance, 12),
                          ZBuilding::text(instance, 20)});
}

void Battle::place_vehicle(const Instance& instance, size_t index, const FindInstance& find) {
    if (instance.script == "zconvoy") {
        convoy_.boats.emplace_back(instance, index, route_of(path_of(instance, find), find_model_),
                                   std::vector<Ball>{});
    } else if (instance.script == "ztrain") {
        trains_.emplace_back(instance, index, route_of(path_of(instance, find), find_model_));
        trains_.back().blast_damage = number(dat_, "zTrain", "Splatter Damage");
        trains_.back().blast_radius = number(dat_, "zTrain", "Splatter Radius");
    } else if (instance.script == "zzeppelin") {
        trains_.push_back(Train::zeppelin(instance, index, route_of(path_of(instance, find), find_model_),
                                          ZBuilding::text(instance, 8)));
    } else if (instance.script == "zdropship") {
        Train ship = Train::troopship(instance, index, route_of(find(ZBuilding::text(instance, 2)), find_model_),
                                      ZBuilding::text(instance, 22), lower(ZBuilding::text(instance, 10)));
        ship.health = ship.full = number(dat_, ship.section, "Health");
        ship.blast_damage = number(dat_, ship.section, "Splatter Damage");
        ship.blast_radius = number(dat_, ship.section, "Splatter Radius");
        ship.body = find_model_ ? find_model_(instance.name) : nullptr;
        trains_.push_back(ship);
    } else {
        const auto route = [&](size_t word_at) {
            return route_of(find(ZBuilding::text(instance, word_at)), find_model_);
        };
        Train manta = Train::carrier(instance, index, route(9), route(26), ZBuilding::text(instance, 18));
        manta.health = number(dat_, manta.section, "Health");
        manta.blast_damage = number(dat_, manta.section, "Radius Damage");
        manta.blast_radius = number(dat_, manta.section, "Radius");
        trains_.push_back(manta);
    }
}

void Battle::place_hatch(const Instance& instance, size_t index) {
    const ZSds sds(instance);
    Prop prop;
    prop.moving = index;
    prop.health = prop.full = std::max(sds.health, 1.0f);
    prop.sends = sds.sends;
    prop.at = {instance.matrix.m[12], instance.matrix.m[13], instance.matrix.m[14]};
    prop.sound = named("zSDS", "Death Sound");
    prop.explosion = named("zSDS", "Explosion Template");
    hatches_.push_back(
        {props_.size(), index, sds, find_model_ ? find_model_(instance.name) : nullptr, instance.matrix});
    props_.push_back(prop);
}

// A zdestructible, a zbuilding or a hidden zanimplayer: a wall that moves when its number comes.
void Battle::place_prop(const Instance& instance, size_t index, int& buildings) {
    Prop prop;
    prop.moving = index;
    if (instance.script == "zdestructible") {
        prop.health = static_cast<float>(word(instance, 0));
        prop.shootable = word(instance, 1) != 0;
        prop.sends = word(instance, 2);
        prop.falls_to = word(instance, 3);
        prop.meter = health_meter(instance, dat_);
        prop.ambient = ambient(instance, dat_);
        prop.takes_splash = takes_splash(instance, dat_);
        const WreckBlast blast = wreck_blast(instance, find_model_);
        prop.blast_radius = blast.radius;
        prop.blast_damage = blast.damage;
        prop.blast_step = blast.step;
        prop.at = {instance.matrix.m[12], instance.matrix.m[13], instance.matrix.m[14]};
        prop.sound = ZBuilding::text(instance, kDestructibleSound);
        prop.hum = ZBuilding::text(instance, kDestructibleHum);
        prop.item = carried_item(word(instance, 33));
        // Answers the group query 0x404 like a building (zDestructible.dll 0x10001730).
        prop.group = word(instance, kDestructibleGroup);
        // The carcass of a dead piranha (mode 1) only lies down.
        if (word(instance, kDestructibleMode) != 1) prop.explosion = ZBuilding::text(instance, kDestructibleBlast);
    } else if (instance.script == "zbuilding") {
        const ZBuilding building(instance);
        prop.health = building.health;
        prop.sends = building.sends;
        prop.falls_to = building.falls_to;
        prop.building = true;
        prop.at = {instance.matrix.m[12], instance.matrix.m[13], instance.matrix.m[14]};
        prop.sound = building.sound;
        prop.explosion = building.explosion;
        prop.blast_radius = building.radius;
        prop.blast_damage = building.damage;
        prop.group = word(instance, 22);
        prop.girder = static_cast<int>(pickups_.size());
        // What a falling building throws out, one of these.
        static const char* const kGirders[] = {"w_slavepipe", "p_girder_01", "p_girder_02", "p_girder_03"};
        Pickup girder;
        girder.model = kGirders[buildings++ % 4];
        girder.position = {prop.at.x, prop.at.y, prop.at.z + 35};
        girder.yaw = std::atan2(instance.matrix.m[1], instance.matrix.m[0]) / kRadians;
        girder.taken = girder.girder = true;
        pickups_.push_back(girder);
    } else {
        prop.shootable = false;
        prop.falls_to = word(instance, ZAnimPlayer::kHears);
        if (const Model* wall = find_model_ ? find_model_(instance.name) : nullptr)
            prop.wait = static_cast<int>(std::ceil(length_of(*wall, "up") / 4));
    }
    prop.health = std::max(prop.health, 1.0f);
    prop.full = prop.health;
    props_.push_back(prop);
}

void Battle::place_mover(const Instance& instance, const SizeOf& box, const FindInstance& find) {
    const Matrix& m = instance.matrix;
    Mover mover;
    mover.model = instance.name;
    mover.walker = instance.script == "zwalker";
    mover.hover = instance.script == "zhover";
    if (!mover.hover) mover.horn = chance(0, 1);
    if (!mover.walker) {
        const Box size = box(instance.name);
        mover.radius = std::max(std::max(size.high.x - size.low.x, size.high.y - size.low.y) / 2, 14.0f);
        mover.height = std::max(size.high.z - size.low.z, 20.0f);
        mover.lift = (size.low.z + size.high.z) / 2;
    }
    mover.position = {m.m[12], m.m[13], m.m[14]};
    mover.yaw = std::atan2(m.m[1], m.m[0]) / kRadians;
    const ZPath route = route_of(path_of(instance, find), find_model_);
    if (route) mover.position = route.at(0);
    int more = 0;
    if (mover.hover) {
        const ZHover car(instance);
        mover.backward = car.backward;
        more = car.copies;
    }
    for (int copy = 0; copy <= more; ++copy) {
        movers_.push_back(mover);
        routes_.push_back(route);
    }
}

void Battle::place_enemy(const Instance& instance, const SizeOf& box, const FindInstance& find) {
    const Matrix& m = instance.matrix;
    Enemy enemy;
    enemy.model = instance.name;
    enemy.name = instance.object;
    enemy.script = instance.script;
    enemy.position = {m.m[12], m.m[13], m.m[14]};
    enemy.yaw = std::atan2(m.m[1], m.m[0]) / kRadians;
    const Box size = box(instance.name);
    enemy.radius = std::max(std::max(size.high.x - size.low.x, size.high.y - size.low.y) / 2, 8.0f);
    enemy.height = std::max(size.high.z - size.low.z, 16.0f);

    Mind mind;
    const Words words = read_mind(instance, enemy, mind);
    enemy.skin = held_frame(instance);
    const bool boss = instance.script == "ztitan";
    enemy.waits = boss ? mind.titan.wakes : words.wakes ? word(instance, words.wakes) : 0;
    mind.last_words = boss ? mind.titan.dies : words.dies ? word(instance, words.dies) : 0;
    if (instance.script == "zraider") enemy.waits = mind.raider.wakes, mind.last_words = mind.raider.dies;
    if (instance.script == "zshiva") enemy.waits = mind.shiva.wakes, mind.last_words = mind.shiva.dies;
    if (instance.script == "zembryo") enemy.waits = mind.embryo.starts, mind.last_words = mind.embryo.dies;
    enemy.full = enemy.health;
    if (const size_t item = item_word(instance.script)) mind.drop = carried_item(word(instance, item));
    if (instance.script == "zraider") mind.drop = carried_item(mind.raider.item);
    if (instance.script == "zshiva") mind.drop = carried_item(mind.shiva.item);
    // zUmberKnight names its path in word 21, behind the name of its target.
    const Instance* path = instance.script != "zumberknight" ? path_of(instance, find)
                           : word(instance, 20) != 0         ? find(lower(ZBuilding::text(instance, 21)))
                                                             : nullptr;
    mind.path = route_of(path, find_model_);
    // Who has a path waits at its start; where the level file puts them is outside the level.
    if (mind.path) enemy.position = mind.path.at(0);
    mind.animation = mind.idle;
    if (instance.script == "ztank")
        mind.wait = static_cast<int>(between(mind.delay_min, mind.delay_max) * kStepsPerSecond);
    mind.body = find_model_ ? find_model_(instance.name) : nullptr;
    enemies_.push_back(enemy);
    minds_.push_back(mind);
    if (instance.script == "zslave1") equip(enemies_.size() - 1);
    if (instance.script == "zwolfspider") place_ghost_spiders(instance, box);
}

// What a wolf spider lets out stands ready, unseen: as many as it has at once and the five of its death (word 19).
void Battle::place_ghost_spiders(const Instance& instance, const SizeOf& box) {
    const size_t mother = enemies_.size() - 1;
    const int brood = minds_[mother].burst_max + count_of(static_cast<float>(word(instance, 19)));
    const char* s = word(instance, 0) ? "zGhostSpider (Sovkhan)" : "zGhostSpider (Industrial)";
    const Box ghost_size = box("a_ghostspider_live");
    Enemy ghost;
    ghost.model = ghost.name = "a_ghostspider_live";
    ghost.script = "zghostspider";
    ghost.position = enemies_[mother].position;
    ghost.health = ghost.full = number(dat_, s, "Health");
    ghost.radius =
        std::max(std::max(ghost_size.high.x - ghost_size.low.x, ghost_size.high.y - ghost_size.low.y) / 2, 8.0f);
    ghost.height = std::max(ghost_size.high.z - ghost_size.low.z, 16.0f);
    ghost.away = true;
    ghost.skin = word(instance, 0) != 0 ? 1 : 0;  // as its mother (zGhostSpider.dll 0x10001882)
    Mind small;
    small.section = s;
    small.speed = (number(dat_, s, "Pursuit Speed Min") + number(dat_, s, "Pursuit Speed Max")) / 2 / kStepsPerSecond;
    small.death_radius = number(dat_, s, "Explosion Radius");
    small.death_damage = number(dat_, s, "Explosion Damage");
    small.ghost.rest_min = number(dat_, s, "Attack Delay Min") * Player::kTicks * kStepsPerSecond;
    small.ghost.rest_max = number(dat_, s, "Attack Delay Max") * Player::kTicks * kStepsPerSecond;
    small.ghost.attach = number(dat_, s, "Attach Time") * Player::kTicks * kStepsPerSecond;
    small.ghost.scatter = number(dat_, s, "Scatter Speed") / kStepsPerSecond;
    small.idle = small.forward = small.backward = small.fire = small.death = "ghostspider_run";
    small.body = find_model_ ? find_model_(ghost.model) : nullptr;
    for (int out = 0; out < brood; ++out) {
        minds_[mother].inside.push_back(enemies_.size());
        enemies_.push_back(ghost);
        minds_.push_back(small);
    }
}

// zHealthMeter: word 0 the group of buildings it adds up, 1 its label, 9 and 10 the numbers that show and hide it, 11
// whose health it reads: 2 that of buildings, 12 the width of its bar.
void Battle::read_base_meters(const std::vector<Instance>& placed) {
    for (const Instance& instance : placed) {
        if (instance.script != "zhealthmeter" || word(instance, 11) != 2) continue;
        Base base;
        base.group = word(instance, 0);
        base.meter.texture = ZBuilding::text(instance, 1);
        base.meter.on = word(instance, 9);
        base.meter.off = word(instance, 10);
        base.meter.width = real(instance, 12) / 100;
        base.full = 0;
        for (const Prop& prop : props_)
            if (prop.group == base.group) base.full += prop.full;
        if (base.full > 0) bases_.push_back(base);
    }
}

// Who a hatch copies stands hidden in the level and takes no part: it and a second copy wait to come out.
void Battle::hide_broods() {
    for (const Hatch& hatch : hatches_) {
        Brood brood;
        for (size_t i = 0; i < enemies_.size() && brood.slots.empty(); ++i) {
            if (lower(enemies_[i].name) != hatch.script.enemy) continue;
            brood.enemy = enemies_[i];
            brood.mind = minds_[i];
            enemies_[i].away = true;
            enemies_[i].waits = 0;
            brood.slots = {i};
        }
        while (!brood.slots.empty() && brood.slots.size() < kBrood) {
            brood.slots.push_back(enemies_.size());
            enemies_.push_back(enemies_[brood.slots.front()]);
            minds_.push_back(brood.mind);
        }
        broods_.push_back(brood);
    }
}

void Battle::add_argilus(const std::vector<Instance>& moving) {
    for (size_t i = 0; i < moving.size(); ++i) {
        const Instance& instance = moving[i];
        if (instance.script != "zboss1") continue;
        Boss boss;
        boss.body = find_model_(instance.name);
        boss.mind = Argilus(dat_, boss.body);
        boss.enemy = enemies_.size();
        boss.moving = i;
        Enemy enemy = boss_body(instance, boss.mind.health);
        enemy.armour = boss.mind.armour();
        enemy.radius = 45;
        enemy.height = 265;
        enemy.aim_at = 240;  // its head
        enemy.away = true;   // until its scene has brought it
        show_meter(enemy, boss.mind, "i_hud_boss1");
        enemies_.push_back(enemy);
        minds_.push_back(Mind{});
        minds_.back().body = boss.body;
        bosses_.push_back(boss);
    }
}

void Battle::add_sangonar(const std::vector<Instance>& moving, const FindInstance& find) {
    const auto route = [&](const char* key) {
        const auto section = dat_.find("zBoss2");
        if (section == dat_.end() || !section->second.count(key)) return ZPath{};
        return route_of(find(section->second.at(key)), find_model_);
    };
    for (size_t i = 0; i < moving.size(); ++i) {
        const Instance& instance = moving[i];
        if (instance.script != "zboss2") continue;
        Boss2 boss;
        boss.body = find_model_(instance.name);
        boss.mind =
            Sangonar(dat_, boss.body, route("Phase One Path"), route("Phase Two Path"), route("Phase Three Path"));
        boss.enemy = enemies_.size();
        boss.moving = i;
        // ponytail: the pools by their names; the original knows the water it is in.
        for (size_t l = 0; l < lifts_.size(); ++l)
            if (lower(moving[lifts_[l].moving].object).rfind("boss02_water", 0) == 0) {
                const Model* pool = find_model_(moving[lifts_[l].moving].name);
                boss.pools.emplace_back(l, pool && !pool->vertices.empty() ? pool->vertices[0].z : 0);
            }
        Enemy enemy = boss_body(instance, boss.mind.health);
        enemy.radius = 35;
        enemy.height = 130;
        enemy.aim_at = 80;  // its chest
        enemy.away = true;  // until its number has come
        show_meter(enemy, boss.mind, "i_hud_boss2");
        enemies_.push_back(enemy);
        minds_.push_back(Mind{});
        minds_.back().body = boss.body;
        bosses2_.push_back(boss);
    }
}

void Battle::add_maloar(const std::vector<Instance>& moving, const FindInstance& find) {
    for (size_t i = 0; i < moving.size(); ++i) {
        const Instance& instance = moving[i];
        if (instance.script != "zboss4") continue;
        const Vec3 home = {instance.matrix.m[12], instance.matrix.m[13], instance.matrix.m[14]};
        std::array<Matrix, 4> points;
        for (size_t p = 0; p < points.size(); ++p) {
            const Instance* point = find("h_phase" + std::to_string(p + 1));
            points[p] = point ? point->matrix : instance.matrix;
        }
        Boss4 boss;
        boss.mind = Maloar(dat_, home, points);
        boss.enemy = enemies_.size();
        boss.moving = i;
        Enemy enemy = boss_body(instance, boss.mind.health);
        enemy.position = home;
        enemy.yaw = std::atan2(instance.matrix.m[1], instance.matrix.m[0]) / kRadians;
        enemy.radius = 60;
        enemy.height = 200;
        enemy.aim_at = 105;  // its body
        show_meter(enemy, boss.mind, "i_hud_boss4");
        enemies_.push_back(enemy);
        Mind mind;
        mind.body = find_model_(instance.name);
        mind.section = "zBoss4";
        mind.drop = carried_item(18);  // its gun
        minds_.push_back(mind);
        // The spider it makes copies of stands in the level and takes no part; as many wait as it may have at once.
        std::string widow = "h_recluse_01";
        const auto section = dat_.find("zBoss4");
        if (section != dat_.end() && section->second.count("Recluse Name"))
            widow = lower(section->second.at("Recluse Name"));
        for (size_t e = 0; e < boss.enemy && boss.recluses.empty(); ++e) {
            if (lower(enemies_[e].name) != widow) continue;
            enemies_[e].away = true;
            enemies_[e].waits = 0;
            boss.recluses = {e};
            while (static_cast<int>(boss.recluses.size()) < boss.mind.recluses) {
                const Enemy copy = enemies_[e];
                const Mind spare = minds_[e];
                boss.recluses.push_back(enemies_.size());
                enemies_.push_back(copy);
                minds_.push_back(spare);
            }
        }
        bosses4_.push_back(boss);
    }
}

void Battle::add_sovkhan(const std::vector<Instance>& moving) {
    for (size_t i = 0; i < moving.size(); ++i) {
        const Instance& instance = moving[i];
        const Model* body = instance.script == "zboss5" ? find_model_(instance.name) : nullptr;
        if (!body) continue;
        Boss5 boss;
        boss.mind = SovKhan(dat_, *body, instance);
        boss.enemy = enemies_.size();
        boss.moving = i;
        Enemy enemy = boss_body(instance, boss.mind.health);
        enemy.position = boss.mind.position();
        // ponytail: one upright cylinder, wide enough for the head that leans forward; hits below the head do nothing.
        enemy.radius = 80;
        enemy.height = 420;
        enemy.aim_at = 390;
        show_meter(enemy, boss.mind, "i_hud_boss5");
        enemies_.push_back(enemy);
        Mind mind;
        mind.body = body;
        mind.section = "zBoss5";
        minds_.push_back(mind);
        bosses5_.push_back(boss);
    }
}

// Revenant Prime and the towers its storm brings down.
void Battle::add_revenant(const std::vector<Instance>& moving, const FindInstance& find) {
    std::array<const Instance*, Revenant::kBodies> shapes = {};
    for (const Instance& instance : moving) {
        if (instance.script == "zboss3" && word(instance, 0) < shapes.size()) shapes[word(instance, 0)] = &instance;
        if (instance.script != "zdarktarget") continue;
        dark_targets_.push_back({word(instance, 0),
                                 {instance.matrix.m[12], instance.matrix.m[13], instance.matrix.m[14]},
                                 ZBuilding::text(instance, 1),
                                 ZBuilding::text(instance, 9),
                                 real(instance, 17),
                                 real(instance, 18)});
    }
    if (!shapes[0] || !shapes[1] || !shapes[2] || !find_model_) return;
    Boss3 boss;
    boss.mind = Revenant(dat_, shapes, find, find_model_);
    for (int b = 0; b < Revenant::kBodies; ++b) {
        const Instance& instance = *shapes[b];
        boss.enemy[b] = enemies_.size();
        Enemy enemy = boss_body(instance, boss.mind.health);
        enemy.position = boss.mind.position(b);
        enemy.radius = 90;  // of its trunk, measured on the find_model_
        enemy.height = 420;
        enemy.aim_at = 350;
        enemy.away = !boss.mind.shown(b);
        if (b == Revenant::kDelta) show_meter(enemy, boss.mind, "i_hud_boss3");
        enemies_.push_back(enemy);
        minds_.push_back(Mind{});
        minds_.back().body = find_model_(instance.name);
    }
    bosses3_.push_back(std::move(boss));
}

// Which of the cars on a path each is, and where the hovering ones start on it.
void Battle::spread_movers() {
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
        if (!movers_[i].hover || !routes_[i]) continue;
        // The original draws where on its path each one starts; here they are spread over it.
        const float round = routes_[i].length();
        movers_[i].driven = round * static_cast<float>(before) / static_cast<float>(movers_[i].of_path);
        movers_[i].position = routes_[i].at(ZHover::along(movers_[i].driven, round, movers_[i].backward));
    }
}

// Who is named as a target, if it is a train or a car of one, and who rides the trains.
void Battle::hide_freight(size_t placed_enemies) {
    for (Mind& mind : minds_) {
        for (size_t i = 0; i < trains_.size() && !mind.quarry.empty(); ++i) {
            if (lower(trains_[i].name) != mind.quarry) continue;
            mind.prey = static_cast<int>(i);
            trains_[i].hunted = true;
        }
    }
    // The troopers of a dropship: copies of the object it names, which itself never comes (zDropShip.dll 0x10001dc0
    // takes its numbers and shuts it down).
    for (Train& train : trains_)
        for (size_t e = 0; e < placed_enemies && train.dropship; ++e) {
            if (lower(enemies_[e].name) != train.trooper) continue;
            enemies_[e].away = true;
            train.troopers = enemies_.size();
            for (size_t n = 0; n < kTroopers; ++n) {
                const Enemy enemy = enemies_[e];
                const Mind mind = minds_[e];
                enemies_.push_back(enemy);
                minds_.push_back(mind);
            }
            break;
        }
    // What a manta hauls is not there before it comes.
    for (Train& train : trains_)
        for (size_t e = 0; e < placed_enemies && !train.cargo_name.empty(); ++e) {
            if (lower(enemies_[e].name) != train.cargo_name) continue;
            train.cargo = static_cast<int>(e);
            enemies_[e].away = true;
        }
}

// The paths the first ones lead on to, and who sits in the APCs that deploy troops on the way.
void Battle::fill_apcs(size_t placed_enemies, const SizeOf& box, const FindInstance& find) {
    // The events of a path and of all it leads on to.
    const auto follow = [&](const ZPath& first) {
        std::vector<std::string> events;
        std::vector<std::string> seen;
        if (first) first.events(0, 1e9f, events);
        for (size_t e = 0; e < events.size(); ++e) {
            if (events[e].rfind(kNextPath, 0) != 0) continue;
            const std::string name = lower(events[e].substr(std::strlen(kNextPath)));
            if (std::find(seen.begin(), seen.end(), name) != seen.end()) continue;
            seen.push_back(name);
            const ZPath next = route_of(find(name), find_model_);
            if (!next) continue;
            chained_[name] = next;
            next.events(0, 1e9f, events);
        }
        return events;
    };
    for (const Boat& boat : convoy_.boats) follow(boat.path);
    for (size_t i = 0; i < placed_enemies; ++i) {
        const std::vector<std::string> events = follow(minds_[i].path);
        if (enemies_[i].script != "zapc") continue;
        const auto deploys = std::count(events.begin(), events.end(), "deploy_troops");
        const Model* apc = find_model_ ? find_model_(enemies_[i].model) : nullptr;
        if (apc) {
            minds_[i].opens = length_of(*apc, "open");
            minds_[i].closes = length_of(*apc, "close");
        }
        for (long long n = 0; n < deploys * kSquad; ++n) {
            Enemy enemy;
            enemy.model = "a_commando";
            enemy.name = enemies_[i].name + "_commando" + std::to_string(n);
            enemy.script = "zcommando";
            enemy.skin = 0;
            const Box size = box(enemy.model);
            enemy.radius = std::max(std::max(size.high.x - size.low.x, size.high.y - size.low.y) / 2, 4.0f);
            enemy.height = std::max(size.high.z - size.low.z, 16.0f);
            enemy.health = enemy.full = 0.1f;  // the script has none: the first hit fells them
            enemy.away = true;
            Mind mind;
            mind.section = "zCommando";
            mind.body = find_model_ ? find_model_(enemy.model) : nullptr;
            mind.gun.damage = number(dat_, "zCommando", "Shot Damage");
            mind.gun.bullet(number(dat_, "zCommando", "Shot Speed"));
            mind.shot = "e_spark_streak_a";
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

// zCruiser.dll (0x10001890): the parts it names, all of [zCruiser].
void Battle::board(const std::vector<Instance>& moving, const FindInstance& find) {
    const auto section = dat_.find("zCruiser");
    if (section == dat_.end() || !find_model_) return;
    const auto text = [&](const std::string& key) {
        const auto found = section->second.find(key);
        return found == section->second.end() ? std::string() : lower(found->second);
    };
    const Instance* path = find(text("Path"));
    const Model* route = path ? find_model_(path->name) : nullptr;
    if (!route || !animated_part(*route)) return;
    for (size_t i = 0; i < props_.size(); ++i) {
        const Instance& ship = moving[props_[i].moving];
        if (lower(ship.object) != text("Base")) continue;
        Cruiser cruiser{ZCruiser(*path, *route, trigger_number(number(dat_, "zCruiser", "Path Trigger")),
                                 trigger_number(number(dat_, "zCruiser", "Death Trigger"))),
                        i};
        cruiser.body = find_model_(ship.name);
        cruiser.parked = ship.matrix;
        props_[i].moves = true;
        for (int n = 1; n <= 3; ++n) {
            const std::string at = std::to_string(n);
            for (size_t d = 0; d < doors_.size(); ++d)
                if (lower(moving[doors_[d].moving].object) == text("Door" + at))
                    cruiser.doors.push_back(d), doors_[d].moves = true;
            const size_t placed = enemies_.size();
            for (size_t e = 0; e < placed; ++e) {
                const std::string name = lower(enemies_[e].name);
                if (name == text("Gun" + at)) cruiser.turrets.push_back({e, name});
                if (name != text("Jammer" + at)) continue;
                // The jammer of the level is only the pattern of those it lets out, along the path it names here.
                Brood brood{enemies_[e], minds_[e], {e}};
                const Instance* way = find(text("Jammer" + at + " Path 1"));
                const Model* line = way ? find_model_(way->name) : nullptr;
                if (line) brood.mind.path = ZPath(*way, *line);
                enemies_[e].away = true;
                enemies_[e].waits = 0;
                brood.slots.push_back(enemies_.size());
                enemies_.push_back(enemies_[e]);
                minds_.push_back(brood.mind);
                cruiser.bays.push_back({trigger_number(number(dat_, "zCruiser", ("Jammer" + at + " ID").c_str())),
                                        brood.enemy.waits, brood.slots, cruiser_broods_.size()});
                cruiser_broods_.push_back(brood);
            }
        }
        cruisers_.push_back(cruiser);
        return;
    }
}

}  // namespace sz
