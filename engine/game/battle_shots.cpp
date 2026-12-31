#include "game/battle.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

#include "game/battle_internal.h"

namespace sz {
namespace {

constexpr int kShotLife = 300;  // steps: 1200 ticks, as in the scripts (only zBullet has 960)
// The titan's streaks (zTitanCluster.dll 0x10001870, 0x10001e30): units a tick, how much of the way they fly in their
// arc, and what they fall a step after it.
constexpr float kStreakArc = 0.98f, kStreakFall = 0.5f;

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
constexpr size_t kMostMarks = 64;  // assumed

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

// Where a shot's way of this step ends.
struct Battle::Course {
    Vec3 next;                    // where it gets to with nothing in the way
    Vec3 face;                    // normal of the wall in the way
    bool fixed = false;           // and whether that is there to stay
    float wall = 1;               // share of the way up to the wall or the water
    bool wet = false;             // it is water
    const char* water = nullptr;  // what the shot leaves there, as Impact::water
    float first = 1;              // share of the way up to what it meets first
    int hit = -1;                 // the enemy, or any value from 0 for the player
};

void Battle::fly_shots(const World& world, const Player& player, bool played) {
    const Vec3 body = {player.position().x, player.position().y, player.position().z + kPlayerHeight / 2};
    std::vector<Shot> pieces;  // of the missiles that come apart in this step
    for (Shot& shot : shots_) {
        if (shot.played != played) continue;
        speed_up(shot);
        if (shot.split > 0 && !shot.gone) {
            shot.split -= shot.speed;
            if (shot.split <= 0) split(shot, pieces);
        }
        if (shot.gone) continue;
        guide(shot, body);
        shot.velocity.z += shot.gravity;
        Course course = course_of(world, shot, body);
        ++shot.age;
        if (hits_vehicle(shot, course)) {
            shot.gone = true;
        } else if (course.hit < 0 && course.wall >= 1) {
            shot.position = course.next;
            if (shot.age % 2 == 0) smoke(shot);
            shot.gone = shot.age > (shot.seek.life ? shot.seek.life : kShotLife);
        } else {
            land(player, shot, course, body);
        }
    }
    shots_.erase(std::remove_if(shots_.begin(), shots_.end(), [](const Shot& s) { return s.gone; }), shots_.end());
    shots_.insert(shots_.end(), pieces.begin(), pieces.end());
    for (const auto& one : struck_) damage(one.first, one.second, player);
    struck_.clear();
}

// Along the titan's arc, and faster for what climbs to its top speed.
void Battle::speed_up(Shot& shot) {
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
}

// zGuidedRocket.dll (0x10001880): after 0.4 s it turns after the player, at most so far a step.
void Battle::guide(Shot& shot, const Vec3& body) {
    Shot::Seek& seek = shot.seek;
    const bool seeks = seek.life > 0 && shot.age >= 12 && seek.missed < seek.limit &&
                       (seek.enemy >= 0 ? enemies_[static_cast<size_t>(seek.enemy)].there() : !dead());
    if (!seeks) return;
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

Battle::Course Battle::course_of(const World& world, const Shot& shot, const Vec3& body) const {
    Course course;
    course.next = plus(shot.position, shot.velocity);
    const Vec3& next = course.next;
    course.wall = world.ray(shot.position, next, &course.face, &course.fixed);
    if (shot.mine) {
        Vec3 side;
        const float ship = hull(shot.position, next, &side);
        if (ship < course.wall) course.wall = ship, course.face = side, course.fixed = false;
    }
    // Water counts from above only, and only if it comes before the wall.
    const Impact* impact = impact_of(shot);
    course.water = impact ? impact->water : nullptr;
    Vec3 surface;
    const float water = impact && impact->water ? water_.ray(shot.position, next, &surface) : 1;
    course.wet = water < course.wall && dot(surface, shot.velocity) < 0;
    if (course.wet) course.wall = water, course.face = surface, course.fixed = false;
    course.first = course.wall;
    if (shot.mine) {
        for (size_t i = 0; i < enemies_.size(); ++i) {
            if ((!enemies_[i].there() && !enemies_[i].tumbles()) || enemies_[i].carried) continue;
            const float at =
                meets(shot.position, next, enemies_[i].middle(), enemies_[i].radius + 2, enemies_[i].height + 4);
            if (at <= 1 && at <= course.first) {
                course.first = at;
                course.hit = static_cast<int>(i);
            }
        }
    } else if (!dead()) {
        const float at = meets(shot.position, next, body, kPlayerRadius, kPlayerHeight);
        if (at <= 1 && at <= course.first) {
            course.first = at;
            course.hit = 0;
        }
    }
    return course;
}

// A boat, a train or a walker or car, which any hit destroys, is met first; true: the shot ends on it.
bool Battle::hits_vehicle(const Shot& shot, Course& course) {
    const Vec3& next = course.next;
    const int boat = boat_met(shot.position, next, course.first);
    if (boat >= 0) {
        // Whom the siege cannon's shell hits, its explosion hurts as well (zBullet.dll 0x100017a0).
        const bool twice = shot.mine && shot.model == "w_siegecannon_bullet";
        const Vec3 end = plus(shot.position, shot.velocity, course.first);
        convoy_.boats[static_cast<size_t>(boat)].health -= shot.damage;
        strike(shot, end, {}, false, false);
        if (shot.splash_radius > 0) hurt_boats(end, shot.splash, shot.splash_radius, twice ? -1 : boat);
        return true;
    }
    const int train = train_met(shot.position, next, course.first, !shot.mine);
    if (train >= 0) {
        Train& hit_one = trains_[static_cast<size_t>(train)];
        strike(shot, plus(shot.position, shot.velocity, course.first), {}, false, false);
        if (shot.mine && shot.splash_radius > 0) hurt_ships(plus(shot.position, shot.velocity, course.first), shot);
        if (hit_one.vulnerable) hit_one.health -= shot.damage;
        if (hit_one.health <= 0) hit_one.struck = true;
        return true;
    }
    for (Mover& mover : movers_) {
        if (!shot.mine || mover.dead >= 0) continue;
        const float at = meets(shot.position, next, mover.middle(), mover.radius, mover.height);
        if (at > 1 || at > course.first) continue;
        destroy(mover);
        strike(shot, plus(shot.position, shot.velocity, at), {}, false, false);
        return true;
    }
    return false;
}

// The shot ends on a wall, in water or on whom it hit.
void Battle::land(const Player& player, Shot& shot, const Course& course, const Vec3& body) {
    const int hit = course.hit;
    const Vec3 end = plus(shot.position, shot.velocity, std::min(course.first, 1.0f));
    const bool sinks = course.wet && hit < 0 && course.water != kAsOnWalls;
    if (sinks && !*course.water) {
        shot.gone = true;
        return;
    }
    impact_noise(shot, end, sinks);
    if (sinks) {
        explode(course.water, plus(end, course.face, 1), end.z - 1, course.face);
        shot.gone = true;
        return;
    }
    strike(shot, end, course.face, hit < 0, course.fixed);
    if (shot.splash_radius > 0) hurt_boats(end, shot.splash, shot.splash_radius);
    if (shot.mine && shot.splash_radius > 0) hurt_ships(end, shot);
    if (hit >= 0) {
        if (shot.mine) {
            // The height it has where it passes the enemy's axis: a rising shot meets the cylinder below that.
            const Enemy& target = enemies_[static_cast<size_t>(hit)];
            const Vec3& v = shot.velocity;
            const float flat_speed = v.x * v.x + v.y * v.y;
            const float on = flat_speed > 0
                                 ? ((target.position.x - end.x) * v.x + (target.position.y - end.y) * v.y) / flat_speed
                                 : 0;
            damage(static_cast<size_t>(hit), shot.damage, player, end.z + v.z * on - target.position.z);
        } else
            arms_.health -= shot.damage;
    }
    splash(player, shot, hit, end, body);
    shot.gone = true;
}

// For water the scripts load a second sound of each hit, "<name>_w".
void Battle::impact_noise(const Shot& shot, const Vec3& end, bool sinks) {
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
}

// What the blast of a shot that ended at `end` hurts besides whom it hit: walkers, cars, enemies, the player, and doors
// and buildings.
void Battle::splash(const Player& player, const Shot& shot, int hit, const Vec3& end, const Vec3& body) {
    // Whom the siege cannon's shell hits, its explosion hurts as well (zBullet.dll 0x100017a0).
    const bool twice = shot.mine && shot.model == "w_siegecannon_bullet";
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
        if ((twice || !direct) && shot.splash_radius > 0 && prop.takes_splash && prop.holds(end, shot.splash_radius))
            prop.health -= shot.splash;
    }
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

}  // namespace sz
