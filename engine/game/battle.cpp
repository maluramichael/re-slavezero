#include "game/battle.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <stdexcept>

#include "assets/zip.h"
#include "game/wcamera.h"
#include "game/zbuilding.h"
#include "game/zhover.h"
#include "game/ztraffic.h"
#include "game/zwalker.h"

namespace sz {
namespace {

constexpr float kRadians = 3.14159265f / 180;
constexpr int kStepsPerSecond = 30;
constexpr float kPlayerRadius = 16, kPlayerHeight = 70, kMuzzle = 45;
constexpr float kEnemyTurn = 6;  // degrees a step
constexpr float kEnemyStepUp = 25, kEnemyDrop = 40;
constexpr float kChasm = 600;  // a jammer does not jet out over a floor this far down: it would never come back
// Gravity: "Fall Acceleration" 5 of the jammer, a 120th of it a tick, in units a step.
constexpr float kFallFaster = 5.0f / 120 * 16;
constexpr float kJammerAim = 89;  // degrees to either side (zJammer.dll 0x10004b60)
// The black widow (zBlackWidow.dll, SlaveZero.dat "Reactive ..."), ticks.
constexpr float kWidowSeen = 120, kWidowLag = 300, kWidowStill = 120, kWidowWander = 180;
constexpr float kReach = 2000;     // as far as the player aims
constexpr int kShotLife = 300;     // steps: 1200 ticks, as in the scripts (only zBullet has 960)
constexpr int kStayDead = 90;      // steps until fire leaves the death screen (Stay Dead Time=3)
constexpr int kMessage = 90;       // steps a message stays
constexpr int kCorpse = 90;        // steps a destroyed vehicle or flyer stays
constexpr int kLongestFall = 150;  // steps a gunship over nothing tumbles
// The camera shake of a falling building: what zBuilding takes when SlaveZero.dat says nothing, as it does.
constexpr float kShakeAmplitude = 10, kShakeTicks = 60, kShakeRange = 500;
// The titan: how fast it walks and turns (both assumed), how far it sees, and how far its rail gun swings beside and
// up and down (Max Rail Yaw and Max Rail Pitch, their defaults in zTitan.dll).
constexpr float kTitanSpeed = 2, kTitanTurn = 3, kTitanSight = 1000, kTitanAim = 55;
// The titan's streaks (zTitanCluster.dll 0x10001870, 0x10001e30): units a tick, how much of the way they fly in their
// arc, and what they fall a step after it.
constexpr float kStreakSpeed = 1.5f, kStreakArc = 0.98f, kStreakFall = 0.5f;
// Its five targets (zTitan.dll 0x10005c90): a circle around the player, so high above the feet as they answer to
// message 0x402 (zPlayer.dll).
constexpr float kClusterCircle = 80, kClusterHeight = 40;
// The streaks of zHyena, zFireFly and zAPC: what a hit does is fixed (zFirestreak.dll 0x100014b0), Shot Damage of
// their sections never counts.
constexpr float kFireStreakDamage = 2;
// zAPC (0x10002e60): five streaks at once, the next volley 120 to 600 ticks later.
constexpr int kVolley = 5;
// zPlasmaBullet's Acceleration, which SlaveZero.dat leaves out: ticks for one unit a tick more.
constexpr float kPlasmaClimb = 60;
// zAPC: five commandos a deploy_troops, 30 units out within 45 degrees of its front; the doors stay open 360 ticks.
constexpr int kSquad = 5;
constexpr float kSquadAway = 30, kSquadSpread = 45, kDoorsOpen = 360;
constexpr const char* kNextPath = "path_next_";
// Argilus: its sounds that loop, and by how much the player's height may differ from the ring's to be hit by it.
constexpr int kBossLoop = 900;
constexpr int kShipLoop = 950;    // the Nemesis: there is one
constexpr int kBoatLoop = 7000;   // the engines of the convoy
constexpr int kRocketLoop = 960;  // the rockets a scene flies
constexpr int kTrainLoop = 8000;
constexpr float kRingReach = 40;
constexpr const char *kTurretUp = "a_plasmaturret_pop up", *kTurretDown = "a_plasmaturret_go down",
                     *kTurretFires = "a_plasmaturret_fire", *kTurretEmitter = "a_turret_plasma200_live_emitter";
// The other sort, which only stands there.
constexpr const char *kFlakIdle = "a_flakgun_idle", *kFlakFires = "a_flakgun_fire",
                     *kFlakEmitter = "a_flakgun_emmitter";  // sic
// The speeds zTurret.dll (0x10002940) hands its plasma, units a tick.
constexpr float kTurretStart = 13, kTurretTop = 30;
// Numbers of the lasting noises; an enemy's engine is kEngineLoop and its index.
// Each thing that has many gets its number plus its index; 3 is the rain's.
constexpr int kGunLoop = 1, kStrafeLoop = 2, kWarnLoop = 4, kLockLoop = 5, kEngineLoop = 1000, kDoorLoop = 2000,
              kHumLoop = 3000, kIdleLoop = 4000, kHoverLoop = 5000, kShotLoop = 10000, kLiftLoop = 6000,
              kBeepLoop = 9000;
// A noise number is its base plus an index, so two bases from 1000 up must be at least 1000 apart.
constexpr bool loop_bases_apart() {
    constexpr int bases[] = {kEngineLoop, kDoorLoop, kHumLoop,  kIdleLoop,  kHoverLoop,
                             kLiftLoop,   kBeepLoop, kBoatLoop, kTrainLoop, kShotLoop};
    for (int i = 0; i < 10; ++i)
        for (int j = i + 1; j < 10; ++j)
            if (bases[j] - bases[i] < 1000 && bases[i] - bases[j] < 1000) return false;
    return true;
}
static_assert(loop_bases_apart(), "lasting noise bases from 1000 up overlap");
// zGhostSpider.dll: the wolf spider hands it 200 to jump from, ten seconds make it jump anyway, and its jump is
// the track "ghostspider_jump_path" of its own model. The unload of the wolf spider and the ride on it, in ticks.
constexpr float kGhostJumpAt = 200, kGhostFuse = 1200, kGhostJump = 109, kUnload = 197, kGhostRide = 71;
// zBloodKnight.dll (0x10001920, 0x10001ba0, 0x10004330): its jump and dodge animations, the rest after a dodge and
// how long it goes on without sight of the player.
constexpr float kBloodJump = 101, kBloodDodge = 21, kBloodDodgeRest = 120, kBloodLost = 300;
constexpr float kBloodSight = 600;  // it sees as far as the walls let it: assumed
// The steps between two takes of the Dark Matter rifle's charge, and after how many it is full.
constexpr int kChargeEvery = 15, kChargeSteps = 120;
constexpr int kBrood = 2;  // of one hatch at a time: the one before may still live
// Noise::channel: a new sound on it cuts off the last one.
constexpr int kLeftFoot = 1, kRightFoot = 2, kHit = 3, kWhiff = 4, kShotChannel = 5;
constexpr int kLockSteps = 15;    // zHud: 60 ticks on one target until the reticule locks
constexpr float kLowArmour = 20;  // and it warns from here down
constexpr float kHornReach = 60;  // zTraffic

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

void events_of(const Model& model, const std::string& animation, float from, float to, std::vector<std::string>& out) {
    const auto found = model.tracks.find(animation);
    if (found != model.tracks.end()) events_between(found->second, from, to, out);
    for (const Model& child : model.children) events_of(child, animation, from, to, out);
}

// The events the animation of a model has passed since the last call, over the end of its loop too.
std::vector<std::string> passed(const Model* model, const std::string& animation, float time, bool loops,
                                std::string& last, float& at) {
    std::vector<std::string> out;
    const float length = model ? length_of(*model, animation.c_str()) : 0;
    const float now = length > 0 && loops ? std::fmod(time, length) : time;
    const float from = last == animation ? at : 0;
    last = animation;
    at = now;
    if (length <= 0) return out;
    if (now >= from) {
        events_of(*model, animation, from, now, out);
    } else {
        events_of(*model, animation, from, 1e9f, out);
        events_of(*model, animation, 0, now, out);
    }
    return out;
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

Dat battle_tables(const std::string& game, Difficulty difficulty) {
    ZipArchive tables(game + "/Data/dat.zip");
    Dat dat = read_dat(tables.read(values_file(difficulty)));
    // Easy and Hard lack these lines, there the scripts take their own values (zTitan.dll 0x100014df and 0x100018bf,
    // zAPC.dll 0x1000167a).
    for (const char* titan : {"zTitan (Police)", "zTitan (Military)"}) {
        dat[titan].emplace("Hand Attack Range", "50");
        dat[titan].emplace("Punch Damage", "2");
    }
    dat["zAPC"].emplace("Death Sound", "v_m99_death");
    const Dat destructibles = read_dat(tables.read("szDestructible.dat"));
    dat.insert(destructibles.begin(), destructibles.end());
    return dat;
}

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

namespace {

// What an enemy's shot plays, over which part of it (the widow's gun is a thing of its own).
Overlay shot_overlay(const std::string& script, float since) {
    static const struct {
        const char *script, *animation, *from;
    } kShots[] = {{"zpiranha", "a_pirahna_shoot_fire", "a_pir_live_mid"},
                  {"zsentinel1", "regulator_weapon_fire", "a_reg_live_torso_mid"},
                  {"zjammer", "a_jammer_fireweap_fire", "a_jammer_live_mid"},
                  {"zblackwidow", "blackwidow_fire_weapon", "cylinder01"},
                  {"ztank", "fire", "v_m99_live_barrel"},
                  {"zcommando", "commando_shooting", "a_commando_muzzle_flash"}};
    Overlay over;
    for (const auto& shot : kShots)
        if (script == shot.script) {
            over.animation = shot.animation;
            over.from = shot.from;
            over.time = since;
            over.weight = 1;
            over.shot = true;
        }
    return over;
}

}  // namespace

bool battle_moves(const Instance& instance) {
    const std::string& s = instance.script;
    // Triggers are never drawn: their script hides them.
    return is_enemy(s) || is_pickup(s) || s == "zdestructible" || s == "ztrigger" || s == "zdoor" || s == "zbuilding" ||
           s == "zwalker" || s == "ztraffic" || s == "zhover" || s == "zanimplayer" || s == "zsds" || s == "zconvoy" ||
           s == "zwarninglights" || s == "ztrain" || s == "zdropship" || s == "zmanta" || s == "zzeppelin" ||
           s == "zboss3" || s == "zboss4" || s == "zboss5" || s == "zdarktarget";
}

namespace {

// What a shot leaves where it ends: a hit effect or explosion and, on a wall, a scorch mark ("": none). As the scripts
// zBullet, zPlasmaBullet, zRocket, zTitanCluster and the guns that set them up name them; which streak of an enemy
// bursts into e_explosion_firestreak is assumed from zFirestreak.
// On water it ends in an effect of its own, without a mark, and hurts nobody around ("": it just goes under). A script
// that does not know water (zFirestreak) bursts there as on a wall; nullptr: a beam, which goes through (assumed).
struct Impact {
    const char* shot;
    bool mine;
    const char *burst, *mark, *water;
};
constexpr const char *kAsOnWalls = "wall", *kWaterBlast = "e_explosion_water";
constexpr Impact kImpacts[] = {
    {"w_avenger_bullet01", true, "w_avenger_hitfx", "w_avenger_patch", "w_avenger_water_hitfx"},
    {"w_ironroar_bullet", true, "w_ironroar_hitfx", "w_ironroar_patch", "w_ironroar_water_hitfx"},
    {"w_ironroar_bullet", false, "e_spark_center", "w_ironroar_patch", ""},
    {"w_boss2_plasma_bullet", false, "w_boss2_plasma_hit", "w_boss2_plasma_patch", "w_plasma200_water_hitfx"},
    {"w_boss3_plasmarepeater_bullet", false, "w_boss3_plasmarepeater_hit", "w_siegecannon_patch", ""},
    {"w_boss2_rocket_bullet", false, "e_explosion_core", "w_boss2_rocket_patch", "e_explosion_water"},
    {"w_plasma200_bullet", true, "w_plasma200_hit", "w_plasma200_patch", "w_plasma200_water_hitfx"},
    {"w_plasma200_bullet", false, "w_jammer_hitfx", "w_plasma200_patch", ""},
    {"w_arbiter_bullet", false, "w_arbiter_hit", "w_arbiter_patch", ""},
    {"w_cyclone_bullet", true, "w_cyclone_hitfx", "w_cyclone_patch", "w_cyclone_water_hitfx"},
    {"w_plasmarail_core", true, "w_plasmarail_hit", "w_plasmarail_patch", "w_plasmarail_water_hitfx"},
    {"w_plasma400_railcore", true, "w_plasma400_hitfx", "w_plasma400_patch", "w_plasma400_water_hitfx"},
    {"w_plasma400_railcore", false, "w_plasma400_hitfx", "w_plasma400_patch", ""},
    {"w_dmat_bullet", true, "w_dmat_hitfx", "w_dmat_patch", kAsOnWalls},
    {"w_dmat_bullet", false, "w_dmat_hitfx", "w_dmat_patch", kAsOnWalls},
    {"w_shivaswarm_bullet", false, kRocketBlast, "w_shrieker_patch", kWaterBlast},
    {"w_siegecannon_bullet", true, "e_explosion_siegecannon", "w_siegecannon_patch", "e_explosion_siegewater"},
    {"w_siegecannon_bullet", false, "e_explosion_siegecannon", "w_siegecannon_patch", "e_explosion_siegewater"},
    {"w_zulu_bullet", true, kRocketBlast, "w_shrieker_patch", kWaterBlast},
    {"w_plasmaburst_bullet", true, "w_plasmaburst_hit", "w_plasmaburst_patch", "w_plasma200_water_hitfx"},
    {"w_plasmaburst_bullet", false, "w_plasmaburst_hit", "w_plasmaburst_patch", ""},
    {"w_plasmaburst_cbullet", true, "w_plasmaburst_hit", "w_plasmaburst_patch", "w_plasma200_water_hitfx"},
    {"w_plasmaburst_cbullet", false, "w_plasmaburst_hit", "w_plasmaburst_patch", ""},
    {"w_shrieker_bullet", true, kRocketBlast, "w_shrieker_patch", kWaterBlast},
    {"w_shrieker_bullet", false, kRocketBlast, "w_shrieker_patch", kWaterBlast},
    {"w_stonedog_bullet", true, kRocketBlast, "w_shrieker_patch", kWaterBlast},
    {"w_valhalla_bullet", true, kRocketBlast, "w_shrieker_patch", kWaterBlast},
    {"w_valhalla_submunition", true, "e_explosion_core", "w_shrieker_patch", kWaterBlast},
    {"w_m99_rail", false, "w_m99_hitfx", "", nullptr},
    {"e_spark_a", false, "e_spark_center", "w_ironroar_patch", ""},
    {"w_firestreak_bullet", false, "e_explosion_firestreak", "", kAsOnWalls},
    {"w_titan_firestreak", false, "e_explosion_firestreak", "", kAsOnWalls},
    // ponytail: at water a torpedo goes off; the original's runs on under it, and no level arms a gunship with one.
    {"w_torpedo_bullet", false, "e_explosion_core", "w_shrieker_patch", kWaterBlast},
    {"w_hyena_bomb_bullet", false, "e_explosion_hyenabomb", "w_shrieker_patch", ""},
    {"e_spark_streak_a", false, "e_spark_commando", "w_ironroar_patch", ""},
    {"w_titan_railcore", false, "w_titanrail_hitfx", "", nullptr},
    {"titan streak", false, "e_explosion_core", "w_shrieker_patch", kWaterBlast},
};
const Impact* impact_of(const Shot& shot) {
    const std::string key = shot.as ? shot.as : shot.model;
    for (const Impact& impact : kImpacts)
        if (key == impact.shot && shot.mine == impact.mine) return &impact;
    return nullptr;
}
// What the scripts zRocket, zGuidedRocket and zTitanCluster leave behind their rockets: a piece every other step, full
// for 36 ticks, then fading.
struct Trail {
    const char *shot, *model;
    float fade;  // a tick
};
constexpr Trail kTrails[] = {
    {"w_shrieker_bullet", "w_rockettrail_medium", 0.005f},
    {"w_stonedog_bullet", "w_rockettrail_large", 1.0f / 350},
    {"w_valhalla_bullet", "w_rockettrail_large", 1.0f / 350},
    {"w_valhalla_submunition", "w_rockettrail_medium", 0.005f},
    {"titan streak", "w_rockettrail_medium", 1.0f / 350},
    {"w_shivaswarm_bullet", "w_shivaswarm_trail", 1.0f / 350},
    {"w_boss2_rocket_bullet", "w_rockettrail_medium", 1.0f / 350},
    {"w_siegecannon_bullet", "w_rockettrail_large", 1.0f / 350},
    {"w_zulu_bullet", "w_rockettrail_large", 1.0f / 350},
};
constexpr float kTrailHold = 36, kRailHold = 5, kRailFade = 0.05f;
constexpr size_t kMostMarks = 64;   // assumed
constexpr size_t kTroopers = 6;     // assumed: as many of a dropship's troopers as stand at once
constexpr float kPlayedEyes = 40;   // above the feet, from where a camera scene has the mech aim
constexpr float kPlayedSpread = 6;  // how far a shot of a camera scene goes past its target, each way
constexpr float kMuzzleTicks = 16;  // the guns' animation "fire" is 15 long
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

int steps_in(float seconds) {
    return std::max(1, static_cast<int>(std::ceil(seconds * kStepsPerSecond - 0.001f)));
}

}  // namespace

std::vector<std::string> Battle::effect_models() {
    std::vector<std::string> out = {"e_explosion_aircar",
                                    "e_explosion_aircar_01",
                                    "e_explosion_core",
                                    "e_explosion_corew",
                                    kCarBlast,
                                    "e_slavestomp_wave",
                                    "a_commando_blood",
                                    "w_slave_punchsparks",
                                    "w_m99_rail",
                                    "w_titan_railcore",
                                    "e_explosion_sds",
                                    "e_sds_fire",
                                    "e_boss3_joinfx",
                                    "w_boss5_siesmicwave",
                                    "e_explosion_default",  // of a turret
                                    "w_valhalla_separation"};
    for (const Trail& trail : kTrails) out.push_back(trail.model);
    for (const Impact& impact : kImpacts) {
        out.push_back(impact.burst);
        if (*impact.mark) out.push_back(impact.mark);
        if (impact.water && *impact.water && impact.water != kAsOnWalls) out.push_back(impact.water);
    }
    return out;
}

const std::vector<std::string>& Battle::shot_models() {
    static const std::vector<std::string> kModels = {"w_avenger_bullet01",
                                                     "w_ironroar_bullet",
                                                     "w_plasma200_bullet",
                                                     "w_shrieker_bullet",
                                                     "w_stonedog_bullet",
                                                     "w_firestreak_bullet",
                                                     "w_titan_firestreak",
                                                     "e_spark_streak_a",
                                                     "w_plasmaburst_bullet",
                                                     "w_plasmaburst_cbullet",
                                                     "w_cyclone_bullet",
                                                     "w_plasmarail_core",
                                                     "w_arbiter_bullet",
                                                     "w_torpedo_bullet",
                                                     "w_hyena_bomb_bullet",
                                                     "w_valhalla_bullet",
                                                     "w_valhalla_submunition",
                                                     "w_boss2_plasma_bullet",
                                                     "w_boss2_rocket_bullet",
                                                     "w_shivaswarm_bullet",
                                                     "w_plasma400_railcore",
                                                     "e_spark_a",
                                                     "w_boss3_plasmarepeater_bullet",
                                                     "w_siegecannon_bullet",
                                                     "w_zulu_bullet",
                                                     "w_dmat_bullet",
                                                     "w_boss5_slug_bullet",
                                                     "w_boss5_homingmissle_bullet"};
    return kModels;
}

Battle::Battle(const Dat& dat, const std::vector<Instance>& moving, const std::function<Box(const std::string&)>& box,
               const std::function<const Instance*(const std::string&)>& find, const std::vector<Instance>& placed,
               const std::function<const Model*(const std::string&)>& model,
               const std::function<float(const std::string&)>& seconds) {
    dat_ = dat;
    find_model_ = model;
    if (model) messages_ = Messages(placed, model, seconds);
    if (model) mech_ = model("a_slave0_live");
    if (model) {
        float end = 0;
        for (const char* name :
             {"w_avenger_gun", "w_ironroar_gun", "w_cyclone_gun", "w_plasma200_gun", "w_plasmaburst_gun",
              "w_plasmarail_gun", "w_plasma400_gun", "w_siegecannon_gun", "w_dmat_gun"})
            if (const Model* gun = model(name)) {
                const Vec3 emitter = emitter_of(*gun, end);
                tips_[name] = {emitter.x, emitter.y, end};
            }
        const char* const launchers[] = {"w_shrieker_gun", "w_stonedog_gun", "w_valhalla_gun", "w_zulu_gun"};
        for (int i = 0; i < 4; ++i)
            if (const Model* launcher = model(launchers[i])) mouths_[i] = emitter_of(*launcher, end);
    }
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
    // zSpecialEffect.dll: one that lies in the level goes on for as long as the level does, as the fire pot of m14_c.
    for (const auto* list : {&placed, &moving})
        for (const Instance& instance : *list)
            if (instance.script == "zspecialeffect")
                fires_.push_back({instance.name,
                                  {instance.matrix.m[12], instance.matrix.m[13], instance.matrix.m[14]},
                                  -1e9f,
                                  static_cast<uint32_t>(fires_.size()),
                                  kFireWarm,
                                  {}});
    avenger_.damage = number(dat, "zAvenger", "BulletDamage");
    avenger_.bullet(number(dat, "zAvenger", "BulletSpeed"));
    avenger_.delay = number(dat, "zAvenger", "FireDelayS");
    iron_roar_.damage = number(dat, "zIronRoar", "BulletDamage");
    iron_roar_.bullet(number(dat, "zIronRoar", "BulletSpeed"));
    iron_roar_.delay = number(dat, "zIronRoar", "FireDelay");
    // zCyclone.dll (0x10001310) and zPlasmaRailCannon.dll (0x10001300). Both cast a ray in the original.
    // ponytail: here both are bullets so fast (100 a tick, the Cyclone's "BulletSpeed") that nothing gets away. The
    // made-up tables of some tests have no section for them.
    if (dat.count("zCyclone")) {
        cyclone_.damage = number(dat, "zCyclone", "BulletDamage");
        cyclone_.bullet(number(dat, "zCyclone", "BulletSpeed"));
        cyclone_.delay = number(dat, "zCyclone", "FireDelay");
    }
    if (dat.count("zPlasmaRailCannon")) {
        rail_gun_.damage = number(dat, "zPlasmaRailCannon", "Damage");
        rail_gun_.bullet(100);
        rail_gun_.delay = number(dat, "zPlasmaRailCannon", "FireDelay");
    }
    // zSiegeCannon.dll (0x10001330): a heavy shell that falls on its way ("BulletGravity" a tick, as the speed)
    // and blows up where it lands.
    if (dat.count("zSiegeCannon")) {
        siege_.damage = number(dat, "zSiegeCannon", "BulletDamage");
        siege_.bullet(number(dat, "zSiegeCannon", "BulletSpeed"));
        siege_.gravity = number(dat, "zSiegeCannon", "BulletGravity") * Player::kTicks;
        siege_.delay = number(dat, "zSiegeCannon", "FireDelay");
        siege_.splash = number(dat, "zSiegeCannon", "Explosion Damage");
        siege_.splash_radius = number(dat, "zSiegeCannon", "Explosion Radius");
    }
    // zZuluMEMS.dll (0x10001400, 0x10002360): guided rockets that start at 2 and reach their speed in 60 ticks.
    // ponytail: one rocket a shot at what is aimed at; the original marks up to 14 targets while the key is held
    // and then lets one loose at each.
    if (dat.count("zZulu")) {
        zulu_.damage = number(dat, "zZulu", "MissileDamageGuided");
        zulu_.rocket(2, number(dat, "zZulu", "MissileSpeed"), 60);
        zulu_.delay = number(dat, "zZulu", "FireDelay");
        zulu_.splash = number(dat, "zZulu", "MissileSplatterDamage");
        zulu_.splash_radius = number(dat, "zZulu", "MissileSplatterRadius");
    }
    // zPlasma400.dll (0x10001310): while it burns, "BeamDamage" every "DamageDelay" ticks.
    // ponytail: here a bullet too, one every second step with the damage of that time.
    if (dat.count("zPlasma400")) {
        constexpr float kEvery = 2 * Player::kTicks;
        beam_gun_.damage = number(dat, "zPlasma400", "BeamDamage") * kEvery / number(dat, "zPlasma400", "DamageDelay");
        beam_gun_.bullet(100);
        beam_gun_.delay = kEvery / (Player::kTicks * kStepsPerSecond);
    }
    // zDmatRifle.dll (0x10001540): damage and blast of one step of its charge.
    if (dat.count("zDmatRifle")) {
        dmat_.damage = number(dat, "zDmatRifle", "BulletDamage");
        dmat_.bullet(number(dat, "zDmatRifle", "BulletSpeed"));
        dmat_.delay = number(dat, "zDmatRifle", "FireDelay");
        dmat_.splash = number(dat, "zDmatRifle", "Explostion Damage");  // sic
        dmat_.splash_radius = number(dat, "zDmatRifle", "Explostion Radius");
    }
    plasma_.damage = number(dat, "zPlasma200", "ShotDamage");
    plasma_.plasma(number(dat, "zPlasma200", "ShotStartSpeed"), number(dat, "zPlasma200", "ShotMaxSpeed"),
                   kPlasmaClimb);
    plasma_.delay = number(dat, "zPlasma200", "FireDelay");
    // zPlasmaBurstCannon.dll (0x10001660); the bolts fly as zPlasmaBullet's. The made-up tables of some tests have no
    // section for it.
    if (dat.count("zPlasmaBurst")) {
        burst_.damage = number(dat, "zPlasmaBurst", "ShotDamage");
        burst_.plasma(number(dat, "zPlasmaBurst", "ShotStartSpeed"), number(dat, "zPlasmaBurst", "ShotMaxSpeed"),
                      kPlasmaClimb);
        burst_.delay = number(dat, "zPlasmaBurst", "FireDelay");
    }
    // Both launchers' scripts hold the start and the time themselves (zShrieker.dll 0x10001600, zStoneDog.dll
    // 0x100021d0).
    shrieker_.damage = number(dat, "zShrieker", "MissileDamage");
    shrieker_.rocket(2, number(dat, "zShrieker", "MissileSpeed"), 80);
    shrieker_.delay = number(dat, "zShrieker", "FireDelay");
    shrieker_.splash = number(dat, "zShrieker", "MissileSplatterDamage");
    shrieker_.splash_radius = number(dat, "zShrieker", "MissileSplatterRadius");

    // Only a level that has the gun needs its values.
    for (const Instance& instance : moving) {
        if (instance.script != "zstonedog") continue;
        stone_dog_.damage = number(dat, "zStoneDog", "MissileDamageDumb");
        stone_dog_.rocket(2, number(dat, "zStoneDog", "missilespeed"), 70);
        stone_dog_.delay = number(dat, "zStoneDog", "FireDelay");
        stone_dog_.splash = number(dat, "zStoneDog", "MissileSplatterDamage");
        stone_dog_.splash_radius = number(dat, "zStoneDog", "MissileSplatterRadius");
        break;
    }

    // zValhalla (0x10001350): a missile of constant speed that comes apart into falling pieces. Carried into a level
    // without one lying about, so read always.
    if (dat.count("zValhalla")) {
        const float speed = number(dat, "zValhalla", "MissileSpeed");
        valhalla_.damage = number(dat, "zValhalla", "MissileDamage");
        valhalla_.rocket(speed, speed, 1);
        valhalla_.delay = number(dat, "zValhalla", "FireDelay");
        valhalla_.splash = number(dat, "zValhalla", "SplitExplosionDamage");
        valhalla_.splash_radius = number(dat, "zValhalla", "SplitExplosionRadius");
        pieces_ = valhalla_;
        pieces_.damage = number(dat, "zValhalla", "SubMissileDamage");
        pieces_.gravity = number(dat, "zValhalla", "SubMissileGravity") * Player::kTicks * Player::kTicks;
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

    // What a falling building throws out, one of these.
    const char* const kGirders[] = {"w_slavepipe", "p_girder_01", "p_girder_02", "p_girder_03"};
    int buildings = 0;
    for (size_t i = 0; i < moving.size(); ++i) {
        const Instance& instance = moving[i];
        if (instance.script == "zdoor") {
            doors_.push_back({i, ZDoor(instance, model ? model(instance.name) : nullptr), {}, -1});
            doors_.back().aperture = word(instance, 4) == 1;
            continue;
        }
        if (instance.script == "zanimplayer" && (instance.flags & kInstanceHidden) == 0) {
            if (const Model* found = model ? model(instance.name) : nullptr)
                lifts_.push_back({i,
                                  ZAnimPlayer(instance, *found),
                                  {},
                                  -1,
                                  ZBuilding::text(instance, 12),
                                  ZBuilding::text(instance, 20)});
            continue;
        }
        if (instance.script == "zconvoy") {
            const Instance* path = path_of(instance, find);
            const Model* way = path && model ? model(path->name) : nullptr;
            convoy_.boats.emplace_back(instance, i, way ? ZPath(*path, *way) : ZPath(), std::vector<Ball>{});
            continue;
        }
        if (instance.script == "ztrain") {
            const Instance* path = path_of(instance, find);
            const Model* way = path && model ? model(path->name) : nullptr;
            trains_.emplace_back(instance, i, way ? ZPath(*path, *way) : ZPath());
            trains_.back().blast_damage = number(dat, "zTrain", "Splatter Damage");
            trains_.back().blast_radius = number(dat, "zTrain", "Splatter Radius");
            continue;
        }
        if (instance.script == "zzeppelin") {
            const Instance* path = path_of(instance, find);
            const Model* way = path && model ? model(path->name) : nullptr;
            trains_.push_back(
                Train::zeppelin(instance, i, way ? ZPath(*path, *way) : ZPath(), ZBuilding::text(instance, 8)));
            continue;
        }
        if (instance.script == "zdropship") {
            const Instance* path = find(ZBuilding::text(instance, 2));
            const Model* way = path && model ? model(path->name) : nullptr;
            Train ship = Train::troopship(instance, i, way ? ZPath(*path, *way) : ZPath(),
                                          ZBuilding::text(instance, 22), lower(ZBuilding::text(instance, 10)));
            ship.health = ship.full = number(dat, ship.section, "Health");
            ship.blast_damage = number(dat, ship.section, "Splatter Damage");
            ship.blast_radius = number(dat, ship.section, "Splatter Radius");
            ship.body = model ? model(instance.name) : nullptr;
            trains_.push_back(ship);
            continue;
        }
        if (instance.script == "zmanta") {
            const auto route = [&](size_t word_at) {
                const Instance* path = find(ZBuilding::text(instance, word_at));
                const Model* way = path && model ? model(path->name) : nullptr;
                return way ? ZPath(*path, *way) : ZPath();
            };
            Train manta = Train::carrier(instance, i, route(9), route(26), ZBuilding::text(instance, 18));
            manta.health = number(dat, manta.section, "Health");
            manta.blast_damage = number(dat, manta.section, "Radius Damage");
            manta.blast_radius = number(dat, manta.section, "Radius");
            trains_.push_back(manta);
            continue;
        }
        if (instance.script == "zwarninglights") {
            warning_lights_.emplace_back(instance, i);
            continue;
        }
        if (instance.script == "zsds") {
            const ZSds sds(instance);
            Prop prop;
            prop.moving = i;
            prop.health = prop.full = std::max(sds.health, 1.0f);
            prop.sends = sds.sends;
            prop.at = {instance.matrix.m[12], instance.matrix.m[13], instance.matrix.m[14]};
            prop.sound = named("zSDS", "Death Sound");
            prop.explosion = named("zSDS", "Explosion Template");
            hatches_.push_back({props_.size(), i, sds, model ? model(instance.name) : nullptr, instance.matrix});
            props_.push_back(prop);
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
                prop.ambient = ambient(instance, dat);
                prop.takes_splash = takes_splash(instance, dat);
                const WreckBlast blast = wreck_blast(instance, model);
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
                if (word(instance, kDestructibleMode) != 1)
                    prop.explosion = ZBuilding::text(instance, kDestructibleBlast);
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
                const float yaw = std::atan2(instance.matrix.m[1], instance.matrix.m[0]) / kRadians;
                pickups_.push_back(
                    {kGirders[buildings++ % 4], {prop.at.x, prop.at.y, prop.at.z + 35}, yaw, true, true});
            } else {
                prop.shootable = false;
                prop.falls_to = word(instance, ZAnimPlayer::kHears);
                if (const Model* wall = model ? model(instance.name) : nullptr)
                    prop.wait = static_cast<int>(std::ceil(length_of(*wall, "up") / 4));
            }
            prop.health = std::max(prop.health, 1.0f);
            prop.full = prop.health;
            props_.push_back(prop);
            continue;
        }
        const Matrix& m = instance.matrix;
        const Vec3 position = {m.m[12], m.m[13], m.m[14]};
        const float yaw = std::atan2(m.m[1], m.m[0]) / kRadians;
        if (instance.script == "zwalker" || instance.script == "ztraffic" || instance.script == "zhover") {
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
            mover.position = position;
            mover.yaw = yaw;
            ZPath route;
            const Instance* path = path_of(instance, find);
            const Model* way = path && model ? model(path->name) : nullptr;
            if (way) route = ZPath(*path, *way);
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
            mind.besieges = word(instance, 42);
            if (word(instance, 33) == 0) mind.quarry = lower(ZBuilding::text(instance, 34));
            // The second value picks the sort, as the script does.
            const uint32_t sort = word(instance, 1);
            const char* s = sort == 0   ? "zPiranha (Industrial)"
                            : sort == 1 ? "zPiranha (Police)"
                                        : "zPiranha (Military)";
            mind.section = s;
            enemy.health = read(s, "Health");
            mind.gun.damage = read(s, "Shot Damage");
            mind.gun.bullet(read(s, "Shot Speed"));
            mind.shot = "w_ironroar_bullet";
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
            mind.besieges = word(instance, 11);
            // zSentinel1.dll (0x10003bd0): with word 2 zero it goes after the object word 3 names, as zPiranha.dll
            // does with words 33 and 34: the endoskeletons of the twelfth mission.
            if (word(instance, 2) == 0) mind.quarry = lower(ZBuilding::text(instance, 3));
            // Word 1 picks the military one, its values and its sounds (zSentinel1.dll 0x100014bf, 0x10001ca0).
            const bool military = word(instance, 1) != 0;
            const char* s = military ? "zSentinel1 (Military)" : "zSentinel1 (Industrial)";
            mind.section = s;
            enemy.health = read(s, "Health");
            mind.gun.damage = read(s, "Missile Damage");
            // "Acceleration" is the time to the top speed, in seconds (zSentinel1.dll 0x1000158a).
            // The military one asks for "Missile Speed", which the file lacks: 2 holds (0x100018c3).
            mind.gun.rocket(military ? 2.0f : read(s, "Missile Start Speed"), read(s, "Missile Max Speed"),
                            read(s, "Missile Acceleration") * Player::kTicks * kStepsPerSecond);
            mind.gun.splash = read(s, "Missile Splatter Damage");
            mind.gun.splash_radius = read(s, "Missile Splatter Radius");
            mind.shot = "w_shrieker_bullet";
            // "Shot Delay" is the pause between two salvos (0x10005a15), "Shot Delay2" the one between the shots of a
            // salvo (0x10005572). The floor stands for putting the gun away and drawing it again.
            mind.delay_min = std::max(read(s, "Shot Delay Min"), 0.3f);
            mind.delay_max = read(s, "Shot Delay Max");
            mind.burst_delay_min = read(s, "Shot Delay2 Min");
            mind.burst_delay_max = read(s, "Shot Delay2 Max");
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
        } else if (instance.script == "zjammer") {
            wakes = 6, dies = 7;
            // Word 2 says how it takes its path, word 3 whether it moves by itself, word 4 from how far on it chases.
            // ponytail: it does not chase.
            mind.jammer = ZJammer(word(instance, 0) == 1, word(instance, 3) != 0, field(instance, 5, 100),
                                  model ? model(instance.name) : nullptr);
            // Word 0 picks the military one: those the Nemesis lets out.
            const char* s = word(instance, 0) == 1 ? "zJammer (Military)" : "zJammer (Industrial)";
            mind.section = s;
            enemy.health = read(s, "Health");
            mind.gun.damage = read(s, "Shot Damage");
            mind.gun.plasma(read(s, "Shot Start Speed"), read(s, "Shot Max Speed"), kPlasmaClimb);
            mind.gun.splash = read(s, "Plasma Splatter Damage");
            mind.gun.splash_radius = read(s, "Plasma Splatter Radius");
            mind.shot = "w_plasma200_bullet";
            mind.delay_min = read(s, "Shot Delay Min");
            mind.delay_max = read(s, "Shot Delay Max");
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
        } else if (instance.script == "zblackwidow") {
            wakes = 8, dies = 9;
            // Word 4 says how she takes her path, the events path_loose, path_strict and path_reactive change it.
            mind.climbs = static_cast<int>(word(instance, 4));
            // Word 1 makes her a recluse, with its own settings (zBlackWidow.dll 0x100016e0).
            const char* s = word(instance, 1) != 0 && dat.count("zBlackWidow (Recluse)") ? "zBlackWidow (Recluse)"
                                                                                         : "zBlackWidow (Industrial)";
            mind.section = s;
            enemy.health = read(s, "Health");
            mind.gun.damage = read(s, "Shot Damage");
            mind.gun.bullet(read(s, "Shot Speed"));
            mind.shot = "w_ironroar_bullet";
            // The script asks for "BW Shot Delay ..." which the file lacks: its own values hold.
            mind.delay_min = 2, mind.delay_max = 6;
            mind.burst_delay_min = 0.25f, mind.burst_delay_max = 0.5f;
            mind.burst_min = static_cast<int>(read(s, "Num Shots Min"));
            mind.burst_max = static_cast<int>(read(s, "Num Shots Max"));
            mind.keep_far = field(instance, 6, 300);
            mind.keep_near = field(instance, 7, 100);
            mind.range = field(instance, 30, 300);
            mind.spread = field(instance, 31, 0);
            mind.rise = field(instance, 32, 0);
            mind.sight = 600;  // assumed, as for the jammer
            mind.speed = read(s, "Pursuit Speed Min") / kStepsPerSecond;
            mind.corpse = true;
            mind.idle = "blackwidow_idle";
            mind.forward = "blackwidow_ag_crawl";
            mind.backward = "blackwidow_agr_crawl_back";
            mind.fire = "blackwidow_idle";
            mind.death = "blackwidow_death2";
        } else if (instance.script == "ztank") {
            wakes = 11, dies = 22;
            mind.section = "zTank";
            enemy.health = read("zTank", "Health");
            // The script reads Shot Speed and Shot Gravity too and does not use them: its beam hits at once.
            mind.gun = {read("zTank", "Shot Damage")};
            mind.tank = ZTank(field(instance, 18, 360), field(instance, 19, 360), field(instance, 20, 2800));
            mind.delay_min = read("zTank", "Shot Delay Min");
            mind.delay_max = read("zTank", "Shot Delay Max");
            mind.sight = field(instance, 21, 600);
            mind.keep_far = field(instance, 17, 200);
            mind.keep_near = 100;  // the file has no distance: assumed
            mind.speed = read("zTank", "Pursuit Speed Min") / kStepsPerSecond;
            mind.idle = mind.forward = mind.backward = mind.fire = mind.death = "idle";
        } else if (instance.script == "zapc") {
            wakes = 14;
            mind.section = "zAPC";
            enemy.health = read("zAPC", "Health");
            // It names no speed to its streaks (zAPC.dll 0x10002e60), they have their own. Words 11 and 12: how far
            // beside the player each of a volley goes, along the world's x and y.
            mind.gun.damage = kFireStreakDamage;
            mind.gun.bullet(read("zFirestreak", "startspeed"));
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
        } else if (instance.script == "zarbiter") {
            // zArbiter.dll (0x100012b0): word 0 the sort, 4 to 7 its distances, 8 the number that wakes it, 9 the one
            // it sends when it dies, 19 how far it sees, 20 what it gives up.
            wakes = 8, dies = 9;
            const char* s = word(instance, 0) == 0 ? "zArbiter (Police)" : "zArbiter (Military)";
            mind.section = s;
            enemy.health = read(s, "Health");
            enemy.armour = read(s, "Shield Health");
            mind.gun.damage = read(s, "Shot Damage");
            mind.gun.bullet(read(s, "Shot Speed"));
            mind.gun.splash = mind.gun.damage;
            mind.gun.splash_radius = read(s, "Shot Damage Radius");
            mind.shot = "w_arbiter_bullet";
            mind.delay_min = read(s, "Shot Delay Min");
            mind.delay_max = read(s, "Shot Delay Max");
            mind.burst_delay_min = read(s, "Shot Delay2 Min");
            mind.burst_delay_max = read(s, "Shot Delay2 Max");
            mind.burst_min = mind.burst_max = 3;
            mind.death_radius = read(s, "Death Radius");
            mind.death_damage = read(s, "Death Radius Damage");
            mind.sight = field(instance, 19, 400);
            // ponytail: which of the four distances is which is assumed; the original also strafes on paths of its own
            // model and dashes behind its shield, here it closes in fast from far and hits with the shield.
            mind.keep_far = field(instance, 6, 300);
            mind.keep_near = field(instance, 7, 100);
            mind.speed = read(s, "Forward Max Speed");
            mind.dash = read(s, "Charge Max Speed");
            mind.dash_from = read(s, "Shield Charge Min Distance");
            mind.punch_range = enemy.radius + 20;
            mind.punch_damage = read(s, "Shield Damage");
            mind.idle = "a_arbiter_idle";
            mind.forward = "a_arbiter_run";
            mind.backward = "a_arbiter_slideback";
            mind.fire = "a_arbiter_fireweap_idle";
            static const char* const kFalls[] = {"a_arbiter_death", "a_arbiter_death2", "a_arbiter_death3"};
            mind.death = kFalls[enemies_.size() % 3];
        } else if (instance.script == "ztitan") {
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
        } else if (instance.script == "zraider") {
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
        } else if (instance.script == "zslave1") {
            // zSlave1.dll (0x100012b0): 40 words, see docs/exploration.md.
            const char* s = "zSlave1";
            mind.section = s;
            ZSlave& slave = mind.slave;
            slave.second = word(instance, 0) != 0;
            enemy.health = read(s, slave.second ? "Slave2 Health" : "Slave1 Health");
            wakes = word(instance, 1) != 0 ? 10 : 0, dies = 11;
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
            mind.punch_range = read(s, "Hand Attack Range");
            mind.punch_damage = read(s, "Punch Damage");
            mind.death_radius = read(s, "Death Radius");
            mind.death_damage = read(s, "Death Radius Damage");
            mind.corpse = true;
            mind.idle = slave.second ? "slave2_idle01" : "slave1_idle01";
            mind.forward = slave.second ? "slave2_walk" : "slave1_walk";
            mind.backward = slave.second ? "slave2_walk_backwards" : "slave1_walk_backwards";
            mind.run = slave.second ? "slave2_run" : "slave1_run";
            mind.death = slave.second ? "slave2_death" : "slave1_death";
        } else if (instance.script == "zbloodknight") {
            // zBloodKnight.dll (0x100012b0): word 0 nothing for one that hides until the number in word 5 comes,
            // word 1 how it takes its path (1 loose), words 2 to 4 whether, from how far on and up to where it runs
            // after the player, word 6 the number it sends when it dies. It never fires: it jumps on the mech.
            const char* s = "zBloodKnight";
            mind.section = s;
            enemy.health = read(s, "Health");
            wakes = word(instance, 0) == 0 ? 5 : 0, dies = 6;
            enemy.away = word(instance, 0) == 0;
            mind.parasite.loose = word(instance, 1) == 1;
            if (word(instance, 2) != 0) mind.keep_far = field(instance, 3, 100);
            mind.keep_near = field(instance, 4, 100);
            mind.speed = between(read(s, "Pursuit Speed Min"), read(s, "Pursuit Speed Max")) / kStepsPerSecond;
            mind.ghost.rest_min = read(s, "Jump Delay Min") * Player::kTicks * kStepsPerSecond;
            mind.ghost.rest_max = read(s, "Jump Delay Max") * Player::kTicks * kStepsPerSecond;
            mind.ghost.attach = read(s, "Weld Timeout") * Player::kTicks * kStepsPerSecond;
            mind.ghost.rest = between(mind.ghost.rest_min, mind.ghost.rest_max);
            mind.idle = "a_bloodknight_idle";
            mind.forward = mind.backward = "a_bloodknight_run_forward";
            mind.death = "a_bloodknight_idle";  // it goes to pieces at once
        } else if (instance.script == "zumberknight") {
            // zUmberKnight.dll (0x100012b0): 32 words, see docs/exploration.md.
            const char* s = word(instance, 0) == 0 ? "zUmberKnight (Military)" : "zUmberKnight (Sovkhan)";
            mind.section = s;
            enemy.health = read(s, "Health");
            mind.gun.damage = read(s, "Shot Damage");
            mind.gun.bullet(read(s, "Shot Speed"));
            mind.gun.gravity = read(s, "Shot Gravity") * Player::kTicks;
            mind.gun.splash = 10.5f, mind.gun.splash_radius = 50;  // the script's own
            mind.shot = "w_siegecannon_bullet";
            mind.delay_min = read(s, "Shot Delay Min");
            mind.delay_max = read(s, "Shot Delay Max");
            const uint32_t way = word(instance, 20);  // 1, 2 and 4: it waits and then follows its path
            wakes = way == 1 || way == 2 || way == 4 ? 18 : 0, dies = 19;
            mind.range = mind.sight = field(instance, 12, 1000);
            mind.spread = field(instance, 13, 10);
            mind.rise = field(instance, 14, 10);
            if (word(instance, 15) != 0) mind.knight.chase = field(instance, 16, 200);
            mind.knight.turn = read(s, "Turn Rate") * Player::kTicks;
            mind.speed = 3;  // assumed, as a piranha's
            mind.corpse = true;
            mind.idle = "a_umber_idle";
            mind.forward = mind.backward = "a_umber_run";
            mind.fire = "a_umber_fireweap";
            mind.death = "a_umber_death";
        } else if (instance.script == "zshiva") {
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
        } else if (instance.script == "zembryo") {
            mind.embryo = ZEmbryo(instance);
            enemy.health = mind.embryo.health;
            enemy.friendly = true;
            enemy.away = true;
            mind.flies = true;  // its path holds it, no floor
            mind.corpse = true;
        } else if (instance.script == "zturret" && word(instance, 0) != 0) {
            // zTurret.dll (0x100012b0): word 0 is nothing for a plasma turret, else a flak gun. It lobs bursts of
            // bullets and one hit breaks it.
            mind.section = "zTurret";
            enemy.health = read("zTurret", "Flak Turret Health");
            mind.gun.damage = read("zTurret", "Flak Shot Damage");
            mind.gun.bullet(read("zTurret", "Flak Shot Speed"));
            mind.gun.gravity = read("zTurret", "Flak Shot Gravity") * Player::kTicks;  // a tick, as the speed
            mind.shot = "e_spark_a";
            mind.delay_min = mind.delay_max = read("zTurret", "Flak Shot Delay");
            mind.burst_delay_min = mind.burst_delay_max = read("zTurret", "Flak Shot Delay2");
            mind.burst = mind.burst_min = mind.burst_max = static_cast<int>(read("zTurret", "Flak Num Shots"));
            mind.tank = ZTank(field(instance, 1, 360), field(instance, 2, 120), field(instance, 3, 360));
            mind.sight = field(instance, 4, 550);
            mind.range = field(instance, 5, 500);
            mind.up = true;
            mind.idle = mind.forward = mind.backward = mind.fire = mind.death = kFlakIdle;
        } else if (instance.script == "zturret") {
            // The plasma turrets of the Nemesis: one that is part of another thing does not occur yet.
            mind.section = "zTurret";
            enemy.health = read("zTurret", "Plasma Turret Health");
            mind.gun.damage = read("zTurret", "Plasma Shot Damage");
            mind.gun.plasma(kTurretStart, kTurretTop, kPlasmaClimb);
            mind.gun.splash = read("zTurret", "Plasma Splatter Damage");
            mind.gun.splash_radius = read("zTurret", "Plasma Splatter Radius");
            mind.shot = "w_plasma200_bullet";
            mind.delay_min = mind.delay_max = read("zTurret", "Plasma Shot Delay");
            mind.burst_delay_min = mind.burst_delay_max = read("zTurret", "Plasma Shot Delay2");
            mind.burst_min = mind.burst_max = static_cast<int>(read("zTurret", "Plasma Num Shots"));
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
        } else if (instance.script == "zhyena") {
            wakes = 17;
            mind.section = "zHyena";
            mind.hyena = ZHyena(instance);
            enemy.health = ZHyena::kHealth;
            enemy.away = true;
            mind.gun.damage = kFireStreakDamage;
            mind.gun.bullet(read("zFirestreak", "startspeed"));
            mind.shot = "w_firestreak_bullet";
            mind.delay_min = read("zHyena", "Shot Delay Min");
            mind.delay_max = read("zHyena", "Shot Delay Max");
            mind.burst_max = static_cast<int>(read("zHyena", "Num Fire Streaks"));
            if (mind.hyena.arms == ZHyena::Weapon::Torpedo) {
                mind.gun = {};
                mind.gun.damage = ZHyena::kTorpedoDamage;
                mind.gun.speed = ZHyena::kTorpedoSpeed;
                mind.gun.gravity = ZHyena::kTorpedoFall;
                mind.gun.splash = ZHyena::kTorpedoSplash;
                mind.gun.splash_radius = ZHyena::kTorpedoSplashRadius;
                mind.shot = "w_torpedo_bullet";
            } else if (mind.hyena.arms == ZHyena::Weapon::Bombs) {
                mind.gun.damage = read("zHyena", "Bomb Damage");
                mind.gun.bullet(read("zHyena", "Bomb Speed"));
                mind.gun.gravity = read("zHyena", "Bomb Gravity") * Player::kTicks;  // a tick, as the speed
                mind.shot = "w_hyena_bomb_bullet";
            }
            mind.sight = mind.hyena.range;
            mind.besieges = mind.hyena.group;
            mind.flies = true;
            mind.idle = mind.forward = mind.backward = mind.fire = mind.death = "idle";
        } else {
            wakes = 4, dies = 5;
            mind.section = "zFireFly";
            enemy.health = read("zFireFly", "Health");
            // The script reads Shot Speed and does not hand it over (zFireFly.dll 0x10003560): its streaks have their
            // own.
            mind.gun.damage = kFireStreakDamage;
            mind.gun.bullet(read("zFirestreak", "startspeed"));
            mind.shot = "w_firestreak_bullet";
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
        if (instance.script == "zwolfspider") {
            // zWolfSpider.dll (0x100012b0): word 0 the sort, 4 and 5 the distances it keeps, 6 the number that wakes
            // it, 7 the one it sends at its death, 16 how near the player has to be for it to let out ghost spiders.
            // It has no weapon of its own.
            wakes = 6, dies = 7;
            const char* s = word(instance, 0) ? "zWolfSpider (Sovkhan)" : "zWolfSpider (Industrial)";
            mind.section = s;
            enemy.health = read(s, "Health");
            // Its table's speeds times 0.012255 a tick.
            mind.speed = (read(s, "Run Speed Min") + read(s, "Run Speed Max")) / 2 * 1.4706f / kStepsPerSecond;
            mind.delay_min = read(s, "Shot Delay Min");
            mind.delay_max = read(s, "Shot Delay Max");
            mind.burst_max = static_cast<int>(read(s, "Max Ghosts Spiders"));
            mind.range = field(instance, 16, 300);
            mind.sight = 600;
            mind.keep_far = field(instance, 4, 300);
            mind.keep_near = field(instance, 5, 100);
            mind.corpse = true;
            mind.idle = mind.fire = "a_wolfspider_idle";
            mind.forward = "a_wolfspider_walk_forward";
            mind.backward = "a_wolfspider_walk_background";  // sic
            mind.death = "a_wolfspider_death1";
        }
        enemy.skin = held_frame(instance);
        const bool boss = instance.script == "ztitan";
        enemy.waits = boss ? mind.titan.wakes : wakes ? word(instance, wakes) : 0;
        mind.last_words = boss ? mind.titan.dies : dies ? word(instance, dies) : 0;
        if (instance.script == "zraider") enemy.waits = mind.raider.wakes, mind.last_words = mind.raider.dies;
        if (instance.script == "zshiva") enemy.waits = mind.shiva.wakes, mind.last_words = mind.shiva.dies;
        if (instance.script == "zembryo") enemy.waits = mind.embryo.starts, mind.last_words = mind.embryo.dies;
        enemy.full = enemy.health;
        // The word of each script that names what it gives up when it dies.
        const size_t item = instance.script == "zblackwidow"    ? 33
                            : instance.script == "zsentinel1"   ? 43
                            : instance.script == "zpiranha"     ? 49
                            : instance.script == "zslave1"      ? 38
                            : instance.script == "zumberknight" ? 30
                            : instance.script == "zbloodknight" ? 30
                            : instance.script == "zjammer"      ? 20
                            : instance.script == "zarbiter"     ? 20
                            : instance.script == "zwolfspider"  ? 20
                                                                : 0;
        if (item) mind.drop = carried_item(word(instance, item));
        if (instance.script == "zraider") mind.drop = carried_item(mind.raider.item);
        if (instance.script == "zshiva") mind.drop = carried_item(mind.shiva.item);
        // zUmberKnight names its path in word 21, behind the name of its target.
        const Instance* path = instance.script != "zumberknight" ? path_of(instance, find)
                               : word(instance, 20) != 0         ? find(lower(ZBuilding::text(instance, 21)))
                                                                 : nullptr;
        const Model* route = path && model ? model(path->name) : nullptr;
        if (route) mind.path = ZPath(*path, *route);
        // Who has a path waits at its start; where the level file puts them is outside the level.
        if (mind.path) enemy.position = mind.path.at(0);
        mind.animation = mind.idle;
        if (instance.script == "ztank")
            mind.wait = static_cast<int>(between(mind.delay_min, mind.delay_max) * kStepsPerSecond);
        mind.body = model ? model(instance.name) : nullptr;
        enemies_.push_back(enemy);
        minds_.push_back(mind);
        if (instance.script == "zslave1") equip(enemies_.size() - 1);
        if (instance.script != "zwolfspider") continue;
        // What it lets out stands ready, unseen: as many as it has at once and the five of its death (word 19).
        const size_t mother = enemies_.size() - 1;
        const int brood = mind.burst_max + static_cast<int>(word(instance, 19));
        const char* s = word(instance, 0) ? "zGhostSpider (Sovkhan)" : "zGhostSpider (Industrial)";
        const Box ghost_size = box("a_ghostspider_live");
        Enemy ghost;
        ghost.model = ghost.name = "a_ghostspider_live";
        ghost.script = "zghostspider";
        ghost.position = enemy.position;
        ghost.health = ghost.full = read(s, "Health");
        ghost.radius =
            std::max(std::max(ghost_size.high.x - ghost_size.low.x, ghost_size.high.y - ghost_size.low.y) / 2, 8.0f);
        ghost.height = std::max(ghost_size.high.z - ghost_size.low.z, 16.0f);
        ghost.away = true;
        ghost.skin = word(instance, 0) != 0 ? 1 : 0;  // as its mother (zGhostSpider.dll 0x10001882)
        Mind small;
        small.section = s;
        small.speed = (read(s, "Pursuit Speed Min") + read(s, "Pursuit Speed Max")) / 2 / kStepsPerSecond;
        small.death_radius = read(s, "Explosion Radius");
        small.death_damage = read(s, "Explosion Damage");
        small.ghost.rest_min = read(s, "Attack Delay Min") * Player::kTicks * kStepsPerSecond;
        small.ghost.rest_max = read(s, "Attack Delay Max") * Player::kTicks * kStepsPerSecond;
        small.ghost.attach = read(s, "Attach Time") * Player::kTicks * kStepsPerSecond;
        small.ghost.scatter = read(s, "Scatter Speed") / kStepsPerSecond;
        small.idle = small.forward = small.backward = small.fire = small.death = "ghostspider_run";
        small.body = model ? model(ghost.model) : nullptr;
        for (int out = 0; out < brood; ++out) {
            minds_[mother].inside.push_back(enemies_.size());
            enemies_.push_back(ghost);
            minds_.push_back(small);
        }
    }
    // zHealthMeter: word 0 the group of buildings it adds up, 1 its label, 9 and 10 the numbers that show and hide it,
    // 11 whose health it reads: 2 that of buildings, 12 the width of its bar.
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
    for (const Instance& instance : moving)
        if (instance.script == "zrocket") rockets_[lower(instance.object)] = {};
    // Who a hatch copies stands hidden in the level and takes no part: it and a second copy wait to come out.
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
    for (size_t i = 0; i < moving.size() && find_model_; ++i) {
        const Instance& instance = moving[i];
        if (instance.script != "zboss1") continue;
        Boss boss;
        boss.body = find_model_(instance.name);
        boss.mind = Argilus(dat, boss.body);
        boss.enemy = enemies_.size();
        boss.moving = i;
        Enemy enemy;
        enemy.model = instance.name;
        enemy.name = lower(instance.object);
        enemy.script = instance.script;
        enemy.health = enemy.full = boss.mind.health;
        enemy.armour = boss.mind.armour();
        enemy.radius = 45;
        enemy.height = 265;
        enemy.aim_at = 240;  // its head
        enemy.away = true;   // until its scene has brought it
        enemy.meter.on = boss.mind.bar_on;
        enemy.meter.off = boss.mind.bar_off;
        enemy.meter.width = boss.mind.bar_width;
        enemy.meter.texture = "i_hud_boss1";
        enemies_.push_back(enemy);
        minds_.push_back(Mind{});
        minds_.back().body = boss.body;
        bosses_.push_back(boss);
    }
    for (size_t i = 0; i < moving.size() && find_model_; ++i) {
        const Instance& instance = moving[i];
        if (instance.script != "zboss2") continue;
        const auto route = [&](const char* key) {
            const auto section = dat.find("zBoss2");
            if (section == dat.end() || !section->second.count(key)) return ZPath{};
            const Instance* path = find(section->second.at(key));
            const Model* model = path ? find_model_(path->name) : nullptr;
            return model ? ZPath(*path, *model) : ZPath{};
        };
        Boss2 boss;
        boss.body = find_model_(instance.name);
        boss.mind =
            Sangonar(dat, boss.body, route("Phase One Path"), route("Phase Two Path"), route("Phase Three Path"));
        boss.enemy = enemies_.size();
        boss.moving = i;
        // ponytail: the pools by their names; the original knows the water it is in.
        for (size_t l = 0; l < lifts_.size(); ++l)
            if (lower(moving[lifts_[l].moving].object).rfind("boss02_water", 0) == 0) {
                const Model* pool = find_model_(moving[lifts_[l].moving].name);
                boss.pools.emplace_back(l, pool && !pool->vertices.empty() ? pool->vertices[0].z : 0);
            }
        Enemy enemy;
        enemy.model = instance.name;
        enemy.name = lower(instance.object);
        enemy.script = instance.script;
        enemy.health = enemy.full = boss.mind.health;
        enemy.radius = 35;
        enemy.height = 130;
        enemy.aim_at = 80;  // its chest
        enemy.away = true;  // until its number has come
        enemy.meter.on = boss.mind.bar_on;
        enemy.meter.off = boss.mind.bar_off;
        enemy.meter.width = boss.mind.bar_width;
        enemy.meter.texture = "i_hud_boss2";
        enemies_.push_back(enemy);
        minds_.push_back(Mind{});
        minds_.back().body = boss.body;
        bosses2_.push_back(boss);
    }
    for (size_t i = 0; i < moving.size() && find_model_; ++i) {
        const Instance& instance = moving[i];
        if (instance.script != "zboss4") continue;
        const Vec3 home = {instance.matrix.m[12], instance.matrix.m[13], instance.matrix.m[14]};
        std::array<Matrix, 4> points;
        for (size_t p = 0; p < points.size(); ++p) {
            const Instance* point = find("h_phase" + std::to_string(p + 1));
            points[p] = point ? point->matrix : instance.matrix;
        }
        Boss4 boss;
        boss.mind = Maloar(dat, home, points);
        boss.enemy = enemies_.size();
        boss.moving = i;
        Enemy enemy;
        enemy.model = instance.name;
        enemy.name = lower(instance.object);
        enemy.script = instance.script;
        enemy.position = home;
        enemy.yaw = std::atan2(instance.matrix.m[1], instance.matrix.m[0]) / kRadians;
        enemy.health = enemy.full = boss.mind.health;
        enemy.radius = 60;
        enemy.height = 200;
        enemy.aim_at = 105;  // its body
        enemy.meter.on = boss.mind.bar_on;
        enemy.meter.off = boss.mind.bar_off;
        enemy.meter.width = boss.mind.bar_width;
        enemy.meter.texture = "i_hud_boss4";
        enemies_.push_back(enemy);
        Mind mind;
        mind.body = find_model_(instance.name);
        mind.section = "zBoss4";
        mind.drop = carried_item(18);  // its gun
        minds_.push_back(mind);
        // The spider it makes copies of stands in the level and takes no part; as many wait as it may have at once.
        std::string widow = "h_recluse_01";
        const auto section = dat.find("zBoss4");
        if (section != dat.end() && section->second.count("Recluse Name"))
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
    for (size_t i = 0; i < moving.size() && find_model_; ++i) {
        const Instance& instance = moving[i];
        const Model* body = instance.script == "zboss5" ? find_model_(instance.name) : nullptr;
        if (!body) continue;
        Boss5 boss;
        boss.mind = SovKhan(dat, *body, instance);
        boss.enemy = enemies_.size();
        boss.moving = i;
        Enemy enemy;
        enemy.model = instance.name;
        enemy.name = lower(instance.object);
        enemy.script = instance.script;
        enemy.position = boss.mind.position();
        enemy.health = enemy.full = boss.mind.health;
        // ponytail: one upright cylinder, wide enough for the head that leans forward; hits below the head do nothing.
        enemy.radius = 80;
        enemy.height = 420;
        enemy.aim_at = 390;
        enemy.meter.on = boss.mind.bar_on;
        enemy.meter.off = boss.mind.bar_off;
        enemy.meter.width = boss.mind.bar_width;
        enemy.meter.texture = "i_hud_boss5";
        enemies_.push_back(enemy);
        Mind mind;
        mind.body = body;
        mind.section = "zBoss5";
        minds_.push_back(mind);
        bosses5_.push_back(boss);
    }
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
    if (shapes[0] && shapes[1] && shapes[2] && find_model_) {
        Boss3 boss;
        boss.mind = Revenant(dat, shapes, find, find_model_);
        for (int b = 0; b < Revenant::kBodies; ++b) {
            const Instance& instance = *shapes[b];
            boss.enemy[b] = enemies_.size();
            Enemy enemy;
            enemy.model = instance.name;
            enemy.name = lower(instance.object);
            enemy.script = instance.script;
            enemy.health = enemy.full = boss.mind.health;
            enemy.position = boss.mind.position(b);
            enemy.radius = 90;  // of its trunk, measured on the model
            enemy.height = 420;
            enemy.aim_at = 350;
            enemy.away = !boss.mind.shown(b);
            if (b == Revenant::kDelta) {
                enemy.meter.on = boss.mind.bar_on;
                enemy.meter.off = boss.mind.bar_off;
                enemy.meter.width = boss.mind.bar_width;
                enemy.meter.texture = "i_hud_boss3";
            }
            enemies_.push_back(enemy);
            minds_.push_back(Mind{});
            minds_.back().body = find_model_(instance.name);
        }
        bosses3_.push_back(std::move(boss));
    }
    for (Prop& prop : props_) prop.place = moving[prop.moving].matrix;
    board(dat, moving, find);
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

    // The paths the first ones lead on to, and who sits in the APCs that deploy troops on the way.
    const size_t placed_enemies = enemies_.size();
    // Who is named as a target, if it is a train or a car of one.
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
            const Instance* path = find(name);
            const Model* route = path && model ? model(path->name) : nullptr;
            if (!route) continue;
            const ZPath next(*path, *route);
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
            enemy.skin = 0;
            const Box size = box(enemy.model);
            enemy.radius = std::max(std::max(size.high.x - size.low.x, size.high.y - size.low.y) / 2, 4.0f);
            enemy.height = std::max(size.high.z - size.low.z, 16.0f);
            enemy.health = enemy.full = 0.1f;  // the script has none: the first hit fells them
            enemy.away = true;
            Mind mind;
            mind.section = "zCommando";
            mind.body = model ? model(enemy.model) : nullptr;
            mind.gun.damage = number(dat, "zCommando", "Shot Damage");
            mind.gun.bullet(number(dat, "zCommando", "Shot Speed"));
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

namespace {

// A point of the world in the coordinates of a thing placed like this, without a stretch: turned back and moved back.
Vec3 local(const Vec3& point, const Matrix& place) {
    const Vec3 d = {point.x - place.m[12], point.y - place.m[13], point.z - place.m[14]};
    const float* m = place.m;
    return {d.x * m[0] + d.y * m[1] + d.z * m[2], d.x * m[4] + d.y * m[5] + d.z * m[6],
            d.x * m[8] + d.y * m[9] + d.z * m[10]};
}

}  // namespace

// zCruiser.dll (0x10001890): the parts it names, all of [zCruiser].
void Battle::board(const Dat& dat, const std::vector<Instance>& moving,
                   const std::function<const Instance*(const std::string&)>& find) {
    const auto section = dat.find("zCruiser");
    if (section == dat.end() || !find_model_) return;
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
        Cruiser cruiser{ZCruiser(*path, *route, static_cast<uint32_t>(number(dat, "zCruiser", "Path Trigger")),
                                 static_cast<uint32_t>(number(dat, "zCruiser", "Death Trigger"))),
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
                cruiser.bays.push_back({static_cast<uint32_t>(number(dat, "zCruiser", ("Jammer" + at + " ID").c_str())),
                                        brood.enemy.waits, brood.slots, cruiser_broods_.size()});
                cruiser_broods_.push_back(brood);
            }
        }
        cruisers_.push_back(cruiser);
        return;
    }
}

// Puts the ship and all that is fixed to it where its path has it.
void Battle::steer() {
    for (Cruiser& cruiser : cruisers_) {
        std::vector<std::string> events;
        cruiser.script.step(4, events);
        for (const std::string& event : events)
            if (const uint32_t heard = event_number(event)) messages_.send(heard);
        const Matrix place = cruiser.script.place();
        Prop& ship = props_[cruiser.prop];
        ship.place = place;
        ship.at = {place.m[12], place.m[13], place.m[14]};
        ship.low = {1e9f, 1e9f, 1e9f};
        ship.high = {-1e9f, -1e9f, -1e9f};
        for (int corner = 0; corner < 8; ++corner) {
            const Vec3 v =
                transform({corner & 1 ? cruiser.most.x : cruiser.least.x, corner & 2 ? cruiser.most.y : cruiser.least.y,
                           corner & 4 ? cruiser.most.z : cruiser.least.z},
                          place);
            ship.low = {std::min(ship.low.x, v.x), std::min(ship.low.y, v.y), std::min(ship.low.z, v.z)};
            ship.high = {std::max(ship.high.x, v.x), std::max(ship.high.y, v.y), std::max(ship.high.z, v.z)};
        }
        if (!cruiser.script.gone())
            noise(named("zCruiser", cruiser.script.flying() ? "MoveSound" : "IdleSound"), ship.at, false, kShipLoop);
        for (const size_t door : cruiser.doors) doors_[door].door.move(place);
        for (const Cruiser::Mount& mount : cruiser.turrets) {
            Enemy& turret = enemies_[mount.enemy];
            Matrix part;
            const Vec3 before = turret.position;
            if (cruiser.body && part_world(*cruiser.body, place, mount.part, "", 0, false, {}, {}, part))
                turret.position = transform({}, part);
            turret.velocity = cruiser.script.flying() ? minus(turret.position, before) : Vec3{};
            if (!cruiser.script.gone()) continue;
            turret.away = true;  // shut down with the ship
            turret.waits = 0;
        }
    }
}

const Prop* Battle::ship() const {
    for (const Cruiser& cruiser : cruisers_) {
        const Prop& prop = props_[cruiser.prop];
        if (!prop.gone && prop.meter.shown) return &prop;
    }
    return nullptr;
}

float Battle::hull(const Vec3& from, const Vec3& to, Vec3* normal) const {
    for (const Cruiser& cruiser : cruisers_) {
        const Prop& prop = props_[cruiser.prop];
        if (prop.gone) continue;
        Vec3 face;
        const float share = hull_.ray(local(from, prop.place), local(to, prop.place), &face);
        if (share < 1 && normal) *normal = rotate(face, prop.place);
        return share;
    }
    return 1;
}

// zTurret.dll (0x10001fa0): let down it waits for its number; up it turns to the player and fires bursts while it sees
// them.
void Battle::turret(const World& world, const Player& player, size_t index) {
    Enemy& enemy = enemies_[index];
    Mind& mind = minds_[index];
    enemy.shielded = !mind.up;
    if (mind.turning > 0) {
        mind.turning -= 4;
        return;
    }
    if (!mind.up || dead()) return;
    const bool flak = mind.idle == kFlakIdle;
    if (mind.animation == kTurretFires && mind.time >= 30) mind.animation = kTurretUp, mind.time = 1e4f;
    if (mind.animation == kFlakFires && mind.time >= 30) mind.animation = kFlakIdle, mind.time = 0;
    const Vec3 target = {player.position().x, player.position().y, player.position().z + kPlayerHeight / 2};
    const Vec3 muzzle = emitter(index, flak ? kFlakEmitter : kTurretEmitter, enemy.height * 0.8f);
    const Vec3 way = minus(target, muzzle);
    const float far = length(way);
    if (far > mind.sight && mind.range > 0) return;
    const float wanted = std::atan2(way.y, way.x) / kRadians;
    mind.tank.yaw.turn(enemy.yaw, wanted, mind.tank.most, mind.tank.gain, mind.tank.brake);
    if (std::fabs(turn_of(wanted - enemy.yaw)) > 1)
        noise(named("zTurret", flak ? "Flak Rotate Sound" : "Plasma Rotate Sound"), muzzle, false,
              kEngineLoop + static_cast<int>(index));
    if (--mind.wait > 0 || std::fabs(turn_of(wanted - enemy.yaw)) > 15) return;
    if ((mind.range > 0 && far > mind.range) || world.ray(muzzle, target) < 1 || hull(muzzle, target) < 0.95f) return;
    shoot(mind.shot, muzzle, target, mind.gun, false);
    noise(named("zTurret", flak ? "Flak Fire Sound" : "Plasma Fire Sound"), muzzle);
    mind.animation = flak ? kFlakFires : kTurretFires;
    mind.time = 0;
    mind.burst = mind.burst > 1 ? mind.burst - 1 : mind.burst_max;
    mind.wait =
        static_cast<int>((mind.burst == mind.burst_max ? mind.delay_min : mind.burst_delay_min) * kStepsPerSecond);
}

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

// The same numbers in every run: a fight can be repeated.
float Battle::between(float low, float high) {
    random_ = random_ * 1664525u + 1013904223u;
    return low + (high - low) * static_cast<float>(random_ >> 16) / 65535.0f;
}

size_t Battle::alive() const {
    // A hyena that flew off is no longer to be fought, one that has not come yet is.
    return static_cast<size_t>(std::count_if(enemies_.begin(), enemies_.end(), [](const Enemy& e) {
        return e.dead < 0 && !e.friendly && !(e.away && !e.waits);
    }));
}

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

float Climb::at(int steps) const {
    const float part = ticks > 0 ? std::min(static_cast<float>(steps * Player::kTicks) / ticks, 1.0f) : 1;
    return from + (to - from) * (even ? part : part * part);
}

float Arc::share(int steps) const {
    return static_cast<float>(steps * Player::kTicks) * sz::length(way) / length;
}

Vec3 Arc::at(int steps) const {
    Vec3 out = plus(from, way, static_cast<float>(steps * Player::kTicks));
    out.z += std::sin(share(steps) * 180 * kRadians) * height;
    return out;
}

void Battle::Gun::bullet(float a_tick) {
    speed = a_tick * Player::kTicks;
}

void Battle::Gun::rocket(float start, float top, float ticks) {
    climb = {start * Player::kTicks, top * Player::kTicks, ticks};
    speed = climb.at(0);
}

// One unit a tick more every `ticks`.
void Battle::Gun::plasma(float start, float top, float ticks) {
    climb = {start * Player::kTicks, top * Player::kTicks, (top - start) * ticks, true};
    speed = climb.at(0);
}

float Battle::Gun::steps_to(float distance) const {
    if (climb.ticks <= 0) return distance / std::max(speed, 1.0f);
    float gone = 0;
    for (int step = 0; step < kShotLife; ++step) {
        const float next = std::max(climb.at(step), 0.0f);
        if (gone + next >= distance) return static_cast<float>(step) + (distance - gone) / next;
        gone += next;
    }
    return kShotLife;
}

void Battle::shoot(const std::string& model, const Vec3& from, const Vec3& to, const Gun& gun, bool mine) {
    const Vec3 way = minus(to, from);
    const float distance = std::max(length(way), 1.0f);
    Shot shot;
    shot.model = model;
    shot.position = from;
    shot.speed = gun.speed;
    shot.gravity = gun.gravity;
    shot.climb = gun.climb;
    shot.velocity = {way.x / distance * gun.speed, way.y / distance * gun.speed, way.z / distance * gun.speed};
    // An enemy's lobbed shell starts upwards by what it will fall on the way. The player's leaves straight at what is
    // aimed at (zPlayer.dll 0x1000bf00) and falls short of it.
    if (gun.gravity < 0 && !mine) shot.velocity.z -= gun.gravity * distance / gun.speed / 2;
    shot.damage = gun.damage;
    shot.splash = gun.splash;
    shot.splash_radius = gun.splash_radius;
    shot.mine = mine;
    shot.played = played_;
    shot.tail = from;
    shots_.push_back(shot);
    // Maloar hears of a projectile let loose (zBoss4.dll 0x10001cf0); the chain gun, the CR-80 and the PS-400 tell
    // nobody.
    if (mine && model != "w_ironroar_bullet" && model != "w_cyclone_bullet" && model != "w_plasma400_railcore")
        for (Boss4& boss : bosses4_) boss.mind.dodge(from, {way.x / distance, way.y / distance, way.z / distance});
}

void Battle::damage(size_t index, float amount, const Player& player, float height) {
    Enemy& enemy = enemies_[index];
    Mind& mind = minds_[index];
    for (Boss& boss : bosses_) {
        if (boss.enemy != index || !enemy.there()) continue;
        // By the part of the model that is hit there: the head above the shoulders, the legs below the hips.
        const Argilus::Part part = height >= 215                 ? Argilus::kHead
                                   : height >= 0 && height < 100 ? Argilus::kLegs
                                                                 : Argilus::kBody;
        std::vector<const char*> sounds;
        std::vector<uint32_t> sends;
        boss.mind.hit(part, amount, sounds, sends);
        boss_sounds(sounds, enemy.mark());
        enemy.health = std::max(boss.mind.health, 0.0f);
        enemy.armour = boss.mind.armour();
        for (const uint32_t number : sends) messages_.send(number);
        if (boss.mind.dead()) enemy.dead = 0;
        return;
    }
    for (Boss2& flyer : bosses2_) {
        if (flyer.enemy != index || !enemy.there()) continue;
        flyer.mind.hit(amount, [this](float low, float high) { return between(low, high); });
        enemy.health = flyer.mind.health;
        if (flyer.mind.dead()) enemy.dead = 0;
        return;
    }
    for (Boss5& giant : bosses5_) {
        // Only its head takes hits (zBoss5.dll 0x10001c70); a blast beside it does nothing.
        if (giant.enemy != index || !enemy.there() || height < enemy.aim_at - 60) continue;
        giant.mind.hit(amount);
        enemy.health = giant.mind.health;
        if (!giant.mind.dead()) return;
        enemy.dead = 0;
        enemy.away = true;  // the outro has its own of it
        messages_.send(giant.mind.dies);
        return;
    }
    for (const Boss5& giant : bosses5_)
        if (giant.enemy == index) return;
    for (Boss4& walker : bosses4_) {
        if (walker.enemy != index || !enemy.there()) continue;
        walker.mind.hit(amount);
        enemy.health = std::max(walker.mind.health, 0.0f);
        if (!walker.mind.dead()) return;
        // No death of its own: the outro has its copy of it, and its spiders go with it (their word 34).
        enemy.dead = 0;
        enemy.away = true;
        messages_.send(walker.mind.dies);
        for (const size_t slot : walker.recluses) enemies_[slot].away = true;
        return;
    }
    for (Boss3& three : bosses3_) {
        for (int b = 0; b < Revenant::kBodies; ++b)
            if (three.enemy[b] == index && enemy.there()) three.mind.hit(b, amount);
    }
    if (enemy.script == "zboss3") return;
    const bool boss = enemy.script == "ztitan";
    if (enemy.tumbles()) {
        enemy.away = true;
        explode("e_explosion_aircar", enemy.middle(), -1e9f);
        blast_noise(explosion_sound(mind), "e_explosion_aircar", enemy.middle());
    }
    if (!enemy.there() || enemy.carried || (boss && mind.titan.shelled()) || (enemy.script == "zturret" && !mind.up))
        return;
    enemy.awake = true;
    if (mind.knight.planted && enemy.shielded) {
        noise(named(mind.section, "Shield Hit Sound"), mind.knight.shield);
        return;
    }
    if (enemy.script == "zarbiter" && enemy.armour > 0) {  // its shield takes the hits first (0x100037a0)
        enemy.armour -= amount;
        noise(named(mind.section, enemy.armour > 0 ? "Shield Hit Sound" : "Shield Destroyed Sound"), enemy.middle());
        return;
    }
    enemy.health -= amount;
    if (enemy.health > 0) {
        if (enemy.script == "zjammer" && !enemy.coming) mind.jammer.hurt([this] { return between(0, 1); });
        if (boss && !enemy.coming) mind.titan.hit(true);
        if (enemy.script == "zshiva" && !enemy.coming) mind.shiva.hit(amount);
        const std::string hit = named(mind.section, "Hit Sound");
        noise({hit.empty() ? named(mind.section, "Hit1 Sound") : hit, enemy.middle(), false, 0,
               pitched(mind.section, "Hit Pitch Min", "Hit Pitch Max")});
        return;
    }
    for (const char* key : {"Death Sound", "Explosion Sound", "Squish Sound"}) {
        const std::string last = named(mind.section, key);
        if (last.empty()) continue;
        noise(last, enemy.middle());
        break;
    }
    enemy.dead = 0;
    blow_up(enemy);
    // "Explode Hierarchy": a shot this much too strong leaves only pieces, and so does a black widow on a wall
    // (zJammer.dll 0x10002f00, zBlackWidow.dll 0x100033b0).
    const bool widow = enemy.script == "zblackwidow";
    if ((widow || enemy.script == "zjammer" || enemy.script == "zarbiter") &&
        (enemy.health < -5 || (widow && enemy.up().z < 0.5f)))
        enemy.away = true;
    if (enemy.script == "zjammer" && mind.jammer.airborne()) mind.death = "a_jammer_air_death1";
    if (enemy.script == "zshiva" && enemy.health < mind.shiva.explode_below) enemy.away = true;
    if (enemy.script == "zraider" && enemy.health < ZRaider::kExplodeBelow) enemy.away = true;
    if (enemy.script == "zraider") mind.falling = 0;
    if (enemy.script == "zturret" && mind.idle == kFlakIdle) enemy.away = true;
    if (enemy.script == "zhyena") {  // it goes on tumbling
        const auto either = [&] { return (between(0, 1) < 0.5f ? -1.0f : 1.0f) * between(6, 12); };
        mind.spin.x = between(-4, 4);
        mind.spin.y = either();
        mind.spin.z = either();
        enemy.velocity = {enemy.velocity.x * 0.8f, enemy.velocity.y * 0.8f, enemy.velocity.z * 0.8f};
    } else {
        enemy.velocity = {};
    }
    enemy.coming = false;
    if (enemy.script == "zghostspider" || enemy.script == "zbloodknight") enemy.away = true;  // gone in the blast
    if (enemy.script == "zwolfspider") {
        let_go(index);
        // Five more come out of the dead one and run apart, unless the shot blew it apart.
        int left = enemy.health > -5 ? 5 : 0;
        for (const size_t slot : mind.inside) {
            if (left == 0 || enemies_[slot].there()) continue;
            const float angle = between(0, 360) * kRadians, away = between(20, 80);
            release(slot, plus(enemy.position, {std::cos(angle) * away, std::sin(angle) * away, 0}));
            enemies_[slot].yaw = angle / kRadians;
            minds_[slot].ghost.does = Ghost::Does::Scatter;
            minds_[slot].ghost.left = between(60, 180);
            --left;
        }
    }
    give_up(mind.drop, enemy.position);
    if (mind.last_words) messages_.send(mind.last_words);
    mind.animation = mind.death;
    mind.time = 0;
    mind.loop = false;
    // Who clings to the mech is on it, wherever its point is.
    if (mind.ghost.does == Ghost::Does::Cling ||
        (flat(enemy.position, player.position()) < mind.death_radius + kPlayerRadius &&
         std::fabs(enemy.position.z - player.position().z) < kPlayerHeight))
        arms_.health -= mind.death_damage;
}

// What a script shows when its enemy dies; zSentinel1 shows nothing.
void Battle::blow_up(const Enemy& enemy) {
    const char* blast = nullptr;
    float floor = enemy.position.z;
    if (enemy.script == "zpiranha" || enemy.script == "ztitan" || enemy.script == "zjammer" ||
        enemy.script == "zblackwidow" || enemy.script == "zwolfspider" || enemy.script == "zghostspider" ||
        enemy.script == "zarbiter" || enemy.script == "zbloodknight") {
        blast = "e_explosion_core";
    } else if (enemy.script == "zembryo") {
        // zEmbryo.dll (0x10001500): only the sound, no explosion; the wreck takes the tank's place (visuals()).
        noise("e_explosion_big_04", enemy.middle());
    } else if ((enemy.script == "zraider" || enemy.script == "zshiva") &&
               enemy.health < (enemy.script == "zraider" ? ZRaider::kExplodeBelow : -25)) {  // "Explode Hierarchy"
        blast = "e_explosion_core";
    } else if (enemy.script == "ztank" || enemy.script == "zapc") {
        blast = "e_explosion_corew";
    } else if (enemy.script == "zfirefly" || enemy.script == "zhyena") {
        blast = "e_explosion_aircar";
        floor = -1e9f;
    } else if (enemy.script == "zcommando") {
        blast = "a_commando_blood";
    } else if (enemy.script == "zturret") {
        blast = "e_explosion_default";  // the flak is gone with it, the plasma turret leaves its stump
    }
    if (blast) {
        explode(blast, enemy.middle(), floor);
        const size_t index = static_cast<size_t>(&enemy - enemies_.data());
        blast_noise(explosion_sound(minds_[index]), blast, enemy.middle());
    }
    if (enemy.script == "zapc")
        explode("e_slavestomp_wave", {enemy.position.x, enemy.position.y, enemy.position.z + 0.5f}, -1e9f, {0, 0, 1});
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

    const float radians = player.yaw() * kRadians;
    const Vec3 ahead = {std::cos(radians), std::sin(radians), 0};
    const Vec3 feet = player.position();

    if (keys.stomp && stomp_wait_ == 0 && player.state() != Player::State::Air) {
        player.act("slave0_stomp", 120);
        stomp_wait_ = 45;
        stomping_ = true;
        if (!mech_) stomp_lands(player);  // without the animations there is no event to wait for
    }
    if (keys.fire && hand_wait_ == 0 && ready) {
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
            player.act(kPunches[chance(0, 3)], 68);
            hand_wait_ = 17;
            punched_ = 17;
            noise({named("zPlayer", "Punch 1 Whiff"), feet, true, 0,
                   pitched("zPlayer", "PunchPitchMin", "PunchPitchMax"), kWhiff});
            punching_ = static_cast<int>(i);
            if (!mech_) punch_lands(player);  // without the animations there is no event to wait for
            break;
        }
    }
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
    if (keys.fire && !fire_held_ && punched_ == 0 && ready && !arms_.empty_handed() && arms_.ammo[kind] < needs)
        noise(named(in_hand(), "DrySound"), feet, true);
    if (keys.rockets && !rocket_held_ && ready && arms_.shoulder && arms_.ammo[kMissile] == 0)
        noise(named(arms_.missiles(), "DrySound"), feet, true);
    // The trigger again takes a Valhalla missile apart before its distance.
    if (keys.rockets && !rocket_held_) {
        std::vector<Shot> pieces;
        for (Shot& shot : shots_)
            if (shot.split > 0) split(shot, pieces);
        shots_.insert(shots_.end(), pieces.begin(), pieces.end());
    }
    fire_held_ = keys.fire;
    rocket_held_ = keys.rockets;
    // zDmatRifle.dll (0x100019b0, 0x10002050): held, it takes ten energy now and every half second while its
    // "dmat_recharge" of four seconds plays; let go, it fires a ball as strong as what it has taken.
    if (dmat && up && hand_wait_ == 0) {
        if (charge_ == 0 || (keys.fire && charge_steps_ % kChargeEvery == 0 && charge_steps_ < kChargeSteps)) {
            const int taken = std::min(arms_.energy_round(), arms_.ammo[kind]);
            arms_.ammo[kind] -= taken;
            charge_ += taken;
        }
        ++charge_steps_;
    }
    const bool fire = dmat ? charge_ > 0 && !keys.fire && ready : up && hand_wait_ == 0;
    const bool rocket = keys.rockets && rocket_wait_ == 0 && ready;
    if (!fire && !rocket) return;
    const Aim target = aim(world, player);
    // Ahead of a moving enemy, by the time the shot takes.
    const auto lead = [&](const Vec3& from, const Gun& gun) {
        if (target.enemy < 0) return target.point;
        const Enemy& enemy = enemies_[static_cast<size_t>(target.enemy)];
        return plus(target.point, enemy.velocity, gun.steps_to(length(minus(target.point, from))));
    };
    if (fire) {
        if (!dmat) arms_.ammo[kind] -= arms_.round();
        const Vec3 hand = shot_origin(world, player, false);  // out of the aim, before the recoil starts
        fire_hand(player, hand, lead(hand, held_gun()));
    }
    if (rocket && arms_.ammo[kMissile] > 0) {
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

// ponytail: the spread of the six is as wide as the script draws it (10 to 20 degrees), rolled evenly around the
// way; its own draws of pitch per piece are not taken over.
void Battle::split(Shot& shot, std::vector<Shot>& pieces) {
    shot.gone = true;
    shot.split = 0;
    explode("w_valhalla_separation", shot.position, shot.position.z - 1);
    const float span = std::max(length(shot.velocity), 0.001f);
    const Vec3 ahead = {shot.velocity.x / span, shot.velocity.y / span, shot.velocity.z / span};
    const float flat_part = std::max(std::hypot(ahead.x, ahead.y), 0.001f);
    const Vec3 right = {ahead.y / flat_part, -ahead.x / flat_part, 0};
    const Vec3 up = {-ahead.z * ahead.x / flat_part, -ahead.z * ahead.y / flat_part, flat_part};
    const float roll = static_cast<float>(chance(0, 59));
    for (int i = 0; i < 6; ++i) {
        const float angle = (roll + static_cast<float>(60 * i)) * kRadians;
        const float spread = static_cast<float>(chance(10, 20)) * kRadians;
        const Vec3 aside = plus(plus({}, right, std::cos(angle)), up, std::sin(angle));
        const Vec3 way = plus(plus({}, ahead, std::cos(spread)), aside, std::sin(spread));
        Shot piece = shot;
        piece.model = "w_valhalla_submunition";
        piece.gone = false;
        piece.age = 0;
        piece.tail = shot.position;
        piece.velocity = plus({}, way, span);
        piece.climb = {};
        piece.gravity = pieces_.gravity;
        piece.damage = pieces_.damage;
        piece.splash = piece.splash_radius = 0;
        pieces.push_back(piece);
    }
    for (size_t i = 0; i < enemies_.size(); ++i)
        if (enemies_[i].there() && length(minus(enemies_[i].middle(), shot.position)) < valhalla_.splash_radius)
            struck_.push_back({i, valhalla_.splash});
}

// As zPlayer.dll (0x100094b0).
Matrix Enemy::place() const {
    if (!stance) return standing(position, yaw, pitch, roll);
    Matrix on = *stance;
    on.m[12] = position.x, on.m[13] = position.y, on.m[14] = position.z;
    return on;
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

// The scripts' orders to all: whoever waits for a number that came sets out.
void Battle::hear(Player& player) {
    const Vec3 feet = player.position();
    for (const uint32_t number : messages_.step(dead() ? nullptr : &feet)) {
        if (number == 0) continue;
        numbers_.push_back(number);
        if (number == level_.ends) next_level_ = level_.next;
        // zPlayer.dll 0x10002970: a fall to death, as the pits under the upper city send it.
        if (number == kPlayerFell && !dead()) {
            dead_ = 0;
            arms_.health = 0;
            player.act("slave0_fall_to_death", static_cast<float>(kStayDead * 4));
        }
        if (outcome_ == Outcome::Playing && number == kMissionWon) outcome_ = Outcome::Won;
        if (outcome_ == Outcome::Playing && number == kMissionLost) outcome_ = Outcome::Lost;
        for (Prop& prop : props_) {
            if (prop.meter.on == number) prop.meter.shown = true;
            if (prop.meter.off == number) prop.meter.shown = false;
        }
        for (Train& train : trains_) {
            if (train.meter.on == number) train.meter.shown = true;
            if (train.meter.off == number) train.meter.shown = false;
        }
        for (Prop& prop : props_)
            if (prop.falls_to == number) prop.health = 0;
        for (Enemy& enemy : enemies_) {
            if (enemy.meter.on == number) enemy.meter.shown = true;
            if (enemy.meter.off == number) enemy.meter.shown = false;
        }
        for (Base& base : bases_) {
            if (base.meter.on == number) base.meter.shown = true;
            if (base.meter.off == number) base.meter.shown = false;
        }
        for (Door& door : doors_) door.door.receive(number);
        for (Boss& boss : bosses_) boss.mind.receive(number);
        for (Boss2& boss : bosses2_) boss.mind.receive(number);
        for (Boss4& boss : bosses4_) boss.mind.receive(number);
        for (Boss5& boss : bosses5_) boss.mind.receive(number);
        for (Boss3& boss : bosses3_)
            boss.mind.receive(number, [this](float low, float high) { return between(low, high); });
        for (const DarkTarget& target : dark_targets_) {
            if (target.number != number) continue;
            explode(target.explosion, target.at, -1e9f);
            noise(target.sound, target.at);
            Prop blast;
            blast.at = target.at;
            blast.blast_radius = target.radius;
            blast.blast_damage = target.damage;
            hurt_around(blast, player);
        }
        for (Cruiser& cruiser : cruisers_) {
            const bool lived = cruiser.script.alive();
            cruiser.script.receive(number);
            if (lived && !cruiser.script.alive()) noise(named("zCruiser", "DeathSound"), props_[cruiser.prop].at);
            for (const Cruiser::Bay& bay : cruiser.bays) {
                if (number != bay.number || !cruiser.script.alive()) continue;
                const Brood& brood = cruiser_broods_[bay.brood];
                for (const size_t slot : bay.slots) {
                    // ponytail: two of one bay at most, as of a hatch.
                    if (!enemies_[slot].away && enemies_[slot].dead < 0) continue;
                    enemies_[slot] = brood.enemy;
                    enemies_[slot].away = true;
                    minds_[slot] = brood.mind;
                    if (brood.mind.path) enemies_[slot].position = brood.mind.path.at(0);
                    messages_.send(bay.wake);
                    break;
                }
            }
        }
        for (const Cruiser& cruiser : cruisers_)
            for (const Cruiser::Mount& mount : cruiser.turrets) {
                Mind& mind = minds_[mount.enemy];
                if (number != mind.toggles || enemies_[mount.enemy].dead >= 0) continue;
                mind.up = !mind.up;
                mind.animation = mind.up ? kTurretUp : kTurretDown;
                mind.time = 0;
                mind.turning = mind.body ? length_of(*mind.body, mind.animation.c_str()) : 0;
            }
        for (Lift& lift : lifts_) lift.play.receive(number);
        convoy_.receive(number);
        for (Train& train : trains_) train.receive(number);
        for (ZWarningLights& light : warning_lights_) light.receive(number);
        for (Text& text : texts_) {
            if (text.number != number || (text.shown && !text.repeats)) continue;
            text.shown = true;
            say(text.key.c_str());
        }
        for (Hatch& hatch : hatches_) {
            if (number == hatch.script.stops) hatch.stopped = true;
            if (number != hatch.script.opens || hatch.time >= 0 || hatch.stopped || props_[hatch.prop].gone) continue;
            hatch.time = 0;
        }
        for (size_t i = 0; i < enemies_.size(); ++i) {
            Enemy& enemy = enemies_[i];
            if (minds_[i].slave.doom == number && number != 0) minds_[i].slave.doomed = true;
            if (enemy.waits != number || enemy.dead >= 0) continue;
            enemy.waits = 0;
            enemy.awake = true;
            enemy.away = false;
            enemy.coming = static_cast<bool>(minds_[i].path) && (enemy.script != "zraider" || minds_[i].raider.enters);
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
        if (i != index && other.there() && !other.carried && !other.waits &&
            hits(other.position, other.radius, other.height))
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
    if (!mind.flies && mind.climbs < 0 && world.floor(to.x, to.y, to.z + kEnemyStepUp, 4, height) &&
        height > to.z - kEnemyDrop)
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
    if (mind.climbs >= 0) {
        enemy.stance = mind.path.turned(mind.walked);
        enemy.yaw = std::atan2(enemy.stance->m[1], enemy.stance->m[0]) / kRadians;
    }
    enemy.velocity = length(step) < 50 ? step : Vec3{};  // a jump out of hiding is no speed
    enemy.position = to;
    std::vector<std::string> events;
    mind.path.events(from, arrived ? 1e9f : mind.walked, events);
    enemy.coming = !arrived;
    for (const std::string& event : events) {
        if (const uint32_t number = event_number(event)) messages_.send(number);
        if (event == "path_halt") enemy.coming = false;
        if (event == "path_reactive" && enemy.script == "zraider") enemy.coming = false;  // it fights from here
        if (event == "guns_on" && mind.hyena.kit != ZHyena::Weapon::Streaks) mind.hyena.guns = true;
        if (event == "guns_off") mind.hyena.guns = false;
        if (event == "path_flying") {  // the jammer takes off
            mind.flies = true;
            mind.jammer.flies();
            mind.forward = mind.backward = "a_jammer_flyforward";
            mind.idle = mind.fire = "a_jammer_flyidle";
        }
        if (mind.climbs >= 0 && event == "path_loose") mind.climbs = 1;
        if (mind.climbs >= 0 && event == "path_strict") mind.climbs = 2;
        if (mind.climbs >= 0 && event == "path_reactive") mind.climbs = 3;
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

// As zBlackWidow.dll (0x10003cb0, state 0xd). Loose: off the path once she has seen the player for a second. Reactive:
// she stays on it and takes whichever of standing, going on and going back brings her nearest to the player, a reaction
// time after she last stood; standing for long she wanders a little.
void Battle::cling(const Player& player, size_t index, bool sees) {
    Enemy& enemy = enemies_[index];
    Mind& mind = minds_[index];
    if (mind.climbs == 1) {
        mind.seen = sees ? mind.seen + 4 : 0;
        if (mind.seen >= kWidowSeen) enemy.coming = false;
    }
    const float end = mind.path.length();
    const auto off = [&](float walked) { return length(minus(mind.path.at(walked), player.position())); };
    int way = 0;
    if (mind.wander > 0) {
        mind.wander -= 4;
        way = mind.way;
    } else if (mind.lag > 0) {
        mind.lag -= 4;
    } else {
        const float stays = off(mind.walked), on = off(std::min(mind.walked + 4, end)),
                    back = off(std::max(mind.walked - 4, 0.0f));
        way = on < stays && on <= back ? 1 : back < stays ? -1 : 0;
        if (way == 0) {
            mind.still += 4;
            mind.lag = kWidowLag;
            if (mind.still >= kWidowStill) {
                mind.still = 0;
                mind.wander = kWidowWander;
                mind.way = between(0, 1) < 0.5f ? -1 : 1;
            }
        }
    }
    const float walked = std::max(0.0f, std::min(mind.walked + 4 * static_cast<float>(way), end));
    const Vec3 to = mind.path.at(walked);
    const bool moves = walked != mind.walked && !in_the_way(player, index, to);
    const char* animation = !moves ? mind.idle : way > 0 ? mind.forward : mind.backward;
    if (mind.animation != animation) {
        mind.animation = animation;
        mind.time = 0;
    }
    enemy.velocity = {};
    if (!moves) return;
    mind.walked = walked;
    enemy.velocity = minus(to, enemy.position);
    enemy.position = to;
    enemy.stance = mind.path.turned(walked);
    enemy.yaw = std::atan2(enemy.stance->m[1], enemy.stance->m[0]) / kRadians;
}

bool Battle::settle(const World& world, size_t index) {
    Enemy& enemy = enemies_[index];
    Mind& mind = minds_[index];
    float floor = 0;
    if (!world.floor(enemy.position.x, enemy.position.y, enemy.position.z + kEnemyStepUp, 4, floor)) return true;
    mind.falling += kFallFaster;
    enemy.position.z = std::max(floor, enemy.position.z - mind.falling);
    if (enemy.position.z > floor) return false;
    mind.falling = 0;
    return true;
}

// Off her path the widow drops to the floor and stands upright again ("Fall Height" 5).
void Battle::come_down(const World& world, size_t index) {
    Enemy& enemy = enemies_[index];
    if (!enemy.stance) return;
    float floor = 0;
    const bool below = world.floor(enemy.position.x, enemy.position.y, enemy.position.z + 5, 4, floor);
    // ponytail: with nothing below she hangs on; the original lets her die there after ten seconds.
    if (!below) return;
    if (enemy.position.z - floor > 5 && !settle(world, index)) return;
    enemy.position.z = floor;
    enemy.stance.reset();
}

// What the jets and the few steps of a jammer do: it never leaves the floor below it.
void Battle::jammer(const World& world, const Player& player, size_t index, bool sees, float wanted) {
    Enemy& enemy = enemies_[index];
    Mind& mind = minds_[index];
    // The gun on its back turns 89 degrees to either side.
    const ZJammer::Deed deed = mind.jammer.step(
        {sees && std::fabs(turn_of(wanted - enemy.yaw)) <= kJammerAim, flat(enemy.position, player.position())},
        [this] { return between(0, 1); });
    if (mind.jammer.faces()) enemy.yaw += std::max(-kEnemyTurn, std::min(kEnemyTurn, turn_of(wanted - enemy.yaw)));
    enemy.yaw += deed.turn;
    const Vec3 before = enemy.position;
    if (deed.move.x != 0 || deed.move.y != 0 || deed.move.z != 0) {
        const float c = std::cos(enemy.yaw * kRadians), s = std::sin(enemy.yaw * kRadians);
        const float body = std::min(enemy.radius, 16.0f);
        const Vec3 way = {deed.move.x * c - deed.move.y * s, deed.move.x * s + deed.move.y * c, 0};
        const Vec3 to = world.slide(enemy.position, way, {body + 2}, body);
        float floor = 0;
        const bool below = world.floor(to.x, to.y, enemy.position.z + kEnemyStepUp, 4, floor);
        const bool walking = !mind.jammer.airborne();
        const Vec3 next = {to.x, to.y, walking ? floor : enemy.position.z + deed.move.z};
        const Vec3 head = {next.x, next.y, next.z + enemy.height};
        if (!below || floor < enemy.position.z - (walking ? kEnemyDrop : kChasm) || in_the_way(player, index, next) ||
            (deed.move.z > 0 && world.ray(enemy.middle(), head) < 1))
            mind.jammer.stop();
        else
            enemy.position = next;
    }
    if (mind.jammer.sinks() && settle(world, index)) mind.jammer.land();
    // It hangs at the height it has climbed to, but never below the floor.
    float floor = 0;
    if (mind.jammer.airborne() &&
        world.floor(enemy.position.x, enemy.position.y, enemy.position.z + kEnemyStepUp, 4, floor))
        enemy.position.z = std::max(enemy.position.z, floor);
    enemy.velocity = minus(enemy.position, before);
    mind.flies = mind.jammer.airborne();  // its jets sound
    mind.animation = mind.jammer.animation();
    mind.time = mind.jammer.time();
    mind.loop = mind.jammer.loops();
}

// zAPC told to deploy: the doors open, five commandos get out, a while later the doors shut.
void Battle::unload(const World& world, size_t index) {
    Mind& mind = minds_[index];
    if (mind.unloading < 0) return;
    const float before = mind.unloading;
    mind.unloading += 4;
    const float shut = mind.opens + kDoorsOpen;
    const Vec3 heard = enemies_[index].middle();
    if (before == 0) noise(named("zAPC", "Doors Open Sound"), heard);
    if (before <= shut && mind.unloading > shut) noise(named("zAPC", "Doors Close Sound"), heard);
    if (before <= mind.opens && mind.unloading > mind.opens) {
        noise(named("zAPC", "Deploy Sound"), heard);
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
    mind.act = mind.unloading < shut ? "open" : "close";
    mind.loop = false;
    if (mind.unloading < shut + mind.closes) return;
    mind.unloading = -1;
    mind.act = nullptr;
    mind.loop = true;
}

// Where this part of an enemy is, as it stands and moves now; without the model a point this high above its feet.
Matrix Battle::part_of(size_t index, const char* name, float height) const {
    const Enemy& enemy = enemies_[index];
    const Mind& mind = minds_[index];
    Matrix part;
    if (mind.body && part_world(*mind.body, enemy.place(), name, mind.animation, mind.time, mind.loop, {}, {}, part))
        return part;
    return standing({enemy.position.x, enemy.position.y, enemy.position.z + height}, enemy.yaw);
}

Vec3 Battle::emitter(size_t index, const char* name, float height) const {
    return transform({}, part_of(index, name, height));
}

// The shot of zTank and zTitan: a beam along `way` (of length one), to whatever is in the way first. It is there and
// hurts at once.
void Battle::rail(const World& world, const Player& player, const Vec3& from, const Vec3& way, float damage,
                  const char* model) {
    const Vec3 far = plus(from, way, ZTank::kRange);
    Vec3 face;
    bool fixed = false;
    const float wall = world.ray(from, far, &face, &fixed);
    const Vec3 body = {player.position().x, player.position().y, player.position().z + kPlayerHeight / 2};
    const float at = dead() ? 2.0f : meets(from, far, body, kPlayerRadius, kPlayerHeight);
    const bool hit = at <= 1 && at <= wall;
    const float share = std::min({hit ? at : wall, 1.0f});
    const Vec3 end = plus(from, way, ZTank::kRange * share);
    if (hit) arms_.health -= damage;
    if (share < 1) {
        Shot beam;
        beam.model = model;
        beam.velocity = way;
        strike(beam, end, face, !hit, fixed);
    }
    streaks_.push_back({model, from, end, false, kRailHold, kRailFade});
}

// The piece of smoke from where the last one ended to the rocket.
void Battle::smoke(Shot& shot) {
    const std::string key = shot.as ? shot.as : shot.model;
    for (const Trail& trail : kTrails) {
        if (key != trail.shot) continue;
        const Vec3 way = minus(shot.position, shot.tail);
        const float flown = length(way);
        if (flown <= 0) return;
        // Three units longer than the way, so that the pieces meet.
        streaks_.push_back(
            {trail.model, shot.tail, plus(shot.tail, way, (flown + 3) / flown), true, kTrailHold, trail.fade});
        shot.tail = shot.position;
    }
}

// Along its path and away; with its target in range and ahead it fires a volley.
void Battle::fly(const World& world, const Player& player, size_t index) {
    Enemy& enemy = enemies_[index];
    Mind& mind = minds_[index];
    if (!mind.path) return;
    // Set on an attack group it goes for the nearest member of it, for the player once none stands (zHyena.dll
    // 0x10001d00, 0x10002040).
    const Prop* wall = mind.besieges ? besieged(mind.besieges, enemy.position) : nullptr;
    const Vec3 target =
        wall ? wall->at : Vec3{player.position().x, player.position().y, player.position().z + kPlayerHeight / 2};
    const float away = length(minus(target, enemy.position));
    // A building needs no line of sight. ponytail: the original asks none for the player either, but keeps still while
    // the camera cannot see the gunship (InCameraPVS); the ray stands in for that.
    const bool sees = away <= mind.sight && (wall || (!dead() && world.ray(enemy.middle(), target) >= 1));
    // The flaps open at twice the range already.
    const bool flaps = away <= 2 * mind.sight && (wall || !dead());
    mind.forward = mind.idle = flaps && mind.hyena.kit == ZHyena::Weapon::Streaks ? "attack" : "idle";
    walk(world, player, index);
    enemy.away = mind.walked >= mind.path.length();
    // Between guns_on and guns_off it fires wherever its target is (zHyena.dll 0x10001e80, 0x10002040).
    if (enemy.away || (!sees && !mind.hyena.guns)) return;
    const bool streaks = mind.hyena.arms == ZHyena::Weapon::Streaks;
    Vec3 heading = enemy.velocity;
    if (length(heading) < 1e-3f) heading = {std::cos(enemy.yaw * kRadians), std::sin(enemy.yaw * kRadians), 0};
    const float pace = length(heading);
    heading = {heading.x / pace, heading.y / pace, heading.z / pace};
    // Untold it wants its target ahead of the nose, by yaw alone (InFOV, slavezero.exe 0x00406110).
    const Vec3 to = minus(target, enemy.position);
    const float ahead = std::cos(ZHyena::kAhead * kRadians) * std::hypot(heading.x, heading.y) * std::hypot(to.x, to.y);
    if (!mind.hyena.guns && heading.x * to.x + heading.y * to.y < ahead) return;
    if (--mind.wait > 0) return;
    if (streaks) {
        for (int i = 0; i < mind.burst_max; ++i) {
            const Vec3 at = {target.x + between(-mind.hyena.spread, mind.hyena.spread), target.y,
                             target.z + between(-mind.hyena.rise, mind.hyena.rise)};
            shoot(mind.shot, enemy.middle(), at, mind.gun, false);
        }
    } else {
        Gun level = mind.gun;
        level.gravity = 0;  // nobody aims what falls
        shoot(mind.shot, enemy.position, plus(enemy.position, heading), level, false);
        shots_.back().gravity = mind.gun.gravity;
    }
    // Dropping a bomb is silent.
    if (mind.hyena.kit != ZHyena::Weapon::Bombs) {
        const bool torpedo = mind.hyena.kit == ZHyena::Weapon::Torpedo;
        noise(named("zHyena", torpedo ? "Torpedo Fire Sound" : "Fire Streak Fire Sound"), enemy.middle());
    }
    mind.wait = static_cast<int>(between(mind.delay_min, mind.delay_max) * kStepsPerSecond);
}

float Battle::share(const Base& base) const {
    float left = 0;
    for (const Prop& prop : props_)
        if (prop.group == base.group && !prop.gone) left += std::max(prop.health, 0.0f);
    return left / base.full;
}

const Prop* Battle::besieged(uint32_t group, const Vec3& from) const {
    const Prop* nearest = nullptr;
    for (const Prop& prop : props_) {
        if (prop.group != group || prop.gone || prop.health <= 0) continue;
        if (!nearest || length(minus(prop.middle(), from)) < length(minus(nearest->middle(), from))) nearest = &prop;
    }
    return nearest;
}

// ponytail: straight at the player once seen; the original has cover, kneeling and dodging.
void Battle::think(const World& world, const Player& player, size_t index) {
    Enemy& enemy = enemies_[index];
    Mind& mind = minds_[index];
    mind.time += 4;
    mind.since_shot += 4;
    if (mind.hauled) return;
    if (enemy.script == "zboss3") {
        for (Boss3& boss : bosses3_) {
            if (boss.enemy[0] != index) continue;
            boss.mind.step([this](float low, float high) { return between(low, high); });
            revenant(player, boss);
        }
        return;
    }
    if (enemy.script == "zboss4") {
        for (Boss4& boss : bosses4_)
            if (boss.enemy == index) maloar(world, player, boss);
        return;
    }
    if (enemy.script == "zboss5") {
        for (Boss5& boss : bosses5_)
            if (boss.enemy == index) sovkhan(world, player, boss);
        return;
    }
    if (enemy.script == "zboss2") {
        if (enemy.dead >= 0) ++enemy.dead;
        for (Boss2& boss : bosses2_)
            if (boss.enemy == index) sangonar(world, player, boss);
        return;
    }
    if (enemy.dead >= 0) {
        ++enemy.dead;
        // Shot in the air a jammer falls and goes to pieces where it lands (0x10005090).
        if (enemy.script == "zjammer" && !enemy.away && mind.jammer.airborne() && settle(world, index)) {
            enemy.away = true;
            explode("e_explosion_core", enemy.middle(), enemy.position.z);
        }
        // So does a gunner that was not shot to pieces at once (zRaider.dll 0x100028e0).
        if (enemy.script == "zraider" && !enemy.away && settle(world, index)) {
            enemy.away = true;
            explode("e_explosion_core", enemy.middle(), enemy.position.z);
            blast_noise(explosion_sound(mind), "e_explosion_core", enemy.middle());
        }
        if (enemy.script != "zhyena" || enemy.away) return;
        // A shot gunship spins out of the air and blows up where it lands.
        float below = -1e9f;
        const bool over = world.floor(enemy.position.x, enemy.position.y, enemy.position.z, 4, below);
        enemy.velocity.z = std::max(enemy.velocity.z - 0.3f, -7.0f);
        enemy.position = plus(enemy.position, enemy.velocity);
        enemy.pitch += mind.spin.x;
        enemy.roll += mind.spin.y;
        enemy.yaw += mind.spin.z;
        if ((over && enemy.position.z <= below) || enemy.dead > kLongestFall) {
            if (over) enemy.position.z = std::max(enemy.position.z, below);
            enemy.away = true;
            explode("e_explosion_aircar", enemy.position, over ? below : -1e9f);
            blast_noise(explosion_sound(mind), "e_explosion_aircar", enemy.position);
        }
        return;
    }
    if (enemy.script == "zboss1") {
        for (Boss& boss : bosses_)
            if (boss.enemy == index) argilus(world, player, boss);
        return;
    }
    if (enemy.away || mind.held) return;
    if (enemy.script == "zturret") return turret(world, player, index);
    if (enemy.script == "zhyena") return fly(world, player, index);
    if (enemy.script == "ztitan") return titan(world, player, index);
    if (enemy.script == "zraider") return raid(world, player, index);
    if (enemy.script == "zshiva") return giant(world, player, index);
    if (enemy.script == "zumberknight") return knight(world, player, index);
    if (mind.slave.doomed) return damage(index, enemy.health + 1, player, -1);
    if (enemy.script == "zembryo") {
        if (enemy.coming) return walk(world, player, index);
        enemy.velocity = {};
        if (!enemy.waits && !mind.embryo.stays) enemy.away = true;
        return;
    }
    if (enemy.script == "zghostspider") return crawl(world, player, index);
    if (enemy.script == "zbloodknight") return parasite(world, player, index);
    unload(world, index);
    const Vec3 eye = enemy.above(enemy.height * 0.8f);
    // Who besieges a group goes for its nearest member and only for the player once none stands (zSentinel1.dll
    // 0x10002700).
    const Prop* wall = mind.besieges ? besieged(mind.besieges, enemy.position) : nullptr;
    // So does who is after a train (the endoskeletons), until that is gone.
    const Train* prey = mind.prey >= 0 && trains_[static_cast<size_t>(mind.prey)].seen()
                            ? &trains_[static_cast<size_t>(mind.prey)]
                            : nullptr;
    const Vec3 target = prey ? prey->middle()
                        : wall
                            ? wall->middle()
                            : Vec3{player.position().x, player.position().y, player.position().z + kPlayerHeight / 2};
    const float distance = wall || prey ? flat(enemy.position, target) : flat(enemy.position, player.position());
    bool sees = false;
    if (wall) {
        // Its own walls are what the line of sight ends on.
        const float met = world.ray(eye, target);
        sees = met >= 1 || wall->holds(plus(eye, minus(target, eye), met), 3);
    } else {
        sees = (prey || !dead()) && length(minus(target, eye)) < mind.sight && world.ray(eye, target) >= 1;
    }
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
    if (enemy.script == "zwolfspider") litter(player, index);
    const bool widow = enemy.script == "zblackwidow", jumps = enemy.script == "zjammer";
    const float wanted = std::atan2(target.y - eye.y, target.x - eye.x) / kRadians;
    const bool walks = enemy.coming;
    if (walks) {
        if (widow && mind.climbs == 3) {
            cling(player, index, sees);
        } else {
            walk(world, player, index);
            if (widow && mind.climbs == 1) {
                mind.seen = sees ? mind.seen + 4 : 0;
                if (mind.seen >= kWidowSeen) enemy.coming = false;
            }
            if (jumps && !enemy.coming) mind.jammer.arrived();
        }
        // Their guns turn by themselves: they fire on the way.
        if (!widow && !jumps) return;
    } else if (jumps) {
        jammer(world, player, index, sees, wanted);
    } else if (enemy.script == "ztank") {
        // ponytail: the whole tank turns as its turret does; the barrel does not tilt.
        ZTank& tank = mind.tank;
        tank.yaw.turn(enemy.yaw, wanted, tank.most, tank.gain, tank.brake);
        const float up = std::atan2(target.z - eye.z, std::max(distance, 1.0f)) / kRadians;
        tank.pitch.turn(tank.raised, up, tank.most, tank.gain, tank.brake);
    } else {
        enemy.yaw += std::max(-kEnemyTurn, std::min(kEnemyTurn, turn_of(wanted - enemy.yaw)));
    }

    if (!walks && !jumps) {
        come_down(world, index);
        // Closer while too far, back while too close. Out of sight it holds where it is: without the original's way
        // finding it would only walk into corners.
        // A building stays put: who has not got it in sight goes on towards it.
        const float way = !sees                       ? (wall || prey ? 1.0f : 0.0f)
                          : distance > mind.keep_far  ? 1.0f
                          : distance < mind.keep_near ? -0.5f
                                                      : 0.0f;
        const bool dashes = way > 0 && mind.dash > 0 && distance > mind.dash_from;
        const float pace = dashes ? mind.dash : mind.speed;
        Vec3 move = {std::cos(wanted * kRadians) * pace * way, std::sin(wanted * kRadians) * pace * way, 0};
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
            if (world.ray(enemy.position, {next.x, next.y, next.z + (rise > 0 ? body : -body)}) >= 1)
                enemy.position = next;
        }
        enemy.velocity = minus(enemy.position, before);
        show(dashes ? mind.run : way > 0 ? mind.forward : way < 0 ? mind.backward : mind.fire);
    }

    mind.punch_wait = std::max(mind.punch_wait - 1, 0);
    if (!wall && !prey && mind.punch_range > 0 && distance < mind.punch_range &&
        std::fabs(eye.z - target.z) < kPlayerHeight) {
        if (mind.punch_wait == 0) {
            arms_.health -= mind.punch_damage;
            mind.punch_wait = kStepsPerSecond;
        }
    }
    if (enemy.script == "zslave1") arsenal(index, target, sees, distance);
    if (!sees || enemy.script == "zwolfspider") return;
    if (--mind.wait > 0) return;
    if (enemy.script == "ztank") {
        const float yaw = enemy.yaw * kRadians, up = mind.tank.raised * kRadians;
        const Vec3 along = {std::cos(yaw) * std::cos(up), std::sin(yaw) * std::cos(up), std::sin(up)};
        rail(world, player, emitter(index, "v_m99_gun_emitter", enemy.height * 0.8f), along, mind.gun.damage,
             "w_m99_rail");
    } else {
        // The shot takes a moment after the enemy turned to the player; a turret of its own aims by itself.
        if (!widow && std::fabs(turn_of(wanted - enemy.yaw)) > (jumps ? kJammerAim : 30)) return;
        if (mind.range > 0 && length(minus(target, eye)) > mind.range) return;
        // The rail gun has no bolt: a beam that is there at once.
        if (!*mind.shot) {
            const Vec3 way = minus(target, eye);
            const float reach = std::max(length(way), 1.0f);
            rail(world, player, eye, {way.x / reach, way.y / reach, way.z / reach}, mind.gun.damage,
                 "w_titan_railcore");
        }
        for (int streak = 0; *mind.shot && streak < mind.volley; ++streak) {
            Vec3 at = target;
            if (mind.spread > 0 || mind.volley > 1) {
                at.x += between(-mind.spread, mind.spread);
                // zAPC spreads its volley over the ground, the others spread up and down.
                (mind.volley > 1 ? at.y : at.z) += between(-mind.rise, mind.rise);
            }
            shoot(mind.shot, eye, at, mind.gun, false);
        }
    }
    mind.since_shot = 0;
    const std::string bang = named(mind.section, mind.bang);
    // The spider's loop ends with its burst.
    if (!bang.empty() || enemy.script != "zblackwidow" || mind.burst <= 1)
        noise({bang.empty() ? named(mind.section, std::string(mind.bang) + " Outro") : bang, eye, false, 0,
               pitched(mind.section, "Fire Pitch Min", "Fire Pitch Max")});
    if (mind.burst > 1) {
        --mind.burst;
        mind.wait = static_cast<int>(between(mind.burst_delay_min, mind.burst_delay_max) * kStepsPerSecond);
    } else {
        mind.burst = static_cast<int>(
            std::lround(between(static_cast<float>(mind.burst_min), static_cast<float>(mind.burst_max))));
        mind.wait = static_cast<int>(between(mind.delay_min, mind.delay_max) * kStepsPerSecond);
    }
}

void Battle::release(size_t slot, const Vec3& at) {
    Enemy& ghost = enemies_[slot];
    ghost.position = at;
    ghost.health = ghost.full;
    ghost.dead = -1;
    ghost.away = false;
    ghost.awake = true;
    Mind& mind = minds_[slot];
    mind.animation = mind.forward;
    mind.time = 0;
    mind.loop = true;
    mind.falling = 0;
    mind.ghost.does = Ghost::Does::Wait;
    mind.ghost.fuse = kGhostFuse;
    mind.ghost.rest = 0;
    ghost.carried = false;
    ghost.stance.reset();
}

// zSlave1.dll (0x10002070, 0x10002110): the gun in its hands, by its number in words 2 and 3, and the other on its
// back. Which gun parts of its model are seen goes with it.
void Battle::equip(size_t index) {
    Enemy& enemy = enemies_[index];
    Mind& mind = minds_[index];
    static const char* const kGun[] = {"", "Iron Roar", "Plasma 200", "Plasma Burst", "Plasma Rail"};
    static const char* const kPart[] = {"", "ironroar", "plasma200", "plasmaburst", "plasmarail"};
    static const char* const kShot[] = {"", "w_ironroar_bullet", "w_plasma200_bullet", "w_plasmaburst_bullet", ""};
    static const char* const kBang[] = {"", "Ironroar Outro Sound", "Plasma 200 Fire Sound", "Plasma Burst Fire Sound",
                                        "Plasma Rail Fire Sound"};
    static const char* const kAim[2][5] = {{"slave1_idle01", "slave1_fireweap_type2_idle", "slave1_fireweap_type1_idle",
                                            "slave1_fireweap_type2_idle", "slave1_fireweap_type3_idle"},
                                           {"slave2_idle01", "slave2_fireweap_type2_idle", "slave2_fireweap_type1_idle",
                                            "slave2_fireweap_type2_idle", "slave2_fireweap_type3_idle"}};
    const int gun = mind.slave.guns[0], other = mind.slave.guns[1];
    const std::string prefix = mind.slave.second ? "a_s2_" : "a_s1_";
    enemy.hides.clear();
    for (int i = 1; i <= 4; ++i) {
        const std::string part = prefix + kPart[i] + "_gun0";
        if (i != gun) enemy.hides.push_back(part + "1");
        if (i != other) enemy.hides.push_back(part + "2");
    }
    if (mind.slave.rockets != 1) enemy.hides.push_back(prefix + "shrieker_gun");
    if (mind.slave.rockets != 2) enemy.hides.push_back(prefix + "stonedog_gun");
    if (gun < 1 || gun > 4) return;
    const auto read = [&](const char* key) {
        return number(dat_, mind.section, (std::string(kGun[gun]) + " " + key).c_str());
    };
    mind.gun = {};
    mind.gun.damage = read("Shot Damage");
    if (gun != 4) mind.gun.bullet(read("Shot Speed"));
    mind.shot = kShot[gun];
    mind.bang = kBang[gun];
    mind.fire = kAim[mind.slave.second][gun];
    mind.delay_min = read("Shot Delay Min");
    mind.delay_max = read("Shot Delay Max");
    // The burst gun throws all its bolts at once.
    mind.volley = gun == 3 ? static_cast<int>(read("Num Shots Max")) : 1;
    mind.burst_min = gun == 3 ? 1 : static_cast<int>(read("Num Shots Min"));
    mind.burst_max = gun == 3 ? 1 : static_cast<int>(read("Num Shots Max"));
    mind.burst_delay_min = gun == 3 ? 0 : read("Shot Delay2 Min");
    mind.burst_delay_max = gun == 3 ? 0 : read("Shot Delay2 Max");
    mind.spread = gun == 4 ? 0 : read("Horizontal Inaccuracy");
    mind.rise = gun == 4 ? 0 : read("Vertical Inaccuracy");
    mind.range = mind.slave.ranges[gun];
    mind.burst = mind.burst_min;
}

// The other gun every ten seconds, where it reaches ("Switch Timer"), and the rockets on their own (0x100073a0).
// ponytail: it neither dodges nor flinches, and the guns change without the arm's stowing animation.
void Battle::arsenal(size_t index, const Vec3& target, bool sees, float distance) {
    Mind& mind = minds_[index];
    ZSlave& slave = mind.slave;
    if (slave.guns[1] && --slave.swap <= 0 && sees && distance <= slave.ranges[slave.guns[1]]) {
        std::swap(slave.guns[0], slave.guns[1]);
        equip(index);
        slave.swap = static_cast<int>(number(dat_, mind.section, "Plasma Rail Switch Timer") * kStepsPerSecond);
    }
    if (slave.rockets < 1 || slave.rockets > 2 || !sees || distance > slave.ranges[4 + slave.rockets] ||
        --slave.wait > 0)
        return;
    const bool dog = slave.rockets == 2;
    const auto read = [&](const char* key) {
        return number(dat_, mind.section, (std::string(dog ? "Stone Dog " : "Shrieker ") + key).c_str());
    };
    Gun rocket;
    rocket.damage = read("Shot Damage");
    rocket.bullet(read("Shot Speed"));
    rocket.splash = read("Splatter Damage");
    rocket.splash_radius = read("Splatter Radius");
    const float wide = read("Horizontal Inaccuracy"), high = read("Vertical Inaccuracy");
    const Vec3 at = {target.x + between(-wide, wide), target.y, target.z + between(-high, high)};
    const std::string part =
        std::string(slave.second ? "a_s2_" : "a_s1_") + (dog ? "stonedog_emitter_01" : "shrieker_emitter");
    const Vec3 from = emitter(index, part.c_str(), enemies_[index].height * 0.8f);
    shoot(dog ? "w_stonedog_bullet" : "w_shrieker_bullet", from, at, rocket, false);
    if (dog)  // zGuidedRocket, after the player
        shots_.back().seek = {read("Yaw Clip Angle"), read("Yaw Clip Angle"),
                              static_cast<int>(read("Turn Time Limit") * kStepsPerSecond), 0,
                              static_cast<int>(read("Life Span") * kStepsPerSecond)};
    noise(named(mind.section, dog ? "Stone Dog Fire Sound" : "Shrieker Fire Sound"), from);
    const bool over = --slave.left <= 0;
    slave.wait = static_cast<int>(
        between(read(over ? "Shot Delay Min" : "Shot Delay2 Min"), read(over ? "Shot Delay Max" : "Shot Delay2 Max")) *
        kStepsPerSecond);
    if (over) slave.left = static_cast<int>(std::lround(between(read("Num Shots Min"), read("Num Shots Max"))));
}

// zUmberKnight.dll (0x10003be0): a knight with a siege cannon who plants its shield the first chance it gets and fires
// from behind it, leaning out; a player off to the side it steps out and turns to.
// ponytail: without what only a knight without a shield does (lance, arm shield, stepping back), and the planted shield
// is no thing of its own: it keeps out what comes from within 60 degrees of its front while its knight leans in.
void Battle::knight(const World& world, const Player& player, size_t index) {
    Enemy& enemy = enemies_[index];
    Mind& mind = minds_[index];
    ZKnight& knight = mind.knight;
    if (enemy.coming) return walk(world, player, index);
    unload(world, index);
    come_down(world, index);
    const Vec3 eye = enemy.above(50);
    const Vec3 body = {player.position().x, player.position().y, player.position().z + 40};
    const float distance = flat(enemy.position, player.position());
    const bool sees = !dead() && world.ray(eye, body) >= 1;
    if (sees && !enemy.waits) enemy.awake = true;
    const auto length_of = [&](const char* animation) {
        if (!mind.body) return 1.0f;
        const auto track = mind.body->tracks.find(animation);
        return track == mind.body->tracks.end() ? 1.0f : std::max(track->second.length, 1.0f);
    };
    const auto begin = [&](ZKnight::Does does, const char* animation) {
        knight.does = does;
        mind.animation = animation;
        mind.time = 0;
        mind.loop = false;
    };
    const auto stand = [&] {
        begin(ZKnight::Does::Stand, knight.planted ? "a_umber_idle_behind_shield" : "a_umber_idle");
        mind.loop = true;
        mind.wait = static_cast<int>(between(mind.delay_min, mind.delay_max) * kStepsPerSecond);
    };
    mind.time += static_cast<float>(Player::kTicks);
    // Its planted shield covers it while it stands behind it, from the front.
    const Vec3 toward = minus(player.position(), enemy.position);
    enemy.shielded = knight.planted && knight.does == ZKnight::Does::Stand &&
                     std::fabs(turn_of(std::atan2(toward.y, toward.x) / kRadians - knight.front)) <= 60;
    if (!enemy.awake || dead()) return;
    const float wanted = std::atan2(body.y - eye.y, body.x - eye.x) / kRadians;
    const bool done = !mind.loop && mind.time >= length_of(mind.animation.c_str());
    switch (knight.does) {
        case ZKnight::Does::Stand: {
            if (!sees) return;
            if (!knight.planted) {
                enemy.yaw += std::clamp(turn_of(wanted - enemy.yaw), -knight.turn, knight.turn);
                if (knight.chase > 0 && distance >= knight.chase) {
                    const Vec3 move = {std::cos(wanted * kRadians) * mind.speed,
                                       std::sin(wanted * kRadians) * mind.speed, 0};
                    const float girth = std::min(enemy.radius, 16.0f);
                    const Vec3 to = world.slide(enemy.position, move, {girth + 2}, girth);
                    float height = 0;
                    if (world.floor(to.x, to.y, enemy.position.z + kEnemyStepUp, 4, height) &&
                        height > enemy.position.z - kEnemyDrop)
                        enemy.position = {to.x, to.y, height};
                    mind.animation = "a_umber_run";
                    return;
                }
            }
            if (--mind.wait > 0 || distance > mind.range) return;
            if (!knight.planted) {
                noise(named(mind.section, "Shield Activated Sound"), enemy.middle());
                return begin(ZKnight::Does::Plant, "a_umber_put_shield_down");
            }
            knight.behind = std::fabs(turn_of(wanted - knight.front)) <= 60;
            if (knight.behind) enemy.yaw = knight.front;
            return begin(ZKnight::Does::Aim, knight.behind ? "a_umber_lean_out" : "a_umber_fireweap_antic");
        }
        case ZKnight::Does::Plant:
            if (!done) return;
            knight.planted = true;
            knight.front = enemy.yaw;
            knight.shield =
                plus(enemy.position, {std::cos(enemy.yaw * kRadians), std::sin(enemy.yaw * kRadians), 0}, enemy.radius);
            stand();
            mind.wait = 0;
            return;
        case ZKnight::Does::Aim:
            if (!knight.behind) enemy.yaw += std::clamp(turn_of(wanted - enemy.yaw), -knight.turn, knight.turn);
            if (!done) return;
            knight.fired = false;
            return begin(ZKnight::Does::Fire, knight.behind ? "a_umber_lean_out_fireweap" : "a_umber_fireweap");
        case ZKnight::Does::Fire: {
            if (!knight.behind) enemy.yaw += std::clamp(turn_of(wanted - enemy.yaw), -knight.turn, knight.turn);
            // Its animation's event "seige_fire"; half way through, where the model is not there to tell.
            if (!knight.fired && mind.time >= length_of(mind.animation.c_str()) / 2) {
                knight.fired = true;
                const Vec3 from = emitter(index, "a_umber_siege_emitter", enemy.height * 0.8f);
                const Vec3 at = {body.x + between(-mind.spread, mind.spread), body.y,
                                 body.z + between(-mind.rise, mind.rise)};
                shoot(mind.shot, from, at, mind.gun, false);
                noise(named(mind.section, "Fire Sound"), from);
            }
            if (!done) return;
            if (!knight.behind) return stand();
            return begin(ZKnight::Does::Back, "a_umber_lean_in");
        }
        case ZKnight::Does::Back:
            if (done) stand();
            return;
    }
}

// zWolfSpider.dll (0x100042a0, 0x100044a0). While "a_wolfspider_unload" plays, the ghost rides the ghost path part, and
// gets down at its end or when the spider dies (0x10002370).
void Battle::litter(const Player& player, size_t index) {
    Mind& mind = minds_[index];
    if (mind.turning > 0) {
        mind.turning -= 4;
        if (mind.turning <= 0) mind.act = nullptr;
    }
    if (mind.holds >= 0) {
        carry(index);
        if (mind.turning <= 0) let_go(index);
        return;
    }
    const Vec3 at = enemies_[index].position;
    if (--mind.wait > 0 || length(minus(player.position(), at)) > mind.range) return;
    int out = 0;
    size_t free = enemies_.size();
    for (const size_t slot : mind.inside) {
        if (enemies_[slot].there())
            ++out;
        else if (free == enemies_.size())
            free = slot;
    }
    if (out >= mind.burst_max || free == enemies_.size()) return;
    release(free, at);
    enemies_[free].carried = true;
    minds_[free].ghost.does = Ghost::Does::Ride;
    mind.holds = static_cast<int>(free);
    mind.wait = static_cast<int>(between(mind.delay_min, mind.delay_max) * kStepsPerSecond);
    mind.act = "a_wolfspider_unload";
    mind.turning = kUnload;
    carry(index);
    noise(named(mind.section, "Ghost Spawn Sound"), at);
}

void Battle::carry(size_t mother) {
    const Mind& mind = minds_[mother];
    const Enemy& spider = enemies_[mother];
    Enemy& ghost = enemies_[static_cast<size_t>(mind.holds)];
    Matrix part;
    if (mind.body && part_world(*mind.body, spider.place(), "a_wolfspider_ghost_path", "a_wolfspider_ghostpath",
                                std::min(kUnload - mind.turning, kGhostRide), false, {}, {}, part))
        ghost.position = transform({}, part);
    else
        ghost.position = spider.position;
    ghost.yaw = spider.yaw;
}

void Battle::let_go(size_t mother) {
    Mind& mind = minds_[mother];
    if (mind.holds < 0) return;
    const size_t slot = static_cast<size_t>(mind.holds);
    mind.holds = -1;
    enemies_[slot].carried = false;
    minds_[slot].ghost.does = Ghost::Does::Wait;
    minds_[slot].ghost.fuse = kGhostFuse;
}

Vec3 Battle::leapt(size_t index, float ticks) const {
    const Mind& mind = minds_[index];
    const Matrix at = standing({}, enemies_[index].yaw);
    Matrix from, now;
    const bool blood = enemies_[index].script == "zbloodknight";
    const char* part = blood ? "a_bloodknight_path" : "a_ghostspider_path";
    const char* way = !blood                                                       ? "ghostspider_jump_path"
                      : mind.ghost.does != Ghost::Does::Dodge                      ? "a_bloodknight_jump_path"
                      : mind.animation[std::strlen("a_bloodknight_dodge_")] == 'l' ? "a_bloodknight_path_dodge_left"
                                                                                   : "a_bloodknight_path_dodge_right";
    if (!mind.body || !part_world(*mind.body, at, part, way, 0, false, {}, {}, from) ||
        !part_world(*mind.body, at, part, way, ticks, false, {}, {}, now))
        return {};
    return minus(transform({}, now), transform({}, from));
}

// On the point of the mech it holds, as that stands and moves (zPlayer.dll 0x100028f0, message 0x40e).
void Battle::cling_on(const Player& player, size_t index) {
    static const char* const kPoints[] = {"a_slave0_live_point_blood1", "a_slave0_live_point_blood2",
                                          "a_slave0_live_point_blood3"};
    Enemy& enemy = enemies_[index];
    Matrix part;
    if (mech_ &&
        part_world(*mech_, player.place(player.position()), kPoints[minds_[index].ghost.slot], player.animation(),
                   player.animation_time(), player.animation_loops(), player.fade(), player.overlay(), part)) {
        enemy.position = transform({}, part);
        enemy.stance = part;
    } else {
        enemy.position = player.position();
    }
}

// zGhostSpider.dll (0x100021a0, 0x10001f10). It waits until it sees the player, runs at them and jumps once it is close
// or its fuse is through. What touches the mech holds on for "Attach Time" and then goes off; with all three points
// taken it goes off at once. ponytail: it runs straight at the player; the original follows their scent round corners.
void Battle::crawl(const World& world, const Player& player, size_t index) {
    using Does = Ghost::Does;
    Enemy& enemy = enemies_[index];
    Mind& mind = minds_[index];
    Ghost& ghost = mind.ghost;
    ghost.fuse -= Player::kTicks;
    ghost.rest -= Player::kTicks;
    ghost.left -= Player::kTicks;
    enemy.velocity = {};
    if (ghost.does == Does::Ride) return;
    if (ghost.does == Does::Cling) {
        cling_on(player, index);
        if (ghost.left > 0) return;
        enemy.carried = false;
        damage(index, enemy.health, player);
        return;
    }

    const Vec3 to = player.position();
    if (!dead() && flat(enemy.position, to) < kPlayerRadius + enemy.radius + 4 &&
        std::fabs(enemy.position.z - to.z) < kPlayerHeight) {
        const int slot = free_point();
        if (slot < 0) {
            damage(index, enemy.health, player);
            return;
        }
        static const char* const kGrab[] = {"ghostspider_grab1", "ghostspider_grab2", "ghostspider_grab3"};
        ghost.does = Does::Cling;
        ghost.slot = slot;
        ghost.left = ghost.attach;
        enemy.carried = true;
        mind.animation = kGrab[slot];
        mind.time = 0;
        mind.loop = false;
        cling_on(player, index);
        return;
    }

    const Vec3 before = enemy.position;
    const auto land = [&] {
        ghost.does = Does::Wait;
        ghost.rest = between(ghost.rest_min, ghost.rest_max);
        ghost.fuse = kGhostFuse;
        mind.animation = mind.forward;
        mind.time = 0;
        mind.loop = true;
    };
    if (ghost.does == Does::Jump) {
        ghost.flown += Player::kTicks;
        const Vec3 next = plus(ghost.from, leapt(index, ghost.flown));
        const Vec3 middle = {0, 0, enemy.height / 2};
        const bool wall = world.ray(plus(enemy.position, middle), plus(next, middle)) < 1;
        if (!wall) enemy.position = next;
        enemy.velocity = minus(enemy.position, before);
        if (wall || ghost.flown >= kGhostJump) land();
        return;
    }
    // After a jump it comes down first.
    if (ghost.does != Does::Scatter && !settle(world, index)) return;

    // A step this way, on the ground.
    const auto run = [&](const Vec3& move) {
        const Vec3 next = world.slide(enemy.position, move, {enemy.radius + 2}, enemy.radius);
        float height = 0;
        if (world.floor(next.x, next.y, enemy.position.z + kEnemyStepUp, 4, height))
            enemy.position = {next.x, next.y, height};
        enemy.velocity = minus(enemy.position, before);
    };
    if (ghost.does == Does::Scatter) {
        run({std::cos(enemy.yaw * kRadians) * ghost.scatter, std::sin(enemy.yaw * kRadians) * ghost.scatter, 0});
        if (ghost.left <= 0) land();
        return;
    }
    const Vec3 target = {to.x, to.y, to.z + kPlayerHeight / 2};
    const float gap = std::max(flat(enemy.position, to), 1.0f);
    const bool fused = ghost.fuse < 0 && ghost.rest < 0;
    if (ghost.does == Does::Wait) {
        if (!fused && !dead() && world.ray(enemy.middle(), target) >= 1) ghost.does = Does::Run;
        if (!fused) return;
    }
    if (!dead() && (fused || (ghost.rest < 0 && length(minus(target, enemy.position)) <= kGhostJumpAt))) {
        enemy.yaw = std::atan2(to.y - before.y, to.x - before.x) / kRadians;
        ghost.does = Does::Jump;
        ghost.from = before;
        ghost.flown = 0;
        mind.animation = "ghostspider_jump";
        mind.time = 0;
        mind.loop = false;
        return;
    }
    const Vec3 move = {(to.x - before.x) / gap * mind.speed, (to.y - before.y) / gap * mind.speed, 0};
    enemy.yaw = std::atan2(move.y, move.x) / kRadians;
    run(move);
}

// Which of the mech's three points nothing holds, -1: none (zPlayer.dll 0x100028f0, messages 0x40e and 0x40f).
int Battle::free_point() const {
    bool taken[3] = {};
    for (size_t i = 0; i < enemies_.size(); ++i)
        if (enemies_[i].there() && minds_[i].ghost.does == Ghost::Does::Cling) taken[minds_[i].ghost.slot] = true;
    return !taken[0] ? 0 : !taken[1] ? 1 : !taken[2] ? 2 : -1;
}

// zBloodKnight.dll (0x10002cb0): it runs after the player, jumps once it is near, and what touches the mech on the way
// holds on, hurts it in turns and after "Weld Timeout" goes off. It steps aside when the reticule is on it
// (0x10001ba0). ponytail: it runs straight at the player; the original follows their scent round corners.
void Battle::parasite(const World& world, const Player& player, size_t index) {
    using Does = Ghost::Does;
    Enemy& enemy = enemies_[index];
    Mind& mind = minds_[index];
    Ghost& ghost = mind.ghost;
    ghost.rest -= Player::kTicks;
    ghost.left -= Player::kTicks;
    ghost.fuse -= Player::kTicks;
    mind.parasite.dodge -= Player::kTicks;
    enemy.velocity = {};
    const auto show = [&](const char* animation, bool loops = true) {
        if (mind.animation == animation) return;
        mind.animation = animation;
        mind.time = 0;
        mind.loop = loops;
    };
    if (ghost.does == Does::Cling) {
        static const char* const kWeld[] = {"a_bloodknight_weld1", "a_bloodknight_weld2", "a_bloodknight_weld3"};
        cling_on(player, index);
        if (mind.time >= 11) show(kWeld[ghost.slot]);
        if (--mind.wait <= 0) {
            arms_.health -= number(dat_, mind.section, "Weld Damage");
            mind.wait = static_cast<int>(number(dat_, mind.section, "Weld Delay") * kStepsPerSecond);
        }
        if (ghost.left > 0) return;
        enemy.carried = false;
        damage(index, enemy.health, player);
        return;
    }

    const Vec3 to = player.position();
    const Vec3 before = enemy.position;
    const Vec3 eye = enemy.above(enemy.height * 0.8f);
    const Vec3 target = {to.x, to.y, to.z + kPlayerHeight / 2};
    const float gap = std::max(flat(enemy.position, to), 1.0f);
    const bool sees = !dead() && length(minus(target, eye)) < kBloodSight && world.ray(eye, target) >= 1;
    if (sees) enemy.awake = true, ghost.fuse = kBloodLost;
    const float wanted = std::atan2(to.y - before.y, to.x - before.x) / kRadians;

    if (ghost.does == Does::Jump || ghost.does == Does::Dodge) {
        const bool jumps = ghost.does == Does::Jump;
        const float length_of_it = jumps ? kBloodJump : kBloodDodge;
        ghost.flown = std::min(ghost.flown + Player::kTicks, length_of_it);
        const Vec3 next = plus(ghost.from, leapt(index, ghost.flown));
        const Vec3 middle = {0, 0, enemy.height / 2};
        const bool wall = world.ray(plus(enemy.position, middle), plus(next, middle)) < 1;
        if (!wall) enemy.position = next;
        enemy.velocity = minus(enemy.position, before);
        if (jumps && !dead() && flat(enemy.position, to) < kPlayerRadius + enemy.radius + 4 &&
            std::fabs(enemy.position.z - to.z) < kPlayerHeight) {
            const int slot = free_point();
            if (slot < 0) return damage(index, enemy.health, player);
            static const char* const kGrab[] = {"a_bloodknight_grab1", "a_bloodknight_grab2", "a_bloodknight_grab3"};
            ghost.does = Does::Cling;
            ghost.slot = slot;
            ghost.left = ghost.attach;
            mind.wait = 0;
            enemy.carried = true;
            show(kGrab[slot], false);
            cling_on(player, index);
            return;
        }
        if (wall || ghost.flown >= length_of_it) {
            ghost.does = Does::Wait;
            if (jumps) ghost.rest = between(ghost.rest_min, ghost.rest_max);
        }
        return;
    }
    if (enemy.coming) {
        walk(world, player, index);
        if (mind.parasite.loose) {
            mind.seen = sees ? mind.seen + 4 : 0;
            if (mind.seen >= kWidowSeen) enemy.coming = false;
        }
        return;
    }
    if (!settle(world, index)) return;
    if (!enemy.awake || dead()) {
        show(mind.idle);
        return;
    }
    if (ghost.fuse <= 0) {
        enemy.awake = false;
        ghost.does = Does::Wait;
        return;
    }
    enemy.yaw += std::max(-kEnemyTurn, std::min(kEnemyTurn, turn_of(wanted - enemy.yaw)));

    const bool jump = sees && ghost.rest < 0 && length(minus(target, enemy.position)) <= kGhostJumpAt;
    const bool dodge = sees && aimed_ == static_cast<int>(index) && mind.parasite.dodge < 0 &&
                       std::fabs(turn_of(wanted - enemy.yaw)) < 46;
    if (jump || dodge) {
        ghost.does = jump ? Does::Jump : Does::Dodge;
        ghost.from = before;
        ghost.flown = 0;
        if (jump) {
            enemy.yaw = wanted;
            show("a_bloodknight_jump", false);
        } else {
            mind.parasite.dodge = kBloodDodge + kBloodDodgeRest;
            show(between(0, 1) < 0.5f ? "a_bloodknight_dodge_left" : "a_bloodknight_dodge_right", false);
        }
        mind.time = 0;
        return;
    }

    // It runs from words 3 on, up to word 4 and in sight again.
    if (sees && mind.keep_far > 0 && gap >= mind.keep_far) ghost.does = Does::Run;
    if (sees && gap <= mind.keep_near) ghost.does = Does::Wait;
    if (ghost.does != Does::Run) {
        show(mind.idle);
        return;
    }
    show(mind.forward);
    const float body = std::min(enemy.radius, 16.0f);
    const Vec3 move = {(to.x - before.x) / gap * mind.speed, (to.y - before.y) / gap * mind.speed, 0};
    const Vec3 next = world.slide(enemy.position, move, {body + 2}, body);
    float height = 0;
    if (world.floor(next.x, next.y, enemy.position.z + kEnemyStepUp, 4, height) &&
        height > enemy.position.z - kEnemyDrop)
        enemy.position = {next.x, next.y, height};
    enemy.velocity = minus(enemy.position, before);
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

// A walker goes to pieces; a car blows up, falls over and stays as its wreck.
void Battle::destroy(Mover& mover) {
    mover.dead = 0;
    if (mover.hover) {
        if (chance(1, 100) <= ZHover::kAtOnce) return burst(mover);
        const int most = 2 * mover.radius > ZHover::kLong || chance(0, 1) ? 2 : 12;
        const auto turn = [&] {
            const float fast = static_cast<float>(most == 2 ? chance(0, 2) : chance(6, most));
            return chance(0, 1) ? fast : -fast;
        };
        mover.spin = {static_cast<float>(most == 2 ? chance(-2, 2) : chance(-4, 4)), turn(), turn()};
        mover.flash = 0;
        return;
    }
    const char* blast = mover.walker ? "e_explosion_core" : kCarBlast;
    blast_noise(random_explosion(mover.walker ? "zWalker" : "zTraffic"), blast, mover.position);
    if (mover.walker)
        explode(blast, mover.middle(), mover.position.z);
    else
        explode(blast, mover.position, mover.position.z + mover.lift - mover.height / 2);
}

// zTraffic: a car in sight hoots once when an enemy, or the player ahead of it, comes close.
// ponytail: in sight of the player's head; the original asks for the camera's potentially visible set.
void Battle::honk(const World& world, Mover& mover, const Player& player) {
    const auto close_by = [&](const Vec3& at) { return length(minus(at, mover.position)) < kHornReach; };
    const Vec3 to = minus(player.position(), mover.position);
    const float radians = mover.yaw * kRadians;
    bool in_way = !dead() && close_by(player.position()) &&
                  to.x * std::cos(radians) + to.y * std::sin(radians) > length(to) * 0.707f;
    for (const Enemy& enemy : enemies_)
        in_way |= enemy.there() && close_by(enemy.position) &&
                  (enemy.script == "zsentinel1" || enemy.script == "ztank" || enemy.script == "zpiranha");
    const Vec3 head = {player.position().x, player.position().y, player.position().z + kPlayerHeight};
    in_way = in_way && world.ray(head, mover.middle()) >= 1;
    if (in_way && !mover.honked) noise(named("zTraffic", mover.horn ? "Horn Sound2" : "Horn Sound1"), mover.position);
    mover.honked = in_way;
}

// A hovercar's end: it throws its "_dead" model about (zHover.dll 0x100016a0, 0x10001910). All such models have one
// part with polygons, so that is one piece.
void Battle::burst(Mover& mover) {
    const float pace = ZHover::kPieceKeeps * ZHover::kPieceShare * Player::kTicks;
    Piece& piece = mover.piece;
    piece = {mover.position,
             {mover.velocity.x * pace, mover.velocity.y * pace, mover.velocity.z * pace},
             mover.yaw,
             mover.pitch,
             mover.roll};
    piece.spin = between(ZHover::kPieceSpinMin, ZHover::kPieceSpinMax) * (chance(0, 1) ? 1.0f : -1.0f);
    piece.left = chance(ZHover::kPieceMin, ZHover::kPieceMax) / Player::kTicks;
    explode("e_explosion_aircar", mover.position, -1e9f);
    blast_noise(named("zHover", "ExplosionSound"), "e_explosion_aircar", mover.position);
    mover.away = chance(ZHover::kReturnMin, ZHover::kReturnMax) / Player::kTicks;
}

// As zEffect.dll (0x10001b20): it falls, turning as long as it moves.
void Battle::throw_piece(const World& world, Piece& piece) {
    if (piece.left <= 0) return;
    --piece.left;
    if (piece.velocity.x == 0 && piece.velocity.y == 0 && piece.velocity.z == 0) return;
    piece.velocity.z -= ZHover::kPieceFall;
    Vec3 face;
    const float share = world.ray(piece.position, plus(piece.position, piece.velocity), &face);
    if (share < 1) {
        // ponytail: on a floor it lies, along a wall it slides; how LegalizeVelocity treats it is assumed.
        piece.position = plus(piece.position, piece.velocity, std::max(share - 0.05f, 0.0f));
        const float into = dot(piece.velocity, face) / std::max(dot(face, face), 1e-6f);
        piece.velocity = std::fabs(face.z) > 0.7f * length(face) ? Vec3{} : plus(piece.velocity, face, -into);
        return;
    }
    piece.position = plus(piece.position, piece.velocity);
    piece.yaw += piece.spin * ZHover::kPieceTurn;
    piece.pitch += piece.spin * ZHover::kPieceTip;
}

// As zHover.dll (0x10001b70).
void Battle::hover(const World& world, const Player& player, size_t index) {
    Mover& mover = movers_[index];
    const ZPath& route = routes_[index];
    throw_piece(world, mover.piece);
    if (mover.away > 0) {
        if (--mover.away > 0 || !route) return;
        mover.dead = -1;
        mover.roll = mover.driven = 0;
        mover.position = route.at(ZHover::along(0, route.length(), mover.backward));
    }
    if (mover.dead < 0) {
        if (!route) return;
        const Vec3 before = mover.position;
        mover.driven += Player::kTicks;
        mover.position = route.at(ZHover::along(mover.driven, route.length(), mover.backward));
        const Vec3 step = minus(mover.position, before);
        if (length(step) > 0.05f && length(step) < 100) {  // the jump back to the start of a round is no heading
            mover.velocity = step;
            mover.yaw = std::atan2(step.y, step.x) / kRadians;
            mover.pitch = std::atan2(step.z, std::hypot(step.x, step.y)) / kRadians;
        }
        // ponytail: as a loop; the original starts the sound anew whenever it is over and lets the last one ring out.
        if (length(minus(player.position(), mover.position)) <= ZHover::kHeard)
            noise(named("zHover", "DopplerSound"), mover.position, false, kHoverLoop + static_cast<int>(index));
        return;
    }
    if (--mover.flash <= 0) {
        explode("e_explosion_aircar_01", mover.position, -1e9f);
        blast_noise(named("zHover", "ExplosionSound"), "e_explosion_aircar_01", mover.position);
        mover.flash = chance(ZHover::kFlashMin, ZHover::kFlashMax) / Player::kTicks;
    }
    ++mover.dead;
    Vec3& way = mover.velocity;
    way.z = std::max(way.z - ZHover::kGravity, -ZHover::kFastest);
    Vec3 face;
    if (world.ray(mover.position, plus(mover.position, way), &face) < 1) {
        if (chance(1, 100) <= ZHover::kAtWall) return burst(mover);
        mover.spin = {-mover.spin.x, -mover.spin.y, -mover.spin.z};
        way = plus(way, face, -dot(way, face));  // along the wall, and slower: assumed
        way = {way.x * 0.7f, way.y * 0.7f, way.z * 0.7f};
        if (world.ray(mover.position, plus(mover.position, way)) < 1) way = {};
    }
    if (std::max({std::fabs(way.x), std::fabs(way.y), std::fabs(way.z)}) <= ZHover::kStill ||
        static_cast<float>(mover.dead * Player::kTicks) > ZHover::kBurns)
        return burst(mover);
    mover.position = plus(mover.position, way);
    mover.yaw += mover.spin.x;
    mover.pitch += mover.spin.y;
    mover.roll += mover.spin.z;
}

// zCommando.dll (0x10001960): one that is run into is down.
// ponytail: by the player only; the original counts every object, vehicles too.
void Battle::trample(const Player& player) {
    for (size_t i = 0; i < enemies_.size(); ++i)
        if (enemies_[i].script == "zcommando" && enemies_[i].there() &&
            flat(enemies_[i].position, player.position()) < enemies_[i].radius + kPlayerRadius &&
            std::fabs(enemies_[i].position.z - player.position().z) < kEnemyStepUp)
            damage(i, enemies_[i].health, player);
}

std::string Mover::wreck() const {
    const size_t live = model.rfind("_live");
    return walker || live == std::string::npos ? "" : model.substr(0, live) + "_dead";
}

const char* Mover::fall() const {
    static const char* const kFalls[] = {"endover", "nosestub", "roll"};
    return kFalls[number % 3];
}

// Walkers and cars along their paths.
void Battle::drive(const World& world, const Player& player, size_t index) {
    Mover& mover = movers_[index];
    const ZPath& route = routes_[index];
    if (mover.hover) return hover(world, player, index);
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
    if (!mover.walker) honk(world, mover, player);
}

void Battle::fly_shots(const World& world, const Player& player, bool played) {
    const Vec3 body = {player.position().x, player.position().y, player.position().z + kPlayerHeight / 2};
    std::vector<Shot> pieces;  // of the missiles that come apart in this step
    for (Shot& shot : shots_) {
        if (shot.played != played) continue;
        if (shot.arc.length > 0) {
            if (shot.arc.share(shot.age) <= kStreakArc)
                shot.velocity = minus(shot.arc.at(shot.age + 1), shot.position);
            else
                shot.gravity = -kStreakFall;
        }
        if (shot.climb.ticks > 0) {
            const float faster = shot.climb.at(shot.age);
            const float share = faster / shot.speed;
            shot.velocity = {shot.velocity.x * share, shot.velocity.y * share, shot.velocity.z * share};
            shot.speed = faster;
        }
        if (shot.split > 0 && !shot.gone) {
            shot.split -= shot.speed;
            if (shot.split <= 0) split(shot, pieces);
        }
        if (shot.gone) continue;
        // zGuidedRocket.dll (0x10001880): after 0.4 s it turns after the player, at most so far a step.
        if (Shot::Seek& seek = shot.seek;
            seek.life > 0 && shot.age >= 12 && seek.missed < seek.limit &&
            (seek.enemy >= 0 ? enemies_[static_cast<size_t>(seek.enemy)].there() : !dead())) {
            const Vec3 after = seek.enemy >= 0 ? enemies_[static_cast<size_t>(seek.enemy)].middle() : body;
            const Vec3 to = minus(after, shot.position), &v = shot.velocity;
            const float yaw = std::atan2(v.y, v.x) / kRadians, pitch = std::atan2(v.z, std::hypot(v.x, v.y)) / kRadians;
            const float turn = turn_of(std::atan2(to.y, to.x) / kRadians - yaw);
            const float tip = std::atan2(to.z, std::hypot(to.x, to.y)) / kRadians - pitch;
            if (length(to) > 30 && (std::fabs(turn) > 1 || std::fabs(tip) > 1)) {
                seek.missed = std::fabs(turn) > seek.yaw || std::fabs(tip) > seek.pitch ? seek.missed + 1 : 0;
                const float y = (yaw + std::clamp(turn, -seek.yaw, seek.yaw)) * kRadians;
                const float p = (pitch + std::clamp(tip, -seek.pitch, seek.pitch)) * kRadians;
                shot.velocity = {shot.speed * std::cos(y) * std::cos(p), shot.speed * std::sin(y) * std::cos(p),
                                 shot.speed * std::sin(p)};
            }
        }
        shot.velocity.z += shot.gravity;
        const Vec3 next = plus(shot.position, shot.velocity);
        Vec3 face;           // normal of the wall in the way
        bool fixed = false;  // and whether it is there to stay
        float wall = world.ray(shot.position, next, &face, &fixed);
        if (shot.mine) {
            Vec3 side;
            const float ship = hull(shot.position, next, &side);
            if (ship < wall) wall = ship, face = side, fixed = false;
        }
        // Water counts from above only, and only if it comes before the wall.
        const Impact* impact = impact_of(shot);
        Vec3 surface;
        const float water = impact && impact->water ? water_.ray(shot.position, next, &surface) : 1;
        const bool wet = water < wall && dot(surface, shot.velocity) < 0;
        if (wet) wall = water, face = surface, fixed = false;
        float first = wall;
        int hit = -1;  // the enemy, or any value from 0 for the player
        if (shot.mine) {
            for (size_t i = 0; i < enemies_.size(); ++i) {
                if ((!enemies_[i].there() && !enemies_[i].tumbles()) || enemies_[i].carried) continue;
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
        // Whom the siege cannon's shell hits, its explosion hurts as well (zBullet.dll 0x100017a0).
        const bool twice = shot.mine && shot.model == "w_siegecannon_bullet";
        const int boat = boat_met(shot.position, next, first);
        if (boat >= 0) {
            const Vec3 end = plus(shot.position, shot.velocity, first);
            convoy_.boats[static_cast<size_t>(boat)].health -= shot.damage;
            strike(shot, end, {}, false, false);
            if (shot.splash_radius > 0) hurt_boats(end, shot.splash, shot.splash_radius, twice ? -1 : boat);
            shot.gone = true;
            continue;
        }
        const int train = train_met(shot.position, next, first, !shot.mine);
        if (train >= 0) {
            Train& hit_one = trains_[static_cast<size_t>(train)];
            strike(shot, plus(shot.position, shot.velocity, first), {}, false, false);
            if (shot.mine && shot.splash_radius > 0) hurt_ships(plus(shot.position, shot.velocity, first), shot);
            if (hit_one.vulnerable) hit_one.health -= shot.damage;
            if (hit_one.health <= 0) hit_one.struck = true;
            shot.gone = true;
            continue;
        }
        bool struck = false;  // a walker or a car: any hit destroys it
        for (Mover& mover : movers_) {
            if (!shot.mine || mover.dead >= 0) continue;
            const float at = meets(shot.position, next, mover.middle(), mover.radius, mover.height);
            if (at > 1 || at > first) continue;
            destroy(mover);
            strike(shot, plus(shot.position, shot.velocity, at), {}, false, false);
            struck = true;
            break;
        }
        if (struck) {
            shot.gone = true;
            continue;
        }
        if (hit < 0 && wall >= 1) {
            shot.position = next;
            if (shot.age % 2 == 0) smoke(shot);
            shot.gone = shot.age > (shot.seek.life ? shot.seek.life : kShotLife);
            continue;
        }
        const Vec3 end = plus(shot.position, shot.velocity, std::min(first, 1.0f));
        const bool sinks = wet && hit < 0 && impact->water != kAsOnWalls;
        if (sinks && !*impact->water) {
            shot.gone = true;
            continue;
        }
        // For water the scripts load a second sound of each hit, "<name>_w".
        const char* const under = sinks ? "_w" : "";
        if (shot.model == "w_shrieker_bullet" || shot.model == "w_stonedog_bullet") {
            noise(named("zRocket", "ExplosionSound") + under, end);
        } else if (shot.model.rfind("w_valhalla", 0) == 0) {
            noise(named("zValhallaMissile", "ExplosionSound") + under, end);
        } else if (shot.model == "w_plasma200_bullet" || shot.model.rfind("w_plasmaburst", 0) == 0 ||
                   shot.model == "w_boss2_plasma_bullet" || shot.model == "w_arbiter_bullet") {
            noise(named("zPlasmaBullet", "ExplosionSound") + under, end);
        } else if (shot.model == "w_boss2_rocket_bullet") {
            noise(named("zGuidedRocket", "Explosion Sound") + under, end);
        } else if (shot.model == "w_boss3_plasmarepeater_bullet") {
            noise(named("zBoss3", "Plasma Hit Sound"), end);
        } else if (shot.model == "w_titan_firestreak" && shot.splash_radius > 0) {
            noise(named("zTitanCluster", "ExplosionSound"), end);
        } else if (shot.model == "w_torpedo_bullet") {
            noise(named("zTorpedo", "ExplosionSound") + under, end);
        } else if (shot.model == "w_siegecannon_bullet") {
            noise(named("zSiegeCannon", "HitSound") + under, end);
        } else if (shot.model == "w_zulu_bullet") {
            noise(named("zRocket", "ExplosionSound") + under, end);
        } else if (shot.model == "w_plasmarail_core") {
            noise(named("zPlasmaRailCannon", "HitSound") + under, end);
        } else if ((shot.model == "w_avenger_bullet01" || shot.model == "w_ironroar_bullet" ||
                    shot.model == "w_cyclone_bullet" || shot.model == "w_hyena_bomb_bullet") &&
                   (sinks ? splashes_++ : impacts_++) % 5 == 0) {
            // zBullet: only every fifth bullet that ends, on whomever, ricochets.
            const std::string one = "Riccochet" + std::to_string(chance(1, 3));
            noise({named("zBullet", one + "Sound") + under, end, false, 0,
                   pitched("zBullet", one + "PitchMin", one + "PitchMax")});
        }
        if (sinks) {
            explode(impact->water, plus(end, face, 1), end.z - 1, face);
            shot.gone = true;
            continue;
        }
        strike(shot, end, face, hit < 0, fixed);
        if (shot.splash_radius > 0) hurt_boats(end, shot.splash, shot.splash_radius);
        if (shot.mine && shot.splash_radius > 0) hurt_ships(end, shot);
        if (hit >= 0) {
            if (shot.mine) {
                // The height it has where it passes the enemy's axis: a rising shot meets the cylinder below that.
                const Enemy& target = enemies_[static_cast<size_t>(hit)];
                const Vec3& v = shot.velocity;
                const float flat_speed = v.x * v.x + v.y * v.y;
                const float on =
                    flat_speed > 0
                        ? ((target.position.x - end.x) * v.x + (target.position.y - end.y) * v.y) / flat_speed
                        : 0;
                damage(static_cast<size_t>(hit), shot.damage, player, end.z + v.z * on - target.position.z);
            } else
                arms_.health -= shot.damage;
        }
        if (shot.splash_radius > 0) {
            if (shot.mine) {
                for (Mover& mover : movers_)
                    if (mover.dead < 0 && length(minus(mover.middle(), end)) < shot.splash_radius + mover.radius)
                        destroy(mover);
                for (size_t i = 0; i < enemies_.size(); ++i)
                    if ((twice || static_cast<int>(i) != hit) &&
                        length(minus(enemies_[i].middle(), end)) < shot.splash_radius + enemies_[i].radius)
                        damage(i, shot.splash, player);
            } else if (hit < 0 && length(minus(body, end)) < shot.splash_radius) {
                arms_.health -= shot.splash;
            }
        }
        if (shot.mine && hit < 0)
            for (Door& door : doors_)
                if (door.door.touch() && door.holds(end, 3)) door.door.shot();
        // The player's shots hurt whatever can be shot to pieces, the enemies' only the buildings of a base.
        for (Prop& prop : props_) {
            if (prop.gone || !prop.shootable || (!shot.mine && !prop.group)) continue;
            const bool direct = hit < 0 && prop.holds(end, 3);
            if (direct) prop.health -= shot.damage;
            if ((twice || !direct) && shot.splash_radius > 0 && prop.takes_splash &&
                prop.holds(end, shot.splash_radius))
                prop.health -= shot.splash;
        }
        shot.gone = true;
    }
    shots_.erase(std::remove_if(shots_.begin(), shots_.end(), [](const Shot& s) { return s.gone; }), shots_.end());
    shots_.insert(shots_.end(), pieces.begin(), pieces.end());
    for (const auto& one : struck_) damage(one.first, one.second, player);
    struck_.clear();
}

void Battle::sail(const Player& player) {
    const Vec3 feet = player.position();
    std::vector<uint32_t> passed_numbers;
    convoy_.step(dead() ? nullptr : &feet, kPlayerRadius, kPlayerHeight, chained_, passed_numbers);
    for (const uint32_t number : passed_numbers) messages_.send(number);
    for (size_t i = 0; i < convoy_.boats.size(); ++i) {
        const Boat& boat = convoy_.boats[i];
        if (!boat.sunk) noise(boat.engine, boat.position, false, kBoatLoop + static_cast<int>(i));
    }
}

// The cargo of a manta: on its own path until that ends, from then on by itself.
void Battle::haul(Train& train, std::vector<uint32_t>& out) {
    if (train.cargo < 0 || !train.rides) return;
    Enemy& load = enemies_[static_cast<size_t>(train.cargo)];
    Mind& mind = minds_[static_cast<size_t>(train.cargo)];
    if (train.hauled < 0) {
        train.hauled = 0;
        mind.hauled = static_cast<bool>(train.haul);
        load.away = false;
    }
    if (!mind.hauled || load.dead >= 0) return;
    const float from = train.hauled;
    train.hauled = std::min(from + static_cast<float>(Player::kTicks), train.haul.length());
    std::vector<std::string> events;
    train.haul.events(from, train.hauled, events);
    for (const std::string& event : events)
        if (const uint32_t number = event_number(event)) out.push_back(number);
    const Matrix turned = train.haul.turned(train.hauled);
    load.position = train.haul.at(train.hauled);
    load.yaw = std::atan2(turned.m[1], turned.m[0]) / kRadians;
    mind.hauled = train.hauled < train.haul.length();
}

// zDropShip.dll (0x10001730): a trooper at one of the ship's four emitters, which sends the number of the one it
// copies (its word 10).
void Battle::let_out(Train& ship) {
    ship.dropping = false;
    if (!ship.troopers || !ship.body) return;
    for (size_t slot = ship.troopers; slot < ship.troopers + kTroopers; ++slot) {
        if (enemies_[slot].there()) continue;
        const std::string emitter = "a_m11_emit0" + std::to_string(chance(1, 4));
        Matrix part;
        if (!part_world(*ship.body, ship.at, emitter, "", 0, false, {}, {}, part)) part = ship.at;
        const uint32_t number = enemies_[slot].waits;
        release(slot, transform({}, part));
        enemies_[slot].waits = 0;
        messages_.send(number);
        return;
    }
}

void Battle::rail_traffic(const Player& player) {
    const Vec3 feet = player.position();
    std::vector<uint32_t> passed_numbers;
    for (size_t i = 0; i < trains_.size(); ++i) {
        Train& train = trains_[i];
        if (train.struck) {
            // zTrain::SpawnTrainExplosion (0x10001990) and zManta::ExplodeOrShutDown (0x10001b90): a blast, damage
            // around it and its number. A manta that still carries takes the cargo with it.
            train.struck = false;
            train.gone = true;
            const Vec3 at = train.position();
            explode("e_explosion_core", at, -1e9f);
            // The troop ship's bang is its own (zDropShip.dll 0x10001910), the picture its "Explosion Template".
            blast_noise(train.dropship ? "e_explosion_big_04" : random_explosion(train.section), "e_explosion_core",
                        at);
            if (!dead() && length(minus(feet, at)) < train.blast_radius) arms_.health -= train.blast_damage;
            messages_.send(train.sends);
            if (train.cargo >= 0 && train.carries) {
                Enemy& load = enemies_[static_cast<size_t>(train.cargo)];
                load.away = true;
                load.waits = 0;
                minds_[static_cast<size_t>(train.cargo)].hauled = false;
                train.cargo = -1;
            }
            continue;
        }
        train.step(static_cast<float>(Player::kTicks), passed_numbers);
        if (train.dropping) let_out(train);
        haul(train, passed_numbers);
        if (!train.moves()) continue;
        noise(train.airship ? train.drone : named(train.section, "Engine Sound"), train.position(), false,
              kTrainLoop + static_cast<int>(i));
        if (train.manta || train.airship || train.dropship) continue;
        // Its collision (0x10001640): "Impact Damage" each time it meets the player, who is knocked down.
        // ponytail: without the knock-back and the fall, so the mech stays in its way and soon dies of it.
        const std::vector<Ball> balls = train.placed();
        if (!dead() && std::any_of(balls.begin(), balls.end(), [&](const Ball& ball) {
                return std::hypot(ball.at.x - feet.x, ball.at.y - feet.y) < ball.radius + kPlayerRadius &&
                       std::fabs(ball.at.z - (feet.z + kPlayerHeight / 2)) < ball.radius + kPlayerHeight / 2;
            }))
            arms_.health -= number(dat_, "zTrain", "Impact Damage");
    }
    for (const uint32_t number : passed_numbers) messages_.send(number);
}

// ponytail: an enemy's shot only stops at the trains some enemy goes after; in the original any bullet hits any.
int Battle::train_met(const Vec3& from, const Vec3& to, float& first, bool only_hunted) const {
    int out = -1;
    for (size_t i = 0; i < trains_.size(); ++i) {
        if (!trains_[i].seen() || trains_[i].airship || (only_hunted && !trains_[i].hunted)) continue;
        for (const Ball& ball : trains_[i].placed()) {
            const float at = meets(from, to, ball.at, ball.radius, ball.radius * 2);
            if (at > 1 || at > first) continue;
            first = at;
            out = static_cast<int>(i);
        }
    }
    return out;
}

int Battle::boat_met(const Vec3& from, const Vec3& to, float& first) const {
    int out = -1;
    for (size_t i = 0; i < convoy_.boats.size(); ++i) {
        const Boat& boat = convoy_.boats[i];
        if (boat.sunk) continue;
        for (const Ball& ball : boat.placed(boat.position)) {
            const float at = meets(from, to, ball.at, ball.radius, ball.radius * 2);
            if (at > 1 || at > first) continue;
            first = at;
            out = static_cast<int>(i);
        }
    }
    return out;
}

// A blast hurts a dropship too: all of its 2000 health would be a lot for the bare hits.
void Battle::hurt_ships(const Vec3& at, const Shot& shot) {
    for (Train& train : trains_) {
        if (!train.dropship || train.gone || !train.vulnerable) continue;
        const std::vector<Ball> balls = train.placed();
        if (std::none_of(balls.begin(), balls.end(), [&](const Ball& ball) {
                return length(minus(ball.at, at)) < ball.radius + shot.splash_radius;
            }))
            continue;
        train.health -= shot.splash;
        if (train.health <= 0) train.struck = true;
    }
}

void Battle::hurt_boats(const Vec3& at, float damage, float radius, int not_this) {
    for (size_t i = 0; i < convoy_.boats.size(); ++i) {
        Boat& boat = convoy_.boats[i];
        if (boat.sunk || static_cast<int>(i) == not_this) continue;
        const std::vector<Ball> balls = boat.placed(boat.position);
        if (std::any_of(balls.begin(), balls.end(),
                        [&](const Ball& ball) { return length(minus(ball.at, at)) < radius + ball.radius; }))
            boat.health -= damage;
    }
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

// Vehicles stand in the player's way as long as they live, wherever they have got to.
void Battle::place_balls(World& world) const {
    std::vector<Ball> balls;
    for (size_t i = 0; i < enemies_.size(); ++i) {
        const Enemy& enemy = enemies_[i];
        if (enemy.dead >= 0) continue;
        const Matrix place = standing(enemy.position, enemy.yaw);
        for (const Ball& ball : minds_[i].balls) balls.push_back({transform(ball.at, place), ball.radius});
    }
    for (const Boat& boat : convoy_.boats) {
        if (boat.sunk) continue;
        const std::vector<Ball> placed = boat.placed(boat.position);
        balls.insert(balls.end(), placed.begin(), placed.end());
    }
    // A train that stands is in the way; one that rides runs over what is.
    for (const Train& train : trains_) {
        if (!train.seen() || train.moves()) continue;
        const std::vector<Ball> placed = train.placed();
        balls.insert(balls.end(), placed.begin(), placed.end());
    }
    world.set_balls(std::move(balls));
}

void Battle::explode(const std::string& model, const Vec3& at, float floor, const Vec3& normal) {
    if (model.empty()) return;
    const uint32_t seed = static_cast<uint32_t>(steps_) * 31 + static_cast<uint32_t>(blasts_.size());
    blasts_.push_back({model, at, floor, seed, 0, normal});
}

void Battle::strike(const Shot& shot, const Vec3& end, Vec3 normal, bool wall, bool fixed) {
    const Impact* impact = impact_of(shot);
    if (!impact) return;
    if (!wall) normal = {-shot.velocity.x, -shot.velocity.y, -shot.velocity.z};  // back where it came from
    const float length_of_it = std::max(length(normal), 1e-3f);
    const float side = dot(normal, shot.velocity) > 0 ? -length_of_it : length_of_it;
    normal = {normal.x / side, normal.y / side, normal.z / side};
    // An explosion (zexplosion) lies as its template does, a hit effect (zeffect) on the surface.
    const bool explosion = std::strncmp(impact->burst, "e_explosion", 11) == 0;
    const bool ground = wall && (explosion || normal.z > 0.5f);  // debris stays above what was hit
    explode(impact->burst, explosion ? end : plus(end, normal, 1), ground ? end.z - 1 : -1e9f,
            explosion ? Vec3{} : normal);
    if (!wall || !fixed || !*impact->mark) return;
    if (marks_.size() >= kMostMarks) marks_.erase(marks_.begin());
    marks_.push_back({impact->mark, plus(end, normal, 0.3f), -1e9f, 0, 0, normal});
}

float Battle::muzzle() const {
    const float ticks = static_cast<float>(steps_ - fired_) * 4;
    return ticks < kMuzzleTicks ? ticks : -1;
}

// As the script zBuilding, apart from its walls: it explodes, shakes the camera, hurts what its explosion reaches
// and may throw a girder out.
void Battle::fall(World& world, Player& player, Prop& prop) {
    noise(prop.sound, prop.middle());  // zBuilding plays its own, then every explosion again
    blast_noise(prop.sound, prop.explosion, prop.middle());
    explode(prop.explosion, prop.at, prop.low.z);
    const Vec3 to = minus(player.position(), prop.at);
    const float far = to.x * to.x + to.y * to.y + to.z * to.z, range = kShakeRange * kShakeRange;
    if (far < range) player.quake((1 - far / range) * kShakeAmplitude, kShakeTicks);
    hurt_around(prop, player);
    if (prop.girder >= 0 && between(0, 2) < 1) {
        Pickup& girder = pickups_[static_cast<size_t>(prop.girder)];
        girder.taken = false;
        girder.yaw += between(-90, 90);
    }
    if (!prop.ruin.empty()) world.add(prop.ruin);
}

float Prop::distance(const Vec3& point) const {
    const auto off = [](float at, float from, float to) { return std::max(std::max(from - at, at - to), 0.0f); };
    return length({off(point.x, low.x, high.x), off(point.y, low.y, high.y), off(point.z, low.z, high.z)});
}

// The explosion a building or a wreck sets off (zExplosion with a radius): everyone within it loses the full damage
// once, however far away and whatever wall is between, the player, enemies, cars and walkers, and what can be shot to
// pieces.
void Battle::hurt_around(const Prop& prop, const Player& player) {
    const Vec3 body = {player.position().x, player.position().y, player.position().z + kPlayerHeight / 2};
    if (length(minus(body, prop.at)) < prop.blast_radius + kPlayerRadius) arms_.health -= prop.blast_damage;
    for (size_t i = 0; i < enemies_.size(); ++i)
        if (length(minus(enemies_[i].middle(), prop.at)) < prop.blast_radius + enemies_[i].radius)
            damage(i, prop.blast_damage, player);
    for (Mover& mover : movers_)
        if (mover.dead < 0 && length(minus(mover.middle(), prop.at)) < prop.blast_radius + mover.radius) destroy(mover);
    for (Prop& other : props_)
        if (!other.gone && other.shootable && other.takes_splash && other.distance(prop.at) < prop.blast_radius)
            other.health -= prop.blast_damage;
}

// As zDoor: an iris sounds once a move; a jaw gate has an intro, a loop as long as it moves and an outro.
void Battle::door_noises(Door& door, size_t index) {
    const bool opening = std::strcmp(door.door.animation(), "door_open") == 0;
    const bool moving = door.door.moving();  // not while it is stuck: then the intro comes again when it goes on
    const Matrix place = door.door.place();
    const Vec3 at = door.walls.empty() ? Vec3{place.m[12], place.m[13], place.m[14]} : door.walls.front();
    const std::string way = opening ? "Open" : "Close";
    if (door.aperture) {
        if (moving && (!door.moved || opening != door.opening)) noise(named("zDoor", "Aperture" + way + "Sound"), at);
    } else if (moving) {
        noise({named("zDoor", "Jaw" + way + "LoopSound"), at, false,
               kDoorLoop + 2 * static_cast<int>(index) + (opening ? 1 : 0), 0, 0,
               named("zDoor", "Jaw" + way + "IntroSound")});
    } else if (door.moved) {
        noise(named("zDoor", door.door.stuck() ? "JawOpenStuckSound" : "Jaw" + way + "OutroSound"), at);
    }
    door.moved = moving;
    door.opening = opening;
}

// The hatches that are open: the enemy rises out of them and is let go as the number it waits for comes.
void Battle::open_hatches() {
    for (size_t h = 0; h < hatches_.size(); ++h) {
        Hatch& hatch = hatches_[h];
        if (hatch.time < 0) continue;
        const Prop& prop = props_[hatch.prop];
        const float before = hatch.time;
        hatch.time += 4;
        const Brood& brood = broods_[h];
        if (before < ZSds::kSpawn && hatch.time >= ZSds::kSpawn && !prop.gone) {
            for (const size_t slot : brood.slots) {
                // ponytail: two of one hatch at most; with both alive this round is lost. A third copy if it shows.
                if (!enemies_[slot].away && enemies_[slot].dead < 0) continue;
                enemies_[slot] = brood.enemy;
                minds_[slot] = brood.mind;
                minds_[slot].held = true;
                hatch.out = static_cast<int>(slot);
                break;
            }
        }
        Vec3 rises = prop.at;
        Matrix part;
        if (hatch.model && part_world(*hatch.model, hatch.place, "p_sds_enemyspawn" + hatch.script.suffix, "sds_open",
                                      hatch.time, false, {}, {}, part))
            rises = transform({}, part);
        if (hatch.out >= 0) enemies_[static_cast<size_t>(hatch.out)].position = rises;
        if (hatch.time < ZSds::kRelease) continue;
        if (hatch.out >= 0) {
            Enemy& enemy = enemies_[static_cast<size_t>(hatch.out)];
            minds_[static_cast<size_t>(hatch.out)].held = false;
            if (enemy.waits)
                messages_.send(enemy.waits);
            else
                enemy.awake = true;
        }
        noise(named("zSDS", "Move Outro Sound"), prop.at);
        hatch.time = -1;
        hatch.out = -1;
    }
}

// The lifts go their way and take along whom they carry.
void Battle::ride(World& world, Player& player) {
    carried_ = false;
    for (size_t i = 0; i < lifts_.size(); ++i) {
        Lift& lift = lifts_[i];
        if (!lift.play.moving()) {
            lift.under_way = false;
            continue;
        }
        const float before = lift.play.place().m[14];
        // Its numbers are sent by the player of the same object in messages_.
        std::vector<uint32_t> heard;
        lift.play.step(4, heard);
        const float dz = lift.play.place().m[14] - before;
        if (lift.part >= 0) {
            const Vec3& feet = player.position();
            float height = 0;
            if (world.floor_of(lift.part, feet.x, feet.y, feet.z + 6, kPlayerRadius, height) && height > feet.z - 6) {
                player.ride(dz);
                // Before it starts and while it goes; once it holds still again the ride is over.
                carried_ = carried_ || dz != 0 || !lift.under_way;
            }
            world.raise(lift.part, dz);
        }
        lift.under_way = lift.under_way || dz != 0;
        const Vec3 at = transform({}, lift.play.place());
        const int loop = kLiftLoop + static_cast<int>(i);
        if (!lift.play.moving()) {
            noise(lift.outro, at);
            ++changes_;  // where one gets to is another now
        } else {
            noise(lift.loop, at, false, loop);
        }
    }
}

// Takes away the walls of what is gone or open, and puts back those of what closes.
void Battle::shift(World& world, Player& player) {
    for (Prop& prop : props_) {
        if (prop.gone && ++prop.fallen == prop.blast_step) hurt_around(prop, player);
        if (prop.gone || prop.health > 0 || prop.part < 0) continue;
        if (prop.wait > 0) {
            --prop.wait;
            continue;
        }
        prop.gone = true;
        world.remove(prop.part);
        give_up(prop.item, prop.at);
        if (prop.building) {
            fall(world, player, prop);
        } else if (prop.shootable) {
            // zDestructible hands its sound to its explosions and plays it itself only for a generator.
            if (prop.sound == "e_explosion_generator") noise(prop.sound, prop.middle());
            blast_noise(prop.sound, prop.explosion, prop.middle());
            explode(prop.explosion, prop.at, prop.low.z);
        }
        if (prop.sends) messages_.send(prop.sends);
        ++changes_;
    }
    for (const Hatch& hatch : hatches_)
        if (props_[hatch.prop].gone && props_[hatch.prop].fallen == 0)
            explode("e_sds_fire", props_[hatch.prop].at, props_[hatch.prop].low.z);
    // What a building threw out or a crate or an enemy gave up drops to the floor.
    for (Pickup& girder : pickups_) {
        float below = 0;
        if ((girder.girder || girder.falls) && !girder.taken &&
            world.floor(girder.position.x, girder.position.y, girder.position.z, 4, below))
            girder.position.z = std::max(below, girder.position.z - 4);
    }
    for (size_t i = 0; i < doors_.size(); ++i) {
        Door& door = doors_[i];
        std::vector<uint32_t> sent;
        // ponytail: the original can shut on the mech and hold it; here it waits until the doorway is free.
        if (door.door.touch() && door.holds(player.position(), kPlayerRadius + 4)) door.door.hold();
        door.door.step(4, sent);
        for (const uint32_t number : sent) messages_.send(number);
        door_noises(door, i);
        if (door.door.blocks() == (door.part >= 0)) continue;
        if (door.part >= 0) {
            world.remove(door.part);
            door.part = -1;
        } else {
            door.part = world.add(door.walls);
        }
        if (!door.moves && !door.door.touch()) ++changes_;
    }
}

void Battle::enter(World& world, const std::function<std::vector<Vec3>(size_t)>& solid,
                   const std::function<std::vector<Ball>(const std::string&)>& balls,
                   const std::function<std::vector<Vec3>(size_t)>& ruin, const std::vector<Vec3>& water) {
    water_ = World(water);
    for (size_t i = 0; balls && i < enemies_.size(); ++i) {
        const std::string& script = enemies_[i].script;
        if (script == "ztank" || script == "zapc" || script == "zfirefly") minds_[i].balls = balls(enemies_[i].model);
    }
    for (Boat& boat : convoy_.boats)
        if (balls) boat.balls = balls(boat.model);
    for (Train& train : trains_)
        if (balls) train.balls = balls(train.model);
    place_balls(world);
    for (Prop& prop : props_) {
        const std::vector<Vec3> corners = solid(prop.moving);
        prop.low = {1e9f, 1e9f, 1e9f};
        prop.high = {-1e9f, -1e9f, -1e9f};
        for (const Vec3& v : corners) {
            prop.low = {std::min(prop.low.x, v.x), std::min(prop.low.y, v.y), std::min(prop.low.z, v.z)};
            prop.high = {std::max(prop.high.x, v.x), std::max(prop.high.y, v.y), std::max(prop.high.z, v.z)};
        }
        // A thing without walls ("shootme" of m08_a) cannot be hit: only a place its besiegers aim at.
        if (prop.group && corners.empty()) {
            prop.low = prop.high = prop.at;
            prop.shootable = false;
        }
        prop.part = world.add(corners);
        if (ruin) prop.ruin = ruin(prop.moving);
    }
    for (Cruiser& cruiser : cruisers_) {
        const Prop& prop = props_[cruiser.prop];
        world.remove(prop.part);  // nobody stands on a ship
        std::vector<Vec3> walls;
        Vec3 least = {1e9f, 1e9f, 1e9f}, most = {-1e9f, -1e9f, -1e9f};
        // The level holds it parked; what the path makes of that place is where it stands now.
        for (const Vec3& corner : solid(prop.moving)) {
            const Vec3 v = local(corner, cruiser.parked);
            least = {std::min(least.x, v.x), std::min(least.y, v.y), std::min(least.z, v.z)};
            most = {std::max(most.x, v.x), std::max(most.y, v.y), std::max(most.z, v.z)};
            walls.push_back(v);
        }
        hull_ = World(walls);
        cruiser.least = least;
        cruiser.most = most;
    }
    steer();
    for (Door& door : doors_) {
        if (!door.moves) door.walls = solid(door.moving);
        door.low = {1e9f, 1e9f, 1e9f};
        door.high = {-1e9f, -1e9f, -1e9f};
        for (const Vec3& v : door.walls) {
            door.low = {std::min(door.low.x, v.x), std::min(door.low.y, v.y), std::min(door.low.z, v.z)};
            door.high = {std::max(door.high.x, v.x), std::max(door.high.y, v.y), std::max(door.high.z, v.z)};
        }
        door.part = world.add(door.walls);
    }
    for (Lift& lift : lifts_) {
        lift.walls = solid(lift.moving);
        if (!lift.walls.empty()) lift.part = world.add(lift.walls);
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
    noise(named("wHud", "Show Message Sound"), {}, true);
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

std::string Battle::named(const char* section, const std::string& key) const {
    const auto found = dat_.find(section);
    if (found == dat_.end()) return {};
    const auto value = found->second.find(key);
    return value == found->second.end() ? std::string() : value->second;
}

void Battle::noise(std::string name, const Vec3& at, bool own, int loop) {
    noise({std::move(name), at, own, loop});
}

void Battle::noise(Noise heard) {
    if (!heard.name.empty()) noises_.push_back(std::move(heard));
}

int Battle::chance(int low, int high) {
    chance_ = chance_ * 1664525u + 1013904223u;
    return low + static_cast<int>((chance_ >> 16) % static_cast<uint32_t>(high - low + 1));
}

int Battle::pitched(const char* section, const std::string& low, const std::string& high) {
    const int from = std::atoi(named(section, low).c_str()), to = std::atoi(named(section, high).c_str());
    return to > from ? chance(from, to) : from;
}

// GetRandomExplosionName of the original's scripts.
std::string Battle::random_explosion(const char* section) {
    std::string type = named(section, "Explosion Type");
    if (type.empty()) type = named(section, "Explosion Sound Type");
    if (type.empty()) return {};
    const int sort = std::atoi(type.c_str());
    const std::string name = sort == 1   ? "e_explosion_glass_0"
                             : sort == 2 ? "e_explosion_big_0"
                                         : "e_explosion_small_0";
    return name + std::to_string(chance(1, sort == 1 ? 3 : 5));
}

// A gunship that loads the sounds of torpedoes or bombs takes theirs for its own explosions too (zHyena.dll
// 0x10001520, 0x10001920).
std::string Battle::explosion_sound(const Mind& mind) {
    if (mind.hyena.kit == ZHyena::Weapon::Streaks) return random_explosion(mind.section);
    const bool bombs = mind.hyena.kit == ZHyena::Weapon::Bombs;
    const std::string sound = named("zHyena", bombs ? "Bomb Explosion Sound" : "Torpedo Explosion Sound");
    return sound.empty() ? "e_explosion_generic_01" : sound;  // the script's own, the file names none for torpedoes
}

void Battle::blast_noise(const std::string& sound, const std::string& blast, const Vec3& at) {
    if (sound.empty() || blast.empty()) return;
    for (const float ticks : find_model_ ? explosion_times(blast, find_model_) : std::vector<float>{0}) {
        const Noise one{sound, at, false, 0, pitched("zExplosion", "ExplosionSoundPitchMin", "ExplosionSoundPitchMax")};
        const int steps = static_cast<int>(ticks) / 4;
        if (steps == 0)
            noise(one);
        else
            later_.emplace_back(steps, one);
    }
}

// The reticule clicks when it takes or loses an enemy, tracks the one it has and locks on it after a while (zPlayer,
// wHud).
void Battle::visor(const World& world, const Player& player) {
    const int enemy = aim(world, player).enemy;
    if ((enemy >= 0) != (aimed_ >= 0)) noise(named("zPlayer", "ReticuleChangeSound"), {}, true);
    if (enemy >= 0 && enemy != aimed_) {
        noise(named("wHud", "Reticule Track Sound"), {}, true);
        aimed_for_ = 0;
    }
    aimed_ = enemy;
    if (enemy >= 0 && ++aimed_for_ > kLockSteps) noise(named("wHud", "Reticule Lock Sound"), {}, true, kLockLoop);
}

// What goes on sounding: rockets and plasma in flight, health orbs, machines, the warning of a mech near its end.
void Battle::lasting_noises() {
    for (Shot& shot : shots_) {
        const bool plasma = shot.model == "w_plasma200_bullet" || shot.model.rfind("w_plasmaburst", 0) == 0 ||
                            shot.model == "w_boss2_plasma_bullet" || shot.model == "w_arbiter_bullet" ||
                            shot.model == "w_boss3_plasmarepeater_bullet",
                   guided = shot.model == "w_stonedog_bullet" || shot.model == "w_boss2_rocket_bullet";
        if (shot.as || (!plasma && !guided && shot.model != "w_shrieker_bullet" && shot.model != "w_valhalla_bullet"))
            continue;
        const char* section = plasma ? "zPlasmaBullet" : guided ? "zGuidedRocket" : "zRocket";
        if (!shot.serial) {
            shot.serial = ++serials_;
            shot.pitch = guided ? pitched(section, "Fly Pitch Min", "Fly Pitch Max")
                                : pitched(section, "FlyPitchMin", "FlyPitchMax");
        }
        // zRocket and zGuidedRocket name their sound themselves.
        noise({plasma ? named(section, "FlySound") : std::string("w_shrieker_bullet_loop"), shot.position, false,
               kShotLoop + shot.serial, shot.pitch});
    }
    for (size_t i = 0; i < pickups_.size(); ++i) {
        const Pickup& pickup = pickups_[i];
        if (!pickup.taken && !pickup.girder && pickup.model.rfind("p_health", 0) == 0)
            noise(named("zPickup", "IdleSound"), pickup.position, false, kIdleLoop + static_cast<int>(i));
    }
    for (size_t i = 0; i < props_.size(); ++i)
        if (!props_[i].gone) noise(props_[i].hum, props_[i].at, false, kHumLoop + static_cast<int>(i));
    // The patter of the ghost spiders, on the channels after the props'.
    for (size_t i = 0; i < enemies_.size(); ++i)
        if (enemies_[i].there() && enemies_[i].script == "zghostspider") {
            // In the air it beeps instead, on the mech it is still.
            const Ghost::Does does = minds_[i].ghost.does;
            if (does == Ghost::Does::Jump)
                noise(named(minds_[i].section, "Warning Sound"), enemies_[i].position, false,
                      kBeepLoop + static_cast<int>(i));
            else if (does != Ghost::Does::Cling)
                noise(named(minds_[i].section, "Step Land Sound"), enemies_[i].position, false,
                      kHumLoop + static_cast<int>(props_.size() + i));
        }
    if (!dead() && !fma().running() && arms_.health <= kLowArmour)
        noise("i_hud_health_warn", {}, true, kWarnLoop);  // wHud names it itself
}

// What the animation of the mech says: its steps, in water other ones, and where a punch or a stomp hits.
void Battle::step_noises(const Player& player, const Vec3& feet, const std::string& animation, float time, bool loops) {
    for (const std::string& event : passed(mech_, animation, time, loops, heard_, heard_at_)) {
        if (event == "punch") punch_lands(player);
        if (event == "stomp") stomp_lands(player);
        const bool left = event == "left_step";
        if (!left && event != "right_step") continue;
        float surface = 0;
        const bool wet =
            water_.floor(feet.x, feet.y, feet.z + kPlayerHeight, kPlayerRadius, surface) && surface > feet.z;
        const std::string side = left ? "StepSoundLeft" : "StepSoundRight";
        noise({named("zPlayer", wet ? "Water" + side : side), feet, true, 0,
               pitched("zPlayer", side + "PitchMin", side + "PitchMax"), left ? kLeftFoot : kRightFoot});
    }
}

// The player's steps, jumps and strafing, as zPlayer sounds them.
void Battle::move_noises(const Player& player) {
    const Vec3& feet = player.position();
    step_noises(player, feet, player.animation(), player.animation_time(), player.animation_loops());
    const auto strafes = [](Player::State s) {
        return s == Player::State::StrafeLeft || s == Player::State::StrafeRight;
    };
    const Player::State now = player.state();
    if (state_ == Player::State::Air && now != state_) noise(named("zPlayer", "LandSound"), feet, true);
    // The loop follows its intro; zPlayer reads no outro.
    if (strafes(now))
        noise(
            {named("zPlayer", "StrafeLoopSound"), feet, true, kStrafeLoop, 0, 0, named("zPlayer", "StrafeIntroSound")});
    state_ = now;
}

// Engines and the steps of the enemies.
void Battle::enemy_noises() {
    for (size_t i = 0; i < enemies_.size(); ++i) {
        const Enemy& enemy = enemies_[i];
        Mind& mind = minds_[i];
        if (!enemy.there() || enemy.waits) continue;
        const int engine = kEngineLoop + static_cast<int>(i);
        if (enemy.coming || enemy.script == "zhyena")
            noise(named(mind.section, "Engine Sound"), enemy.middle(), false, engine);
        noise(named(mind.section, "Fly Sound"), enemy.middle(), false, engine);
        if (mind.flies) noise(named(mind.section, "Thrust Sound"), enemy.middle(), false, engine);
        if (mind.burst > 1 && enemy.script == "zblackwidow")
            noise(named(mind.section, "Fire Sound Loop"), enemy.middle(), false, engine);
        for (const std::string& event :
             passed(mind.body, mind.animation, mind.time, mind.loop, mind.heard, mind.heard_at))
            if (event.find("step") != std::string::npos) noise(named(mind.section, "Step Sound"), enemy.position);
    }
}

void Battle::step(World& world, Player& player, const Keys& keys) {
    ++steps_;
    for (Pickup& pickup : pickups_) {
        if (pickups_seen_) break;
        float above = 0;
        for (const Prop& prop : props_)
            if (prop.building && prop.holds(pickup.position, 1))
                pickup.outside = !world.floor(pickup.position.x, pickup.position.y, prop.high.z + 5, 4, above) ||
                                 above < pickup.position.z + 20;
    }
    pickups_seen_ = true;
    noises_.clear();
    for (auto& waiting : later_)
        if (--waiting.first == 0) noise(waiting.second);
    later_.erase(std::remove_if(later_.begin(), later_.end(), [](const auto& one) { return one.first <= 0; }),
                 later_.end());
    for (Blast& blast : blasts_) ++blast.steps;
    // ponytail: a placed effect runs round and round between two ages of a blast; the flames jump once a round.
    for (Blast& fire : fires_)
        if (++fire.steps >= ZExplosion::kSteps) fire.steps = kFireWarm;
    for (Streak& streak : streaks_) ++streak.steps;
    streaks_.erase(std::remove_if(streaks_.begin(), streaks_.end(), [](const Streak& s) { return s.opacity() <= 0; }),
                   streaks_.end());
    blasts_.erase(std::remove_if(blasts_.begin(), blasts_.end(),
                                 [](const Blast& blast) { return blast.steps > ZExplosion::kSteps; }),
                  blasts_.end());
    ouch_wait_ = std::max(ouch_wait_ - 1, 0);
    const float health = arms_.health;
    if (message_steps_ > 0) message_steps_--;
    if (message_steps_ == 0) message_.clear();
    if (dead() && ++dead_ > kStayDead && keys.fire && outcome_ == Outcome::Playing) outcome_ = Outcome::Lost;
    const bool watching = fma().running();
    if (watching) {
        punching_ = aimed_ = -1;
        stomping_ = false;
        play_arms(world, player);
        if (keys.fire && !fire_held_) messages_.skip_scene();  // a fire held from before does not
        fire_held_ = keys.fire;
    } else if (!dead()) {
        arm(world, player, keys);
        collect(player);
    }
    hear(player);
    play_orders(player);
    // In the step the scene ends, for what is saved or goes on to the next level.
    if (played_ && (!fma().running() || !next_level_.empty())) end_arms(player);
    Matrix left;
    if (messages_.take_left(left))
        player.put({left.m[12], left.m[13], left.m[14]}, std::atan2(left.m[1], left.m[0]) / kRadians);
    if (fma().shake_ticks() > 0) player.quake(fma().shake(), fma().shake_ticks());
    for (const auto& blast : fma().blasts()) explode(blast.first, blast.second, blast.second.z);
    if (!watching) steer();
    for (size_t i = 0; i < enemies_.size() && !watching; ++i) think(world, player, i);
    if (!dead() && !watching) trample(player);
    for (size_t i = 0; i < movers_.size(); ++i) drive(world, player, i);
    for (ZWarningLights& light : warning_lights_) ++light.steps;
    if (!watching) sail(player), rail_traffic(player);
    if (!dead() && !watching) {
        move_noises(player);
        visor(world, player);
    }
    // In a scene an actor moves the mech, and zPlayer hears its animations as ever.
    if (watching)
        for (const FmaPose& pose : fma().actors()) {
            const Vec3 at = {pose.place.m[12], pose.place.m[13], pose.place.m[14]};
            if (pose.target == kFmaPlayer)  // where the actor walks, which may be in water
                step_noises(player, at, pose.animation, pose.time, pose.loop);
            // zRocket.dll (0x100011f0): one without properties is parked and does what its actor says.
            const auto rocket = rockets_.find(pose.target);
            if (rocket != rockets_.end()) {
                if (pose.smokes) {
                    Shot flies;
                    flies.model = "w_shrieker_bullet";
                    flies.position = at;
                    flies.tail = length(minus(at, rocket->second)) < 200 ? rocket->second : at;
                    if (steps_ % 2 == 0) smoke(flies), rocket->second = at;
                    noise({"w_shrieker_bullet_loop", at, false,
                           kRocketLoop + static_cast<int>(std::distance(rockets_.begin(), rocket))});
                }
                if (pose.collides) {
                    explode("e_explosion_core", at, -1e9f);
                    noise(named("zRocket", "ExplosionSound"), at);
                }
            }
            for (const Boss& boss : bosses_) {
                if (pose.target != enemies_[boss.enemy].name || pose.animation != "a_boss1_intro") continue;
                std::vector<const char*> sounds;
                boss.mind.intro(pose.time, sounds);
                boss_sounds(sounds, at);
            }
        }
    if (!watching) enemy_noises();
    place_balls(world);
    if (!watching || played_) fly_shots(world, player, watching);
    for (size_t i = 0; i < convoy_.boats.size(); ++i) {
        Boat& boat = convoy_.boats[i];
        if (boat.sunk || boat.health > 0) continue;
        // zConvoy.dll (0x100019f0): an explosion, its death sound and its number.
        convoy_.sink(i);
        explode("e_explosion_core", boat.position, -1e9f);
        blast_noise(random_explosion("zConvoy"), "e_explosion_core", boat.position);
        noise(named("zConvoy", "Death Sound"), boat.position);
        messages_.send(boat.sinks);
    }
    if (!watching) open_hatches();
    ride(world, player);
    shift(world, player);
    if (!dead() && arms_.health <= 0) {
        arms_.health = 0;
        dead_ = 0;
        player.act("slave0_death", static_cast<float>(kStayDead * 4));
        noise(named("zPlayer", "DeathSound"), player.position(), true);
        messages_.send(kPlayerDied);  // as zPlayer::StartDeath: counters and timers end, the radio has a last word
    } else if (!dead() && arms_.health < health && ouch_wait_ == 0) {
        noise({named("zPlayer", "Ouch Sound " + std::to_string(chance(1, 4))), player.position(), true, 0,
               pitched("zPlayer", "OuchPitchMin", "OuchPitchMax")});
        ouch_wait_ = kStepsPerSecond;
    }
    lasting_noises();
    step_meters();
}

void Battle::step_meters() {
    for (Prop& prop : props_)
        if (!prop.gone) prop.meter.step(prop.health, prop.full, Player::kTicks);
    for (Enemy& enemy : enemies_)
        if (enemy.there()) enemy.meter.step(enemy.health, enemy.full, Player::kTicks);
    for (Train& train : trains_)
        if (!train.gone) train.meter.step(train.health, train.full, Player::kTicks);
    for (Base& base : bases_) base.meter.step(share(base), 1, Player::kTicks);
}

std::set<uint32_t> Battle::can_send() const {
    std::set<uint32_t> out = {level_.starts, kPlayerDied};
    messages_.can_send(out);
    for (const Prop& prop : props_) out.insert(prop.sends);
    for (const Door& door : doors_) door.door.can_send(out);
    for (const Boss3& boss : bosses3_) boss.mind.can_send(out);
    for (const Boss4& boss : bosses4_) out.insert(boss.mind.dies);
    for (const Boss5& boss : bosses5_) out.insert(boss.mind.dies);
    std::vector<std::string> events;
    for (const Mind& mind : minds_) {
        out.insert(mind.last_words);
        if (mind.path) mind.path.events(0, 1e9f, events);
    }
    for (const auto& path : chained_) path.second.events(0, 1e9f, events);
    for (const Boat& boat : convoy_.boats) {
        out.insert(boat.sinks);
        if (boat.path) boat.path.events(0, 1e9f, events);
    }
    for (const Train& train : trains_) {
        out.insert(train.sends);
        if (train.path) train.path.events(0, 1e9f, events);
        if (train.haul) train.haul.events(0, 1e9f, events);
    }
    for (const std::string& event : events) out.insert(event_number(event));
    out.erase(0);
    return out;
}

Camera Battle::view(const World& world, const Player& player, const Vec3& at, float share) const {
    Matrix place;
    if (!fma().camera(place)) return player_camera(world, player, at, share);
    Camera camera = camera_from(place);
    camera.position = {camera.position.x + camera.right.x * player.shake(),
                       camera.position.y + camera.right.y * player.shake(), camera.position.z + player.shake()};
    return camera;
}

// What the scripts answer to message 0x40a and set up as flags: docs/exploration.md, "Licht der Gegner".
FigureLight Battle::figure_light(const std::string& script) const {
    static const std::set<std::string> kCameraLit = {
        "zarbiter", "zblackwidow", "zbloodknight", "zboss1",  "zboss2",       "zboss3",     "zboss4",
        "zboss5",   "zdropship",   "zghostspider", "zjammer", "zpiranha",     "zraider",    "zsentinel1",
        "zshiva",   "zslave1",     "ztank",        "ztitan",  "zumberknight", "zwolfspider"};
    const auto rgb = [](float red, float green, float blue) {
        const auto byte = [](float share) {
            return static_cast<uint32_t>(std::lround(std::min(std::max(share, 0.0f), 1.0f) * 255));
        };
        return byte(red) << 16 | byte(green) << 8 | byte(blue);
    };
    FigureLight out;
    out.camera = kCameraLit.count(script) != 0;
    // The other sorts that add an "Ambient Modifier" to their floor's light have 0 there.
    if (script == "ztank") out.add = number(dat_, "zTank", "Ambient Modifier");
    if (script == "zapc") out.add = number(dat_, "zAPC", "Ambient Modifier");
    if (script == "zfirefly") out.add = number(dat_, "zFireFly", "Ambient Modifier");
    if (script == "zboss4") out.add = number(dat_, "zBoss4", "Ambient Modifier");
    if (script == "zboss5") out.add = number(dat_, "zBoss5", "Ambient Modifier");
    if (script == "zboss1" || script == "zboss2") {
        const char* s = script == "zboss1" ? "zBoss1" : "zBoss2";
        out.fixed = rgb(number(dat_, s, "Red Ambient Value"), number(dat_, s, "Green Ambient Value"),
                        number(dat_, s, "Blue Ambient Value"));
    }
    if (script == "zboss3")  // its three shapes have the same colour
        out.fixed =
            rgb(number(dat_, "zBoss3", "Alpha Red Ambient Value"), number(dat_, "zBoss3", "Alpha Green Ambient Value"),
                number(dat_, "zBoss3", "Alpha Blue Ambient Value"));
    // zHyena.dll asks for an "Ambient Value" that the file lacks: its own 0.5 holds.
    if (script == "zhyena") out.fixed = rgb(0.5f, 0.5f, 0.5f);
    // The cars answer a grey of their own (zHover.dll 0x10001b0b, zTraffic.dll 0x10001dd0), neither has the camera's
    // light.
    if (script == "zhover" || script == "ztraffic") out.fixed = rgb(0.5f, 0.5f, 0.5f);
    if (script == "zcommando") {
        const float grey = number(dat_, "zCommando", "Ambient Value");
        out.fixed = rgb(grey, grey, grey);
    }
    return out;
}

float glow_rate(const std::string& model) {
    return model == "w_shrieker_gun" || model == "w_stonedog_gun" || model == "w_valhalla_gun" ? 0.05f : 0.01f;
}

std::vector<Visual> Battle::visuals() const {
    std::vector<Visual> out;
    for (size_t i = 0; i < enemies_.size(); ++i) {
        const Enemy& enemy = enemies_[i];
        const Mind& mind = minds_[i];
        out.push_back({enemy.position, enemy.yaw, mind.animation, mind.time, mind.loop,
                       // A boss that still waits is not there to be seen: a scene brings it in.
                       !enemy.away && !(enemy.script == "ztitan" && enemy.waits && !mind.hauled) &&
                           !(enemy.script == "zembryo" && enemy.dead >= 0) && enemy.script != "zboss1" &&
                           enemy.script != "zboss2" && enemy.script != "zboss4" && enemy.script != "zboss5" &&
                           (enemy.dead < 0 || mind.corpse || enemy.dead < kCorpse || enemy.script == "zhyena"),
                       enemy.pitch, enemy.roll});
        if (enemy.stance) out.back().place = enemy.place();
        if (enemy.dead < 0) out.back().over = shot_overlay(enemy.script, mind.since_shot);
    }
    for (const Pickup& pickup : pickups_) out.push_back({pickup.position, pickup.yaw, "", 0, true, !pickup.taken});
    for (const Mover& mover : movers_) {
        if (mover.hover) {
            out.push_back({mover.position, mover.yaw, "", 0, true, mover.away == 0, mover.pitch, mover.roll});
            continue;
        }
        const float time = 4.0f * static_cast<float>(mover.dead >= 0 ? mover.dead : steps_);
        const bool wrecked = mover.dead >= 0 && !mover.walker;
        out.push_back({mover.position, mover.yaw,
                       !mover.walker     ? ""
                       : mover.dead >= 0 ? "walker_death"
                                         : "walker_walk",
                       mover.walker ? time : 0, mover.dead < 0, mover.dead < kCorpse && !wrecked});
    }
    // A wrecked car falls once and stays where it fell; what is left of a hovercar flies on for a while.
    // ponytail: the original fades that out, here it is gone at once.
    for (const Mover& mover : movers_) {
        if (mover.wreck().empty()) continue;
        const Piece& piece = mover.piece;
        if (mover.hover)
            out.push_back({piece.position, piece.yaw, "", 0, false, piece.left > 0, piece.pitch, piece.roll});
        else
            out.push_back({mover.position, mover.yaw, mover.fall(), 4.0f * static_cast<float>(std::max(mover.dead, 0)),
                           false, mover.dead >= 0});
    }
    // The turret of a spider is a thing of its own on its back, turned to the player; the wreck of a freight tank one
    // that shows once the tank is gone.
    for (size_t i = 0; i < enemies_.size(); ++i) {
        const Enemy& enemy = enemies_[i];
        if (enemy.script == "zumberknight") {
            const ZKnight& knight = minds_[i].knight;
            out.push_back({knight.shield, knight.front, "a_umbershield_extend", 1e6f, false,
                           knight.planted && !enemy.away && enemy.dead < kCorpse});
        }
        if (enemy.script == "zembryo") {
            out.push_back({enemy.position, enemy.yaw, "", 0, false, enemy.dead >= 0});
            if (enemy.stance) out.back().place = enemy.place();
        }
        if (enemy.script != "zblackwidow") continue;
        const Mind& mind = minds_[i];
        Vec3 at = enemy.middle();
        Matrix part;
        if (mind.body && part_world(*mind.body, enemy.place(), "a_blackwidow_turret_emitter", mind.animation, mind.time,
                                    mind.loop, {}, {}, part))
            at = transform({}, part);
        out.push_back({at, enemy.yaw, "blackwidow_fire_weapon", 0, false, !enemy.away && enemy.dead < kCorpse});
        if (enemy.dead < 0) out.back().over = shot_overlay(enemy.script, mind.since_shot);
        if (enemy.stance) {
            Matrix on = *enemy.stance;
            on.m[12] = at.x, on.m[13] = at.y, on.m[14] = at.z;
            out.back().place = on;
        }
    }
    return out;
}

}  // namespace sz
