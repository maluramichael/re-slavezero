#include "game/battle.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "game/battle_internal.h"

namespace sz {
namespace {

constexpr float kChasm = 600;  // a jammer does not jet out over a floor this far down: it would never come back
// zBloodKnight.dll (0x10001920, 0x10001ba0, 0x10004330): its jump and dodge animations, the rest after a dodge and
// how long it goes on without sight of the player.
constexpr float kBloodJump = 101, kBloodDodge = 21, kBloodDodgeRest = 120, kBloodLost = 300;
constexpr float kBloodSight = 600;  // it sees as far as the walls let it: assumed

}  // namespace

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
    mind.volley = gun == 3 ? count_of(read("Num Shots Max")) : 1;
    mind.burst_min = gun == 3 ? 1 : count_of(read("Num Shots Min"));
    mind.burst_max = gun == 3 ? 1 : count_of(read("Num Shots Max"));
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
    if (ghost.does == Does::Cling) return weld(player, index);

    const Vec3 to = player.position();
    const Vec3 before = enemy.position;
    const Vec3 eye = enemy.above(enemy.height * 0.8f);
    const Vec3 target = {to.x, to.y, to.z + kPlayerHeight / 2};
    const float gap = std::max(flat(enemy.position, to), 1.0f);
    const bool sees = !dead() && length(minus(target, eye)) < kBloodSight && world.ray(eye, target) >= 1;
    if (sees) enemy.awake = true, ghost.fuse = kBloodLost;
    const float wanted = std::atan2(to.y - before.y, to.x - before.x) / kRadians;

    if (ghost.does == Does::Jump || ghost.does == Does::Dodge) return leap(world, player, index, before);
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
        show_ghost(mind, mind.idle);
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
            show_ghost(mind, "a_bloodknight_jump", false);
        } else {
            mind.parasite.dodge = kBloodDodge + kBloodDodgeRest;
            show_ghost(mind, between(0, 1) < 0.5f ? "a_bloodknight_dodge_left" : "a_bloodknight_dodge_right", false);
        }
        mind.time = 0;
        return;
    }

    // It runs from words 3 on, up to word 4 and in sight again.
    if (sees && mind.keep_far > 0 && gap >= mind.keep_far) ghost.does = Does::Run;
    if (sees && gap <= mind.keep_near) ghost.does = Does::Wait;
    if (ghost.does != Does::Run) {
        show_ghost(mind, mind.idle);
        return;
    }
    show_ghost(mind, mind.forward);
    const float body = std::min(enemy.radius, 16.0f);
    const Vec3 move = {(to.x - before.x) / gap * mind.speed, (to.y - before.y) / gap * mind.speed, 0};
    const Vec3 next = world.slide(enemy.position, move, {body + 2}, body);
    float height = 0;
    if (world.floor(next.x, next.y, enemy.position.z + kEnemyStepUp, 4, height) &&
        height > enemy.position.z - kEnemyDrop)
        enemy.position = {next.x, next.y, height};
    enemy.velocity = minus(enemy.position, before);
}

void Battle::show_ghost(Mind& mind, const char* animation, bool loops) {
    if (mind.animation == animation) return;
    mind.animation = animation;
    mind.time = 0;
    mind.loop = loops;
}

// Held on to the mech: it hurts it in turns and goes off at the end.
void Battle::weld(const Player& player, size_t index) {
    Enemy& enemy = enemies_[index];
    Mind& mind = minds_[index];
    const Ghost& ghost = mind.ghost;
    static const char* const kWeld[] = {"a_bloodknight_weld1", "a_bloodknight_weld2", "a_bloodknight_weld3"};
    cling_on(player, index);
    if (mind.time >= 11) show_ghost(mind, kWeld[ghost.slot]);
    if (--mind.wait <= 0) {
        arms_.health -= number(dat_, mind.section, "Weld Damage");
        mind.wait = static_cast<int>(number(dat_, mind.section, "Weld Delay") * kStepsPerSecond);
    }
    if (ghost.left > 0) return;
    enemy.carried = false;
    damage(index, enemy.health, player);
}

// In the air, at the player or aside; from `before`, where it was at the start of the step.
void Battle::leap(const World& world, const Player& player, size_t index, const Vec3& before) {
    using Does = Ghost::Does;
    Enemy& enemy = enemies_[index];
    Mind& mind = minds_[index];
    Ghost& ghost = mind.ghost;
    const Vec3 to = player.position();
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
        show_ghost(mind, kGrab[slot], false);
        cling_on(player, index);
        return;
    }
    if (wall || ghost.flown >= length_of_it) {
        ghost.does = Does::Wait;
        if (jumps) ghost.rest = between(ghost.rest_min, ghost.rest_max);
    }
}

}  // namespace sz
