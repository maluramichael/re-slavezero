#include "game/battle.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "game/battle_internal.h"
#include "game/zhover.h"
#include "game/zpath.h"
#include "game/ztraffic.h"
#include "game/zwalker.h"

namespace sz {
namespace {

constexpr float kHornReach = 60;  // zTraffic

}  // namespace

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

}  // namespace sz
