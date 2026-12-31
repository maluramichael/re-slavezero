#include "game/battle.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "game/battle_internal.h"

namespace sz {
namespace {

// Gravity: "Fall Acceleration" 5 of the jammer, a 120th of it a tick, in units a step.
constexpr float kFallFaster = 5.0f / 120 * 16;
constexpr int kLongestFall = 150;  // steps a gunship over nothing tumbles

}  // namespace

void Battle::damage(size_t index, float amount, const Player& player, float height) {
    if (hit_boss(index, amount, height)) return;
    Enemy& enemy = enemies_[index];
    Mind& mind = minds_[index];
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
    die(index, player);
}

// The bosses take their hits their own way; true: this is one of them.
bool Battle::hit_boss(size_t index, float amount, float height) {
    Enemy& enemy = enemies_[index];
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
        return true;
    }
    for (Boss2& flyer : bosses2_) {
        if (flyer.enemy != index || !enemy.there()) continue;
        flyer.mind.hit(amount, [this](float low, float high) { return between(low, high); });
        enemy.health = flyer.mind.health;
        if (flyer.mind.dead()) enemy.dead = 0;
        return true;
    }
    for (Boss5& giant : bosses5_) {
        if (giant.enemy != index) continue;
        // Only its head takes hits (zBoss5.dll 0x10001c70); a blast beside it does nothing.
        if (!enemy.there() || height < enemy.aim_at - 60) return true;
        giant.mind.hit(amount);
        enemy.health = giant.mind.health;
        if (!giant.mind.dead()) return true;
        enemy.dead = 0;
        enemy.away = true;  // the outro has its own of it
        messages_.send(giant.mind.dies);
        return true;
    }
    for (Boss4& walker : bosses4_) {
        if (walker.enemy != index || !enemy.there()) continue;
        walker.mind.hit(amount);
        enemy.health = std::max(walker.mind.health, 0.0f);
        if (!walker.mind.dead()) return true;
        // No death of its own: the outro has its copy of it, and its spiders go with it (their word 34).
        enemy.dead = 0;
        enemy.away = true;
        messages_.send(walker.mind.dies);
        for (const size_t slot : walker.recluses) enemies_[slot].away = true;
        return true;
    }
    for (Boss3& three : bosses3_) {
        for (int b = 0; b < Revenant::kBodies; ++b)
            if (three.enemy[b] == index && enemy.there()) three.mind.hit(b, amount);
    }
    return enemy.script == "zboss3";
}

void Battle::die(size_t index, const Player& player) {
    Enemy& enemy = enemies_[index];
    Mind& mind = minds_[index];
    for (const char* key : {"Death Sound", "Explosion Sound", "Squish Sound"}) {
        const std::string last = named(mind.section, key);
        if (last.empty()) continue;
        noise(last, enemy.middle());
        break;
    }
    enemy.dead = 0;
    blow_up(enemy);
    fall_apart(index);
    if (enemy.script == "zwolfspider") scatter_ghosts(index);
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

// Whether a dead one goes to pieces, and how it moves on.
void Battle::fall_apart(size_t index) {
    Enemy& enemy = enemies_[index];
    Mind& mind = minds_[index];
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
}

// The ghost a dead wolf spider holds goes, and five more come out of it and run apart, unless the shot blew it apart.
void Battle::scatter_ghosts(size_t index) {
    const Enemy& enemy = enemies_[index];
    let_go(index);
    int left = enemy.health > -5 ? 5 : 0;
    for (const size_t slot : minds_[index].inside) {
        if (left == 0 || enemies_[slot].there()) continue;
        const float angle = between(0, 360) * kRadians, away = between(20, 80);
        release(slot, plus(enemy.position, {std::cos(angle) * away, std::sin(angle) * away, 0}));
        enemies_[slot].yaw = angle / kRadians;
        minds_[slot].ghost.does = Ghost::Does::Scatter;
        minds_[slot].ghost.left = between(60, 180);
        --left;
    }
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

// As zPlayer.dll (0x100094b0).
Matrix Enemy::place() const {
    if (!stance) return standing(position, yaw, pitch, roll);
    Matrix on = *stance;
    on.m[12] = position.x, on.m[13] = position.y, on.m[14] = position.z;
    return on;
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
    if (mind.hauled || boss_thinks(world, player, index)) return;
    if (enemy.dead >= 0) {
        ++enemy.dead;
        go_down(world, index);
        return;
    }
    if (enemy.script == "zboss1") {
        for (Boss& boss : bosses_)
            if (boss.enemy == index) argilus(world, player, boss);
        return;
    }
    if (enemy.away || mind.held || script_thinks(world, player, index)) return;
    unload(world, index);
    const Sight sight = look_out(world, player, index);
    if (sight.sees && !enemy.waits) enemy.awake = true;
    if (!enemy.awake || dead()) {
        enemy.velocity = {};
        animate(mind, mind.idle);
        return;
    }
    if (enemy.script == "zwolfspider") litter(player, index);
    const bool widow = enemy.script == "zblackwidow", jumps = enemy.script == "zjammer";
    const float wanted = std::atan2(sight.target.y - sight.eye.y, sight.target.x - sight.eye.x) / kRadians;
    const bool walks = enemy.coming;
    if (walks) {
        go_along(world, player, index, sight.sees);
        // Their guns turn by themselves: they fire on the way.
        if (!widow && !jumps) return;
    } else if (jumps) {
        jammer(world, player, index, sight.sees, wanted);
    } else if (enemy.script == "ztank") {
        // ponytail: the whole tank turns as its turret does; the barrel does not tilt.
        ZTank& tank = mind.tank;
        tank.yaw.turn(enemy.yaw, wanted, tank.most, tank.gain, tank.brake);
        const float up = std::atan2(sight.target.z - sight.eye.z, std::max(sight.distance, 1.0f)) / kRadians;
        tank.pitch.turn(tank.raised, up, tank.most, tank.gain, tank.brake);
    } else {
        enemy.yaw += std::max(-kEnemyTurn, std::min(kEnemyTurn, turn_of(wanted - enemy.yaw)));
    }
    if (!walks && !jumps) close_in(world, player, index, sight, wanted);

    mind.punch_wait = std::max(mind.punch_wait - 1, 0);
    if (!sight.wall && !sight.prey && mind.punch_range > 0 && sight.distance < mind.punch_range &&
        std::fabs(sight.eye.z - sight.target.z) < kPlayerHeight) {
        if (mind.punch_wait == 0) {
            arms_.health -= mind.punch_damage;
            mind.punch_wait = kStepsPerSecond;
        }
    }
    if (enemy.script == "zslave1") arsenal(index, sight.target, sight.sees, sight.distance);
    if (!sight.sees || enemy.script == "zwolfspider") return;
    if (--mind.wait > 0) return;
    open_fire(world, player, index, sight, wanted);
}

void Battle::animate(Mind& mind, const char* wanted) {
    const char* animation = mind.act ? mind.act : wanted;
    if (mind.animation == animation) return;
    mind.animation = animation;
    mind.time = 0;
}

// The bosses that think before anything else, dead or not; false: this is none of them.
bool Battle::boss_thinks(const World& world, const Player& player, size_t index) {
    Enemy& enemy = enemies_[index];
    if (enemy.script == "zboss3") {
        for (Boss3& boss : bosses3_) {
            if (boss.enemy[0] != index) continue;
            boss.mind.step([this](float low, float high) { return between(low, high); });
            revenant(player, boss);
        }
        return true;
    }
    if (enemy.script == "zboss4") {
        for (Boss4& boss : bosses4_)
            if (boss.enemy == index) maloar(world, player, boss);
        return true;
    }
    if (enemy.script == "zboss5") {
        for (Boss5& boss : bosses5_)
            if (boss.enemy == index) sovkhan(world, player, boss);
        return true;
    }
    if (enemy.script != "zboss2") return false;
    if (enemy.dead >= 0) ++enemy.dead;
    for (Boss2& boss : bosses2_)
        if (boss.enemy == index) sangonar(world, player, boss);
    return true;
}

// What is left of a dead one while it falls.
void Battle::go_down(const World& world, size_t index) {
    Enemy& enemy = enemies_[index];
    const Mind& mind = minds_[index];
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
}

// Those whose scripts think their own way; false: it goes about as the others do.
bool Battle::script_thinks(const World& world, const Player& player, size_t index) {
    const Enemy& enemy = enemies_[index];
    const std::string& s = enemy.script;
    if (s == "zturret")
        turret(world, player, index);
    else if (s == "zhyena")
        fly(world, player, index);
    else if (s == "ztitan")
        titan(world, player, index);
    else if (s == "zraider")
        raid(world, player, index);
    else if (s == "zshiva")
        giant(world, player, index);
    else if (s == "zumberknight")
        knight(world, player, index);
    else if (minds_[index].slave.doomed)
        damage(index, enemy.health + 1, player, -1);
    else if (s == "zembryo")
        drift(world, player, index);
    else if (s == "zghostspider")
        crawl(world, player, index);
    else if (s == "zbloodknight")
        parasite(world, player, index);
    else
        return false;
    return true;
}

// An embryo tank on its path; once there it is gone, unless it stays.
void Battle::drift(const World& world, const Player& player, size_t index) {
    Enemy& enemy = enemies_[index];
    if (enemy.coming) {
        walk(world, player, index);
        return;
    }
    enemy.velocity = {};
    if (!enemy.waits && !minds_[index].embryo.stays) enemy.away = true;
}

// What it goes for: the nearest of the group it besieges, the train it is after or the player. Whether it sees that.
Battle::Sight Battle::look_out(const World& world, const Player& player, size_t index) const {
    const Enemy& enemy = enemies_[index];
    const Mind& mind = minds_[index];
    Sight sight;
    sight.eye = enemy.above(enemy.height * 0.8f);
    // Who besieges a group goes for its nearest member and only for the player once none stands (zSentinel1.dll
    // 0x10002700).
    sight.wall = mind.besieges ? besieged(mind.besieges, enemy.position) : nullptr;
    // So does who is after a train (the endoskeletons), until that is gone.
    sight.prey = mind.prey >= 0 && trains_[static_cast<size_t>(mind.prey)].seen()
                     ? &trains_[static_cast<size_t>(mind.prey)]
                     : nullptr;
    const Vec3& eye = sight.eye;
    const Vec3 target = sight.prey ? sight.prey->middle()
                        : sight.wall
                            ? sight.wall->middle()
                            : Vec3{player.position().x, player.position().y, player.position().z + kPlayerHeight / 2};
    sight.target = target;
    sight.distance = sight.wall || sight.prey ? flat(enemy.position, target) : flat(enemy.position, player.position());
    if (sight.wall) {
        // Its own walls are what the line of sight ends on.
        const float met = world.ray(eye, target);
        sight.sees = met >= 1 || sight.wall->holds(plus(eye, minus(target, eye), met), 3);
    } else {
        sight.sees = (sight.prey || !dead()) && length(minus(target, eye)) < mind.sight && world.ray(eye, target) >= 1;
    }
    return sight;
}

// On its path. A black widow that came off it once she has seen the player long enough, a jammer that got there.
void Battle::go_along(const World& world, const Player& player, size_t index, bool sees) {
    Enemy& enemy = enemies_[index];
    Mind& mind = minds_[index];
    const bool widow = enemy.script == "zblackwidow";
    if (widow && mind.climbs == 3) {
        cling(player, index, sees);
        return;
    }
    walk(world, player, index);
    if (widow && mind.climbs == 1) {
        mind.seen = sees ? mind.seen + 4 : 0;
        if (mind.seen >= kWidowSeen) enemy.coming = false;
    }
    if (enemy.script == "zjammer" && !enemy.coming) mind.jammer.arrived();
}

// Closer while too far, back while too close. Out of sight it holds where it is: without the original's way finding it
// would only walk into corners. A building stays put: who has not got it in sight goes on towards it.
void Battle::close_in(const World& world, const Player& player, size_t index, const Sight& sight, float wanted) {
    Enemy& enemy = enemies_[index];
    Mind& mind = minds_[index];
    come_down(world, index);
    const float distance = sight.distance;
    const float way = !sight.sees                 ? (sight.wall || sight.prey ? 1.0f : 0.0f)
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
    move_enemy(world, player, index, move);
    enemy.velocity = minus(enemy.position, before);
    animate(mind, dashes ? mind.run : way > 0 ? mind.forward : way < 0 ? mind.backward : mind.fire);
}

// Along the floor, or in the air at the height of the player's head for who flies.
void Battle::move_enemy(const World& world, const Player& player, size_t index, const Vec3& move) {
    Enemy& enemy = enemies_[index];
    const Mind& mind = minds_[index];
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
    if (!mind.flies) return;
    const float level = player.position().z + 70;
    const float rise = std::max(-mind.speed, std::min(mind.speed, level - enemy.position.z));
    const Vec3 next = {enemy.position.x, enemy.position.y, enemy.position.z + rise};
    if (world.ray(enemy.position, {next.x, next.y, next.z + (rise > 0 ? body : -body)}) >= 1) enemy.position = next;
}

void Battle::open_fire(const World& world, const Player& player, size_t index, const Sight& sight, float wanted) {
    const Enemy& enemy = enemies_[index];
    Mind& mind = minds_[index];
    const Vec3& eye = sight.eye;
    const Vec3& target = sight.target;
    if (enemy.script == "ztank") {
        const float yaw = enemy.yaw * kRadians, up = mind.tank.raised * kRadians;
        const Vec3 along = {std::cos(yaw) * std::cos(up), std::sin(yaw) * std::cos(up), std::sin(up)};
        rail(world, player, emitter(index, "v_m99_gun_emitter", enemy.height * 0.8f), along, mind.gun.damage,
             "w_m99_rail");
    } else {
        // The shot takes a moment after the enemy turned to the player; a turret of its own aims by itself.
        const bool widow = enemy.script == "zblackwidow", jumps = enemy.script == "zjammer";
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
    reload(index, eye);
}

// The sound of the shot that went, and the wait for the next one: within a burst, or for the next burst.
void Battle::reload(size_t index, const Vec3& eye) {
    Mind& mind = minds_[index];
    const std::string bang = named(mind.section, mind.bang);
    // The spider's loop ends with its burst.
    if (!bang.empty() || enemies_[index].script != "zblackwidow" || mind.burst <= 1)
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

// zCommando.dll (0x10001960): one that is run into is down.
// ponytail: by the player only; the original counts every object, vehicles too.
void Battle::trample(const Player& player) {
    for (size_t i = 0; i < enemies_.size(); ++i)
        if (enemies_[i].script == "zcommando" && enemies_[i].there() &&
            flat(enemies_[i].position, player.position()) < enemies_[i].radius + kPlayerRadius &&
            std::fabs(enemies_[i].position.z - player.position().z) < kEnemyStepUp)
            damage(i, enemies_[i].health, player);
}

}  // namespace sz
