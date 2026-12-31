#include "game/battle.h"
#include "game/battle_internal.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

namespace sz {
namespace {

// The camera shake of a falling building: what zBuilding takes when SlaveZero.dat says nothing, as it does.
constexpr float kShakeAmplitude = 10, kShakeTicks = 60, kShakeRange = 500;

// A point of the world in the coordinates of a thing placed like this, without a stretch: turned back and moved back.
Vec3 local(const Vec3& point, const Matrix& place) {
    const Vec3 d = {point.x - place.m[12], point.y - place.m[13], point.z - place.m[14]};
    const float* m = place.m;
    return {d.x * m[0] + d.y * m[1] + d.z * m[2], d.x * m[4] + d.y * m[5] + d.z * m[6],
            d.x * m[8] + d.y * m[9] + d.z * m[10]};
}

}  // namespace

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

float Battle::share(const Base& base) const {
    float left = 0;
    for (const Prop& prop : props_)
        if (prop.group == base.group && !prop.gone) left += std::max(prop.health, 0.0f);
    return left / base.full;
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

}  // namespace sz
