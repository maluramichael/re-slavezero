// The helpers and constants that the files of the fight (battle*.cpp) share. Only those files include it.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <stdexcept>
#include <string>

#include "game/battle.h"
#include "game/vec.h"

namespace sz {

constexpr float kRadians = 3.14159265f / 180;
constexpr int kStepsPerSecond = 30;
constexpr float kPlayerRadius = 16, kPlayerHeight = 70, kMuzzle = 45;
constexpr float kEnemyTurn = 6;  // degrees a step
constexpr float kEnemyStepUp = 25, kEnemyDrop = 40;
constexpr float kJammerAim = 89;  // degrees to either side (zJammer.dll 0x10004b60)
// The black widow (zBlackWidow.dll, SlaveZero.dat "Reactive ..."), ticks.
constexpr float kWidowSeen = 120, kWidowLag = 300, kWidowStill = 120, kWidowWander = 180;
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
constexpr const char *kTurretUp = "a_plasmaturret_pop up", *kTurretDown = "a_plasmaturret_go down",
                     *kTurretFires = "a_plasmaturret_fire", *kTurretEmitter = "a_turret_plasma200_live_emitter";
// The other sort, which only stands there.
constexpr const char *kFlakIdle = "a_flakgun_idle", *kFlakFires = "a_flakgun_fire",
                     *kFlakEmitter = "a_flakgun_emmitter";  // sic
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
constexpr const char *kAsOnWalls = "wall", *kWaterBlast = "e_explosion_water";
constexpr size_t kTroopers = 6;  // assumed: as many of a dropship's troopers as stand at once

inline Vec3 minus(const Vec3& a, const Vec3& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
inline Vec3 plus(const Vec3& a, const Vec3& b, float t = 1) {
    return {a.x + b.x * t, a.y + b.y * t, a.z + b.z * t};
}
inline float dot(const Vec3& a, const Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
inline float length(const Vec3& a) {
    return std::sqrt(dot(a, a));
}
// A number of things from a table or an object (shots of a salvo, a brood): the game's largest is 70. A broken one
// would spawn millions.
constexpr int kMostAtOnce = 200;
inline int count_of(float value) {
    return std::clamp(static_cast<int>(value), 0, kMostAtOnce);
}
// The values come from the player's own SlaveZero.dat: there is nothing to put in their place.
inline float number(const Dat& dat, const char* section, const char* key) {
    const auto found = dat.find(section);
    if (found != dat.end()) {
        const auto value = found->second.find(key);
        if (value != found->second.end()) return text_number(value->second);
    }
    throw std::runtime_error(std::string("SlaveZero.dat misses [") + section + "] " + key);
}
// The length of an animation in ticks, the longest of all parts that have it.
inline float length_of(const Model& model, const char* animation) {
    const auto found = model.tracks.find(animation);
    float out = found == model.tracks.end() ? 0 : found->second.length;
    for (const Model& child : model.children) out = std::max(out, length_of(child, animation));
    return out;
}
// How far along from -> to the standing cylinder of `radius` and `height` with its middle at `middle` is met, 0 to 1;
// more than 1: not at all.
inline float meets(const Vec3& from, const Vec3& to, const Vec3& middle, float radius, float height) {
    const Vec3 along = minus(to, from);
    const float square = along.x * along.x + along.y * along.y;
    float t = square > 0 ? ((middle.x - from.x) * along.x + (middle.y - from.y) * along.y) / square : 0;
    t = std::max(0.0f, std::min(1.0f, t));
    const Vec3 at = plus(from, along, t);
    return flat(at, middle) <= radius && std::fabs(at.z - middle.z) <= height / 2 ? t : 2.0f;
}

}  // namespace sz
