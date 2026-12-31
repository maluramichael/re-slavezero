#include "stage.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

#include "assets/sound.h"

namespace {

constexpr char kActor[] = "a_slave0_live";  // the player mech

}  // namespace

Stage::Stage(sz::Scene& into, const std::string& game, sz::Difficulty difficulty)
    : scene(into),
      battle(
          sz::battle_tables(game, difficulty), scene.moving(),
          [&](const std::string& model) { return scene.box(model); },
          [&](const std::string& name) { return scene.find(name); }, scene.placed(),
          [&](const std::string& name) { return scene.model(name); }, sz::sound_seconds(game)),
      hud(game, difficulty),
      explosions(game) {
    player = scene.spawn(kActor);
    jets = scene.spawn("a_slave0_jets");
    for (const char* gun : sz::kPlayerGuns) guns[gun] = scene.spawn(gun);
    for (const sz::Enemy& enemy : battle.enemies()) {
        // The titan's glows are tiny until the scale keys of its animations blow them up, as is a turret's
        // flash; the flash of the others comes with their shot (Visual::over).
        things.push_back(scene.spawn(enemy.model, enemy.script == "ztitan" || enemy.script == "zturret"));
        if (enemy.skin >= 0) scene.skin(things.back(), enemy.skin);
    }
    for (const sz::Pickup& pickup : battle.pickups()) things.push_back(scene.spawn(pickup.model));
    // The cars answer the same grey whatever they stand on, and a wreck is still the same object.
    for (const sz::Mover& mover : battle.movers()) {
        things.push_back(scene.spawn(mover.model));
        scene.skin(things.back(), 0);  // zHover, zTraffic and zWalker hold the first livery
        if (!mover.walker) scene.tint(things.back(), car_light(mover), false);
    }
    for (const sz::Mover& mover : battle.movers()) {
        if (mover.wreck().empty()) continue;
        things.push_back(scene.spawn(mover.wreck()));
        scene.tint(things.back(), car_light(mover), false);
    }
    for (const sz::Enemy& enemy : battle.enemies())
        if (enemy.script == "zumberknight")
            things.push_back(scene.spawn("a_umbershield"));
        else if (enemy.script == "zblackwidow")
            things.push_back(scene.spawn("a_blackwidow_turret"));
        else if (enemy.script == "zembryo")
            things.push_back(scene.spawn("a_slaveembryotank2_dead"));
    // Buildings stand in the scene already, blockers are not seen.
    for (const sz::Prop& prop : battle.props()) {
        const sz::Instance& instance = scene.moving()[prop.moving];
        const bool drawn = instance.script == "zdestructible" || instance.script == "zsds";
        props.push_back(drawn ? scene.spawn(instance.name) : -1);
        // A destructible answers the light of its entry in szDestructible.dat; a hatch (zSDS) is not asked.
        if (props.back() >= 0 && prop.ambient) scene.tint(props.back(), prop.ambient, false);
    }
    // A boat of the convoy and what it leaves on the water, and the alarm lamps.
    for (const sz::Boat& boat : battle.boats()) {
        const char* const sort = boat.type == 2 ? "transport" : boat.type == 1 ? "gunship" : "escort";
        const std::string wake = std::string("e_") + (boat.type == 1 ? "gunboat" : sort) + "_wake_";
        boats.push_back({scene.spawn(boat.model), scene.spawn(std::string("v_boat_") + sort + "_wakepatch"),
                         scene.spawn(wake + "left", true), scene.spawn(wake + "right", true)});
    }
    for (const sz::Train& train : battle.trains()) {
        trains.push_back(scene.spawn(train.model));
        scene.skin(trains.back(), 0);
    }
    for (const sz::ZWarningLights& light : battle.warning_lights())
        lamps.push_back(scene.spawn(scene.moving()[light.moving].name));
    // Argilus fires its beam and its ring; both are things of their own, as the charge it wears for the ring.
    if (!battle.bosses().empty())
        for (const char* model : {"a_boss1_beam", "e_boss1_wavecharge", "w_boss1_waveattack"})
            boss_effects.push_back(scene.spawn(model, true));
    // Sangonar: its beam, what glows at both ends of it and around it while it charges.
    if (!battle.bosses2().empty())
        for (const char* model :
             {"w_boss2_megabeam_beam", "e_boss2_megamuzzle", "w_boss2_megabeam_contactspark", "e_boss2_supercharge"})
            boss2_effects.push_back(scene.spawn(model, true));
    // Maloar: the glow at its face while the beam winds up and burns, and the beam.
    if (!battle.bosses4().empty())
        for (const char* model : {"w_boss4_facebeam_railcore", "w_boss4_facebeam_muzzle", "w_boss4_face_muzzle_idle"})
            boss4_effects.push_back(scene.spawn(model, true));
    // The SovKhan: the beam from its mouth and what glows at both ends of it.
    if (!battle.bosses5().empty())
        for (const char* model : {"w_boss5_mouthbeam_beam", "w_boss5_mouthbeam_muzzlefx", "w_boss5_mbeam_contactspark"})
            boss5_effects.push_back(scene.spawn(model, true));
    for (const std::string& model : sz::Battle::shot_models())
        for (int i = 0; i < kShots; ++i) shots[model].push_back(scene.spawn(model, true));
    // Its bubbles and their trails show under water only (zTorpedo.dll 0x100012b0).
    for (const int torpedo : shots["w_torpedo_bullet"])
        scene.without(torpedo, {"w_torpedo_bubbleshell", "torpedo_trail01", "torpedo_trail02"});
    std::set<std::string> blasts;
    for (const std::string& blast : sz::Battle::effect_models()) blasts.insert(blast);
    for (const std::string& blast : battle.fma().blast_models()) blasts.insert(blast);
    for (const sz::Prop& prop : battle.props())
        if (!prop.explosion.empty()) blasts.insert(prop.explosion);
    for (const sz::DarkTarget& target : battle.dark_targets()) blasts.insert(target.explosion);
    for (const sz::Blast& fire : battle.fires()) blasts.insert(fire.model);
    for (const std::string& blast : blasts)
        for (const sz::Model* part : explosions.parts(blast, models())) scene.load(*part);
}

sz::ZExplosion::Find Stage::models() const {
    return [this](const std::string& name) { return scene.model(name); };
}

// What is to be seen of the explosions and the rain, for this camera; the drops `share` of the way through a step.
void Stage::flash(const sz::Camera& camera, float share) {
    std::vector<sz::Puff> puffs;
    for (const sz::Blast& mark : battle.marks()) explosions.puffs(mark, camera, models(), puffs);
    for (const sz::Blast& blast : battle.blasts()) explosions.puffs(blast, camera, models(), puffs);
    for (const sz::Blast& fire : battle.fires()) explosions.puffs(fire, camera, models(), puffs);
    for (const sz::Streak& streak : battle.streaks()) explosions.puffs(streak, camera, models(), puffs);
    scene.raindrops(share, puffs);
    scene.puffs(puffs);
}

// Puts everything where the battle has it; the mech `share` of the way through a step.
void Stage::pose(const sz::Player& mech, const sz::Vec3& at, float share) {
    pose_mech(mech, at, share);
    cast(mech);
    const std::vector<sz::Visual> visuals = battle.visuals();
    pose_visuals(visuals);
    light_enemies(visuals);
    glow_pickups(visuals);
    pose_props();
    for (const sz::Boss& boss : battle.bosses()) argilus(boss);
    for (const sz::Boss2& boss : battle.bosses2()) sangonar(boss);
    for (const sz::Boss4& boss : battle.bosses4()) maloar(boss);
    for (const sz::Boss5& boss : battle.bosses5()) sovkhan(boss);
    for (size_t i = 0; i < boats.size(); ++i) sail(battle.boats()[i], boats[i]);
    pose_trains();
    for (size_t i = 0; i < lamps.size(); ++i) {
        const sz::ZWarningLights& light = battle.warning_lights()[i];
        scene.pose(lamps[i], scene.moving()[light.moving].matrix, light.animation(),
                   static_cast<float>(light.steps * 4), true);
    }
    for (const sz::Door& door : battle.doors())
        scene.pose(scene.actor_of(door.moving), door.door.place(), door.door.animation(), door.door.time(), false);
    for (const sz::Lift& lift : battle.lifts())
        scene.pose(scene.actor_of(lift.moving), lift.play.place(), lift.play.animation(), lift.play.time(), false);
    for (const sz::Hatch& hatch : battle.hatches()) {
        // Shot shut, only the wrecked plate is left of it.
        const std::string& s = hatch.script.suffix;
        const bool gone = battle.props()[hatch.prop].gone;
        scene.without(props[hatch.prop], gone ? std::vector<std::string>{"p_sds_basedoora" + s, "p_sds_basedoorb" + s}
                                              : std::vector<std::string>{"p_sds_basedoor_dead" + s});
        scene.pose(props[hatch.prop], hatch.place, "sds_open", std::max(hatch.time, 0.0f), false);
    }
    pose_shots();
}

// The mech with its guns and jets.
void Stage::pose_mech(const sz::Player& mech, const sz::Vec3& at, float share) {
    const auto gun = [&](const std::string& model) { return model.empty() ? -1 : guns.at(model); };
    scene.hold(player, "a_slave0_live_point_back_dock", gun(battle.arms().stowed()));
    scene.hold(player, "a_slave0_live_point_weap_master", gun(battle.arms().gun()), battle.muzzle() < 0 ? "" : "fire",
               std::max(battle.muzzle(), 0.0f));
    scene.hold(player, "a_slave0_live_point_rocket", gun(battle.arms().shoulder ? battle.arms().launcher() : ""));
    scene.hold(player, "a_slave0_live_point_jets_master", jets, mech.jets(), mech.jets_time(), mech.jets_loop());
    scene.pose(player, mech.place(at, share), mech.animation(), mech.animation_time(), mech.animation_loops(),
               mech.fade(), mech.overlay(share));
    // In the air it keeps the light of the floor it left.
    uint32_t floor = 0;
    if (mech.state() != sz::Player::State::Air && scene.floor_light(mech.position(), floor)) scene.light(player, floor);
}

void Stage::pose_visuals(const std::vector<sz::Visual>& visuals) {
    const std::vector<sz::Enemy>& enemies = battle.enemies();
    for (size_t i = 0; i < visuals.size(); ++i) {
        const sz::Visual& v = visuals[i];
        if (i < enemies.size()) hide_parts(enemies[i], v, things[i]);
        if (v.shown)
            scene.pose(things[i], v.place ? *v.place : sz::standing(v.position, v.yaw, v.pitch, v.roll), v.animation,
                       v.time, v.loop, {}, v.over);
        else
            scene.hide(things[i]);
    }
}

void Stage::hide_parts(const sz::Enemy& enemy, const sz::Visual& v, int thing) {
    if (enemy.script == "ztitan") scene.without(thing, sz::ZTitan::unseen(v.animation, v.time));
    // The arbiter's jets and, but for its dash, the shield on its arm are dark.
    if (enemy.script == "zarbiter") {
        std::vector<std::string> dark = {"a_slave0_jets_l_flame", "a_slave0_jets_l_flare", "a_slave0_jets_l_flare01"};
        if (v.animation != "a_arbiter_slideforward") dark.push_back("a_arbiter_plasmashield");
        scene.without(thing, dark);
    }
    if (!enemy.hides.empty()) scene.without(thing, enemy.hides);
}

// The enemies come first among the visuals, the turrets of the spiders last and lit as their spider is.
void Stage::light_enemies(const std::vector<sz::Visual>& visuals) {
    const std::vector<sz::Enemy>& enemies = battle.enemies();
    const auto with_extra = [](const sz::Enemy& enemy) {
        return enemy.script == "zblackwidow" || enemy.script == "zumberknight" || enemy.script == "zembryo";
    };
    size_t turret = visuals.size() - static_cast<size_t>(std::count_if(enemies.begin(), enemies.end(), with_extra));
    for (size_t i = 0; i < enemies.size(); ++i) {
        const sz::Enemy& enemy = enemies[i];
        sz::FigureLight as = battle.figure_light(enemy.script);
        // A script knows its floor once it has moved against the walls: a turret does at its setup, a tank as soon
        // as it is in sight, the others once they are awake. Before that they have the level's base light.
        const bool stands = enemy.awake || enemy.script == "ztank" || enemy.script == "zturret";
        if (visuals[i].shown) light(things[i], as, visuals[i].position, stands);
        if (!with_extra(enemy)) continue;
        if (enemy.script != "zblackwidow") {
            ++turret;
            continue;
        }
        as.camera = false;  // the turret is a thing of its own, without that flag
        if (visuals[turret].shown) light(things[turret], as, visuals[i].position, stands);
        ++turret;
    }
}

// A pickup answers a grey that sweeps up and down, at its own pace for each.
void Stage::glow_pickups(const std::vector<sz::Visual>& visuals) {
    glows.resize(battle.pickups().size());
    for (size_t i = 0; i < glows.size(); ++i) {
        const sz::Pickup& pickup = battle.pickups()[i];
        const size_t index = battle.enemies().size() + i;
        if (pickup.girder || !visuals[index].shown) continue;
        const uint32_t grey =
            static_cast<uint32_t>(std::lround(glows[i].answer(battle.steps(), sz::glow_rate(pickup.model)) * 255.0f));
        scene.tint(things[index], grey << 16 | grey << 8 | grey, false);
    }
}

void Stage::pose_props() {
    for (size_t i = 0; i < props.size(); ++i) {
        const sz::Prop& prop = battle.props()[i];
        if (prop.gone) scene.fell(prop.moving, static_cast<float>(prop.fallen * 4));
        if (props[i] < 0 || scene.moving()[prop.moving].script == "zsds") continue;
        if (prop.gone)
            scene.hide(props[i]);
        else
            scene.pose(props[i], prop.place, "", 0, true);  // the Nemesis flies
    }
}

void Stage::pose_trains() {
    for (size_t i = 0; i < trains.size(); ++i) {
        const sz::Train& train = battle.trains()[i];
        if (!train.seen()) {
            scene.hide(trains[i]);
            continue;
        }
        if (train.airship)  // the next advertisement, each "Advertisement Time" of 190 ticks
            scene.skin(trains[i], static_cast<int>(battle.steps() * sz::Player::kTicks / 190 % 6));
        scene.pose(trains[i], train.at, "", 0, true);
    }
}

void Stage::pose_shots() {
    std::map<std::string, size_t> used;
    for (const sz::Shot& shot : battle.shots()) {
        const size_t i = used[shot.model]++;
        if (i >= shots[shot.model].size()) continue;
        // As every object of the original it plays its model's first animation from the start, 4 ticks a step.
        const sz::Model* model = scene.model(shot.model);
        scene.pose(shots[shot.model][i],
                   sz::standing(shot.position, std::atan2(shot.velocity.y, shot.velocity.x) * 57.29578f,
                                std::atan2(shot.velocity.z, std::hypot(shot.velocity.x, shot.velocity.y)) * 57.29578f),
                   model ? model->first_animation : std::string(), static_cast<float>(shot.age * 4), true);
    }
    for (const auto& pool : shots)
        for (size_t i = used[pool.first]; i < pool.second.size(); ++i) scene.hide(pool.second[i]);
}

// The boat with its animation, and while it moves its wake.
void Stage::sail(const sz::Boat& boat, const std::array<int, 4>& actors) {
    if (boat.sunk) {
        for (const int actor : actors) scene.hide(actor);
        return;
    }
    const sz::Matrix place = sz::standing(boat.position, boat.yaw);
    const float time = static_cast<float>(boat.driven * 4);
    const sz::Model* model = scene.model(boat.model);
    scene.pose(actors[0], place, model ? model->first_animation : std::string(), time, true);
    for (size_t i = 1; i < actors.size(); ++i) {
        if (!boat.moves()) {
            scene.hide(actors[i]);
            continue;
        }
        const char* const side = i == 2 ? "left" : "right";
        const char* const sort = boat.type == 2 ? "transport" : boat.type == 1 ? "gunboat" : "escort";
        const sz::Model* wake = i == 1 ? nullptr : scene.model(std::string("e_") + sort + "_wake_" + side);
        scene.pose(actors[i], place, wake ? wake->first_animation : std::string(), time, true);
    }
}

// Argilus out of its scenes, where the battle has it, without its chains and lift and the armour it lost.
void Stage::argilus(const sz::Boss& boss) {
    const sz::Enemy& enemy = battle.enemies()[boss.enemy];
    if (boss.mind.waits() || battle.fma().running()) {
        for (const int effect : boss_effects) scene.hide(effect);
        return;
    }
    std::vector<std::string> gone = {"a_boss1_live_lift", "a_boss1_chains_lf1_01", "a_boss1_chains_rt1_01",
                                     "a_boss1_chains_lf2_01", "a_boss1_chains_rt2_01"};
    const std::pair<sz::Argilus::Part, const char*> kArmour[] = {
        {sz::Argilus::kHead, "head_skull_armr"},    {sz::Argilus::kBody, "arm_rt_bicep_armr"},
        {sz::Argilus::kBody, "arm_lf_bicep_armr"},  {sz::Argilus::kBody, "arm_rt_tend_armr"},
        {sz::Argilus::kBody, "arm_lf_tend_armr"},   {sz::Argilus::kBody, "torso_armr"},
        {sz::Argilus::kLegs, "mid_armr"},           {sz::Argilus::kLegs, "thigh_frnt_armr"},
        {sz::Argilus::kLegs, "legs_thigh_rt_armr"}, {sz::Argilus::kLegs, "legs_thigh_lf_armr"}};
    for (const auto& piece : kArmour)
        if (boss.mind.broken(piece.first)) gone.push_back(std::string("a_boss1_live_") + piece.second);
    const int actor = scene.actor_of(boss.moving);
    const sz::Matrix place = sz::standing(enemy.position, enemy.yaw);
    scene.without(actor, std::move(gone));
    scene.pose(actor, place, boss.mind.animation(), boss.mind.time(), boss.mind.loops());
    light(actor, battle.figure_light(enemy.script), enemy.position);
    if (boss.beam) {  // its mesh is 1500 long and "grow" shows as much of it as the frame says
        const sz::Vec3 way = {boss.end.x - boss.emitter.x, boss.end.y - boss.emitter.y, boss.end.z - boss.emitter.z};
        const float flat = std::hypot(way.x, way.y);
        scene.pose(
            boss_effects[0],
            sz::standing(boss.emitter, std::atan2(way.y, way.x) * 57.29578f, std::atan2(way.z, flat) * 57.29578f),
            "grow", std::hypot(flat, way.z), false);
    } else {
        scene.hide(boss_effects[0]);
    }
    if (boss.mind.charge() >= 0)
        scene.pose(boss_effects[1], place, "waveattackcharge", boss.mind.charge(), false);
    else
        scene.hide(boss_effects[1]);
    if (boss.mind.ring() >= 0)
        scene.pose(boss_effects[2], place, "spread_out", boss.mind.ring(), false);
    else
        scene.hide(boss_effects[2]);
}

// Sangonar where its mind has it, unseen under the acid. Its scenes pose it themselves.
void Stage::sangonar(const sz::Boss2& boss) {
    const auto hide = [&] {
        for (const int effect : boss2_effects) scene.hide(effect);
    };
    if (battle.fma().running()) return hide();
    const int actor = scene.actor_of(boss.moving);
    if (!boss.mind.shown()) {
        scene.hide(actor);
        return hide();
    }
    const sz::Enemy& enemy = battle.enemies()[boss.enemy];
    const sz::Matrix place = sz::standing(enemy.position, enemy.yaw);
    scene.pose(actor, place, boss.mind.animation(), boss.mind.time(), boss.mind.loops());
    light(actor, battle.figure_light(enemy.script), enemy.position);
    hide();
    if (boss.mind.charging()) scene.pose(boss2_effects[3], place, "supercharge", boss.mind.charged(), false);
    if (!boss.beam) return;
    const sz::Vec3 way = {boss.end.x - boss.muzzle.x, boss.end.y - boss.muzzle.y, boss.end.z - boss.muzzle.z};
    const float flat = std::hypot(way.x, way.y);
    const sz::Matrix aimed =
        sz::standing(boss.muzzle, std::atan2(way.y, way.x) * 57.29578f, std::atan2(way.z, flat) * 57.29578f);
    // The beam is one unit long and "boss2_rail_scale" stretches it by a unit a tick.
    scene.pose(boss2_effects[0], aimed, "boss2_rail_scale", std::max(std::hypot(flat, way.z), 1.0f), false);
    scene.pose(boss2_effects[1], aimed, "", 0, true);
    scene.pose(boss2_effects[2], sz::standing(boss.end, 0), "", 0, true);
}

// Maloar where its mind has it. Its scenes pose it themselves, and dead it is theirs.
void Stage::maloar(const sz::Boss4& boss) {
    for (const int effect : boss4_effects) scene.hide(effect);
    if (battle.fma().running()) return;
    const int actor = scene.actor_of(boss.moving);
    if (boss.mind.dead()) {
        scene.hide(actor);
        return;
    }
    if (boss.mind.waits()) return;
    const sz::Enemy& enemy = battle.enemies()[boss.enemy];
    const sz::Matrix place = sz::standing(enemy.position, enemy.yaw);
    scene.without(actor, enemy.hides);
    scene.pose(actor, place, boss.mind.animation(), boss.mind.time(), boss.mind.loops());
    light(actor, battle.figure_light(enemy.script), enemy.position);
    // ponytail: the glows at the height of its face, its head is not turned after the player.
    if (boss.mind.winding()) scene.pose(boss4_effects[1], place, "face_muzzle", boss.mind.charged(), false);
    if (!boss.beam) return;
    const sz::Vec3 way = {boss.end.x - boss.muzzle.x, boss.end.y - boss.muzzle.y, boss.end.z - boss.muzzle.z};
    const float flat = std::hypot(way.x, way.y);
    const sz::Matrix aimed =
        sz::standing(boss.muzzle, std::atan2(way.y, way.x) * 57.29578f, std::atan2(way.z, flat) * 57.29578f);
    scene.pose(boss4_effects[0], aimed, "boss2_rail_scale", std::max(std::hypot(flat, way.z), 1.0f), false);
    scene.pose(boss4_effects[2], aimed, "shazaaam", 0, true);
}

// The SovKhan where its mind has it. Waiting or dead it is the scenes', which bring their own.
void Stage::sovkhan(const sz::Boss5& boss) {
    for (const int effect : boss5_effects) scene.hide(effect);
    if (battle.fma().running() || boss.mind.dead()) return;
    const int actor = things[boss.enemy];  // the enemies come first among the things
    const sz::Enemy& enemy = battle.enemies()[boss.enemy];
    if (boss.mind.waits()) return;
    scene.pose(actor, sz::standing(enemy.position, enemy.yaw), boss.mind.animation(), boss.mind.time(),
               boss.mind.loops());
    light(actor, battle.figure_light(enemy.script), enemy.position);
    if (!boss.beam) return;
    const sz::Vec3 way = {boss.end.x - boss.muzzle.x, boss.end.y - boss.muzzle.y, boss.end.z - boss.muzzle.z};
    const float flat = std::hypot(way.x, way.y);
    const sz::Matrix aimed =
        sz::standing(boss.muzzle, std::atan2(way.y, way.x) * 57.29578f, std::atan2(way.z, flat) * 57.29578f);
    scene.pose(boss5_effects[0], aimed, "a_plasma_rail_scale", std::max(std::hypot(flat, way.z), 1.0f), false);
    scene.pose(boss5_effects[1], aimed, "fire_mouthbeam", 0, true);
    scene.pose(boss5_effects[2], sz::standing(boss.end, 0), "", 0, true);
}

uint32_t Stage::car_light(const sz::Mover& mover) const {
    return battle.figure_light(mover.hover ? "zhover" : "ztraffic").fixed;
}

// The original asks every figure for its ambient light before it draws it (message 0x40a).
void Stage::light(int actor, const sz::FigureLight& as, const sz::Vec3& feet, bool floor) {
    if (as.fixed) return scene.tint(actor, as.fixed, as.camera);
    Floor* under = floor ? &floors[actor] : nullptr;
    if (under && (!under->asked || under->at.x != feet.x || under->at.y != feet.y || under->at.z != feet.z)) {
        under->found = scene.floor_light(feet, under->color);
        under->at = feet;
        under->asked = true;
    }
    // Without a floor the script answers nothing: the base light alone.
    const bool found = under && under->found;
    scene.light(actor, found ? under->color : 0, as.camera, found ? as.add : 0);
}

// What the camera scenes move: at its own place, or where the running scene has it.
void Stage::cast(const sz::Player& mech) {
    const std::vector<sz::FmaPose> played = battle.fma().actors();
    for (size_t i = 0; i < scene.moving().size(); ++i) {
        const sz::Instance& object = scene.moving()[i];
        // What the battle moves it draws itself; any other script leaves its object to the scenes (the people
        // of the intro are zGeneric).
        if (sz::battle_moves(object) || scene.actor_of(i) < 0) continue;
        const sz::Model* model = scene.model(object.name);
        const std::string own = model ? model->first_animation : std::string();
        const std::string name = sz::lower(object.object);
        const auto part =
            std::find_if(played.begin(), played.end(), [&](const sz::FmaPose& pose) { return pose.target == name; });
        if (part == played.end())
            scene.pose(scene.actor_of(i), object.matrix, own, 0, true);
        else
            scene.act(scene.actor_of(i), *part, own);
        if (part == played.end()) continue;
        // As the scripts set up their objects: the big enemies have their script's light and the camera's, the
        // lamps reach whoever is without the camera's.
        const sz::FigureLight as = battle.figure_light(object.script);
        if (as.camera)
            light(scene.actor_of(i), as, {part->place.m[12], part->place.m[13], part->place.m[14]});
        else
            scene.shine(scene.actor_of(i), *part);
    }
    for (const sz::FmaPose& pose : played) {
        if (pose.target != sz::kFmaPlayer) continue;
        scene.act(player, pose, "", sz::Battle::played_overlay(mech, pose));
        uint32_t floor = 0;
        if (scene.floor_light({pose.place.m[12], pose.place.m[13], pose.place.m[14]}, floor))
            scene.light(player, floor);
    }
}
