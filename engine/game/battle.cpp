#include "game/battle.h"

#include <algorithm>
#include <cmath>
#include <set>

#include "assets/zip.h"
#include "game/battle_internal.h"
#include "game/wcamera.h"

namespace sz {
namespace {

constexpr int kStayDead = 90;  // steps until fire leaves the death screen (Stay Dead Time=3)
constexpr int kMessage = 90;   // steps a message stays
constexpr int kCorpse = 90;    // steps a destroyed vehicle or flyer stays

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

// The scripts' orders to all: whoever waits for a number that came sets out.
void Battle::hear(Player& player) {
    const Vec3 feet = player.position();
    for (const uint32_t number : messages_.step(dead() ? nullptr : &feet))
        if (number != 0) receive(player, number);
}

void Battle::receive(Player& player, uint32_t number) {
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
    receive_meters(number);
    for (Door& door : doors_) door.door.receive(number);
    for (Boss& boss : bosses_) boss.mind.receive(number);
    for (Boss2& boss : bosses2_) boss.mind.receive(number);
    for (Boss4& boss : bosses4_) boss.mind.receive(number);
    for (Boss5& boss : bosses5_) boss.mind.receive(number);
    for (Boss3& boss : bosses3_)
        boss.mind.receive(number, [this](float low, float high) { return between(low, high); });
    for (const DarkTarget& target : dark_targets_)
        if (target.number == number) set_off(target, player);
    receive_cruisers(number);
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
    wake(number);
}

void Battle::set_off(const DarkTarget& target, const Player& player) {
    explode(target.explosion, target.at, -1e9f);
    noise(target.sound, target.at);
    Prop blast;
    blast.at = target.at;
    blast.blast_radius = target.radius;
    blast.blast_damage = target.damage;
    hurt_around(blast, player);
}

// The health bars a number shows and hides, and the props it fells.
void Battle::receive_meters(uint32_t number) {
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
}

// The cruiser lets out the jammers of a bay and turns its turrets up and down.
void Battle::receive_cruisers(uint32_t number) {
    for (Cruiser& cruiser : cruisers_) {
        const bool lived = cruiser.script.alive();
        cruiser.script.receive(number);
        if (lived && !cruiser.script.alive()) noise(named("zCruiser", "DeathSound"), props_[cruiser.prop].at);
        for (const Cruiser::Bay& bay : cruiser.bays)
            if (number == bay.number && cruiser.script.alive()) open_bay(bay);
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
}

// The next free slot of the bay takes a jammer of its brood.
void Battle::open_bay(const Cruiser::Bay& bay) {
    const Brood& brood = cruiser_broods_[bay.brood];
    for (const size_t slot : bay.slots) {
        // ponytail: two of one bay at most, as of a hatch.
        if (!enemies_[slot].away && enemies_[slot].dead < 0) continue;
        enemies_[slot] = brood.enemy;
        enemies_[slot].away = true;
        minds_[slot] = brood.mind;
        if (brood.mind.path) enemies_[slot].position = brood.mind.path.at(0);
        messages_.send(bay.wake);
        return;
    }
}

// Who waits for the number sets out; a slave whose doom it is dies.
void Battle::wake(uint32_t number) {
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

void Battle::say(const char* key) {
    message_ = key;
    message_steps_ = kMessage;
    noise(named("wHud", "Show Message Sound"), {}, true);
}

void Battle::step(World& world, Player& player, const Keys& keys) {
    ++steps_;
    find_outside_pickups(world);
    noises_.clear();
    for (auto& waiting : later_)
        if (--waiting.first == 0) noise(waiting.second);
    later_.erase(std::remove_if(later_.begin(), later_.end(), [](const auto& one) { return one.first <= 0; }),
                 later_.end());
    age_effects();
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
    if (watching) act_scene(player);
    if (!watching) enemy_noises();
    place_balls(world);
    if (!watching || played_) fly_shots(world, player, watching);
    sink_boats();
    if (!watching) open_hatches();
    ride(world, player);
    shift(world, player);
    feel_hurt(player, health);
    lasting_noises();
    step_meters();
}

// Once, before the first step: which pickups in buildings lie outside, under the open sky.
void Battle::find_outside_pickups(const World& world) {
    if (pickups_seen_) return;
    for (Pickup& pickup : pickups_) {
        float above = 0;
        for (const Prop& prop : props_)
            if (prop.building && prop.holds(pickup.position, 1))
                pickup.outside = !world.floor(pickup.position.x, pickup.position.y, prop.high.z + 5, 4, above) ||
                                 above < pickup.position.z + 20;
    }
    pickups_seen_ = true;
}

void Battle::age_effects() {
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
}

// In a scene an actor moves the mech, and zPlayer hears its animations as ever.
void Battle::act_scene(const Player& player) {
    for (const FmaPose& pose : fma().actors()) {
        const Vec3 at = {pose.place.m[12], pose.place.m[13], pose.place.m[14]};
        if (pose.target == kFmaPlayer)  // where the actor walks, which may be in water
            step_noises(player, at, pose.animation, pose.time, pose.loop);
        fly_rocket(pose, at);
        for (const Boss& boss : bosses_) {
            if (pose.target != enemies_[boss.enemy].name || pose.animation != "a_boss1_intro") continue;
            std::vector<const char*> sounds;
            boss.mind.intro(pose.time, sounds);
            boss_sounds(sounds, at);
        }
    }
}

// zRocket.dll (0x100011f0): one without properties is parked and does what its actor says.
void Battle::fly_rocket(const FmaPose& pose, const Vec3& at) {
    const auto rocket = rockets_.find(pose.target);
    if (rocket == rockets_.end()) return;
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

// zConvoy.dll (0x100019f0): a boat without health goes down with an explosion, its death sound and its number.
void Battle::sink_boats() {
    for (size_t i = 0; i < convoy_.boats.size(); ++i) {
        Boat& boat = convoy_.boats[i];
        if (boat.sunk || boat.health > 0) continue;
        convoy_.sink(i);
        explode("e_explosion_core", boat.position, -1e9f);
        blast_noise(random_explosion("zConvoy"), "e_explosion_core", boat.position);
        noise(named("zConvoy", "Death Sound"), boat.position);
        messages_.send(boat.sinks);
    }
}

// The player dies, or says ouch at most once a second; `health`: what it had before the step.
void Battle::feel_hurt(Player& player, float health) {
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
