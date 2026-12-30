// The fight and the flow of the first mission in the engine alone, no window: the rules one by one, the autopilot with
// the keys and the mouse from the start of the mission to victory, and saved games.
#include <algorithm>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include "assets/sound.h"
#include "assets/zip.h"
#include "game/autopilot.h"
#include "game/autopilot_runs.h"
#include "game/battle.h"
#include "game/collision.h"
#include "game/controls.h"
#include "game/messages.h"
#include "game/savegame.h"
#include "game/wcamera.h"
#include "game/whud.h"
#include "game/zdestructible.h"
#include "game/zendtext.h"
#include "game/zexplosion.h"
#include "mission.h"
#include "platform.h"
#include "platform/system.h"
#include "platform/window.h"
#include "re/test.h"
#include "replay.h"
#include "scene/scene.h"

// Under AddressSanitizer and on the debug heap a step takes many times as long. clang tells of the sanitizer only
// through __has_feature, MSVC and gcc through the macro.
#if defined(__SANITIZE_ADDRESS__) || defined(_DEBUG)
#define SZ_SLOW_BUILD
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define SZ_SLOW_BUILD
#endif
#endif

using re::test::check;

namespace {

// The autopilot plays a section as the game does, every step written down, until `done` or until it has had nothing
// to do for `patience` steps.
template <class Done, class Each>
void pilot_through(Mission& mission, sz::Player& player, sz::Save& save, int most, int patience, const Done& done,
                   const Each& each) {
    const sz::Controls controls("", true);
    sz::Autopilot pilot(controls);
    sz::Battle& battle = mission.battle;
    size_t alive = battle.alive();
    for (int step = 0, waited = 0; step < most && !done() && waited < patience; ++step) {
        waited += pilot.given_up();
        const sz::Pad pad = pilot.given_up() ? sz::Pad{} : pilot.step(mission.world, player, battle);
        player.look(controls.yaw(pad.dx), controls.pitch(pad.dy));
        save.step(mission.world, player, battle, controls.keys(pad.held));
        each();
        if (battle.alive() != alive || step % 900 == 0) {
            alive = battle.alive();
            const sz::Vec3& p = player.position();
            std::printf("  %5.1f s: %zu enemies, health %.0f, ammo %d %d %d, dead %d, at %.0f %.0f %.0f\n",
                        static_cast<double>(step) / 30, alive, battle.arms().health, battle.arms().ammo[0],
                        battle.arms().ammo[1], battle.arms().ammo[2], battle.dead(), p.x, p.y, p.z);
            std::fflush(stdout);
        }
    }
}

// Saved, read back and played again, a section is where it was, down to every enemy.
void check_saved(const std::string& game_dir, const sz::Save& save, const Mission& mission, const sz::Player& player,
                 uint32_t seed = 0, float boss = 0) {
    const std::string path = sz::exe_folder() + "battle.sav";
    sz::Save back;
    check(save.write(path) && back.read(path), "saved and read: " + save.level());
    if (back.level() != save.level()) return;
    Mission again(game_dir, back.level());
    again.battle.carry(back.carried());
    if (seed) again.battle.seed(seed);
    if (boss > 0) again.battle.weaken_bosses(boss);
    sz::Player other = at_start(again);
    check(back.replay(again.world, other, again.battle), "ends where it did: " + back.level());
    const sz::Vec3 &a = player.position(), &b = other.position();
    check(a.x == b.x && a.y == b.y && a.z == b.z && player.yaw() == other.yaw(), "the player to the bit");
    const sz::Battle &was = mission.battle, &is = again.battle;
    check(was.arms().health == is.arms().health && was.arms().ammo[0] == is.arms().ammo[0] &&
              was.arms().ammo[1] == is.arms().ammo[1] && was.arms().ammo[2] == is.arms().ammo[2],
          "health and ammunition");
    check(was.outcome() == is.outcome() && was.next_level() == is.next_level() && was.alive() == is.alive(),
          "where the mission stands");
    size_t same = 0;
    for (size_t i = 0; i < was.enemies().size(); ++i) {
        const sz::Enemy &one = was.enemies()[i], &two = is.enemies()[i];
        same += one.position.x == two.position.x && one.position.y == two.position.y && one.health == two.health;
    }
    check(same == was.enemies().size(),
          "every enemy: " + std::to_string(same) + " of " + std::to_string(was.enemies().size()));
    std::remove(path.c_str());
}

bool came(const sz::Battle& battle, uint32_t number) {
    return std::count(battle.numbers().begin(), battle.numbers().end(), number) > 0;
}

// How far the picture is from where the player's own camera would take it.
float away(const Mission& mission, const sz::Player& player) {
    const sz::Vec3 a = mission.battle.view(mission.world, player, player.position()).position;
    const sz::Vec3 b = sz::player_camera(mission.world, player, player.position()).position;
    return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z);
}

bool noisy(const sz::Battle& battle, const char* name, int loop) {
    for (const sz::Noise& noise : battle.noises())
        if (noise.name == name && noise.loop == loop) return true;
    return false;
}

// Every noise of so many steps, the player going on with these keys.
std::vector<sz::Noise> listen(Mission& mission, sz::Player& player, const sz::Keys& keys, int steps) {
    std::vector<sz::Noise> out;
    for (int i = 0; i < steps; ++i) {
        player.step(mission.world, keys);
        mission.battle.step(mission.world, player, keys);
        out.insert(out.end(), mission.battle.noises().begin(), mission.battle.noises().end());
    }
    return out;
}

// How many of them carry a name that starts like this.
int times(const std::vector<sz::Noise>& noises, const std::string& start) {
    return static_cast<int>(std::count_if(noises.begin(), noises.end(),
                                          [&](const sz::Noise& noise) { return noise.name.rfind(start, 0) == 0; }));
}

// The camera on a point, as far as the mouse takes it.
void aim_at(const sz::World& world, sz::Player& player, const sz::Vec3& target) {
    for (int i = 0; i < 4; ++i) {
        const sz::Camera camera = sz::player_camera(world, player, player.position());
        const float pitch = std::atan2(target.z - camera.position.z,
                                       std::hypot(target.x - camera.position.x, target.y - camera.position.y));
        const float yaw = std::atan2(target.y - camera.position.y, target.x - camera.position.x);
        player.look(yaw * 180 / 3.14159265f - player.yaw(), pitch * 180 / 3.14159265f - player.pitch());
    }
}

// Puts the player this far from an enemy that is there, on a floor, with a clear view of it. Returns its number.
size_t beside(Mission& mission, float away, sz::Player& player) {
    const auto& enemies = mission.battle.enemies();
    for (size_t i = 0; i < enemies.size(); ++i) {
        const sz::Enemy& enemy = enemies[i];
        if (!enemy.there() || enemy.waits || enemy.script == "zhyena" || enemy.script == "ztank") continue;
        for (int side = 0; side < 8; ++side) {
            const float yaw = static_cast<float>(side) * 45, radians = yaw * 3.14159265f / 180;
            const sz::Vec3 at = {enemy.position.x - std::cos(radians) * (enemy.radius + away),
                                 enemy.position.y - std::sin(radians) * (enemy.radius + away), enemy.position.z};
            float floor = 0;
            if (!mission.world.floor(at.x, at.y, at.z + 10, 4, floor) || floor < at.z - 10 ||
                mission.world.ray({at.x, at.y, at.z + 45}, enemy.middle()) < 1)
                continue;
            player = sz::Player({at.x, at.y, floor}, yaw);
            player.step(mission.world, {});
            return i;
        }
    }
    throw std::runtime_error("no enemy to stand beside");
}

// A player whose gun arm has been up for a while: it takes 40 ticks to come up before the first shot.
sz::Player armed(const sz::Vec3& feet, float yaw) {
    const auto at = [&](float x, float y) { return sz::Vec3{feet.x + x, feet.y + y, feet.z}; };
    const sz::World floor({at(-99, -99), at(99, -99), at(99, 99), at(-99, -99), at(99, 99), at(-99, 99)});
    sz::Player player(feet, yaw);
    while (!player.hold_gun("slave0_fireweap_type1_idle", true)) player.step(floor, {});
    return player;
}

// One step with a player under something that flies, who shoots at it from out of the fist's reach.
void shoot_at(Mission& mission, const sz::Vec3& target) {
    sz::Arms arms = mission.battle.arms();
    arms.health = 100;
    arms.ammo[sz::kSlug] = 100;
    mission.battle.carry(arms);
    sz::Player player = armed({target.x - 100, target.y, target.z - 50}, 0);
    aim_at(mission.world, player, target);
    sz::Keys fire;
    fire.fire = true;
    mission.battle.step(mission.world, player, fire);
}

}  // namespace

// The scene m01_a starts with (director fmadirector): its cameras take the picture, the player takes no keys, and
// after its 2477 ticks both are back.
// What the scripts answer when the original asks for their light, and whose setup switches on the camera's.
RE_TEST_DATA(battle_enemies_are_lit_as_their_scripts_say) {
    Mission mission(game_dir);
    const sz::Battle& battle = mission.battle;
    const sz::FigureLight tank = battle.figure_light("ztank"), apc = battle.figure_light("zapc");
    check(tank.camera && !tank.fixed && std::abs(tank.add - 0.6f) < 0.001f, "tank: floor plus 0.6, camera");
    check(!apc.camera && !apc.fixed && std::abs(apc.add - 0.6f) < 0.001f, "carrier: floor plus 0.6");
    check(battle.figure_light("zsentinel1").camera && battle.figure_light("zpiranha").camera, "camera light");
    check(!battle.figure_light("zfirefly").camera && !battle.figure_light("zturret").camera, "no camera light");
    check(battle.figure_light("zboss1").fixed == 0x4DA64D, "Argilus has his own green");
    check(battle.figure_light("zhyena").fixed == 0x808080 && battle.figure_light("zcommando").fixed == 0xE6E6E6,
          "gunship and commando are grey wherever they are");
}

// The cars answer a grey of their own, a pickup a grey that sweeps between 0.1 and 1 and back, a destructible the light
// of its entry in szDestructible.dat (zHover.dll 0x10001b0b, zTraffic.dll 0x10001dd0, zPickup.dll 0x100013b0).
RE_TEST_DATA(battle_cars_pickups_and_destructibles_are_lit_as_their_scripts_say) {
    Mission mission(game_dir);
    const sz::Battle& battle = mission.battle;
    check(battle.figure_light("zhover").fixed == 0x808080 && battle.figure_light("ztraffic").fixed == 0x808080,
          "cars are grey 0.5");
    check(!battle.figure_light("zhover").camera && !battle.figure_light("ztraffic").camera, "cars: no camera light");
    check(!battle.figure_light("zshrieker").camera && !battle.figure_light("zstonedog").camera,
          "the weapons do not have it either");
    // The first answer is 0, then 0.1 and up by 4 ticks a step.
    sz::Glow glow;
    check(glow.answer(0, 0.01f) == 0 && std::abs(glow.answer(1, 0.01f) - 0.1f) < 0.0001f, "starts at 0, then 0.1");
    check(std::abs(glow.answer(2, 0.01f) - 0.14f) < 0.0001f, "0.04 a step");
    check(glow.answer(2, 0.01f) == glow.answer(2, 0.01f), "asked twice in a step, answered the same");
    float low = 1, high = 0;
    for (int step = 3; step < 200; ++step) {
        const float value = glow.answer(step, 0.01f);
        low = std::min(low, value), high = std::max(high, value);
    }
    check(std::abs(low - 0.1f) < 0.0001f && std::abs(high - 1.0f) < 0.0001f, "sweeps 0.1 to 1");
    check(sz::glow_rate("w_shrieker_gun") == 0.05f && sz::glow_rate("p_ammo_slug") == 0.01f, "weapons sweep faster");
    // A destructible lights its green channel with the entry's "Blue Ambient Value", the script's second answer.
    check(sz::ambient({}, {}) == 0x333333, "no entry: 0.2");
    sz::Instance object;
    object.properties.assign(236, 0);
    for (const char c : std::string("Generic Destructible")) object.properties.push_back(static_cast<uint8_t>(c));
    const sz::Dat dat = {
        {"Generic Destructible",
         {{"Red Ambient Value", "0.3"}, {"Blue Ambient Value", "0.4"}, {"Green Ambient Value", "0.5"}}}};
    check(sz::ambient(object, dat) == 0x4D6680, "red 0.3, green channel 0.4 (blue key), blue channel 0.5 (green key)");
}

RE_TEST_DATA(battle_camera_scene_takes_the_picture_and_gives_it_back) {
    Mission mission(game_dir);
    sz::Player player = at_start(mission);
    check(!mission.battle.fma().running() && away(mission, player) == 0, "no scene before the first step");
    sz::Save save(std::string("m01_a"), mission.battle.arms(), false);
    sz::Keys walk;
    walk.forward = walk.fire = true;
    const sz::Vec3 start = player.position();
    const int slugs = mission.battle.arms().ammo[sz::kSlug];
    save.step(mission.world, player, mission.battle, {});
    check(mission.battle.fma().running() && !mission.battle.takes_keys(), "the level starts with a scene");
    check(away(mission, player) > 200, "its camera is away from the player: " + std::to_string(away(mission, player)));
    int steps = 1;
    const sz::Vec3 first = mission.battle.view(mission.world, player, player.position()).position;
    float travelled = 0;
    bool played = false;
    int footsteps = 0;
    walk.fire = false;
    for (; mission.battle.fma().running() && steps < 1000; ++steps) {
        save.step(mission.world, player, mission.battle, walk);
        for (const sz::FmaPose& pose : mission.battle.fma().actors())
            played |= pose.target == "playerctrl1" && pose.animation == "slave0_run";
        if (!mission.battle.fma().running()) break;
        for (const sz::Noise& noise : mission.battle.noises())
            footsteps += noise.name.rfind("a_slave0_step_", 0) == 0;  // the run of the scene crosses water
        const sz::Vec3 at = mission.battle.view(mission.world, player, player.position()).position;
        travelled = std::max(travelled, std::hypot(at.x - first.x, at.y - first.y, at.z - first.z));
    }
    check(steps >= 619 && steps <= 621, "it takes its 2477 ticks: " + std::to_string(steps) + " steps");
    check(travelled > 1000, "the cameras move through the level: " + std::to_string(travelled));
    check(played, "an actor runs the mech through it");
    check(footsteps >= 8 && footsteps <= 20, "and its steps are heard: " + std::to_string(footsteps));
    check(away(mission, player) == 0, "the camera is the player's again");
    check(player.position().x == start.x && player.position().y == start.y &&
              mission.battle.arms().ammo[sz::kSlug] == slugs,
          "the player stood still while it ran");
    save.step(mission.world, player, mission.battle, walk);
    save.step(mission.world, player, mission.battle, walk);
    check(player.position().x != start.x || player.position().y != start.y, "and walks after it");
    for (const uint32_t number : {5900u, 8501u, 5901u})
        check(came(mission.battle, number), "the director sends " + std::to_string(number));
    check_saved(game_dir, save, mission, player);
}

// Fire skips a scene with the numbers of its short version; the scene at the door of m01_a loads m01_b either way.
RE_TEST_DATA(battle_camera_scene_is_skipped_with_fire) {
    Mission mission(game_dir);
    sz::Player player = at_start(mission);
    sz::Keys fire;
    fire.fire = true;
    mission.battle.step(mission.world, player, {});
    mission.battle.step(mission.world, player, fire);
    mission.battle.step(mission.world, player, fire);
    check(!mission.battle.fma().running() && came(mission.battle, 17005) && came(mission.battle, 2500),
          "fire ends it with the numbers of skip_fma_anim");
    check(!came(mission.battle, 5901), "and not with those of the long one");

    mission.battle.send(13);
    mission.battle.step(mission.world, player, fire);  // held since before: it does not skip the scene that starts
    mission.battle.step(mission.world, player, fire);
    check(mission.battle.fma().running() && away(mission, player) > 200, "number 13 starts the scene of the door");
    int steps = 0;
    for (; mission.battle.next_level().empty() && steps < 200; ++steps) mission.battle.step(mission.world, player, {});
    check(mission.battle.next_level() == "m01_b" && steps > 60, "which loads m01_b at its end");
}

// What the events in an actor's animation do to its object, on made-up data.
RE_TEST(battle_camera_scene_reads_actor_events) {
    const auto object = [](const char* name, uint32_t sort) {
        sz::Instance instance;
        instance.name = name;
        instance.script = "zfma";
        instance.properties.resize((sz::kFmaStartup + 1) * 4);
        instance.properties[sz::kFmaSort * 4] = static_cast<uint8_t>(sort);
        instance.properties[sz::kFmaStartup * 4] = sort == sz::kFmaDirector;
        if (sort == sz::kFmaActor) std::memcpy(&instance.properties[sz::kFmaName * 4], "thing", 5);
        return instance;
    };
    sz::Model director, actor;
    director.first_animation = actor.first_animation = "play";
    director.tracks["play"].length = 1000;
    actor.tracks["play"].events = {{0, "hide_a"},   {0, "hide_b"},  {0, "#hold 01"}, {4, "ambient_0.5"},
                                   {8, "unhide_a"}, {8, "#hold_3"}, {12, "#play 5"}, {16, "#hold"}};
    sz::ZFma fma({object("director", sz::kFmaDirector), object("actor", sz::kFmaActor)},
                 [&](const std::string& name) { return name == "director" ? &director : &actor; });
    std::vector<uint32_t> sent;
    fma.step(sent);  // 4 ticks
    sz::FmaPose pose = fma.actors().at(0);
    check(pose.hidden == std::vector<std::string>({"a", "b"}) && pose.frame == 1 && pose.ambient == 0.5f,
          "parts hidden, textures held, a light of its own");
    fma.step(sent);
    pose = fma.actors().at(0);
    check(pose.hidden == std::vector<std::string>{"b"} && pose.frame == 3, "one part back, another picture");
    fma.step(sent);
    fma.step(sent);
    check(fma.actors().at(0).frame == -1, "the textures run again");
}

// Guns, trigger, target and an animation that starts further in, on made-up data.
RE_TEST(battle_camera_scene_arms_its_actor) {
    const auto object = [](const char* name, uint32_t sort, const char* target) {
        sz::Instance instance;
        instance.name = instance.object = name;
        instance.script = "zfma";
        instance.properties.resize((sz::kFmaStartup + 1) * 4);
        instance.properties[sz::kFmaSort * 4] = static_cast<uint8_t>(sort);
        instance.properties[sz::kFmaStartup * 4] = sort == sz::kFmaDirector;
        std::memcpy(&instance.properties[sz::kFmaName * 4], target, std::strlen(target));
        return instance;
    };
    sz::Model director, actor, mark;
    director.first_animation = actor.first_animation = mark.first_animation = "play";
    director.tracks["play"].length = mark.tracks["play"].length = 1000;
    actor.tracks["play"].events = {{0, "give_weapon_W_IronRoar_gun"},
                                   {0, "!roar f300 t60"},
                                   {4, "aim_at_Mark"},
                                   {4, "hand_fire_on"},
                                   {8, "hand_fire_off"},
                                   {8, "rocket_fire_on"},
                                   {12, "aim_off"},
                                   {12, "rocket_fire_off"}};
    std::vector<sz::Instance> placed = {object("director", sz::kFmaDirector, ""),
                                        object("actor", sz::kFmaActor, sz::kFmaPlayer),
                                        object("mark", sz::kFmaActor, "mark_ref")};
    placed[2].matrix.m[12] = 100;
    placed[2].matrix.m[14] = 40;
    sz::ZFma fma(placed, [&](const std::string& name) {
        return name == "director" ? &director : name == "actor" ? &actor : &mark;
    });
    std::vector<uint32_t> sent;
    fma.step(sent);  // 4 ticks
    sz::FmaPose pose = fma.actors().at(0);
    const std::vector<std::string> orders = fma.take_orders();
    check(orders.size() == 2 && orders[0] == "give_weapon_W_IronRoar_gun", "it was given a gun");
    check(fma.take_orders().empty(), "once");
    check(pose.animation == "roar" && pose.time == 304, "the animation starts 300 ticks in");
    check(pose.fires && !pose.rockets && pose.aims && pose.aim.x == 100 && pose.aim.z == 40, "it fires at the mark");

    // The mark is 100 ahead and level with the eyes; from the side the chest turns to it, the head does not.
    const sz::Player player({0, 0, 0}, 0);
    sz::Overlay over = sz::Battle::played_overlay(player, pose);
    check(std::abs(over.side) < 0.01f && std::abs(over.tilt) < 0.01f && over.head.empty(), "straight ahead");
    pose.place = sz::standing({0, 0, 0}, 30);
    pose.aim.z = 140;
    over = sz::Battle::played_overlay(player, pose);
    check(std::abs(over.side + 30) < 0.01f && std::abs(over.tilt - 45) < 0.01f, "to the right and up");

    fma.step(sent);
    pose = fma.actors().at(0);
    check(!pose.fires && pose.rockets && pose.aims, "the rockets instead");
    fma.step(sent);
    pose = fma.actors().at(0);
    check(!pose.fires && !pose.rockets && !pose.aims, "and nothing more");

    actor.tracks["skip_fma_anim"].events = {{16, "restore_weapons"}};
    sz::ZFma cut(placed, [&](const std::string& name) {
        return name == "director" ? &director : name == "actor" ? &actor : &mark;
    });
    cut.step(sent);
    cut.take_orders();
    cut.skip(sent);
    check(cut.take_orders() == std::vector<std::string>{"restore_weapons"}, "skipped, the short version's events");
}

// The intro gives the mech the Iron Roar and has it fire at a mark, which a bullet reaches within a step. As
// nothing takes the gun back, it keeps it.
RE_TEST_DATA(battle_intro_fires_the_iron_roar) {
    Mission mission(game_dir, "m00_intro");
    sz::Player player = at_start(mission);
    const auto played = [&] {
        for (const sz::FmaPose& pose : mission.battle.fma().actors())
            if (pose.target == sz::kFmaPlayer) return pose;
        return sz::FmaPose();
    };
    int hits = 0;
    bool close = true;
    for (int steps = 0; steps < 30 * 130 && !(hits && !played().fires); ++steps) {
        player.step(mission.world, {});
        mission.battle.step(mission.world, player, {});
        const sz::FmaPose pose = played();
        for (const sz::Blast& blast : mission.battle.blasts()) {
            if (!pose.fires || blast.steps > 1 || blast.model != "w_ironroar_hitfx") continue;
            ++hits;
            close &= std::hypot(blast.at.x - pose.aim.x, blast.at.y - pose.aim.y, blast.at.z - pose.aim.z) < 200;
        }
    }
    check(hits > 0 && close, "shots hit at the mark: " + std::to_string(hits));
    check(std::string(mission.battle.arms().gun()) == "w_ironroar_gun", "out of the Iron Roar");
    check(player.overlay().weight == 1, "with the arm up");
    sz::Keys skip;
    skip.fire = true;
    for (int i = 0; i < 4 && mission.battle.fma().running(); ++i) {
        mission.battle.step(mission.world, player, i % 2 ? sz::Keys() : skip);
    }
    check(!mission.battle.fma().running() && std::string(mission.battle.arms().gun()) == "w_ironroar_gun" &&
              mission.battle.shots().empty(),
          "after the scene it still has it, and no shot is left");
}

// What the player brings into the scenes below: the plasma gun in the hand, the Avenger on the back, the StoneDog.
sz::Arms brought(const Mission& mission) {
    sz::Arms arms = mission.battle.arms();
    arms.health = 60;
    arms.ammo[sz::kSlug] = 37;
    arms.ammo[sz::kEnergy] = 5;
    arms.ammo[sz::kMissile] = 3;
    arms.plasma = arms.energy_in_hand = arms.stone_dog = true;
    return arms;
}

// Hand, back, shoulder and ammunition in one line.
std::string held(const sz::Arms& arms) {
    std::string out = std::string(arms.gun()) + "|" + arms.stowed() + "|" + (arms.shoulder ? arms.launcher() : "");
    for (const int ammo : arms.ammo) out += " " + std::to_string(ammo);
    return out;
}
const char kBrought[] = "w_plasma200_gun|w_avenger_gun|w_stonedog_gun 37 5 3";

// A camera scene, played up to a tick of it, four a step.
struct Watched {
    Watched(const std::string& game_dir, const std::string& level, uint32_t number)
        : mission(game_dir, level), player(at_start(mission)) {
        if (number)
            mission.skip_opening(player);
        else
            ticks = 4, step({});  // m07_a has ammunition at the start, taken in this step
        mission.battle.carry(brought(mission));
        if (number) {
            mission.battle.send(number);
            while (!mission.battle.fma().running() && waited++ < 10) step({});
        }
    }
    void step(const sz::Keys& keys) {
        player.step(mission.world, {});
        mission.battle.step(mission.world, player, keys);
        for (const sz::Shot& shot : mission.battle.shots()) {
            if (shot.age > 1 || shot.model == "w_ironroar_bullet") continue;  // 1: fired in this step
            ++(shot.model == "w_shrieker_bullet" ? rockets : others);
        }
        // A bullet of the Iron Roar has hit within the step it was fired in: its muzzle flash tells.
        slugs += mission.battle.muzzle() == 0 && std::string(mission.battle.arms().gun()) == "w_ironroar_gun";
    }
    std::string at(int tick) {
        for (; ticks < tick; ticks += 4) step({});
        return held(mission.battle.arms());
    }
    std::string end() {
        for (int i = 0; i < 2000 && mission.battle.fma().running(); ++i) step({});
        check(!mission.battle.fma().running(), "the scene ends");
        return held(mission.battle.arms());
    }
    std::string skip() {
        sz::Keys fire;
        fire.fire = true;
        step(fire);
        check(!mission.battle.fma().running(), "the scene is cut short");
        return held(mission.battle.arms());
    }

    Mission mission;
    sz::Player player;
    int ticks = 0, waited = 0, slugs = 0, rockets = 0, others = 0;
};

void same_arms(const std::string& is, const std::string& want, const std::string& when) {
    check(is == want, when + ": " + is);
}

// m02_a starts with the fall into the city: without weapons, then with the Iron Roar and the Shrieker, which fire
// without ammunition. Afterwards, or skipped, the player has what they came with.
RE_TEST_DATA(battle_scene_arms_of_m02_a) {
    Watched scene(game_dir, "m02_a", 0);
    same_arms(scene.at(8), kBrought, "before");
    same_arms(scene.at(60), "|| 0 0 0", "taken away");
    same_arms(scene.at(120), "w_ironroar_gun|| 0 0 0", "the Iron Roar");
    same_arms(scene.at(1000), "w_ironroar_gun||w_shrieker_gun 0 0 0", "and the Shrieker");
    check(scene.slugs == 0 && scene.rockets == 0, "no shot yet");
    scene.at(1160);
    check(scene.slugs > 0 && scene.rockets == 0, "the Iron Roar fires " + std::to_string(scene.slugs));
    scene.at(1400);
    check(scene.rockets > 0 && scene.others == 0, "then rockets " + std::to_string(scene.rockets));
    same_arms(scene.end(), kBrought, "after");
    check(scene.mission.battle.arms().health == 60, "and the health");

    Watched cut(game_dir, "m02_a", 0);
    same_arms(cut.at(400), "w_ironroar_gun||w_shrieker_gun 0 0 0", "in the middle");
    same_arms(cut.skip(), kBrought, "skipped");
}

// m07_a: the Iron Roar goes on the back at once and comes into the hand for the shots.
RE_TEST_DATA(battle_scene_arms_of_m07_a) {
    Watched scene(game_dir, "M07_A", 0);
    same_arms(scene.at(8), kBrought, "before");
    same_arms(scene.at(28), "w_ironroar_gun|| 0 0 0", "the Iron Roar instead");
    check(scene.player.swapping(), "on its way to the back");
    same_arms(scene.at(300), "|w_ironroar_gun| 0 0 0", "on the back, the hand empty");
    check(!scene.player.swapping(), "there");
    same_arms(scene.at(3040), "|w_ironroar_gun| 0 0 0", "still");
    same_arms(scene.at(3196), "w_ironroar_gun|| 0 0 0", "in the hand");
    check(scene.slugs == 0, "no shot yet");
    scene.at(3420);
    check(scene.slugs > 0 && scene.others == 0, "it fires " + std::to_string(scene.slugs));
    same_arms(scene.end(), kBrought, "after");

    Watched cut(game_dir, "M07_A", 0);
    cut.at(300);
    same_arms(cut.skip(), kBrought, "skipped");
}

// m08_a: only a change of guns, and the player takes it along into the next section.
RE_TEST_DATA(battle_scene_arms_of_m08_a) {
    const std::string changed = "w_avenger_gun|w_plasma200_gun|w_stonedog_gun 37 5 3";
    Watched scene(game_dir, "M08_A", 1190);
    check(scene.mission.battle.fma().running(), "the scene runs");
    same_arms(scene.at(590), kBrought, "before");
    same_arms(scene.at(640), kBrought, "on its way to the back");
    check(scene.player.swapping() && scene.player.overlay().swap_weight > 0, "to be seen");
    same_arms(scene.at(740), changed, "the other gun");
    same_arms(scene.end(), changed, "after");
}

// The events of the Titan's scene (number 6010 of m01_b) on the objects its actors move: a part taken away is not
// drawn, textures stay at a frame and the object gets a light of its own.
RE_TEST_DATA(battle_camera_scene_hides_parts_of_its_actors) {
    Mission mission(game_dir, "m01_b");
    sz::Player player = at_start(mission);
    mission.battle.send(6010);
    for (int i = 0; i < 3; ++i) mission.battle.step(mission.world, player, {});
    size_t seen = 0;
    for (const sz::FmaPose& pose : mission.battle.fma().actors()) {
        if (pose.target == "fma_miniboss_manta_ref") {
            ++seen;
            check(pose.frame == 1 && pose.hidden.empty() && pose.ambient < 0, "the manta holds its second picture");
        }
        if (pose.target != "fma_miniboss_titan_ref") continue;
        ++seen;
        check(pose.frame == 0 && pose.ambient == 0.7f, "the Titan holds its first picture and has its own light");
        check(pose.hidden == std::vector<std::string>{"a_titan_cluster_fire"}, "without the fire of its launcher");
        for (size_t i = 0; i < mission.scene.moving().size(); ++i) {
            if (sz::lower(mission.scene.moving()[i].object) != pose.target) continue;
            const int actor = mission.scene.actor_of(i);
            sz::FmaPose whole = pose;
            whole.hidden.clear();
            mission.scene.act(actor, whole, "");
            const size_t all = mission.scene.shown(actor);
            mission.scene.act(actor, pose, "");
            check(all > 100 && mission.scene.shown(actor) == all - 1,
                  "the hidden part is not drawn: " + std::to_string(mission.scene.shown(actor)) + " of " +
                      std::to_string(all));
        }
    }
    check(seen == 2, "the scene moves the Titan and the manta");
}

// zTitan (0x10005c90): the five streaks of the shell aim at a circle of radius 80 around the player, 40 above the
// feet, 72 degrees apart, in the plane of the second and third axis of its rocket emitter.
RE_TEST_DATA(battle_titan_salvo_targets) {
    Mission mission(game_dir, "m01_b");
    sz::Battle& battle = mission.battle;
    const sz::Enemy& titan = mission.enemy("h_miniboss_titan");
    sz::Player away = at_start(mission);
    mission.skip_opening(away);
    battle.send(titan.waits);
    sz::Keys fire;
    fire.fire = true;
    for (int step = 0; step < 900 && (titan.coming || titan.waits || battle.fma().running()); ++step)
        battle.step(mission.world, away, battle.fma().running() && step % 2 ? fire : sz::Keys{});
    const float yaw = titan.yaw * 0.0174532925f;
    const sz::Vec3 feet = {titan.position.x + 200 * std::cos(yaw), titan.position.y + 200 * std::sin(yaw),
                           titan.position.z};
    sz::Player player(feet, titan.yaw + 180);
    std::vector<sz::Vec3> targets;
    // Shot at between two of its rail shots it closes its shell.
    for (int step = 0; step < 3000 && targets.empty(); ++step) {
        sz::Arms arms = battle.arms();
        arms.health = 1000;
        arms.ammo[0] = 100;
        battle.carry(arms);
        player.step(mission.world, fire);
        battle.step(mission.world, player, fire);
        for (const sz::Shot& shot : battle.shots()) {
            if (shot.mine || !shot.as || shot.as != std::string("titan streak")) continue;
            const float ticks =
                shot.arc.length / std::sqrt(shot.arc.way.x * shot.arc.way.x + shot.arc.way.y * shot.arc.way.y +
                                            shot.arc.way.z * shot.arc.way.z);
            targets.push_back({shot.arc.from.x + shot.arc.way.x * ticks, shot.arc.from.y + shot.arc.way.y * ticks,
                               shot.arc.from.z + shot.arc.way.z * ticks});
        }
    }
    if (targets.size() != 5) return check(false, "five streaks: " + std::to_string(targets.size()));
    const auto apart = [](const sz::Vec3& a, const sz::Vec3& b) {
        return std::hypot(std::hypot(a.x - b.x, a.y - b.y), a.z - b.z);
    };
    const sz::Vec3 centre = {feet.x, feet.y, feet.z + 40};
    for (size_t i = 0; i < 5; ++i) {
        check(std::fabs(apart(targets[i], centre) - 80) < 1,
              "80 from the player: " + std::to_string(apart(targets[i], centre)));
        const float side = apart(targets[i], targets[(i + 1) % 5]);  // 2 * 80 * sin(36 degrees)
        check(std::fabs(side - 94.05f) < 1, "72 degrees to the next: " + std::to_string(side));
    }
    // The circle stands upright across the way the titan faces, its first target straight above the player.
    const float facing = titan.yaw * 0.0174532925f;
    for (const sz::Vec3& target : targets)
        check(std::fabs((target.x - centre.x) * std::cos(facing) + (target.y - centre.y) * std::sin(facing)) < 2,
              "upright");
    check(std::fabs(targets[0].z - centre.z - 80) < 1, "the first one above");
}

// The bubble around the Titan as it comes down, and the yellow glow of its shoulders once it has landed: the flares of
// the two lamps on its torso, which turn away from the camera in between.
RE_TEST_DATA(battle_titan_comes_down_in_a_lens_flare) {
    Mission mission(game_dir, "m01_b");
    sz::Player player = at_start(mission);
    mission.battle.send(6010);
    int steps = 0;
    const auto flaring = [&](int until) {
        for (; steps < until; ++steps) mission.battle.step(mission.world, player, {});
        for (const sz::FmaPose& pose : mission.battle.fma().actors())
            for (size_t i = 0; i < mission.scene.moving().size(); ++i)
                if (sz::lower(mission.scene.moving()[i].object) == pose.target)
                    mission.scene.act(mission.scene.actor_of(i), pose, "");
        const sz::Camera camera = mission.battle.view(mission.world, player, player.position());
        mission.scene.flares(
            camera, [&](const sz::Vec3& eye, const sz::Vec3& lamp) { return mission.world.ray(eye, lamp) >= 1; });
        return mission.scene.flaring();
    };
    check(flaring(60) == 0, "none before it is there");
    check(flaring(225) == 2, "both on the way down");
    check(flaring(300) == 0, "none while it falls past the camera");
    check(flaring(340) == 2, "both after it has landed");
}

// The titan's rail shot is a beam: it hurts as it fires, nothing flies, and the beam fades. What is drawn of it reaches
// from the gun to where it ends, also for the tank's rail and a piece of rocket smoke.
RE_TEST_DATA(battle_titan_rail) {
    Mission mission(game_dir, "m01_b");
    sz::Battle& battle = mission.battle;
    const sz::Enemy& titan = mission.enemy("h_miniboss_titan");
    sz::Player away = at_start(mission);
    mission.skip_opening(away);
    battle.send(titan.waits);
    sz::Keys fire;
    fire.fire = true;
    for (int step = 0; step < 900 && (titan.coming || titan.waits || battle.fma().running()); ++step)
        battle.step(mission.world, away, battle.fma().running() && step % 2 ? fire : sz::Keys{});
    const float yaw = titan.yaw * 0.0174532925f;
    const sz::Vec3 feet = {titan.position.x + 200 * std::cos(yaw), titan.position.y + 200 * std::sin(yaw),
                           titan.position.z};
    sz::Player player(feet, 0);
    const auto rail = [&]() -> const sz::Streak* {
        for (const sz::Streak& streak : battle.streaks())
            if (streak.model == std::string("w_titan_railcore")) return &streak;
        return nullptr;
    };
    float health = battle.arms().health;
    for (int step = 0; step < 900 && !rail(); ++step) {
        health = battle.arms().health;
        battle.step(mission.world, player, {});
    }
    if (!rail()) return check(false, "the titan fires");
    const sz::Streak beam = *rail();
    check(battle.arms().health < health && beam.steps == 0, "it hurts in the step it fires");
    for (const sz::Shot& shot : battle.shots()) check(shot.mine, "nothing flies: " + shot.model);
    check(beam.opacity() == 1 && !beam.turns, "in full, lying flat");
    const auto apart = [](const sz::Vec3& a, const sz::Vec3& b) {
        return std::hypot(std::hypot(a.x - b.x, a.y - b.y), a.z - b.z);
    };
    check(apart(beam.from, titan.middle()) < 80 && std::hypot(beam.to.x - feet.x, beam.to.y - feet.y) < 30,
          "from its gun to the player");

    const sz::ZExplosion explosions(game_dir);
    const sz::ZExplosion::Find find = [&](const std::string& name) { return mission.scene.model(name); };
    const sz::Camera camera = battle.view(mission.world, player, feet);
    const sz::Vec3 from{0, 0, 0}, to{300, 0, 0};
    for (const char* name : {"w_titan_railcore", "w_m99_rail", "w_rockettrail_medium"}) {
        std::vector<sz::Puff> drawn;
        explosions.puffs(sz::Streak{name, from, to, false, 5, 0.05f}, camera, find, drawn);
        float furthest = 0;
        bool far_glare = false;
        for (const sz::Puff& puff : drawn) {
            const bool strip = puff.model->name.find("glare") == std::string::npos;
            for (const sz::Vec3& vertex : puff.model->vertices) {
                const sz::Vec3 at = sz::transform(vertex, puff.place);
                if (strip) furthest = std::max(furthest, at.x);
            }
            far_glare =
                far_glare || (puff.model->name == "titanbeam_contact_glare" && std::fabs(puff.place.m[12] - 300) < 5);
        }
        check(std::fabs(furthest - 300) < 5, std::string(name) + " reaches to " + std::to_string(furthest));
        if (name == std::string("w_titan_railcore"))
            check(drawn.size() == 4 && far_glare, "beam, two glares at the gun and one where it ends");
    }

    int shown = 0;
    while (rail() && rail()->from.x == beam.from.x && shown < 20) battle.step(mission.world, player, {}), ++shown;
    check(shown == 7, "gone after 25 ticks, at step " + std::to_string(shown));
}

RE_TEST_DATA(battle_noises) {
    Mission mission(game_dir);
    const sz::Instance* start = mission.scene.find("player_start_1");
    sz::Player player(start->matrix);
    mission.skip_opening(player);
    mission.battle.step(mission.world, player, {});
    sz::Keys fire;
    fire.fire = true;
    // zAvenger: a sound for every shot that cuts off the last, no loop and no outro.
    const std::vector<sz::Noise> held = listen(mission, player, fire, 40);
    check(times(held, "w_avenger_gun_fire") > 3, "a sound for every shot");
    for (const sz::Noise& noise : held)
        if (noise.name == "w_avenger_gun_fire") check(noise.loop == 0 && noise.channel != 0, "it cuts off the last");
    check(times(listen(mission, player, {}, 5), "w_avenger_gun_fire") == 0, "quiet when let go");
    // zBullet: only every fifth bullet that ends somewhere ricochets.
    player.look(0, -25);  // into the floor
    std::vector<sz::Noise> volley = listen(mission, player, fire, 60);
    const std::vector<sz::Noise> rest = listen(mission, player, {}, 30);
    volley.insert(volley.end(), rest.begin(), rest.end());
    const int shots = times(volley, "w_avenger_gun_fire"), ricochets = times(volley, "e_ricochet_");
    check(shots >= 10 && ricochets >= 2 && ricochets * 2 < shots,
          std::to_string(ricochets) + " ricochets for " + std::to_string(shots) + " shots");
    player.look(0, 25);
    // zIronRoar: a loop as long as it fires, then its outro.
    sz::Arms roar = mission.battle.arms();
    roar.iron_roar = true;
    mission.battle.carry(roar);
    listen(mission, player, fire, 40);
    check(noisy(mission.battle, "w_ironroar_gun_fire_loop", 1), "the Iron Roar sounds while it fires");
    const std::vector<sz::Noise> let_go = listen(mission, player, {}, 5);
    check(times(let_go, "w_ironroar_gun_fire_outro") == 1 && times(let_go, "w_ironroar_gun_fire_loop") == 0,
          "and once more when it is let go");
    // zPlasma200: each shot at its own rate, and the bolt hums on its way.
    sz::Arms plasma = mission.battle.arms();
    plasma.plasma = plasma.energy_in_hand = true;
    mission.battle.carry(plasma);
    const std::vector<sz::Noise> bolts = listen(mission, player, fire, 40);
    check(times(bolts, "w_plasma200_gun_fire") > 0 && times(bolts, "w_plasma200_bullet_loop") > 0, "plasma");
    for (const sz::Noise& noise : bolts)
        if (noise.name == "w_plasma200_gun_fire") check(std::abs(noise.rate) <= 1000, "its rate");
    // zRocket: a loop that flies with the rocket.
    sz::Keys launch;
    launch.rockets = true;
    const std::vector<sz::Noise> rocket = listen(mission, player, launch, 3);
    check(times(rocket, "w_shrieker_bullet_loop") > 1, "the rocket is heard on its way");
    mission.battle.send(5900);
    mission.battle.step(mission.world, player, {});
    bool heard = false;
    for (const uint32_t number : mission.battle.numbers()) heard |= number == 5900;
    check(heard, "the level's numbers are kept for the music");
}

#ifdef SZ_SLOW_BUILD
// Under AddressSanitizer and on the debug heap a step takes many times as long, and the whole mission runs past the
// time limit of a case. These builds play each section only until the first enemy falls, saved and played again.
RE_TEST_DATA(battle_autopilot_plays_the_first_mission) {
    sz::Arms carried;
    for (const std::string level : {"m01_a", "m01_b"}) {
        Mission mission(game_dir, level);
        if (level == "m01_b") mission.battle.carry(carried);
        sz::Player player = at_start(mission);
        sz::Save save(level, mission.battle.arms(), false);
        const size_t before = mission.battle.alive();
        sz::Keys skip;
        skip.fire = true;
        save.step(mission.world, player, mission.battle, {});
        save.step(mission.world, player, mission.battle, skip);  // past the scene m01_a starts with
        const auto one_fell = [&] { return mission.battle.alive() < before; };
        pilot_through(mission, player, save, 30 * 60 * 3, 300, one_fell, [] {});
        check(one_fell(), "the autopilot fights in " + level);
        check_saved(game_dir, save, mission, player);
        carried = mission.battle.arms();
    }
}
#else
// The whole first mission with the keys and the mouse: from the start of m01_a until m01_b is loaded, and there the
// generators, the mini boss and what its death opens, to victory.
RE_TEST_DATA(battle_autopilot_plays_the_first_mission) {
    Mission mission(game_dir);
    sz::Scene& scene = mission.scene;
    sz::Battle& battle = mission.battle;
    // 39 placed ones and five commandos for each of the three deploy_troops of the APCs' paths.
    size_t pickups = 0;  // without the girders its buildings hold
    for (const sz::Pickup& pickup : battle.pickups()) pickups += !pickup.girder && !pickup.held;
    check(battle.enemies().size() == 54 && pickups == 51,
          "enemies and pickups of the mission: " + std::to_string(battle.enemies().size()) + " " +
              std::to_string(pickups));
    check(scene.balls("v_m99_live").size() == 1 && std::abs(scene.balls("v_m99_live")[0].radius - 23.4f) < 0.1f,
          "the tank is in the way with one ball of 23.4");
    sz::Player player = at_start(mission);
    sz::Save first(std::string("m01_a"), battle.arms(), false);
    // The last thing it walks into starts the scene that loads the next section: with nothing left to do it waits.
    pilot_through(mission, player, first, 30 * 60 * 20, 300, [&] { return !battle.next_level().empty(); }, [] {});
    // One piranha stands outside the level, over nothing, where no walk, jump or shot gets to it. A hyena that
    // reached the end of its path is gone, and three wait for a number nothing in this section sends. Commandos of an
    // APC that was shot first never get out. One firefly comes by a timer that a way over the ledges does not start.
    const auto beatable = [](const sz::Enemy& enemy) {
        return !((enemy.script == "zcommando" || enemy.script == "zhyena") && enemy.away) &&
               enemy.name != "h_a_piranha24" && !(enemy.name == "h_firefly_little_02" && enemy.waits);
    };
    size_t shot_down = 0, still_flying = 0;
    for (const sz::Enemy& enemy : battle.enemies()) {
        if (enemy.script != "zhyena" || enemy.dead < 0) continue;
        ++shot_down;
        still_flying += !enemy.away;
    }
    check(shot_down > 0 && still_flying == 0,
          "shot hyenas spin down and blow up: " + std::to_string(shot_down) + " shot");
    size_t left = 0;
    for (const sz::Enemy& enemy : battle.enemies()) {
        left += enemy.dead < 0 && beatable(enemy);
        if (enemy.dead < 0)
            std::printf("  left: %s %s at %.0f %.0f %.0f waits %u away %d\n", enemy.script.c_str(), enemy.name.c_str(),
                        enemy.position.x, enemy.position.y, enemy.position.z, enemy.waits, enemy.away);
    }
    check(left == 0, "all enemies beaten: " + std::to_string(left) + " left");
    check(battle.next_level() == "m01_b", "m01_b follows: '" + battle.next_level() + "'");
    if (battle.next_level().empty()) return;
    check_saved(game_dir, first, mission, player);
    record_replay(game_dir, first);

    // What the player carries comes along.
    Mission next(game_dir, battle.next_level());
    next.battle.carry(battle.arms());
    check(next.battle.arms().health == battle.arms().health && next.battle.arms().ammo[0] == battle.arms().ammo[0] &&
              next.battle.arms().plasma == battle.arms().plasma &&
              next.battle.arms().iron_roar == battle.arms().iron_roar,
          "health, ammunition and weapons are carried over");
    sz::Player there = at_start(next);
    sz::Save second(battle.next_level(), next.battle.arms(), false);
    bool bar = false;
    // Once nothing is left that it can get at, the last scene is still to come: up to two minutes of it.
    pilot_through(
        next, there, second, 30 * 60 * 15, 30 * 120, [&] { return next.battle.outcome() != sz::Outcome::Playing; },
        [&] { bar |= next.enemy("h_miniboss_titan").meter.shown; });
    check(next.enemy("h_miniboss_titan").dead >= 0, "the titan is beaten");
    check(bar, "its health bar was shown");
    check(!next.enemy("h_miniboss_titan").meter.shown, "and is gone with it");
    check(!next.battle.doors().empty() && !next.battle.doors()[0].door.blocks(), "its death opened the door");
    check(next.battle.outcome() == sz::Outcome::Won, "the mission is won");
    check(next.battle.level_after() == "m02_a", "and the second follows: " + next.battle.level_after());
    check_saved(game_dir, second, next, there);
    if (next.battle.outcome() == sz::Outcome::Won) record_replay(game_dir, second);
}

// With other chances the fight runs another way. At this start the pilot once stood under fire, aiming at the open air
// between the walls of a building, until it was dead.
RE_TEST_DATA(battle_autopilot_wins_the_mini_boss_with_other_chances) {
    Mission mission(game_dir, "m01_b");
    sz::Arms carried = mission.battle.arms();
    carried.health = 78;
    carried.ammo[sz::kSlug] = 0, carried.ammo[sz::kMissile] = 11;
    carried.iron_roar = true;
    mission.battle.carry(carried);
    mission.battle.seed(6);
    sz::Player player = at_start(mission);
    sz::Save save("m01_b", mission.battle.arms(), false);
    pilot_through(
        mission, player, save, 30 * 60 * 15, 30 * 120,
        [&] { return mission.battle.outcome() != sz::Outcome::Playing || mission.battle.dead(); }, [] {});
    check(mission.battle.outcome() == sz::Outcome::Won, "the mission is won");
}
#endif

// Every section of a run of autopilot_runs.h from `level` on, one after the other, with what it took along: until the
// next one starts with the arms of a new mission, or is not played by the pilot.
void pilot_mission(const std::string& game_dir, const std::string& level,
                   [[maybe_unused]] std::set<std::string>* heard = nullptr) {
    sz::Arms carried;
    bool first = true;
    for (const sz::AutopilotRun* run = sz::autopilot_run(level); run && (first || !run->fresh);
         run = sz::autopilot_run(run->follows)) {
        Mission mission(game_dir, run->level);
        sz::start_run(mission.battle, *run, first ? nullptr : &carried);
        first = false;
        sz::Player player = at_start(mission);
        sz::Save save(run->level, mission.battle.arms(), false);
        const auto done = [&] {
            return !mission.battle.next_level().empty() || mission.battle.outcome() != sz::Outcome::Playing ||
                   mission.battle.dead();
        };
#ifdef SZ_SLOW_BUILD
        pilot_through(mission, player, save, 30 * 10, 300, done, [] {});
#else
        pilot_through(mission, player, save, 30 * 60 * 20, 30 * 120, done, [&] {
            if (!heard) return;
            for (const sz::Noise& noise : mission.battle.noises()) heard->insert(noise.name);
        });
        const bool won = mission.battle.outcome() == sz::Outcome::Won;
        const bool ends =
            mission.battle.next_level() == run->follows || (won && mission.battle.level_after() == run->follows);
        check(ends, std::string(run->level) + " ends and " + run->follows + " follows");
        if (ends) record_replay(game_dir, save, run->seed, run->boss);
        if (!done()) return;
#endif
        check_saved(game_dir, save, mission, player, run->seed, run->boss);
        carried = mission.battle.arms();
    }
}

RE_TEST_DATA(battle_autopilot_plays_the_second_mission) {
    pilot_mission(game_dir, "m02_a");
}

// The pilot skips scenes: the chains and the roar of Argilus are heard by who watches.
RE_TEST_DATA(battle_the_intro_of_argilus_sounds) {
    Mission mission(game_dir, "m03_c");
    sz::Player player = at_start(mission);
    mission.skip_opening(player);
    player.put({-7201, 2182, -6425}, 90);  // on the trigger of his scene
    const std::vector<sz::Noise> heard = listen(mission, player, {}, 30 * 70);
    check(times(heard, "b_boss1_intro_chain_break") > 0, "the chains break");
    check(times(heard, "b_boss1_intro_roar") > 0, "he roars");
}

// The Nemesis in m03_b and Argilus in m03_c. By now the Plasma 200 of the first mission is in the player's hands.
RE_TEST_DATA(battle_autopilot_plays_the_third_mission) {
    std::set<std::string> heard;
    pilot_mission(game_dir, "m03_a", &heard);
#ifndef SZ_SLOW_BUILD
    for (const char* sound : {"v_nemesis_move_idle", "v_nemesis_move_loop", "v_nemesis_die", "a_turret_plasma200_turn",
                              "w_shrieker_gun_fire", "b_boss1_hit_armor", "b_boss1_hit_meat", "b_boss1_phase2_roar"})
        check(heard.count(sound) == 1, std::string("heard: ") + sound);
#endif
}

// The wolf spider of m04_a and the defence of the base in m04_b.
RE_TEST_DATA(battle_autopilot_plays_the_fourth_mission) {
    pilot_mission(game_dir, "m04_a");
    pilot_mission(game_dir, "m04_b");
}

RE_TEST_DATA(battle_autopilot_plays_the_fifth_mission) {
    pilot_mission(game_dir, "m05_a");
}

// The escape through the sewers and Sangonar in the shaft the acid fills.
RE_TEST_DATA(battle_autopilot_plays_the_sixth_mission) {
    pilot_mission(game_dir, "m06_a");
}

// The city of the trains: the carriers that drop titans, the arbiters and the train yard.
RE_TEST_DATA(battle_autopilot_plays_the_seventh_mission) {
    pilot_mission(game_dir, "m07_a");
}

// The embryo tanks: the freight through the train yards, the flying gunners and the white giant.
RE_TEST_DATA(battle_autopilot_plays_the_eighth_mission) {
    std::set<std::string> heard;
    pilot_mission(game_dir, "m08_a", &heard);
#ifndef SZ_SLOW_BUILD
    for (const char* sound : {"a_raider_fly_loop", "w_flakgun_fire", "a_titan_gun_missile_fire"})
        check(heard.count(sound) == 1, std::string("heard: ") + sound);
#endif
}

// The upper reaches: streets, bridges and lifts, and Revenant Prime on the roofs of four towers.
RE_TEST_DATA(battle_autopilot_plays_the_ninth_mission) {
    pilot_mission(game_dir, "m09_a");
    pilot_mission(game_dir, "m09_b");
    pilot_mission(game_dir, "m09_c");
}

// The dropships and the endoskeletons. The pilot is boosted (autopilot_runs.h): this proves that the way through the
// missions and their saved games hold, not that a player's load is enough.
RE_TEST_DATA(battle_autopilot_plays_the_eleventh_mission) {
    pilot_mission(game_dir, "m11_a");
    pilot_mission(game_dir, "m11_b");
    pilot_mission(game_dir, "m11_c");
}

RE_TEST_DATA(battle_autopilot_plays_the_twelfth_mission) {
    pilot_mission(game_dir, "m12_a");
    pilot_mission(game_dir, "m12_b");
    pilot_mission(game_dir, "m12_c");
}

// The upper city with its BloodKnights, the two sections the pilot gets through with a normal load.
RE_TEST_DATA(battle_autopilot_plays_the_fourteenth_mission) {
    pilot_mission(game_dir, "m14_a");
    pilot_mission(game_dir, "m14_b");
}

// Nothing fells the player of this mission any more, and its guns do not run dry. Before the first step: the dead
// stay dead.
void harden(Mission& mission) {
    sz::Arms arms = mission.battle.arms();
    arms.health = 1e6f;
    arms.plasma = true;
    arms.ammo[sz::kSlug] = arms.ammo[sz::kMissile] = arms.ammo[sz::kEnergy] = 100000;
    mission.battle.carry(arms);
}

// The player on a floor this far from an enemy, with a clear view of it.
sz::Player facing(Mission& mission, const std::string& name, float away) {
    const sz::Enemy& enemy = mission.enemy(name);
    for (int side = 0; side < 16; ++side) {
        const float radians = static_cast<float>(side) * 22.5f * 3.14159265f / 180;
        sz::Vec3 at = {enemy.position.x + std::cos(radians) * away, enemy.position.y + std::sin(radians) * away, 0};
        float floor = 0;
        if (!mission.world.floor(at.x, at.y, enemy.position.z + 200, 4, floor)) continue;
        at.z = floor;
        if (mission.world.ray({at.x, at.y, at.z + 60}, enemy.middle()) >= 1)
            return sz::Player(at, static_cast<float>(side) * 22.5f + 180);
    }
    throw std::runtime_error("nowhere to see " + name + " from");
}

// Fires at an enemy, gun and rockets, until it falls or a minute has passed.
void shoot_down(Mission& mission, sz::Player& player, const std::string& name) {
    for (int i = 0; i < 30 * 60 && mission.enemy(name).dead < 0; ++i) {
        aim_at(mission.world, player, mission.enemy(name).mark());
        sz::Keys keys;
        keys.fire = keys.rockets = true;
        player.step(mission.world, keys);
        mission.battle.step(mission.world, player, keys);
    }
}

// The white giant of m08_c: unseen before its number, then rockets, beam and bolt, and dead it leaves the PS-400.
RE_TEST_DATA(battle_the_white_giant_fights_and_leaves_the_ps400) {
    Mission mission(game_dir, "m08_c");
    harden(mission);
    sz::Player start = at_start(mission);
    mission.skip_opening(start);
    check(!mission.enemy("h_shiva_01").there(), "not before its number");
    mission.battle.send(1120);
    listen(mission, start, {}, 30 * 20);  // along its path
    check(mission.enemy("h_shiva_01").there(), "it has come");
    sz::Player player = facing(mission, "h_shiva_01", 300);
    const std::vector<sz::Noise> heard = listen(mission, player, {}, 30 * 30);
    check(times(heard, "a_titan_gun_missile_fire") > 0, "rockets");
    check(times(heard, "a_titan_gun_arm_charge") > 0, "the beam gets ready");
    check(times(heard, "a_shiva_fire_loop") > 0, "and burns");
    check(times(heard, "w_plasma200_gun_fire") > 0, "a bolt");
    shoot_down(mission, player, "h_shiva_01");
    check(mission.enemy("h_shiva_01").dead >= 0, "it dies");
    const auto gun = std::find_if(mission.battle.pickups().begin(), mission.battle.pickups().end(),
                                  [](const sz::Pickup& p) { return p.model == "w_plasma400_gun" && !p.held; });
    check(gun != mission.battle.pickups().end(), "and gives up the PS-400");
    if (gun == mission.battle.pickups().end()) return;
    sz::Player on_it(gun->position, player.yaw());
    listen(mission, on_it, {}, 60);
    check(mission.battle.arms().beam, "taken");
    sz::Keys keys;
    if (!mission.battle.arms().energy_in_hand) {
        keys.switch_weapon = true;
        listen(mission, on_it, keys, 1);
        keys.switch_weapon = false;
        listen(mission, on_it, keys, 60);
    }
    keys.fire = true;
    const int before = mission.battle.arms().ammo[sz::kEnergy];
    const std::vector<sz::Noise> fired = listen(mission, on_it, keys, 90);
    check(times(fired, "a_shiva_fire_loop") > 0, "its beam sounds");
    check(mission.battle.arms().ammo[sz::kEnergy] < before, "and takes energy");
}

// A tank of the freight shot to pieces loses the eighth mission.
RE_TEST_DATA(battle_a_lost_embryo_tank_loses_the_mission) {
    Mission mission(game_dir, "m08_c");
    harden(mission);
    sz::Player start = at_start(mission);
    mission.skip_opening(start);
    mission.battle.send(16005);  // the freight sets off
    listen(mission, start, {}, 30);
    check(mission.enemy("h_embryo_ingame_01").there(), "the tank is on its way");
    sz::Player player = facing(mission, "h_embryo_ingame_01", 200);
    const auto lost = [&] {
        return std::any_of(mission.battle.enemies().begin(), mission.battle.enemies().end(),
                           [](const sz::Enemy& e) { return e.friendly && e.dead >= 0; });
    };
    for (int i = 0; i < 30 * 60 && !lost(); ++i) {
        aim_at(mission.world, player, mission.enemy("h_embryo_ingame_01").mark());
        sz::Keys keys;
        keys.fire = keys.rockets = true;
        player.step(mission.world, keys);
        mission.battle.step(mission.world, player, keys);
    }
    check(lost(), "a tank goes to pieces");
    check(!mission.battle.dead(), "with the player alive");
    for (size_t i = 0; i < mission.battle.enemies().size(); ++i) {
        const sz::Enemy& tank = mission.battle.enemies()[i];
        if (tank.friendly && tank.dead >= 0)
            check(!mission.battle.visuals()[i].shown, "the tank gives way to its wreck: " + tank.name);
    }
    check(mission.scene.model("a_slaveembryotank2_dead") != nullptr, "which the game has");
    for (int i = 0; i < 30 * 60 && mission.battle.outcome() == sz::Outcome::Playing; ++i)
        mission.battle.step(mission.world, player, {});
    check(mission.battle.outcome() == sz::Outcome::Lost, "the mission is lost");
}

// The first carrier of the seventh mission: unseen until its trigger, then it flies its titan in and lets go.
RE_TEST_DATA(battle_a_carrier_brings_its_titan) {
    Mission mission(game_dir, "m07_a");
    const auto carrier = [&]() -> const sz::Train& {
        for (const sz::Train& t : mission.battle.trains())
            if (t.manta) return t;
        throw std::runtime_error("no carrier");
    };
    check(!carrier().seen() && !mission.enemy("h_city_titan_02").there(), "nothing before the trigger");
    mission.walk_in("h_trigger_manta_136", 30);
    check(carrier().seen() && carrier().carries, "it comes with the titan");
    mission.walk_in("h_trigger_manta_136", 30 * 40);
    check(!carrier().carries && mission.enemy("h_city_titan_02").there(), "the titan is set down");
}

// Sangonar (zBoss2) by itself: up its first path, under the acid and out again, a dive once it has taken its share of a
// phase, and dead it sends the number the outro waits for.
RE_TEST_DATA(battle_sangonar_flies_dives_and_dies) {
    sz::Scene scene(game_dir, "m06_a", "", sz::battle_moves);
    const auto path = [&](const char* name) {
        const sz::Instance* at = scene.find(name);
        const sz::Model* model = at ? scene.model(at->name) : nullptr;
        if (!model) throw std::runtime_error("no path " + std::string(name));
        return sz::ZPath(*at, *model);
    };
    const auto boss = std::find_if(scene.moving().begin(), scene.moving().end(),
                                   [](const sz::Instance& i) { return i.script == "zboss2"; });
    check(boss != scene.moving().end(), "the boss");
    sz::Sangonar mind(sz::battle_tables(game_dir), scene.model(boss->name), path("h_path_phase01"),
                      path("h_path_phase02"), path("h_path_phase03"));
    const auto lowest = [](float low, float) { return low; };
    std::vector<uint32_t> sends;
    int bolts = 0;
    const auto take = [&] {
        const sz::Sangonar::Deed deed = mind.take();
        sends.insert(sends.end(), deed.sends.begin(), deed.sends.end());
        bolts += deed.bolt;
    };
    const auto sent = [&](uint32_t number) { return std::count(sends.begin(), sends.end(), number) > 0; };
    // The bar over the screen is read only when it is first drawn, under the name the script gives it.
    sz::ZipArchive textures(game_dir + "/Data/textures.zip");
    check(!textures.read("i_hud_boss2.tex").empty(), "the picture of its bar");
    check(mind.waits() && !mind.shown(), "not there before its number");
    mind.receive(997);
    const sz::Vec3 start = mind.position();
    const sz::Vec3 player = {start.x, start.y + 200, start.z};
    const float acid = start.z - 28;
    const auto run = [&](const std::function<bool()>& until) {
        for (int i = 0; i < 30 * 60 && !until(); ++i) {
            mind.step(player, acid, lowest);
            take();
        }
        check(until(), "it comes to that");
    };
    mind.receive(1);
    run([&] { return bolts > 0; });
    run([&] { return !mind.shown(); });
    check(sent(1000) && sent(1001) && sent(3801), "shots on, off, and the acid starts as it leaves");
    run([&] { return mind.shown(); });
    run([&] { return std::string(mind.animation()) == "a_boss2_flyup"; });  // out of the acid
    check(sent(1100), "the timer of the second phase");
    mind.hit(250, lowest);
    take();
    check(sent(1101) && std::string(mind.animation()) == "a_boss2_fall to water", "it dives");
    run([&] { return !mind.shown(); });
    run([&] { return mind.shown(); });
    mind.hit(5000, lowest);
    take();
    check(mind.dead() && sent(42), "dead, and the outro may start");
    run([&] { return mind.gone(); });
}

// The gun of the spider room of m05_b: its missile comes apart into six, at its distance or on the trigger again.
RE_TEST_DATA(battle_the_valhalla_missile_splits) {
    for (const bool again : {false, true}) {
        Mission mission(game_dir, "m05_b");
        sz::Battle& battle = mission.battle;
        sz::Player player({-1289, -876, -747}, 90);
        mission.skip_opening(player);
        battle.step(mission.world, player, {});
        check(battle.arms().valhalla, "walking over it takes it");
        sz::Keys keys;
        keys.rockets = true;
        battle.step(mission.world, player, keys);
        const auto count = [&](const char* model) {
            return std::count_if(battle.shots().begin(), battle.shots().end(),
                                 [&](const sz::Shot& shot) { return shot.model == model; });
        };
        check(count("w_valhalla_bullet") == 1, "one missile");
        battle.step(mission.world, player, {});
        if (again) battle.step(mission.world, player, keys);
        for (int i = 0; i < 12 && !again && count("w_valhalla_submunition") == 0; ++i)
            battle.step(mission.world, player, {});
        check(count("w_valhalla_bullet") == 0 && count("w_valhalla_submunition") > 0,
              again ? "the trigger takes it apart" : "it comes apart on its way");
    }
}

// A BloodKnight of m14_a runs up, jumps at the mech, holds on, hurts it in turns and goes off five seconds later
// (zBloodKnight.dll 0x10002cb0, 0x10002a10).
RE_TEST_DATA(battle_a_blood_knight_jumps_and_sucks) {
    Mission mission(game_dir, "m14_a");
    sz::Battle& battle = mission.battle;
    const sz::Enemy& knight = mission.enemy("h_bloodknight_01");
    sz::Player player({knight.position.x, knight.position.y, knight.position.z + 2000}, 0);
    mission.skip_opening(player);
    for (int turn = 0; turn < 16; ++turn) {
        const float angle = static_cast<float>(turn) * 0.393f;
        const sz::Vec3 to = {knight.position.x + 150 * std::cos(angle), knight.position.y + 150 * std::sin(angle),
                             knight.position.z};
        float floor = 0;
        if (mission.world.floor(to.x, to.y, to.z + 20, 4, floor) && std::abs(floor - to.z) < 10 &&
            mission.world.ray(knight.middle(), {to.x, to.y, floor + 35}) >= 1) {
            player = sz::Player({to.x, to.y, floor}, 0);
            break;
        }
    }
    int steps = 0;
    for (; !knight.carried && knight.there() && steps < 900; ++steps) battle.step(mission.world, player, {});
    if (!knight.carried) return check(false, "it gets hold of the mech");
    check(std::hypot(knight.position.x - player.position().x, knight.position.y - player.position().y) < 60 &&
              knight.position.z > player.position().z + 10,
          "up on it: " + std::to_string(knight.position.z - player.position().z));
    const float before = battle.arms().health;
    int held = 0;
    for (; knight.there() && held < 300; ++held) battle.step(mission.world, player, {});
    check(held > 140 && held <= 151, "for five seconds: " + std::to_string(held));
    check(before - battle.arms().health >= 18, "and drains: " + std::to_string(before - battle.arms().health));
}

// zDMATRifle.dll (0x100019b0): held, it takes ten energy a step of its charge; let go, it fires a ball as strong as
// all it took.
RE_TEST_DATA(battle_the_dark_matter_rifle_charges_and_fires) {
    Mission mission(game_dir, "m01_a");
    sz::Battle& battle = mission.battle;
    sz::Player player = at_start(mission);
    mission.skip_opening(player);
    sz::Arms arms = battle.arms();
    arms.plasma = arms.dmat = arms.energy_in_hand = true;
    arms.ammo[sz::kEnergy] = 100;
    battle.carry(arms);
    sz::Keys fire;
    fire.fire = true;
    for (int step = 0; step < 90; ++step) player.step(mission.world, {}), battle.step(mission.world, player, fire);
    const int taken = 100 - battle.arms().ammo[sz::kEnergy];
    check(taken >= 30 && taken <= 80 && taken % 10 == 0, "it takes ten at a time: " + std::to_string(taken));
    battle.step(mission.world, player, {});
    float damage = 0, blast = 0;
    for (const sz::Shot& shot : battle.shots())
        if (shot.model == "w_dmat_bullet") damage = shot.damage, blast = shot.splash;
    check(damage == static_cast<float>(taken) && blast == damage,
          "as strong as its charge: " + std::to_string(damage) + ", " + std::to_string(blast));
}

// zBoss4.dll: it shoots dark matter until its gun breaks at half its health; hurt that far, a shot at it sends it to
// one of its four points, and every such shift ends in the beam.
RE_TEST(battle_maloar_shoots_breaks_shifts_and_burns) {
    sz::Dat dat;
    dat["zBoss4"] = {{"Health", "100"},          {"DMAT Health", "50"},      {"Phase Health", "60"},
                     {"Start Trigger", "1"},     {"Attack Range", "1000"},   {"Approach Distance", "200"},
                     {"Movement Radius", "425"}, {"Phase Distance", "180"},  {"Shot Delay Min", "1"},
                     {"Shot Delay Max", "1"},    {"Beam Duration Min", "1"}, {"Beam Duration Max", "1"}};
    std::array<sz::Matrix, 4> points{};
    for (int i = 0; i < 4; ++i) points[i].m[12] = i % 2 ? 250.0f : -250.0f, points[i].m[13] = i < 2 ? 250.0f : -250.0f;
    sz::Maloar mind(dat, {0, 0, 0}, points);
    const auto walk = [](const sz::Vec3&, const sz::Vec3& to) { return to; };
    const auto chance = [](float low, float) { return low; };
    const sz::Vec3 player = {400, 0, 0};
    mind.step(player, walk, chance);
    check(mind.waits(), "it waits for its number");
    mind.receive(1);
    bool shot = false;
    for (int step = 0; step < 600 && !shot; ++step) mind.step(player, walk, chance), shot = mind.take().shot;
    check(shot, "it shoots");
    mind.hit(50);
    check(mind.take().broke && !mind.has_gun(), "its gun breaks at half");
    for (int step = 0; step < 600 && std::string(mind.animation()) != "a_boss4_idle"; ++step)
        mind.step(player, walk, chance);
    mind.dodge({400, 0, 50}, {-1, 0, 0});
    check(std::string(mind.animation()) == "a_boss4_shift_out", std::string("it shifts away: ") + mind.animation());
    for (int step = 0; step < 300 && !mind.beam(); ++step) mind.step(player, walk, chance);
    check(mind.beam() && std::abs(mind.position().x) == 250, "and burns from one of its points");
    mind.hit(60);
    check(mind.dead() && mind.take().died, "it dies");
}

// In m13_c it stands up on its number, shoots, and lets a small spider out of its gun on each 9120.
RE_TEST_DATA(battle_maloar_fights_in_its_room) {
    Mission mission(game_dir, "m13_c");
    sz::Battle& battle = mission.battle;
    if (battle.bosses4().empty()) return check(false, "it is there");
    const sz::Boss4& boss = battle.bosses4().front();
    const sz::Vec3 home = battle.enemies()[boss.enemy].position;
    float floor = home.z;
    mission.world.floor(home.x + 300, home.y, home.z + 20, 4, floor);
    sz::Player player({home.x + 300, home.y, floor}, 180);
    mission.skip_opening(player);
    player.put({home.x + 300, home.y, floor}, 180);
    sz::Arms arms = battle.arms();
    arms.health = 1000;
    battle.carry(arms);
    battle.send(9100);
    for (int step = 0; step < 3; ++step) battle.step(mission.world, player, {});
    check(!boss.mind.waits(), "it starts on 9100");
    battle.send(9120);
    bool shot = false;
    for (int step = 0; step < 600 && !shot; ++step) {
        battle.step(mission.world, player, {});
        for (const sz::Shot& ball : battle.shots()) shot |= ball.model == "w_dmat_bullet";
    }
    check(shot, "it shoots dark matter");
    check(std::any_of(boss.recluses.begin(), boss.recluses.end(),
                      [&](size_t slot) { return !battle.enemies()[slot].away; }),
          "a small spider is out");
}

// zBoss5.dll: the SovKhan round its tower in m15_c, hurt in the head alone, through its three stages to the end.
RE_TEST_DATA(battle_sovkhan_walks_shoots_breaks_and_dies) {
    Mission mission(game_dir, "m15_c");
    sz::Battle& battle = mission.battle;
    if (battle.bosses5().empty()) return check(false, "it is there");
    const sz::Boss5& boss = battle.bosses5().front();
    sz::Player player = at_start(mission);
    mission.skip_opening(player);
    sz::Arms arms = battle.arms();
    arms.health = 1e6f;
    battle.carry(arms);
    bool shot = false;
    sz::Vec3 from = {};
    for (int step = 0; step < 30 * 40; ++step) {
        battle.step(mission.world, player, {});
        if (step == 0) from = boss.mind.position();
        shot |= boss.beam;
        for (const sz::Shot& one : battle.shots()) shot |= one.model.rfind("w_boss5", 0) == 0;
    }
    check(!boss.mind.waits(), "it starts after the opening");
    check(std::hypot(boss.mind.position().x - from.x, boss.mind.position().y - from.y) > 50, "it walks");
    check(shot, "it attacks");
    sz::SovKhan mind = boss.mind;
    mind.take();
    std::vector<uint32_t> sent;
    for (int blow = 0; blow < 100 && !mind.dead(); ++blow) {
        mind.hit(mind.full / 40);
        const sz::SovKhan::Deed deed = mind.take();
        sent.insert(sent.end(), deed.sends.begin(), deed.sends.end());
    }
    check(sent == std::vector<uint32_t>{667, 668, mind.dies}, "two stages end, then it dies");
}

// The last mission to the end credits. The SovKhan is weakened like Sangonar.
RE_TEST_DATA(battle_autopilot_plays_the_fifteenth_mission) {
    pilot_mission(game_dir, "m15_a");
    pilot_mission(game_dir, "m15_b");
    pilot_mission(game_dir, "m15_c");
}

// zSpecialEffect.dll: the fire pot at the top of m14_c burns for as long as the level does.
RE_TEST_DATA(battle_a_placed_fire_burns_on) {
    Mission mission(game_dir, "m14_c");
    if (mission.battle.fires().size() != 1) return check(false, "there is one");
    const sz::ZExplosion explosions(game_dir);
    const sz::ZExplosion::Find find = [&](const std::string& name) { return mission.scene.model(name); };
    for (const sz::Model* part : explosions.parts(mission.battle.fires().front().model, find))
        mission.scene.load(*part);
    sz::Player player = at_start(mission);
    for (int step = 0; step < 400; ++step) mission.battle.step(mission.world, player, {});
    const sz::Blast& fire = mission.battle.fires().front();
    std::vector<sz::Puff> puffs;
    explosions.puffs(fire, sz::camera_at({fire.at.x, fire.at.y - 200, fire.at.z + 50}, 90, 0), find, puffs);
    check(!puffs.empty(), "after 400 steps: " + std::to_string(puffs.size()) + " particles");
}

// The wolf spider of m04_a unloads a ghost spider: it rides out under it, jumps at the mech with its beep, holds on to
// one of three points and goes off five seconds later (zGhostSpider.dll 0x100021a0).
RE_TEST_DATA(battle_a_ghost_spider_rides_jumps_and_clings) {
    Mission mission(game_dir, "m04_a");
    sz::Battle& battle = mission.battle;
    const sz::Enemy& wolf = mission.enemy("h_wolfspider_of_fun");
    // High up the player is out of the spider's range while it comes out to its place.
    sz::Player player({wolf.position.x, wolf.position.y, wolf.position.z + 2000}, 0);
    mission.skip_opening(player);
    battle.send(wolf.waits);
    for (int step = 0; step < 900 && (step < 30 || wolf.coming); ++step) battle.step(mission.world, player, {});
    // Then the player stands on its floor, in sight.
    for (int turn = 0; turn < 16; ++turn) {
        const float angle = static_cast<float>(turn) * 0.393f;
        const sz::Vec3 to = {wolf.position.x + 150 * std::cos(angle), wolf.position.y + 150 * std::sin(angle),
                             wolf.position.z};
        float floor = 0;
        if (mission.world.floor(to.x, to.y, to.z + 20, 4, floor) && std::abs(floor - to.z) < 10 &&
            mission.world.ray(wolf.middle(), {to.x, to.y, floor + 35}) >= 1) {
            player = sz::Player({to.x, to.y, floor}, 0);
            break;
        }
    }

    const sz::Enemy* ghost = nullptr;
    for (int step = 0; !ghost && step < 300; ++step) {
        battle.step(mission.world, player, {});
        for (const sz::Enemy& e : battle.enemies())
            if (!ghost && e.script == "zghostspider" && e.there()) ghost = &e;
    }
    if (!ghost) return check(false, "the wolf spider lets a ghost spider out");
    check(ghost->carried, "which it carries at first");

    int ride = 0, beeps = 0, steps = 0;
    float top = 0;
    for (; ghost->carried && ride < 100; ++ride) battle.step(mission.world, player, {});
    check(ride > 40 && ride <= 50, "as long as it unloads: " + std::to_string(ride));
    float low = ghost->position.z;  // it drops off first
    for (; !ghost->carried && ghost->there() && steps < 300; ++steps) {
        battle.step(mission.world, player, {});
        if (ghost->carried) break;  // it has reached the mech
        low = std::min(low, ghost->position.z);
        top = std::max(top, ghost->position.z - low);
        for (const sz::Noise& noise : battle.noises()) beeps += noise.name == "a_ghost_beep";
    }
    check(top > 15, "it jumps: " + std::to_string(top));
    check(beeps > 0, "and beeps as it does");
    if (!ghost->carried) return check(false, "it clings to the mech");
    check(std::hypot(ghost->position.x - player.position().x, ghost->position.y - player.position().y) < 60 &&
              ghost->position.z > player.position().z + 10,
          "up on it: " + std::to_string(ghost->position.z - player.position().z));

    float before = 0;
    int held = 0;
    for (; ghost->there() && held < 300; ++held) {
        before = battle.arms().health;
        battle.step(mission.world, player, {});
    }
    check(held == 150, "for five seconds: " + std::to_string(held));
    check(before - battle.arms().health == 10, "then it goes off: " + std::to_string(before - battle.arms().health));
}

// The rockets of m04_a's opening scene are zRocket objects its actors fly: all three go off.
RE_TEST_DATA(battle_the_rockets_of_the_fourth_opening_go_off) {
    Mission mission(game_dir, "m04_a");
    sz::Player player = at_start(mission);
    const std::vector<sz::Noise> heard = listen(mission, player, {}, 30 * 30);
    check(times(heard, "W_SHRIEKER_BULLET_HIT") == 3, "three hits, as the table writes it");
}

// The bar "Rebel Base" of m04_b adds up its five buildings.
RE_TEST_DATA(battle_the_rebel_base_has_one_bar) {
    Mission mission(game_dir, "m04_b");
    check(mission.battle.bases().size() == 1, "one bar");
    const sz::Base& base = mission.battle.bases().front();
    check(base.full == 840 && mission.battle.share(base) == 1, "the health of its buildings");
    check(base.meter.texture == "i_hud_rebelbase" && base.meter.on == 63 && base.meter.off == 17002, "as placed");
}

// The PS(7) of m04_a: seven bolts and seven units of energy a shot, and no half volley.
RE_TEST_DATA(battle_the_burst_cannon_fires_seven_bolts) {
    Mission mission(game_dir, "m04_a");
    sz::Player player = at_start(mission);
    mission.skip_opening(player);
    player.put(player.position(), player.yaw());
    sz::Arms arms = mission.battle.arms();
    arms.plasma = arms.burst = arms.energy_in_hand = true;
    arms.ammo[sz::kEnergy] = 10;
    mission.battle.carry(arms);
    sz::Keys fire;
    fire.fire = true;
    size_t most = 0;
    for (int i = 0; i < 90; ++i) {
        listen(mission, player, fire, 1);
        most = std::max(most, mission.battle.shots().size());
    }
    check(most == 7, "seven bolts");
    check(mission.battle.arms().ammo[sz::kEnergy] == 3, "seven units, and the three left stay");
}

// The lifts of the second mission: a trigger on the platform sends it up, and it takes the player along.
RE_TEST_DATA(battle_lift_carries_the_player) {
    Mission mission(game_dir, "m02_a");
    const sz::Instance* lift = mission.scene.find("h_trigger_99990a");
    check(lift != nullptr, "the trigger on the lift");
    if (!lift) return;
    sz::Player player({0, 0, 5000}, 0);
    mission.skip_opening(player);  // which leaves the mech where its scene ends
    player.put({lift->matrix.m[12], lift->matrix.m[13], lift->matrix.m[14]}, 0);
    for (int i = 0; i < 10; ++i) player.step(mission.world, {});
    const float low = player.position().z;
    float high = low;
    for (int i = 0; i < 420; ++i) {  // the ride takes 1560 ticks
        player.step(mission.world, {});
        mission.battle.step(mission.world, player, {});
        high = std::max(high, player.position().z);
    }
    check(std::fabs(high - low - 160) < 5, "160 units up: " + std::to_string(high - low));
    check(std::fabs(player.position().z - low) < 5, "and down again: " + std::to_string(player.position().z - low));
}

// A hatch of zSDS: the enemy it copies takes no part until its number opens the hatch, then rises out of it.
RE_TEST_DATA(battle_hatch_lets_out_a_copy) {
    Mission mission(game_dir, "m02_a");
    sz::Battle& battle = mission.battle;
    check(battle.hatches().size() == 3, "three hatches: " + std::to_string(battle.hatches().size()));
    if (battle.hatches().empty()) return;
    const auto out = [&] {
        size_t count = 0;
        for (const sz::Enemy& enemy : battle.enemies()) count += enemy.there() && enemy.name == "h_piranha_01";
        return count;
    };
    check(out() == 0, "the one it copies is not there");
    sz::Player away({0, 0, 5000}, 0);
    mission.skip_opening(away);
    battle.send(4600);
    for (int i = 0; i < 15; ++i) battle.step(mission.world, away, {});
    check(out() == 0, "nothing before the doors are open");
    battle.step(mission.world, away, {});
    check(out() == 1, "then it rises");
    float below = 0;
    for (const sz::Enemy& enemy : battle.enemies())
        if (enemy.there() && enemy.name == "h_piranha_01") below = enemy.position.z;
    for (int i = 0; i < 90; ++i) battle.step(mission.world, away, {});
    for (const sz::Enemy& enemy : battle.enemies())
        if (enemy.there() && enemy.name == "h_piranha_01")
            check(enemy.position.z > below + 30 && !enemy.waits, "up and on its way");
    battle.send(4600);
    for (int i = 0; i < 40; ++i) battle.step(mission.world, away, {});
    check(out() == 2, "and a second one while the first lives");
}

// Without game data: a saved game comes back as written, and a file that is none is refused.
RE_TEST(battle_save_file) {
    const std::string path = sz::exe_folder() + "unit.sav";
    sz::Arms arms;
    arms.health = 37.5f;
    arms.ammo[sz::kMissile] = 3;
    arms.ammo_max[sz::kMissile] = 50;
    arms.plasma = true;
    check(sz::Save("m01_b", arms, true).write(path), "written");
    sz::Save back;
    check(back.read(path) && back.level() == "m01_b" && back.first_person() && back.steps() == 0, "read");
    check(back.carried().health == 37.5f && back.carried().ammo[sz::kMissile] == 3 &&
              back.carried().ammo_max[sz::kMissile] == 50 && back.carried().plasma && !back.carried().iron_roar,
          "with what the player carried");
    check(sz::Save("m01_a", arms, false).write(path) && back.read(path) && back.level() == "m01_a",
          "written over the one before");
    for (const char* wrong : {"", "something else", "slavezero-save 2\nm01_a 0\n", "slavezero-save 1\n..\\x 0\n",
                              "slavezero-save 1\nm01_a 0\n100 1 1 1 1 1 1 0 0 0 0\n0 0 0 100\n5\n1 0 0\n"}) {
        std::ofstream(path, std::ios::binary | std::ios::trunc) << wrong;
        check(!back.read(path), std::string("refused: ") + wrong);
    }
    check(back.level() == "m01_a", "what was read stays");
    std::remove(path.c_str());
}

RE_TEST(battle_save_keeps_the_difficulty) {
    const std::string path = sz::exe_folder() + "difficulty.sav";
    sz::Save back;
    for (const sz::Difficulty one : {sz::Difficulty::Easy, sz::Difficulty::Medium, sz::Difficulty::Hard})
        check(sz::Save("m01_b", sz::Arms(), false, one).write(path) && back.read(path) && back.difficulty() == one,
              std::string("comes back: ") + sz::difficulty_name(one));
    const auto read = [&](const std::string& text) {
        std::ofstream(path, std::ios::binary | std::ios::trunc) << text;
        return back.read(path);
    };
    // As the engine wrote it before it knew the difficulty.
    const std::string rest = "37.5 60 300 0 100 3 50 1 0 1 0\n1.5 -2 3 37.5\n1\n5 90 -12.5\n";
    check(read("slavezero-save 1\nm01_b 1\n" + rest) && back.difficulty() == sz::Difficulty::Medium, "version 1");
    check(back.level() == "m01_b" && back.first_person() && back.steps() == 1 && back.carried().health == 37.5f &&
              back.carried().iron_roar && back.carried().plasma,
          "nothing of it is lost");
    for (const char* wrong : {"slavezero-save 2\nm01_b 1 3\n", "slavezero-save 2\nm01_b 1 -1\n",
                              "slavezero-save 3\nm01_b 1 1\n", "slavezero-save 0\nm01_b 1\n"})
        check(!read(wrong + rest), std::string("refused: ") + wrong);
    std::remove(path.c_str());
}

RE_TEST(battle_save_slots) {
    const std::string folder = sz::exe_folder() + "slot-test/";
    make_folder(folder);
    for (const std::string& path : sz::saved_slots(folder)) std::remove(path.c_str());
    check(sz::free_slot(folder) == folder + "savegame01.sav", "the first name");
    check(sz::Save("m01_a", sz::Arms(), false).write(folder + "savegame02.sav"), "written");
    check(sz::Save("m01_b", sz::Arms(), false).write(sz::free_slot(folder)), "written into the gap");
    const std::vector<std::string> slots = sz::saved_slots(folder);
    check(slots.size() == 2 && slots[0] == folder + "savegame01.sav" &&
              sz::free_slot(folder) == folder + "savegame03.sav",
          "by number");
    const std::map<std::string, std::string> levels = {{"m01_A", "Comm Tower A"}};
    const std::string title = sz::save_title(folder + "savegame02.sav", levels);
    check(title.rfind("Comm Tower A ", 0) == 0 && title.size() > 24 && title.back() == 'M', "named: " + title);
    check(sz::save_title(folder + "savegame01.sav", levels).rfind("m01_b ", 0) == 0, "without a name the file's");
    check(sz::save_title(folder + "none.sav", levels).empty(), "no saved game, no title");
    for (const std::string& path : slots) std::remove(path.c_str());
    remove_folder(folder);
}

RE_TEST_DATA(battle_difficulty_changes_the_values) {
    // The mini boss of the first mission is a Titan: Easy and Hard have no line for its sabre.
    Mission easy(game_dir, "m01_b", {}, sz::Difficulty::Easy), medium(game_dir, "m01_b"),
        hard(game_dir, "m01_b", {}, sz::Difficulty::Hard);
    std::set<std::string> seen;
    for (const sz::Enemy& enemy : medium.battle.enemies()) {
        if (enemy.script != "zsentinel1" && enemy.script != "ztitan") continue;
        seen.insert(enemy.script);
        const float low = easy.enemy(enemy.name).health, high = hard.enemy(enemy.name).health;
        check(low < enemy.health && enemy.health < high, enemy.name + ": " + std::to_string(low) + " " +
                                                             std::to_string(enemy.health) + " " + std::to_string(high));
    }
    check(seen.size() == 2, "a regulator and a titan");
    // What the engine reads for Medium is there for the others too, or the reader has the value of the script for it.
    const std::set<std::string> fallback = {"zTitan (Police) Punch Force", "zTitan (Military) Punch Force",
                                            "zBoss3 Phase1 Health", "zPlayer Max Girder Hits"};
    const sz::Dat all = sz::battle_tables(game_dir);
    for (const sz::Difficulty other : {sz::Difficulty::Easy, sz::Difficulty::Hard}) {
        sz::Dat dat = sz::battle_tables(game_dir, other);
        for (const auto& section : all)
            for (const auto& value : section.second)
                check(dat[section.first].count(value.first) || fallback.count(section.first + " " + value.first),
                      std::string(sz::difficulty_name(other)) + " lacks [" + section.first + "] " + value.first);
    }
}

RE_TEST_DATA(battle_cars_drive_and_the_walker_dies_of_a_shot) {
    Mission mission(game_dir, "m01_b");
    sz::Battle& battle = mission.battle;
    const std::vector<sz::Mover> before = battle.movers();
    sz::Player away({0, 0, 5000}, 0);
    for (int i = 0; i < 90; ++i) battle.step(mission.world, away, {});
    size_t cars = 0, moved = 0, walker = before.size();
    for (size_t i = 0; i < battle.movers().size(); ++i) {
        const sz::Mover& mover = battle.movers()[i];
        if (mover.walker) walker = i;
        cars += !mover.walker;
        moved += std::hypot(mover.position.x - before[i].position.x, mover.position.y - before[i].position.y) > 10;
    }
    check(cars == 17 && moved == before.size(), "17 cars and a walker, all under way: " + std::to_string(cars) +
                                                    " cars, " + std::to_string(moved) + " moved");
    check(walker < before.size(), "the walker");
    if (walker >= before.size()) return;

    // The player a few steps beside it, holding the trigger.
    sz::Keys fire;
    fire.fire = true;
    for (int i = 0; i < 90 && battle.movers()[walker].dead < 0; ++i) {
        const sz::Vec3 at = battle.movers()[walker].position;
        sz::Player player = armed({at.x - 50, at.y, at.z}, 0);
        player.look(0, -12);
        battle.step(mission.world, player, fire);
    }
    check(battle.movers()[walker].dead >= 0, "a hit destroys it");
}

RE_TEST_DATA(battle_a_shot_car_blows_up_and_falls_over) {
    Mission mission(game_dir, "m01_b");
    sz::Battle& battle = mission.battle;
    size_t car = battle.movers().size();
    for (size_t i = 0; i < battle.movers().size(); ++i)
        if (!battle.movers()[i].walker) car = i;
    check(car < battle.movers().size() && !battle.movers()[car].wreck().empty(), "a car with a wreck model");
    if (car >= battle.movers().size()) return;
    size_t cars = 0;
    for (const sz::Mover& mover : battle.movers()) cars += !mover.walker;

    sz::Keys fire;
    fire.fire = true;
    std::vector<sz::Noise> heard;
    for (int i = 0; i < 90 && battle.movers()[car].dead < 0; ++i) {
        const sz::Vec3 at = battle.movers()[car].position;
        sz::Player player = armed({at.x - 120, at.y, at.z}, 0);
        player.look(0, -22);
        battle.step(mission.world, player, fire);
        heard.insert(heard.end(), battle.noises().begin(), battle.noises().end());
    }
    check(battle.movers()[car].dead >= 0, "a hit destroys it");
    check(times(heard, "e_explosion_small_0") == 1 && times(heard, "v_car_crash") == 0,
          "one of the five small explosions, as GetRandomExplosionName draws them");
    bool blew = false;
    for (const sz::Blast& blast : battle.blasts()) blew = blew || blast.model == sz::kCarBlast;
    check(blew, "it blows up");
    // Its wreck is the last of the things to draw, and shows one of the three falls.
    sz::Player away({0, 0, 5000}, 0);
    for (int i = 0; i < 200; ++i) battle.step(mission.world, away, {});
    const std::vector<sz::Visual> now = battle.visuals();
    size_t shown = 0;
    for (size_t i = now.size() - cars; i < now.size(); ++i) {
        shown += now[i].shown;
        check(now[i].animation == "endover" || now[i].animation == "nosestub" || now[i].animation == "roll",
              "the wreck falls: " + now[i].animation);
    }
    check(shown == 1, "one wreck stays: " + std::to_string(shown));
}

RE_TEST_DATA(battle_generator_has_a_health_bar) {
    Mission mission(game_dir);
    const sz::Prop* generator = nullptr;
    for (const sz::Prop& prop : mission.battle.props())
        if (prop.meter.on != 0) generator = &prop;
    check(generator != nullptr, "a thing with a health bar");
    if (!generator) return;
    check(generator->meter.on == 5108 && generator->meter.off == 5109 && generator->sends == 3 && generator->full == 50,
          "the first generator as szDestructible.dat and the level describe it");
    sz::Player player({0, 0, 5000}, 0);
    check(!generator->meter.shown, "hidden at first");
    mission.battle.send(2);  // the counter in front of it turns this into 5108
    mission.battle.step(mission.world, player, {});
    mission.battle.step(mission.world, player, {});
    check(generator->meter.shown, "shown once its number came");

    sz::Hud hud(game_dir);
    sz::Image over;
    hud.draw(over, mission.battle.arms(), false);
    const sz::Image before = over;
    hud.draw_events(over, mission.battle);
    check(over.pixels != before.pixels, "the bar is in the picture");
    hud.draw_end(over, "m01_b", true);
    check(over.pixels.size() == 640 * 480 && over.pixels[0] == 0x60000000, "the end screen darkens the picture");

    mission.battle.send(3);
    mission.battle.step(mission.world, player, {});
    mission.battle.step(mission.world, player, {});
    check(!generator->meter.shown, "hidden when the generator is gone");

    // The words of a saved and a loaded game are the installation's own.
    for (const char* key :
         {"SAVE_GAME_MESSAGE", "QUICK_SAVE_GAME_MESSAGE", "QUICK_LOAD_GAME_MESSAGE", "SAVE_GAME_FAILURE_MESSAGE"}) {
        mission.battle.say(key);
        sz::Image words = before;
        hud.draw_events(words, mission.battle);
        check(words.pixels != before.pixels, std::string("on the picture: ") + key);
    }
}

// The bar of the first generator: the label slides in, then the bar fills up within five seconds, and a hit shows.
RE_TEST_DATA(battle_a_meter_fills_up_when_it_appears) {
    Mission mission(game_dir);
    const sz::Prop* generator = nullptr;
    for (const sz::Prop& prop : mission.battle.props())
        if (prop.meter.on == 5108) generator = &prop;
    check(generator != nullptr, "the first generator");
    if (!generator) return;
    const sz::HealthMeter& meter = generator->meter;
    check(std::abs(meter.width - 0.9f) < 1e-4f, "its full bar takes 90 percent of the screen");
    sz::Player player({0, 0, 5000}, 0);
    const auto wait = [&](int steps) {
        for (int i = 0; i < steps; ++i) mission.battle.step(mission.world, player, {});
    };
    sz::Hud hud(game_dir);
    // How long the bar is on the picture, and the colour in its middle row.
    const auto length = [&](uint32_t& color) {
        sz::Image out;
        out.width = 640, out.height = 480;
        out.pixels.assign(640 * 480, 0xFF000000);
        hud.draw_events(out, mission.battle);
        int right = 45;
        while (right < 640 && (out.pixels[31 * 640 + right] & 0xFFFFFF) != 0) ++right;
        color = out.pixels[31 * 640 + 45] & 0xFFFFFF;
        return right - 45;
    };
    const auto red = [](uint32_t color) { return (color >> 16) > 0 && (color & 0xFFFF) == 0; };
    const auto cyan = [](uint32_t color) { return (color >> 16) == 0 && (color & 0xFF) > 0 && (color >> 8) > 0; };
    uint32_t color = 0;
    mission.battle.send(5108);
    wait(1);
    check(meter.shown && meter.share == 0 && meter.top < 0, "the label comes from above, no bar yet");
    wait(20);
    const int early = length(color);
    check(meter.top == sz::HealthMeter::kTop && early > 10 && early < 100 && red(color), "short and red at first");
    wait(5 * 30);
    check(length(color) == 576 && cyan(color), "then all of its health, in cyan");
    check(meter.bright == 0 && meter.hurt == 0, "nothing hit it");

    sz::HealthMeter hit = meter;
    hit.step(generator->full / 2, generator->full, 4);
    check(hit.hurt == sz::HealthMeter::kHurtTicks && hit.bright == sz::HealthMeter::kBrightTicks, "a hit shows");
    check(hit.share < 1 && hit.share > 0.99f, "and the bar runs down");
    for (int i = 0; i < 100; ++i) hit.step(generator->full / 2, generator->full, 4);
    check(hit.share == 0.5f && hit.hurt == 0 && hit.bright == 0, "to what is left");
}

RE_TEST_DATA(battle_won_after_the_last_generator) {
    Mission mission(game_dir, "m01_b");
    int last = 0;
    for (const sz::Prop& prop : mission.battle.props()) last += prop.sends == 9 && prop.meter.on == 5112;
    check(last == 1, "the third generator sends 9");
    sz::Player player({0, 0, 5000}, 0);
    mission.battle.send(9);  // what it sends when it goes: a timer, then the director of the last scene
    int steps = 0;
    while (mission.battle.outcome() == sz::Outcome::Playing && steps < 30 * 120) {
        mission.battle.step(mission.world, player, {});
        ++steps;
    }
    check(mission.battle.outcome() == sz::Outcome::Won, "won");
    check(steps > 30 * 30, "after the last scene: " + std::to_string(steps) + " steps");

    sz::ZipArchive archive(game_dir + "/Data/dat.zip");
    const auto texts = sz::read_dat(archive.read("strings.dat")).at("English");
    const std::vector<std::string> lines = sz::end_text(texts, "m01_b", true);
    check(lines.size() > 4 && lines[0] == "mission 01" && lines[1] == "success" &&
              lines[3].rfind("The Comm Array", 0) == 0,
          "the words of the installation for mission 1");
}

// There is no M10, the original counts on: the dropships of M11 are its tenth mission.
RE_TEST_DATA(battle_end_text_counts_missions_without_a_gap) {
    sz::ZipArchive archive(game_dir + "/Data/dat.zip");
    const auto texts = sz::read_dat(archive.read("strings.dat")).at("English");
    check(sz::end_text(texts, "m09_c", true).at(0) == "mission 09", "no gap before M10");
    check(sz::end_text(texts, "m15_c", true).at(0) == "mission 14", "the last one");
    const std::vector<std::string> lines = sz::end_text(texts, "m11_c", true);
    check(lines.at(0) == "mission 10", "the tenth after the dropships");
    check(lines.at(3).rfind("You have destroyed the dropships", 0) == 0, "with the text of the dropships");
}

RE_TEST_DATA(battle_death_loses_the_mission) {
    Mission mission(game_dir);
    sz::Player player({0, 0, 5000}, 0);
    sz::Keys fire;
    fire.fire = true;
    sz::Arms arms = mission.battle.arms();
    arms.health = 0;
    mission.battle.carry(arms);
    mission.battle.step(mission.world, player, fire);
    check(mission.battle.dead(), "dead at no health");
    for (int i = 0; i < 60; ++i) mission.battle.step(mission.world, player, fire);
    check(mission.battle.outcome() == sz::Outcome::Playing, "fire does nothing for three seconds");
    for (int i = 0; i < 90; ++i) mission.battle.step(mission.world, player, {});
    check(mission.battle.dead() && mission.battle.outcome() == sz::Outcome::Playing, "the death screen waits for fire");
    mission.battle.step(mission.world, player, fire);
    check(mission.battle.outcome() == sz::Outcome::Lost, "lost");
}

// The player walks into triggers of the mission: who waits for their numbers sets out, at once or by a timer.
RE_TEST_DATA(battle_triggers_send_out_enemies) {
    Mission mission(game_dir);
    const auto enemy = [&](const std::string& name) -> const sz::Enemy& { return mission.enemy(name); };
    const auto walk_in = [&](const std::string& trigger, int steps) { mission.walk_in(trigger, steps); };
    const sz::Vec3 guard = enemy("h_piranha_guard01").position, tank = enemy("h_tank_little_01").position;
    check(enemy("h_piranha_guard01").waits != 0 && !enemy("h_piranha_guard01").coming, "the guard waits");

    walk_in("h_trigger_60014", 30);
    const sz::Enemy& out = enemy("h_piranha_guard01");
    check(out.awake && std::hypot(out.position.x - guard.x, out.position.y - guard.y) > 20, "the guard set out");
    check(enemy("h_tank_little_01").position.x == tank.x && enemy("h_tank_little_01").waits != 0, "the tank waits");

    walk_in("h_trigger_60000", 60);  // by way of a timer
    const sz::Enemy& rolling = enemy("h_tank_little_01");
    check(rolling.awake && std::hypot(rolling.position.x - tank.x, rolling.position.y - tank.y) > 20,
          "the tank set out");
}

// An APC drives its path to deploy_troops: the doors open and five commandos stand around it.
RE_TEST_DATA(battle_apc_deploys_troops) {
    Mission mission(game_dir);
    sz::Battle& battle = mission.battle;
    const sz::Instance* start = mission.scene.find("player_start_1");
    check(start != nullptr, "start of the player");
    if (!start) return;
    sz::Player player(start->matrix);  // far from the APC: it does not see the player
    const std::string name = "h_apc_little_03";
    battle.send(mission.enemy(name).waits);
    const auto out = [&] {
        std::vector<const sz::Enemy*> there;
        for (const sz::Enemy& enemy : battle.enemies())
            if (enemy.script == "zcommando" && enemy.there()) there.push_back(&enemy);
        return there;
    };
    const size_t before = battle.alive();
    check(out().empty(), "nobody is out before");
    int step = 0;
    for (; step < 30 * 120 && out().empty(); ++step) battle.step(mission.world, player, {});
    const sz::Enemy& apc = mission.enemy(name);
    check(out().size() == 5, "five commandos after " + std::to_string(step) + " steps");
    check(battle.alive() == before + 5, "they count as enemies now");
    for (const sz::Enemy* commando : out())
        check(std::hypot(commando->position.x - apc.position.x, commando->position.y - apc.position.y) < 60,
              commando->name + " stands at the APC");
    const size_t index = static_cast<size_t>(&apc - battle.enemies().data());
    check(battle.visuals()[index].animation == "open", "the doors are open");
    for (int i = 0; i < 30 * 8; ++i) battle.step(mission.world, player, {});
    check(battle.visuals()[index].animation != "open" && battle.visuals()[index].animation != "close",
          "and shut again: " + battle.visuals()[index].animation);
}

// The door of the first section stands in the way until a trigger sends its number.
RE_TEST_DATA(battle_door_opens_on_its_trigger) {
    Mission mission(game_dir);
    check(mission.battle.doors().size() == 1, "one door");
    const sz::Instance* door = mission.scene.find("door_01");
    check(door != nullptr && !mission.battle.doors().empty(), "door_01");
    if (!door || mission.battle.doors().empty()) return;
    const sz::Vec3 at = {door->matrix.m[12], door->matrix.m[13], door->matrix.m[14]};
    // Straight through the middle of the opening between the frames, which is beside the middle of the panel.
    const auto walk = [&] {
        sz::Player player({at.x + 16, at.y - 60, at.z - 60}, 90);
        sz::Keys keys;
        keys.forward = true;
        for (int i = 0; i < 90; ++i) player.step(mission.world, keys);
        std::printf("  walked to %.0f %.0f %.0f\n", player.position().x, player.position().y, player.position().z);
        return player.position().y;
    };
    check(walk() < at.y, "the shut door is in the way");
    mission.walk_in("trigger_door_chunk", 40);
    check(!mission.battle.doors()[0].door.blocks(), "it stands open");
    check(walk() > at.y + 20, "and lets the player through");
}

namespace {

// A model that plays `tracks`, and an object with these words.
sz::Model playing(std::map<std::string, sz::Track> tracks) {
    sz::Model out;
    for (auto& track : tracks) out.tracks.emplace(track.first, std::move(track.second));
    return out;
}

sz::Track track(float length, std::vector<sz::Event> events) {
    sz::Track out;
    out.length = length;
    out.events = std::move(events);
    return out;
}

sz::Instance with_words(std::vector<uint32_t> words, const std::string& animation = {}) {
    sz::Instance out;
    out.properties.assign(48, 0);
    std::memcpy(out.properties.data(), words.data(), words.size() * 4);
    std::memcpy(&out.properties[12], animation.data(), animation.size());
    return out;
}

// What it sends in that many steps, as "step:number", steps counted from 1.
template <class Script>
std::string sent_in(Script& script, int steps) {
    std::string out;
    for (int step = 1; step <= steps; ++step) {
        std::vector<uint32_t> sent;
        script.step(4, sent);
        for (const uint32_t number : sent)
            out += (out.empty() ? "" : " ") + std::to_string(step) + ":" + std::to_string(number);
    }
    return out;
}

void check_sent(const std::string& got, const std::string& expected, const std::string& what) {
    check(got == expected, what + ": " + got + " instead of " + expected);
}

}  // namespace

RE_TEST(battle_door_sends_the_numbers_of_its_animations) {
    // An event at 0 never comes, one at the very end does.
    const sz::Model model = playing({{"door_open", track(20, {{0, "trigger_1"}, {6, "trigger_2"}, {20, "trigger_3"}})},
                                     {"door_close", track(20, {{10, "trigger_4"}, {11, "door_halt"}})}});
    sz::ZDoor door(with_words({0, 7}), &model);
    std::set<uint32_t> can;
    door.can_send(can);
    check(can == std::set<uint32_t>({2, 3, 4}), "what it can send");
    check_sent(sent_in(door, 10), "", "shut and still");
    door.receive(7);
    check_sent(sent_in(door, 10), "2:2 5:3", "opening, once");
    door.receive(7);
    check_sent(sent_in(door, 3), "3:4", "closing");
    door.receive(7);  // turns round 12 of 20 ticks into closing, so 8 into opening: past the first event
    check_sent(sent_in(door, 10), "3:3", "opening again from there");
    door.receive(sz::kPlayerDied);
    door.receive(7);
    check_sent(sent_in(door, 10), "", "silent after the player's death");
    check(door.blocks() && !door.moving(), "but it shut");
}

// "door_halt" jams a door that opens, until its number comes again; one that closes takes no notice.
RE_TEST(battle_door_jams_at_its_halt) {
    const sz::Model model = playing({{"door_open", track(20, {{6, "trigger_2"}, {8, "door_halt"}, {16, "trigger_3"}})},
                                     {"door_close", track(20, {{10, "door_halt"}})}});
    sz::ZDoor door(with_words({0, 7}), &model);
    door.receive(7);
    check_sent(sent_in(door, 30), "2:2", "it stops on the way");
    check(door.stuck() && door.blocks() && !door.moving(), "stuck, and still in the way");
    const float stood = door.time();
    door.receive(7);
    check(door.moving() && door.time() == stood, "its number sends it on from there");
    check_sent(sent_in(door, 10), "2:3", "to the end");
    check(!door.blocks() && !door.stuck(), "it stands open");
    door.receive(7);
    sent_in(door, 10);
    check(door.blocks() && !door.moving() && !door.stuck(), "and shuts without a halt");
}

RE_TEST(battle_animation_player_sends_halts_and_loops) {
    const sz::Model model =
        playing({{"lift", track(41, {{5, "trigger_1"}, {16, "anim_halt"}, {17, "trigger_2"}, {30, "trigger_3"}})}});
    const auto player = [&](uint32_t mode) { return sz::ZAnimPlayer(with_words({7, mode, 0}, "Lift"), model); };
    sz::ZAnimPlayer once = player(1);
    std::set<uint32_t> can;
    once.can_send(can);
    check(can == std::set<uint32_t>({1, 2, 3}), "what it can send");
    check_sent(sent_in(once, 20), "", "waits");
    once.receive(7);
    check_sent(sent_in(once, 1), "", "sets out");
    once.receive(7);  // not heard while it plays
    check_sent(sent_in(once, 20), "1:1", "stands at the halt");
    once.receive(7);
    check_sent(sent_in(once, 20), "1:2 4:3", "goes on from there");
    once.receive(7);
    check_sent(sent_in(once, 20), "", "only once");

    sz::ZAnimPlayer loop = player(2);
    loop.receive(7);
    sent_in(loop, 20);
    loop.receive(7);
    check_sent(sent_in(loop, 20), "1:2 4:3 7:1", "over the end and up to the halt again");

    sz::ZAnimPlayer mute = player(0);
    mute.receive(sz::kPlayerFell);
    mute.receive(7);
    check_sent(sent_in(mute, 20), "", "silent after the player's death");
}

// The numbers go round in the level: a door starts a line of the radio, a lift opens the door at its top.
RE_TEST_DATA(battle_doors_and_lifts_send_in_their_levels) {
    const auto times = [&](const std::string& level, uint32_t start, uint32_t number, int steps) {
        Mission mission(game_dir, level);
        sz::Player player({0, 0, 5000}, 0);
        mission.battle.send(start);
        for (int i = 0; i < steps; ++i) mission.battle.step(mission.world, player, {});
        const std::vector<uint32_t>& numbers = mission.battle.numbers();  // all since the start
        return std::count(numbers.begin(), numbers.end(), number);
    };
    check(times("M04_B", 63, 2991, 90) == 1, "h_door_jaw_05 of m04_b sends 2991 once");
    check(times("m02_b", 4499, 555, 90) == 1, "h_finallift_01 of m02_b sends 555 once");
    check(times("m11_a", 4500, 5150, 300) == 1, "h_elevator_01 of m11_a sends 5150 once");
}

// Puts the player where the camera can be aimed at this prop.
bool stand_before(Mission& mission, const sz::Prop& prop, sz::Player& player) {
    const sz::Vec3 middle = prop.middle();
    for (int way = 0; way < 64; ++way) {
        const float yaw = static_cast<float>(way % 16) * 22.5f, radians = yaw * 3.14159265f / 180;
        const float away = 120.0f + 40.0f * static_cast<float>(way - way % 16) / 16;
        sz::Vec3 from = {middle.x - std::cos(radians) * away, middle.y - std::sin(radians) * away, 0};
        if (!mission.world.floor(from.x, from.y, middle.z, 4, from.z)) continue;
        player = sz::Player(from, yaw);
        player.step(mission.world, {});
        for (int i = 0; i < 4; ++i) {
            const sz::Camera camera = sz::player_camera(mission.world, player, player.position());
            const float pitch = std::atan2(middle.z - camera.position.z,
                                           std::hypot(middle.x - camera.position.x, middle.y - camera.position.y));
            player.look(0, pitch * 180 / 3.14159265f - player.pitch());
        }
        if (prop.holds(mission.battle.aim(mission.world, player).point, 3)) return true;
    }
    return false;
}

// The same for an enemy: a spot on the level's floor with the camera on it.
bool stand_before_enemy(Mission& mission, size_t index, sz::Player& player) {
    const sz::Vec3 middle = mission.battle.enemies()[index].middle();
    for (int way = 0; way < 64; ++way) {
        const float yaw = static_cast<float>(way % 16) * 22.5f, radians = yaw * 3.14159265f / 180;
        const float away = 120.0f + 40.0f * static_cast<float>(way - way % 16) / 16;
        sz::Vec3 from = {middle.x - std::cos(radians) * away, middle.y - std::sin(radians) * away, 0};
        if (!mission.world.floor(from.x, from.y, middle.z, 4, from.z)) continue;
        player = sz::Player(from, yaw);
        player.step(mission.world, {});
        for (int i = 0; i < 4; ++i) {
            const sz::Camera camera = sz::player_camera(mission.world, player, player.position());
            const float pitch = std::atan2(middle.z - camera.position.z,
                                           std::hypot(middle.x - camera.position.x, middle.y - camera.position.y));
            player.look(0, pitch * 180 / 3.14159265f - player.pitch());
        }
        if (mission.battle.aim(mission.world, player).enemy == static_cast<int>(index) &&
            mission.world.ray({from.x, from.y, from.z + 45}, middle) >= 1)
            return true;
    }
    return false;
}

struct Reached {
    size_t enemies = 0, spared = 0, things = 0;
};

// Since enemies and things were as given, this one has blown up: who stands within its radius lost its damage once,
// everyone else nothing.
Reached check_blast(const sz::Battle& battle, const sz::Prop& from, const std::vector<sz::Enemy>& enemies,
                    const std::vector<sz::Prop>& props, const std::string& where) {
    Reached reached;
    const sz::Vec3 at = from.at;
    for (size_t i = 0; i < enemies.size(); ++i) {
        if (!enemies[i].there()) continue;
        const sz::Vec3 middle = enemies[i].middle();
        const float gap = std::hypot(middle.x - at.x, middle.y - at.y, middle.z - at.z) - enemies[i].radius;
        const float lost = enemies[i].health - battle.enemies()[i].health;
        if (std::fabs(gap - from.blast_radius) < 5) continue;  // it may have crossed the line in this step
        const bool within = gap < from.blast_radius;
        ++(within ? reached.enemies : reached.spared);
        if (lost != (within ? from.blast_damage : 0))
            check(false, where + enemies[i].name + " loses " + std::to_string(lost));
    }
    for (size_t i = 0; i < props.size(); ++i) {
        if (props[i].moving == from.moving) continue;
        const float lost = props[i].health - battle.props()[i].health;
        const bool within = !props[i].gone && props[i].shootable && props[i].distance(at) < from.blast_radius;
        reached.things += within;
        if (lost != (within ? from.blast_damage : 0)) check(false, where + "a thing loses " + std::to_string(lost));
    }
    return reached;
}

// A shot generator blows up 165 ticks later, at the event radius_damage of its wreck: who stands within its radius
// loses health, who stands outside does not.
void check_generator_blast(const std::string& game_dir, const std::string& level, float away, bool inside) {
    Mission mission(game_dir, level);
    sz::Battle& battle = mission.battle;
    const sz::Prop* generator = nullptr;
    size_t blasts = 0;
    for (const sz::Prop& prop : battle.props()) {
        blasts += prop.blast_step > 0;
        if (prop.blast_step > 0 && !generator) generator = &prop;
    }
    check(blasts == (level == "m01_a" ? 1u : 2u), level + ": only the generators blow up, " + std::to_string(blasts));
    if (!generator) return;
    check(generator->blast_step == 42 && generator->blast_damage == 50, "after 165 ticks, with 50");
    sz::Player player({0, 0, 0}, 0);
    check(stand_before(mission, *generator, player), "a spot to shoot at the generator");
    mission.skip_opening(player);
    sz::Keys fire;
    fire.fire = fire.rockets = true;
    const sz::Arms full = battle.arms();
    for (int i = 0; i < 30 * 20 && !generator->gone; ++i) {
        battle.carry(full);
        battle.step(mission.world, player, fire);
    }
    check(generator->gone, "shot to pieces");
    const sz::Vec3 at = generator->at;
    sz::Player away_from_it({at.x, at.y, at.z + 5000}, 0);
    while (generator->gone && generator->fallen < generator->blast_step - 1)
        battle.step(mission.world, away_from_it, {});

    const std::vector<sz::Enemy> enemies = battle.enemies();
    const std::vector<sz::Prop> props = battle.props();
    battle.carry(full);
    sz::Player beside({at.x + away, at.y, at.z - 35}, 0);
    battle.step(mission.world, beside, {});
    const std::string where = level + ", " + std::to_string(away) + " away: ";
    check(battle.arms().health == full.health - (inside ? 50 : 0),
          where + "health " + std::to_string(battle.arms().health));
    const Reached reached = check_blast(battle, *generator, enemies, props, where);
    check(reached.enemies > 0 && reached.spared > 0,
          where + std::to_string(reached.enemies) + " enemies hit, " + std::to_string(reached.spared) + " spared");
    check((reached.things > 0) == (level == "m01_b"),
          where + std::to_string(reached.things) + " things hit, a carcass in m01_b");
    const float left = battle.arms().health;
    battle.step(mission.world, beside, {});
    check(battle.arms().health == left, where + "only once");
}

RE_TEST_DATA(battle_generator_hurts_what_stands_around_it) {
    check_generator_blast(game_dir, "m01_a", 200, true);
    check_generator_blast(game_dir, "m01_a", 275, false);
    check_generator_blast(game_dir, "m01_b", 150, true);
}

// A building blows up as it falls and hurts what its explosion reaches. Brought down by its number, so that no shot
// takes anything besides.
void check_building_blast(const std::string& game_dir, const std::string& level, uint32_t number, float away,
                          bool inside, size_t things) {
    Mission mission(game_dir, level);
    sz::Battle& battle = mission.battle;
    const sz::Prop* building = nullptr;
    for (const sz::Prop& prop : battle.props())
        if (prop.building && prop.falls_to == number) building = &prop;
    check(building != nullptr, level + ": a building that falls to its number");
    if (!building) return;
    const sz::Vec3 at = building->at;
    sz::Player beside({at.x + away, at.y, at.z - 35}, 0);
    mission.skip_opening(beside);
    beside.put({at.x + away, at.y, at.z - 35}, 0);  // m02_b's opening takes the mech up its lift
    const sz::Arms full = battle.arms();
    std::vector<sz::Enemy> enemies;
    std::vector<sz::Prop> props;
    battle.send(number);
    for (int i = 0; i < 10 && !building->gone; ++i) {
        enemies = battle.enemies();
        props = battle.props();
        battle.carry(full);
        battle.step(mission.world, beside, {});
    }
    const std::string where = level + ", " + std::to_string(static_cast<int>(away)) + " away: ";
    check(building->gone, where + "it falls");
    const float lost = full.health - battle.arms().health;
    check(lost == (inside ? building->blast_damage : 0), where + "the player loses " + std::to_string(lost));
    const Reached reached = check_blast(battle, *building, enemies, props, where);
    check(reached.spared > 0 && reached.things == things && (reached.enemies > 0) == (level == "m02_b"),
          where + std::to_string(reached.enemies) + " enemies and " + std::to_string(reached.things) + " things hit, " +
              std::to_string(reached.spared) + " enemies spared");
}

RE_TEST_DATA(battle_falling_building_hurts_what_stands_around_it) {
    check_building_blast(game_dir, "m02_b", 104, 100, true, 0);
    check_building_blast(game_dir, "m02_b", 104, 175, false, 0);
    check_building_blast(game_dir, "m08_a", 6000, 90, false, 2);
}

// Without game data: explosions leave alone what szDestructible.dat says so of (the train of a later mission).
RE_TEST(battle_a_destructible_may_refuse_splash) {
    const sz::Dat dat = {{"Train_array", {{"Accept Splatter Damage", "0"}}},
                         {"Power_Generator_1", {{"Accept Splatter Damage", "1"}}}};
    const auto takes = [&](const std::string& name) {
        sz::Instance instance;
        instance.properties.assign(236, 0);
        instance.properties.insert(instance.properties.end(), name.begin(), name.end());
        instance.properties.push_back(0);
        return sz::takes_splash(instance, dat);
    };
    check(!takes("Train_array") && takes("Power_Generator_1") && takes(""), "only the train refuses");
}

// A fallen building explodes, and about every other one throws out the girder it held.
RE_TEST_DATA(battle_fallen_building_throws_out_its_girder) {
    Mission mission(game_dir);
    sz::Battle& battle = mission.battle;
    const sz::Arms full = battle.arms();
    int fallen = 0, thrown = 0;
    sz::Keys keys;
    keys.rockets = keys.fire = true;
    for (const sz::Prop& prop : battle.props()) {
        sz::Player player({0, 0, 0}, 0);
        if (!prop.building || thrown || !stand_before(mission, prop, player)) continue;
        battle.carry(full);
        std::vector<sz::Noise> heard;
        const auto step = [&](const sz::Keys& held) {
            battle.step(mission.world, player, held);
            heard.insert(heard.end(), battle.noises().begin(), battle.noises().end());
        };
        for (int i = 0; i < 30 * 20 && !prop.gone; ++i) step(keys);
        if (!prop.gone) continue;
        ++fallen;
        for (int i = 0; i < 60; ++i) step({});
        const size_t blasts = sz::explosion_times(prop.explosion, [&](const std::string& name) {
                                  return mission.scene.model(name);
                              }).size();
        // zBuilding plays its sound, and every explosion of the blast once more; the rockets have their own.
        const sz::Vec3 middle = prop.middle();
        const auto own = std::count_if(heard.begin(), heard.end(), [&](const sz::Noise& noise) {
            return noise.name == prop.sound && noise.at.x == middle.x && noise.at.y == middle.y &&
                   noise.at.z == middle.z;
        });
        if (fallen == 1)
            check(blasts == 5 && own == static_cast<int>(blasts) + 1,
                  std::to_string(own) + " x " + prop.sound + " for " + std::to_string(blasts) + " explosions");
        bool exploded = false;
        for (const sz::Blast& blast : battle.blasts()) exploded |= blast.model == prop.explosion;
        check(exploded, "it goes up in " + prop.explosion);
        const sz::Pickup& girder = battle.pickups()[static_cast<size_t>(prop.girder)];
        if (girder.taken) continue;
        ++thrown;
        const float top = girder.position.z;
        for (int i = 0; i < 60; ++i) battle.step(mission.world, player, {});
        float floor = 0;
        check(mission.world.floor(girder.position.x, girder.position.y, girder.position.z, 4, floor) &&
                  girder.position.z <= top && girder.position.z - floor < 1,
              girder.model + " lies on the ground");
        check(!battle.wanted(girder) && !girder.taken, "and stays there");
    }
    check(thrown == 1, "a building threw out its girder, the " + std::to_string(fallen) + ". that fell");
}

bool shows(const std::vector<sz::Blast>& blasts, const std::string& model) {
    return std::any_of(blasts.begin(), blasts.end(), [&](const sz::Blast& blast) { return blast.model == model; });
}

// A player on a floor of its own this far west of the target and below it, the camera on the target.
sz::Player sights_on(const sz::World& world, const sz::Vec3& target, float away, float below) {
    sz::Player player = armed({target.x - away, target.y, target.z - below}, 0);
    for (int i = 0; i < 4; ++i) {
        const sz::Camera camera = sz::player_camera(world, player, player.position());
        const float pitch = std::atan2(target.z - camera.position.z,
                                       std::hypot(target.x - camera.position.x, target.y - camera.position.y));
        player.look(0, pitch * 180 / 3.14159265f - player.pitch());
    }
    return player;
}

// Shots into the street: the muzzle flashes, the hit shows its effect and the wall keeps a mark.
RE_TEST_DATA(battle_hits_show_their_effects) {
    for (const bool rockets : {false, true}) {
        Mission mission(game_dir);
        sz::Battle& battle = mission.battle;
        sz::Player player = at_start(mission);
        mission.skip_opening(player);
        player.look(0, -20 - player.pitch());
        sz::Keys keys;
        keys.fire = !rockets;
        keys.rockets = rockets;
        bool flashed = false, hit = false;
        const std::string burst = rockets ? sz::kRocketBlast : "w_avenger_hitfx";
        const std::string mark = rockets ? "w_shrieker_patch" : "w_avenger_patch";
        for (int i = 0; i < 60; ++i) {
            player.step(mission.world, {});
            battle.step(mission.world, player, keys);
            flashed |= battle.muzzle() >= 0;
            hit |= shows(battle.blasts(), burst);
        }
        check(hit, "a hit sets off " + burst);
        check(shows(battle.marks(), mark), "and leaves " + mark);
        check(flashed != rockets, "only the gun in hand has a muzzle flash");
        check(battle.marks().size() <= 64, "marks do not pile up");
    }
}

// Behind a rocket of either launcher lies smoke, piece by piece from where it started.
RE_TEST_DATA(battle_rockets_leave_their_trail) {
    for (const bool stone_dog : {false, true}) {
        Mission mission(game_dir, stone_dog ? "m01_b" : "m01_a");  // the values of a gun come with its level
        sz::Battle& battle = mission.battle;
        sz::Player player = at_start(mission);
        mission.skip_opening(player);
        sz::Arms arms = battle.arms();
        arms.stone_dog = stone_dog;
        battle.carry(arms);
        sz::Keys keys;
        keys.rockets = true;
        size_t most = 0;
        const std::string smoke = stone_dog ? "w_rockettrail_large" : "w_rockettrail_medium";
        for (int i = 0; i < 40; ++i) {
            player.step(mission.world, {});
            battle.step(mission.world, player, i == 0 ? keys : sz::Keys{});
            const auto& streaks = battle.streaks();
            most = std::max<size_t>(most, std::count_if(streaks.begin(), streaks.end(),
                                                        [&](const sz::Streak& s) { return s.model == smoke; }));
        }
        check(most >= 2, smoke + ": " + std::to_string(most) + " pieces");
    }
}

// A shot into the water of the first mission sets off the splash its gun names, a rocket the explosion of its script,
// and leaves no mark.
RE_TEST_DATA(battle_water_splashes) {
    const struct {
        const char* gun;
        bool rocket;
        const char *splash, *wall;
    } kGuns[] = {{"w_avenger_gun", false, "w_avenger_water_hitfx", "w_avenger_hitfx"},
                 {"w_ironroar_gun", false, "w_ironroar_water_hitfx", "w_ironroar_hitfx"},
                 {"w_plasma200_gun", false, "w_plasma200_water_hitfx", "w_plasma200_hit"},
                 {"w_shrieker_gun", true, "e_explosion_water", sz::kRocketBlast},
                 {"w_stonedog_gun", true, "e_explosion_water", sz::kRocketBlast}};
    for (const auto& gun : kGuns) {
        const bool second = gun.gun == std::string("w_stonedog_gun");  // its values come with its level
        Mission mission(game_dir, second ? "m01_b" : "m01_a");
        const float level = second ? 402.0f : 240.0f;  // of the shallow water it stands in
        sz::Battle& battle = mission.battle;
        sz::Player player(second ? sz::Vec3{645, 2200, 397} : sz::Vec3{633, -3, 236}, second ? 90.0f : 0.0f);
        mission.skip_opening(player);
        player.look(0, -40 - player.pitch());
        sz::Arms arms = battle.arms();
        arms.iron_roar = gun.gun == std::string("w_ironroar_gun");
        arms.plasma = arms.energy_in_hand = gun.gun == std::string("w_plasma200_gun");
        arms.stone_dog = second;
        for (int& ammo : arms.ammo) ammo = 100;
        battle.carry(arms);
        const std::string held = gun.rocket ? battle.arms().launcher() : battle.arms().gun();
        check(held == gun.gun, "in use: " + held);
        sz::Keys keys;
        keys.fire = !gun.rocket;
        keys.rockets = gun.rocket;
        bool splashed = false, burst = false, flat = true;
        for (int i = 0; i < 40; ++i) {
            player.step(mission.world, {});
            battle.step(mission.world, player, keys);
            burst |= shows(battle.blasts(), gun.wall);
            for (const sz::Blast& blast : battle.blasts()) {
                if (blast.model != gun.splash) continue;
                splashed = true;
                flat = flat && std::fabs(blast.at.z - level - 1) < 0.5f && blast.normal.z > 0.99f;
            }
        }
        check(splashed && flat, std::string(gun.gun) + " sets off " + gun.splash + " on the water");
        check(!burst && battle.marks().empty(), std::string(gun.gun) + " does not reach the ground");
    }
}

// A destroyed tank and a destroyed generator go up in the explosions their scripts name.
RE_TEST_DATA(battle_destroyed_things_explode) {
    Mission mission(game_dir);
    sz::Battle& battle = mission.battle;
    const sz::Arms full = battle.arms();
    sz::Keys keys;
    keys.fire = keys.rockets = true;
    size_t tank = battle.enemies().size();
    for (size_t i = 0; i < battle.enemies().size(); ++i)
        if (battle.enemies()[i].script == "ztank") tank = i;
    check(tank < battle.enemies().size(), "a tank");
    if (tank >= battle.enemies().size()) return;
    sz::Player gunner({0, 0, 0}, 0);
    check(stand_before_enemy(mission, tank, gunner), "a spot to shoot at " + battle.enemies()[tank].name);
    for (int i = 0; i < 30 * 60 && battle.enemies()[tank].dead < 0; ++i) {
        if (i % 30 == 0) battle.carry(full);
        gunner.step(mission.world, {});
        battle.step(mission.world, gunner, keys);
    }
    check(battle.enemies()[tank].dead >= 0, "the tank is destroyed");
    check(shows(battle.blasts(), "e_explosion_corew"), "and explodes");

    bool found = false;
    for (const sz::Prop& prop : battle.props()) {
        if (found || prop.meter.on == 0) continue;
        found = true;
        check(prop.explosion == "e_explosion_default" && prop.sound == "e_explosion_generator",
              "the generator as the level describes it: " + prop.explosion + ", " + prop.sound);
        sz::Player player({0, 0, 0}, 0);
        check(stand_before(mission, prop, player), "a spot to shoot at it");
        for (int i = 0; i < 30 * 60 && !prop.gone; ++i) {
            if (i % 30 == 0) battle.carry(full);
            battle.step(mission.world, player, keys);
        }
        check(prop.gone && shows(battle.blasts(), "e_explosion_default"), "it explodes");
    }
    check(found, "a generator");
}

// A gunship that is hit again while it tumbles blows up in the air.
RE_TEST_DATA(battle_second_hit_blows_up_a_hyena) {
    Mission mission(game_dir);
    sz::Battle& battle = mission.battle;
    const sz::Arms full = battle.arms();
    sz::Player away({0, 0, 5000}, 0);
    mission.skip_opening(away);
    battle.send(3);  // the first generator's number: three of them set out
    for (int i = 0; i < 60; ++i) battle.step(mission.world, away, {});
    size_t hyena = battle.enemies().size();
    for (size_t i = 0; i < battle.enemies().size(); ++i)
        if (battle.enemies()[i].script == "zhyena" && battle.enemies()[i].there()) hyena = i;
    check(hyena < battle.enemies().size(), "a hyena in the air");
    if (hyena >= battle.enemies().size()) return;
    const sz::Enemy& ship = battle.enemies()[hyena];
    sz::Keys keys;
    keys.fire = true;
    int down = -1, up = -1;  // the steps it was hit and blew up
    for (int i = 0; i < 30 * 30 && up < 0; ++i) {
        if (i % 30 == 0) battle.carry(full);
        sz::Player player = sights_on(mission.world, ship.middle(), 100, 40);
        battle.step(mission.world, player, keys);
        if (down < 0 && ship.dead >= 0) down = i;
        if (ship.away) up = i;
    }
    check(down >= 0 && up > down, "hit, then blown up: " + std::to_string(down) + " and " + std::to_string(up));
    check(up - down < 60, "by the second shot, long before the longest fall: " + std::to_string(up - down) + " steps");
}

// Every hit effect, mark and explosion the battle can set off has a template that shows something.
RE_TEST_DATA(zexplosion_every_effect_draws) {
    sz::Scene scene(game_dir, "m01_a", "", sz::battle_moves);
    const sz::ZExplosion explosions(game_dir);
    const sz::ZExplosion::Find find = [&](const std::string& name) { return scene.model(name); };
    sz::Camera camera;
    camera.forward = {1, 0, 0};
    camera.right = {0, -1, 0};
    camera.up = {0, 0, 1};
    for (const std::string& name : sz::Battle::effect_models()) {
        sz::Blast blast{name, {}, -1000, 1, 0, {0, 0, 1}};
        std::vector<sz::Puff> puffs;
        for (; blast.steps <= sz::ZExplosion::kSteps && puffs.empty(); ++blast.steps)
            explosions.puffs(blast, camera, find, puffs);
        check(!puffs.empty(), name + " shows something");
        const std::vector<const sz::Model*> parts = explosions.parts(name, find);
        for (const sz::Puff& puff : puffs)
            check(std::find(parts.begin(), parts.end(), puff.model) != parts.end(), name + " loads what it shows");
    }
}

// The ring of a splash lies on the water whatever the camera sees, and grows from small: its first picture is not the
// part at rest, which is full size.
RE_TEST_DATA(zexplosion_water_ring_lies_and_grows) {
    sz::Scene scene(game_dir, "m01_a", "", sz::battle_moves);
    const sz::ZExplosion explosions(game_dir);
    const sz::ZExplosion::Find find = [&](const std::string& name) { return scene.model(name); };
    sz::Camera camera;
    camera.forward = {1, 0, 0};
    camera.right = {0, -1, 0};
    camera.up = {0, 0, 1};
    const auto wide = [&](int steps) {
        std::vector<sz::Puff> puffs;
        explosions.puffs({"w_avenger_water_hitfx", {}, -1, 1, steps, {0, 0, 1}}, camera, find, puffs);
        for (const sz::Puff& puff : puffs) {
            if (puff.model->name != "av_spread") continue;
            float low = 1e9f, high = -1e9f, thick = 0;
            for (const sz::Vec3& vertex : puff.model->vertices) {
                const sz::Vec3 at = sz::transform(vertex, puff.place);
                low = std::min(low, at.x);
                high = std::max(high, at.x);
                thick = std::max(thick, std::fabs(at.z));
            }
            check(thick < 2, "flat on the water at step " + std::to_string(steps));
            return high - low;
        }
        return -1.0f;
    };
    const float first = wide(0), later = wide(15);
    check(first > 0 && first < 3 && later > 15, std::to_string(first) + " wide, then " + std::to_string(later));
}

// An explosion has something to show from its start, and nothing is left when the battle forgets it.
RE_TEST_DATA(zexplosion_shows_and_ends) {
    sz::Scene scene(game_dir, "m01_a", "", sz::battle_moves);
    const sz::ZExplosion explosions(game_dir);
    const sz::ZExplosion::Find find = [&](const std::string& name) { return scene.model(name); };
    sz::Camera camera;
    camera.forward = {1, 0, 0};
    camera.right = {0, -1, 0};
    camera.up = {0, 0, 1};
    for (const char* name : {"e_explosion_zbuilding", "e_explosion_default", "e_explosion_aircar", sz::kRocketBlast}) {
        sz::Blast blast{name, {}, -1000, 1, 0};
        std::vector<sz::Puff> puffs;
        size_t most = 0;
        for (blast.steps = 0; blast.steps <= sz::ZExplosion::kSteps; blast.steps += 5) {
            puffs.clear();
            explosions.puffs(blast, camera, find, puffs);
            most = std::max(most, puffs.size());
        }
        check(most > (std::string(name) == "e_explosion_default" ? 2u : 10u),
              std::string(name) + " shows " + std::to_string(most) + " things");
        check(puffs.empty(), std::string(name) + " is over after " + std::to_string(sz::ZExplosion::kSteps) + " steps");
        check(!explosions.parts(name, find).empty(), std::string(name) + " knows its models");
    }
}

// Rockets bring down a house; then what it held can be taken.
RE_TEST_DATA(battle_building_breaks) {
    Mission mission(game_dir);
    sz::Battle& battle = mission.battle;
    const sz::Prop* house = nullptr;
    const sz::Pickup* inside = nullptr;
    for (const sz::Prop& prop : battle.props())
        for (const sz::Pickup& pickup : battle.pickups())
            if (!house && prop.building && pickup.model == "p_ammo_missile" && prop.holds(pickup.position, 1))
                house = &prop, inside = &pickup;
    check(house != nullptr, "a building with rockets in it");
    if (!house) return;
    const std::string name = mission.scene.moving()[house->moving].object;
    sz::Player player({0, 0, 0}, 0);
    const bool found = stand_before(mission, *house, player);
    check(found, "a spot to shoot at " + name);
    check(!battle.wanted(*inside), "shut inside");
    mission.skip_opening(player);
    sz::Keys keys;
    keys.rockets = true;
    const size_t changes = battle.changes();
    bool burst = false;
    for (int i = 0; i < 30 * 20 && !house->gone; ++i) {
        battle.step(mission.world, player, keys);
        for (const sz::Blast& blast : battle.blasts()) burst |= blast.model == sz::kRocketBlast;
    }
    check(burst, "a rocket bursts into " + std::string(sz::kRocketBlast));
    check(house->gone && battle.changes() > changes, name + " fell");
    check(battle.wanted(*inside), "what it held can be taken");
}

// zBlackWidow walks her path up the walls: its turn keys tip her (FollowPath, 0x42c060). Shot up there she comes
// apart at once, and what she carries falls to the floor (zBlackWidow.dll 0x100033b0).
RE_TEST_DATA(battle_widow_walks_on_walls_and_gives_up_her_item) {
    size_t walls = 0, dropped = 0;
    for (const char* level : {"m04_a", "m04_b", "m05_a", "m05_b"}) {
        Mission mission(game_dir, level);
        sz::Battle& battle = mission.battle;
        sz::Player away({0, 0, 9000}, 0);
        mission.skip_opening(away);
        for (const sz::Instance& instance : mission.moving) {
            if (instance.script != "zblackwidow") continue;
            const sz::Enemy& widow = mission.enemy(instance.object);
            const size_t index = static_cast<size_t>(&widow - battle.enemies().data());
            battle.send(sz::word(instance, 8));
            bool tipped = false;
            for (int i = 0; i < 900 && !tipped && (i < 30 || widow.coming); ++i) {
                battle.step(mission.world, away, {});
                tipped = widow.up().z < 0.5f;
            }
            if (!widow.there()) continue;
            if (!tipped) continue;
            ++walls;
            check(battle.visuals()[index].place.has_value(), instance.object + " is drawn as she stands on the wall");
            const size_t held = static_cast<size_t>(std::count_if(battle.pickups().begin(), battle.pickups().end(),
                                                                  [](const sz::Pickup& p) { return p.held; }));
            for (int i = 0; i < 2000 && widow.dead < 0; ++i) shoot_at(mission, widow.middle());
            if (widow.dead < 0) continue;
            check(widow.away == (widow.up().z < 0.5f || widow.health < -5),
                  instance.object + " comes apart on a wall only");
            dropped += held - static_cast<size_t>(std::count_if(battle.pickups().begin(), battle.pickups().end(),
                                                                [](const sz::Pickup& p) { return p.held; }));
        }
    }
    check(walls > 0, "a widow climbs a wall");
    check(dropped > 0, "and one drops what she carries");
}

// zJammer in a fight: a few steps, leaps to the side and up on its jets, and down to the floor again.
RE_TEST_DATA(battle_jammer_dodges_and_flies_up) {
    std::set<std::string> seen;
    float highest = 0;
    bool landed = false;
    for (const char* level : {"m03_a", "m03_b"}) {
        Mission mission(game_dir, level);
        sz::Battle& battle = mission.battle;
        for (const sz::Instance& instance : mission.moving) {
            if (instance.script != "zjammer" || sz::word(instance, 3) == 0) continue;
            const sz::Enemy& jammer = mission.enemy(instance.object);
            const size_t index = static_cast<size_t>(&jammer - battle.enemies().data());
            sz::Player player = armed({jammer.position.x + 200, jammer.position.y, jammer.position.z}, 180);
            mission.skip_opening(player);
            battle.send(sz::word(instance, 6));
            for (int i = 0; i < 3000 && jammer.there(); ++i) {
                sz::Arms arms = battle.arms();
                arms.health = 100;
                battle.carry(arms);
                // In front of it, so that its gun has them wherever it gets to.
                player = armed({jammer.position.x + 250, jammer.position.y, jammer.position.z}, 180);
                battle.step(mission.world, player, {});
                const std::string animation = battle.visuals()[index].animation;
                if (jammer.coming) continue;
                seen.insert(animation);
                float floor = 0;
                if (!mission.world.floor(jammer.position.x, jammer.position.y, jammer.position.z + 25, 4, floor))
                    continue;
                highest = std::max(highest, jammer.position.z - floor);
                landed = landed || (highest > 50 && jammer.position.z - floor < 1);
            }
        }
    }
    for (const std::string& animation : seen) std::printf("  %s\n", animation.c_str());
    check(seen.count("a_jammer_takeoff") && seen.count("a_jammer_flyup"), "it takes off");
    check(seen.count("a_jammer_flyleft") || seen.count("a_jammer_flyright"), "it leaps aside");
    check(highest > 100, "it flies up: " + std::to_string(highest));
    check(landed, "and comes down again");
}

// Without game data: a hit makes a jammer flinch and then leap, and it comes down again after five seconds.
RE_TEST(battle_jammer_leaps_when_hit_and_sinks) {
    sz::ZJammer jammer(false, false, 100, nullptr);
    const auto roll = [] { return 0.0f; };  // up it goes
    jammer.hurt(roll);
    check(std::string(jammer.animation()) == "a_jammer_takehit2", "it flinches");
    std::set<std::string> seen;
    int steps = 0;
    for (; steps < 1000 && !jammer.sinks(); ++steps) {
        jammer.step({}, roll);
        seen.insert(jammer.animation());
    }
    check(seen.count("a_jammer_takeoff") && seen.count("a_jammer_flyup"), "takes off");
    check(jammer.sinks() && steps > 150, "hovers, then sinks: " + std::to_string(steps));
    jammer.land();
    check(std::string(jammer.animation()) == "a_jammer_idle_ground", "and stands");
}

// Without game data: a path waits while the player is in the way, and path_next_ leads on to the next one.
RE_TEST(battle_path_waits_and_goes_on) {
    const auto object = [](const char* model, const char* script, float x) {
        sz::Instance out;
        out.name = out.object = model;
        out.script = script;
        out.matrix.m[0] = out.matrix.m[5] = out.matrix.m[10] = out.matrix.m[15] = 1;
        out.matrix.m[12] = x;
        return out;
    };
    // A second along the x axis, then by the event at its start on to the second path, along y.
    const auto route = [](float x, float y, const char* event) {
        sz::Track track;
        track.length = 120;
        track.moves = {{0, {}, {}, {}}, {120, {x, y, 0}, {}, {}}};
        if (event) track.events = {{0, event}};
        sz::Model out;
        out.tracks.emplace("go", track);
        return out;
    };
    const sz::Model first = route(100, 0, "path_next_walk_b"), second = route(0, 100, nullptr);
    const sz::Instance walk_a = object("walk_a", "zpath", 0), walk_b = object("walk_b", "zpath", 100);
    sz::Instance piranha = object("piranha", "zpiranha", 0);
    // Word 2: the name of its path; word 14: the number it waits for.
    piranha.properties.assign(64, 0);
    for (int i = 0; i < 6; ++i) piranha.properties[8 + i] = static_cast<uint8_t>("walk_a"[i]);
    piranha.properties[56] = 7;

    sz::Dat dat;
    const auto put = [&](const char* section, std::initializer_list<const char*> keys) {
        for (const char* key : keys) dat[section][key] = "1";
    };
    put("zAvenger", {"BulletDamage", "BulletSpeed", "FireDelayS"});
    put("zIronRoar", {"BulletDamage", "BulletSpeed", "FireDelay"});
    put("zPlasma200", {"ShotDamage", "ShotStartSpeed", "FireDelay", "ShotMaxSpeed"});
    put("zShrieker", {"MissileDamage", "MissileSpeed", "FireDelay", "MissileSplatterDamage", "MissileSplatterRadius"});
    put("zPlayer",
        {"Punch Hand Damage", "Punch Hand Range", "Stomp Radius", "Stomp Damage", "Max Slug Ammo", "Max Energy Ammo",
         "Max Missile Ammo", "Num Slug Pickup", "Num Energy Pickup", "Num Missile Pickup"});
    put("zPiranha (Industrial)", {"Health", "Shot Damage", "Shot Speed", "Shot Delay Min", "Shot Delay Max",
                                  "Death Radius", "Death Radius Damage"});
    sz::Battle battle(
        dat, {piranha}, [](const std::string&) { return sz::Box{{-10, -10, 0}, {10, 10, 40}}; },
        [&](const std::string& name) { return name == "walk_a"   ? &walk_a
                                              : name == "walk_b" ? &walk_b
                                                                 : nullptr; }, {},
        [&](const std::string& name) { return name == "walk_a"   ? &first
                                              : name == "walk_b" ? &second
                                                                 : nullptr; });
    sz::World world({{-500, -500, 0}, {500, -500, 0}, {500, 500, 0}, {-500, -500, 0}, {500, 500, 0}, {-500, 500, 0}});
    const auto run = [&](sz::Player& player, int steps) {
        for (int i = 0; i < steps; ++i) battle.step(world, player, {});
        return battle.enemies()[0].position;
    };
    sz::Player in_the_way({60, 0, 0}, 0), gone({-400, -400, 0}, 0);
    battle.send(7);
    const sz::Vec3 held = run(in_the_way, 90);
    check(held.x > 0 && held.x < 40, "stops short of the player: " + std::to_string(held.x));
    check(battle.enemies()[0].coming, "and stays on its path");
    const sz::Vec3 done = run(gone, 90);
    check(std::fabs(done.x - 100) < 1 && std::fabs(done.y - 100) < 1,
          "the end of the second path: " + std::to_string(done.x) + " " + std::to_string(done.y));
}

// Without game data: who hears which number, and what follows.
RE_TEST(battle_level_numbers) {
    const auto object = [](const char* model, const char* script, std::initializer_list<uint32_t> words) {
        sz::Instance out;
        out.name = model;
        out.script = script;
        for (const uint32_t word : words)
            for (int byte = 0; byte < 4; ++byte) out.properties.push_back(static_cast<uint8_t>(word >> 8 * byte));
        return out;
    };
    sz::Model ball, clock;
    ball.balls.push_back({{}, 10});
    sz::Track track;
    track.length = 12;
    track.events = {{0, "trigger_7"}, {10, "trigger_8"}, {11, "path_halt"}};
    clock.tracks.emplace("time", track);
    // The trigger sends 2, the counter wants two of those for 3, the timer starts at 3.
    const std::vector<sz::Instance> placed = {object("ball", "ztrigger", {0, 2, 2, 0, 0}),
                                              object("", "zcounter", {2, 2, 3, 0}),
                                              object("clock", "ztimer", {3, 0, 0})};
    sz::Messages messages(placed, [&](const std::string& name) { return name == "ball" ? &ball : &clock; });
    const sz::Vec3 inside, outside{100, 0, 0};
    const auto sent = [&](const sz::Vec3& feet, int steps) {
        std::vector<uint32_t> out;
        for (int i = 0; i < steps; ++i)
            for (const uint32_t number : messages.step(&feet)) out.push_back(number);
        return out;
    };
    using Numbers = std::vector<uint32_t>;
    check(sent(outside, 1).empty(), "nothing by itself");
    check(sent(inside, 3) == Numbers{2}, "once when entered");
    check(sent(outside, 1).empty() && sent(inside, 6) == Numbers({2, 3, 7, 8}), "the second time the rest follows");
    check(sent(outside, 1).empty() && sent(inside, 1).empty(), "used up");
    messages.send(3);
    check(sent(outside, 6) == Numbers{3}, "a timer runs once");
}

// Without game data: one enemy of a script 150 in front of the player on a floor, every number 1.
struct Duel {
    sz::World world{{{-500, -500, 0}, {500, -500, 0}, {500, 500, 0}, {-500, -500, 0}, {500, 500, 0}, {-500, 500, 0}}};
    sz::Player player{{0, 0, 0}, 0};
    std::unique_ptr<sz::Battle> battle;

    // `values` are the section's own, `plasma` those of [zPlasma200], the others stay 1.
    Duel(const char* script, const char* section, const std::vector<sz::Vec3>& water = {},
         const std::map<std::string, std::string>& values = {}, const std::map<std::string, std::string>& plasma = {},
         const sz::Model* gate = nullptr) {
        sz::Instance placed = in_front(script);
        sz::Dat dat;
        const auto put = [&](const char* name, std::initializer_list<const char*> keys) {
            for (const char* key : keys) dat[name][key] = "1";
        };
        put("zAvenger", {"BulletDamage", "BulletSpeed", "FireDelayS"});
        put("zIronRoar", {"BulletDamage", "BulletSpeed", "FireDelay"});
        put("zPlasma200", {"ShotDamage", "ShotStartSpeed", "FireDelay", "ShotMaxSpeed"});
        put("zShrieker",
            {"MissileDamage", "MissileSpeed", "FireDelay", "MissileSplatterDamage", "MissileSplatterRadius"});
        put("zPlayer",
            {"Punch Hand Damage", "Punch Hand Range", "Stomp Radius", "Stomp Damage", "Max Slug Ammo",
             "Max Energy Ammo", "Max Missile Ammo", "Num Slug Pickup", "Num Energy Pickup", "Num Missile Pickup"});
        put("zFirestreak", {"startspeed"});
        put(section, {"Health",
                      "Shot Damage",
                      "Shot Speed",
                      "Shot Delay Min",
                      "Shot Delay Max",
                      "Shot Delay2 Min",
                      "Shot Delay2 Max",
                      "Num Shots Min",
                      "Num Shots Max",
                      "Missile Damage",
                      "Missile Start Speed",
                      "Missile Max Speed",
                      "Missile Splatter Damage",
                      "Missile Splatter Radius",
                      "Missile Acceleration",
                      "Death Radius",
                      "Death Radius Damage",
                      "Hand Attack Range",
                      "Punch Damage",
                      "Pursuit Speed Min"});
        for (const auto& [key, value] : values) dat[section][key] = value;
        for (const auto& [key, value] : plasma) dat["zPlasma200"][key] = value;
        std::vector<sz::Instance> moving = {placed};
        if (gate) {  // a jaw gate that waits for number 7
            moving.push_back(with_words({0, 7, 0, 0, 0}));
            moving.back().name = "gate";
            moving.back().script = "zdoor";
            dat["zDoor"] = {{"JawOpenIntroSound", "jaw_intro"},
                            {"JawOpenLoopSound", "jaw_loop"},
                            {"JawOpenOutroSound", "jaw_outro"},
                            {"JawOpenStuckSound", "jaw_stuck"}};
        }
        battle = std::make_unique<sz::Battle>(
            dat, moving, [](const std::string&) { return sz::Box{{-10, -10, 0}, {10, 10, 40}}; },
            [](const std::string&) -> const sz::Instance* { return nullptr; }, std::vector<sz::Instance>{},
            [gate](const std::string& name) { return name == "gate" ? gate : nullptr; });
        battle->enter(world, [](size_t) { return std::vector<sz::Vec3>(); }, {}, {}, water);
    }

    // The same with finished tables and the object's own words.
    Duel(const sz::Dat& dat, const char* script, const std::vector<uint32_t>& words) {
        sz::Instance placed = in_front(script);
        placed.properties = with_words(words).properties;
        battle = std::make_unique<sz::Battle>(
            dat, std::vector<sz::Instance>{placed},
            [](const std::string&) { return sz::Box{{-10, -10, 0}, {10, 10, 40}}; },
            [](const std::string&) -> const sz::Instance* { return nullptr; }, std::vector<sz::Instance>{},
            [](const std::string&) -> const sz::Model* { return nullptr; });
        battle->enter(world, [](size_t) { return std::vector<sz::Vec3>(); }, {}, {}, {});
    }

    static sz::Instance in_front(const char* script) {
        sz::Instance out;
        out.name = script;
        out.script = script;
        out.matrix.m[0] = out.matrix.m[5] = out.matrix.m[10] = out.matrix.m[15] = 1;
        out.matrix.m[12] = 150;
        return out;
    }

    void step(const sz::Keys& keys = {}) {
        player.step(world, keys);
        battle->step(world, player, keys);
    }
};

// zSentinel1.dll 0x100014bf: word 1 picks the section, 0 industrial, else military. "Shot Delay" is the pause between
// two salvos (0x10005a15), and a military salvo is one rocket.
RE_TEST_DATA(battle_regulators_take_the_values_of_their_sort) {
    const sz::Dat dat = sz::battle_tables(game_dir);
    for (const uint32_t sort : {0u, 1u}) {
        const char* section = sort ? "zSentinel1 (Military)" : "zSentinel1 (Industrial)";
        const auto value = [&](const char* key) {
            return static_cast<float>(std::atof(dat.at(section).at(key).c_str()));
        };
        Duel duel(dat, "zsentinel1", {0, sort});
        const sz::Battle& battle = *duel.battle;
        const std::string name = section;
        check(battle.enemies()[0].health == value("Health"), name + " health");
        std::vector<int> fired;
        for (int step = 0; step < 600 && fired.size() < 2; ++step) {
            duel.step();
            for (const sz::Shot& shot : battle.shots()) {
                if (shot.age > 1 || (!fired.empty() && step - fired.back() < 3)) continue;
                fired.push_back(step);
                check(shot.damage == value("Missile Damage"), name + " damage " + std::to_string(shot.damage));
                check(shot.splash == value("Missile Splatter Damage") &&
                          shot.splash_radius == value("Missile Splatter Radius"),
                      name + " splash");
            }
        }
        check(fired.size() == 2, name + " fires twice");
        if (!sort || fired.size() < 2) continue;
        const float pause = static_cast<float>(fired[1] - fired[0]) / 30;
        check(pause >= value("Shot Delay Min") && pause <= value("Shot Delay Max") + 0.1f,
              name + " seconds between two rockets: " + std::to_string(pause));
    }
}

// zFirestreak: a hit does 2, whatever Shot Damage of the enemy's section says (1 here). zAPC lets five go at once and
// the next five one to five seconds later.
RE_TEST(battle_fire_streaks_as_in_the_original) {
    const struct {
        const char *script, *section;
        size_t volley;
    } kGunners[] = {{"zfirefly", "zFireFly", 1}, {"zapc", "zAPC", 5}};
    for (const auto& want : kGunners) {
        Duel duel(want.script, want.section, {}, {{"Health", "1000"}}, {});
        sz::Battle& battle = *duel.battle;
        const auto& shots = battle.shots();
        const float health = battle.arms().health;
        const std::string name = want.script;
        int step = 0;
        for (; step < 300 && shots.empty(); ++step) duel.step();
        check(shots.size() == want.volley, name + " at once: " + std::to_string(shots.size()));
        for (const sz::Shot& shot : shots) check(shot.damage == 2, name + " a streak: " + std::to_string(shot.damage));
        for (step = 0; step < 100 && !shots.empty(); ++step) duel.step();
        const float lost = health - battle.arms().health;
        if (want.volley == 1) continue;  // a firefly circles and may fire again meanwhile
        check(lost == static_cast<float>(2 * want.volley), name + " the player loses " + std::to_string(lost));
        int pause = step;
        for (; pause < 300 && shots.empty(); ++pause) duel.step();
        check(shots.size() == want.volley && pause >= 29 && pause <= 150,
              name + " the next volley after steps: " + std::to_string(pause));
    }
}

// No level has a door that jams: a gate made up for it, with its sounds.
RE_TEST(battle_stuck_gate_sounds) {
    const sz::Model model = playing({{"door_open", track(40, {{16, "door_halt"}})}, {"door_close", track(20, {})}});
    Duel duel("zpiranha", "zPiranha (Industrial)", {}, {}, {}, &model);
    sz::Battle& battle = *duel.battle;
    const auto heard = [&](int steps) {
        std::string out;
        for (int i = 0; i < steps; ++i) {
            duel.step();
            for (const sz::Noise& noise : battle.noises())
                if (noise.name.rfind("jaw", 0) == 0 && (noise.loop == 0 || out.find(noise.name) == std::string::npos))
                    out += noise.name + (noise.intro.empty() ? "" : "(" + noise.intro + ")") + " ";
        }
        return out;
    };
    battle.send(7);
    std::string sounds = heard(30);
    check(sounds == "jaw_loop(jaw_intro) jaw_stuck ", "it jams: " + sounds);
    battle.send(7);
    sounds = heard(30);
    check(sounds == "jaw_loop(jaw_intro) jaw_outro ", "and goes on: " + sounds);
    check(!battle.doors()[0].door.blocks(), "until it is open");
}

// What flies at the player is what the original's script of each enemy creates: tracers, small rockets and streaks,
// never the flat disc of w_dmat_bullet. Behind a rocket lies a trail, one piece every other step.
RE_TEST(battle_enemy_shot_models) {
    const struct {
        const char *script, *section, *model;
    } kEnemies[] = {{"zpiranha", "zPiranha (Industrial)", "w_ironroar_bullet"},
                    {"zsentinel1", "zSentinel1 (Industrial)", "w_shrieker_bullet"},
                    {"zfirefly", "zFireFly", "w_firestreak_bullet"},
                    {"zapc", "zAPC", "w_titan_firestreak"}};
    for (const auto& enemy : kEnemies) {
        Duel duel(enemy.script, enemy.section);
        sz::Battle& battle = *duel.battle;
        std::string seen;
        sz::Vec3 from;
        for (int step = 0; step < 300 && seen.empty(); ++step) {
            duel.step();
            for (const sz::Shot& shot : battle.shots())
                if (!shot.mine) seen = shot.model, from = shot.position;
        }
        check(seen == enemy.model, std::string(enemy.script) + " shoots " + seen);
        const auto& drawn = sz::Battle::shot_models();
        check(std::find(drawn.begin(), drawn.end(), enemy.model) != drawn.end(),
              std::string(enemy.model) + " is drawn");

        for (int step = 0; step < 4; ++step) duel.step();
        const bool rocket = enemy.model == std::string("w_shrieker_bullet");
        check(battle.streaks().empty() != rocket,
              std::string(enemy.model) + (rocket ? " leaves" : " has no") + " trail");
        if (!rocket || battle.streaks().size() < 2) continue;
        const sz::Streak &first = battle.streaks()[0], &second = battle.streaks()[1];
        check(first.model == std::string("w_rockettrail_medium") && first.turns, "the rocket's smoke");
        check(std::fabs(second.from.x - first.to.x - 3) < 1 && second.to.x < second.from.x,
              "the next piece goes on, 3 over");
    }
}

// A sentinel's rocket gains speed with the square of the time: after half of the time that the file calls acceleration
// it is a quarter of the way up. Speeds in the file are units a tick, four ticks a step.
RE_TEST(battle_rockets_speed_up_as_in_the_original) {
    Duel duel("zsentinel1", "zSentinel1 (Industrial)", {},
              {{"Missile Start Speed", "1"}, {"Missile Max Speed", "3"}, {"Missile Acceleration", "0.4"}});
    const auto& shots = duel.battle->shots();
    for (int step = 0; step < 300 && shots.empty(); ++step) duel.step();
    check(!shots.empty(), "the sentinel fires");
    const auto speed = [&] {
        const sz::Vec3& v = shots[0].velocity;
        return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    };
    // 0.4 seconds are twelve steps. A shot of age n has made its n-th step at the speed of n - 1.
    const float kWant[] = {4, 6, 12};
    const int kAges[] = {1, 7, 13};
    for (int i = 0; i < 3; ++i) {
        while (!shots.empty() && shots[0].age < kAges[i]) duel.step();
        check(!shots.empty(), "still on its way");
        if (shots.empty()) return;
        check(std::fabs(speed() - kWant[i]) < 0.01f,
              "speed at age " + std::to_string(kAges[i]) + ": " + std::to_string(speed()));
    }
}

// zSentinel1.dll: "Shot Delay" lies between two salvos (0x10005a10), "Shot Delay2" between the shots of one
// (0x10005572).
RE_TEST(battle_sentinel_salvos) {
    Duel duel("zsentinel1", "zSentinel1 (Industrial)", {},
              {{"Shot Delay Min", "3"},
               {"Shot Delay Max", "3"},
               {"Shot Delay2 Min", "0.5"},
               {"Shot Delay2 Max", "0.5"},
               {"Num Shots Min", "2"},
               {"Num Shots Max", "2"}});
    std::vector<int> fired;
    for (int step = 0; step < 600 && fired.size() < 5; ++step) {
        duel.step();
        for (const sz::Shot& shot : duel.battle->shots())
            if (!shot.mine && shot.age == 1) fired.push_back(step);
    }
    if (fired.size() < 5) return check(false, "the sentinel fires");
    // The first salvo has one shot, then two belong together.
    std::string gaps;
    for (int i = 1; i < 5; ++i) gaps += std::to_string(fired[i] - fired[i - 1]) + " ";
    check(gaps == "90 15 90 15 ", "steps between the shots: " + gaps);
}

// Speeds in the file are units a tick, four ticks a step. A bullet keeps its speed. The streaks of a firefly have that
// of [zFirestreak], whatever its own section says: its script never hands Shot Speed over.
RE_TEST(battle_bullets_fly_in_units_a_tick) {
    const struct {
        const char *script, *section;
        float a_step;
    } kShots[] = {{"zpiranha", "zPiranha (Industrial)", 12}, {"zfirefly", "zFireFly", 4}, {"zapc", "zAPC", 4}};
    for (const auto& want : kShots) {
        Duel duel(want.script, want.section, {}, {{"Shot Speed", "3"}});
        const auto& shots = duel.battle->shots();
        for (int step = 0; step < 300 && shots.empty(); ++step) duel.step();
        check(!shots.empty(), std::string(want.script) + " fires");
        if (shots.empty()) continue;
        const sz::Vec3 from = shots[0].position;
        const int age = shots[0].age;
        for (int step = 0; step < 5; ++step) duel.step();
        check(!shots.empty() && shots[0].age == age + 5, "still on its way");
        if (shots.empty()) continue;
        const sz::Vec3& at = shots[0].position;
        const float gone = std::sqrt((at.x - from.x) * (at.x - from.x) + (at.y - from.y) * (at.y - from.y) +
                                     (at.z - from.z) * (at.z - from.z));
        check(std::fabs(gone - 5 * want.a_step) < 0.05f,
              std::string(want.script) + ": way of five steps " + std::to_string(gone));
    }
}

// The plasma gun's shot gains one unit a tick in 60 ticks, evenly, up to its top speed.
RE_TEST(battle_plasma_speeds_up_evenly) {
    Duel duel("zpiranha", "zPiranha (Industrial)", {}, {{"Health", "1000"}},
              {{"ShotStartSpeed", "1"}, {"ShotMaxSpeed", "1.5"}});
    sz::Arms arms = duel.battle->arms();
    arms.plasma = arms.energy_in_hand = true;
    arms.ammo[1] = 10;
    duel.battle->carry(arms);
    sz::Keys fire;
    fire.fire = true;
    const auto mine = [&]() -> const sz::Shot* {
        for (const sz::Shot& shot : duel.battle->shots())
            if (shot.mine) return &shot;
        return nullptr;
    };
    for (int step = 0; step < 60 && !mine(); ++step) duel.step(fire);
    check(mine() != nullptr, "the plasma gun fires");
    // A shot of age n has made its n-th step at the speed of n - 1: 4 units a step and 4 / 15 more each step, to 6.
    for (const auto& [age, want] : {std::pair{1, 4.0f}, {4, 4.8f}, {8, 5.8667f}, {9, 6.0f}, {12, 6.0f}}) {
        while (mine() && mine()->age < age) duel.step();
        const sz::Shot* shot = mine();
        check(shot != nullptr, "still on its way");
        if (!shot) return;
        const sz::Vec3& v = shot->velocity;
        const float speed = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
        check(std::fabs(speed - want) < 0.01f, "speed at age " + std::to_string(age) + ": " + std::to_string(speed));
    }
}

// The titan's streaks go straight to the target at a fixed speed, and half a sine lifts them on the way.
RE_TEST(battle_titan_streaks_fly_a_sine) {
    const sz::Arc arc = {{0, 0, 100}, {1.5f, 0, 0}, 600, 150};
    for (const auto& [step, share, high] :
         {std::tuple{0, 0.0f, 100.0f}, {25, 0.25f, 206.066f}, {50, 0.5f, 250.0f}, {100, 1.0f, 100.0f}}) {
        const sz::Vec3 at = arc.at(step);
        check(std::fabs(arc.share(step) - share) < 0.001f && std::fabs(at.x - 600 * share) < 0.01f &&
                  std::fabs(at.z - high) < 0.01f,
              "step " + std::to_string(step) + ": " + std::to_string(at.x) + " " + std::to_string(at.z));
    }
}

// Water in the way: a piranha's bullets go under without a trace, a sentinel's rocket bursts in the explosion for water
// and its splash hurts nobody. Out of the water, from behind its surface, both pass.
RE_TEST(battle_water_stops_shots_from_outside) {
    const sz::Vec3 a{40, -400, -10}, b{40, 400, -10}, c{40, 400, 400}, d{40, -400, 400};
    const std::vector<sz::Vec3> one_way = {a, b, c, a, c, d}, other_way = {a, c, b, a, d, c};
    for (const char* script : {"zpiranha", "zsentinel1"}) {
        const bool rocket = script == std::string("zsentinel1");
        int hurt = 0;
        for (const auto& water : {one_way, other_way}) {
            Duel duel(script, rocket ? "zSentinel1 (Industrial)" : "zPiranha (Industrial)", water);
            const float health = duel.battle->arms().health;
            bool splashed = false, burst = false;
            for (int step = 0; step < 300; ++step) {
                duel.step();
                splashed |= shows(duel.battle->blasts(), "e_explosion_water");
                burst |= shows(duel.battle->blasts(), rocket ? sz::kRocketBlast : "e_spark_center");
            }
            const bool through = duel.battle->arms().health < health;
            hurt += through;
            check(burst == through, std::string(script) + " bursts only where it gets through");
            check(splashed == (rocket && !through), std::string(script) + " on the water");
        }
        check(hurt == 1, std::string(script) + " gets through from one side only");
    }
}

// The tank's gun is a beam: it hurts as it fires, nothing flies, and the beam fades away within 25 ticks. Its turret
// lags behind what it aims at.
RE_TEST(battle_tank_rail) {
    Duel duel("ztank", "zTank");
    sz::Battle& battle = *duel.battle;
    const float health = battle.arms().health;
    bool flew = false;
    // The turret swings round first: it passes the player before it rests on them.
    for (int steps = 0; steps < 900 && battle.arms().health == health; ++steps) {
        duel.step();
        flew = flew || !battle.shots().empty();
    }
    check(battle.arms().health < health && !flew, "it hits, and nothing flies");
    if (battle.streaks().empty()) return check(false, "the tank fires");
    const sz::Streak beam = battle.streaks().back();
    check(beam.model == std::string("w_m99_rail") && !beam.turns, "its rail");
    check(std::fabs(beam.to.x) < 12 && beam.from.x > 100, "from the tank to the player, not beyond");
    check(sz::Streak{beam.model, {}, {}, false, 5, 0.05f, 1}.opacity() == 1, "in full at first");
    int shown = 0;
    while (!battle.streaks().empty() && battle.streaks()[0].from.x == beam.from.x && shown < 20) duel.step(), ++shown;
    check(shown == 7, "gone after 25 ticks, at step " + std::to_string(shown));

    sz::Lag lag;
    float angle = 0, most = 0;
    for (int step = 0; step < 15; ++step) lag.turn(angle, 90, 3, 0.1f, 0.78f);
    check(angle > 20 && angle < 90, "still on its way after half a second: " + std::to_string(angle));
    for (int step = 0; step < 300; ++step) lag.turn(angle, 90, 3, 0.1f, 0.78f), most = std::max(most, angle);
    check(std::fabs(angle - 90) < 5, "then on the target: " + std::to_string(angle));
    check(most > 90, "after going past it");
}

// Without game data: a floor, a piranha in front of the player and two things to pick up.
namespace {

using Table = std::initializer_list<std::pair<const char*, const char*>>;

void fill(sz::Dat& dat, const char* section, Table values) {
    for (const auto& value : values) dat[section][value.first] = value.second;
}

// What a battle needs to begin, with values made up for the tests; the game's own stay in the installation.
sz::Dat made_up_tables() {
    sz::Dat dat;
    fill(dat, "zAvenger", {{"BulletDamage", "1"}, {"BulletSpeed", "1"}, {"FireDelayS", "1"}});
    fill(dat, "zIronRoar", {{"BulletDamage", "1"}, {"BulletSpeed", "1"}, {"FireDelay", "1"}});
    fill(dat, "zPlasma200", {{"ShotDamage", "1"}, {"ShotStartSpeed", "1"}, {"FireDelay", "1"}, {"ShotMaxSpeed", "1"}});
    fill(dat, "zShrieker",
         {{"MissileDamage", "1"},
          {"MissileSpeed", "1"},
          {"FireDelay", "1"},
          {"MissileSplatterDamage", "1"},
          {"MissileSplatterRadius", "1"}});
    fill(dat, "zPlayer",
         {{"Punch Hand Damage", "15"},
          {"Punch Hand Range", "50"},
          {"Stomp Radius", "50"},
          {"Stomp Damage", "10"},
          {"Max Slug Ammo", "200"},
          {"Max Energy Ammo", "200"},
          {"Max Missile Ammo", "200"},
          {"Num Slug Pickup", "7"},
          {"Num Energy Pickup", "7"},
          {"Num Missile Pickup", "7"}});
    fill(dat, "zPiranha (Industrial)",
         {{"Health", "20"},
          {"Shot Damage", "1"},
          {"Shot Speed", "1"},
          {"Shot Delay Min", "1"},
          {"Shot Delay Max", "1"},
          {"Death Radius", "1"},
          {"Death Radius Damage", "1"}});
    return dat;
}

sz::Instance lying(const char* model, const char* script, float x, float y = 0) {
    sz::Instance out;
    out.name = model;
    out.script = script;
    out.matrix.m[0] = out.matrix.m[5] = out.matrix.m[10] = out.matrix.m[15] = 1;
    out.matrix.m[12] = x;
    out.matrix.m[13] = y;
    return out;
}

}  // namespace

// zSiegeCannon.dll (0x10001330, 0x10001640), zBullet.dll (0x100017a0, 0x10001a30).
RE_TEST(battle_the_siege_cannon_fires_a_shell_that_falls) {
    // One in the line of fire, one within the explosion and one out of it.
    const std::vector<sz::Instance> moving = {
        lying("piranha", "zpiranha", 300, 0), lying("piranha", "zpiranha", 300, 50),
        lying("piranha", "zpiranha", 300, 200), lying("w_siegecannon_gun", "zsiegecannon", 0, 0)};
    sz::Dat dat = made_up_tables();
    fill(dat, "zPiranha (Industrial)", {{"Health", "100"}});
    fill(dat, "zSiegeCannon",
         {{"BulletDamage", "11"},
          {"BulletSpeed", "10"},
          {"BulletGravity", "-0.05"},
          {"FireDelay", "1.5"},
          {"Explosion Damage", "7"},
          {"Explosion Radius", "60"},
          {"FireSoundLoop", "siege_fire"}});
    sz::Battle battle(
        dat, moving, [](const std::string&) { return sz::Box{{-10, -10, 0}, {10, 10, 40}}; },
        [](const std::string&) -> const sz::Instance* { return nullptr; });
    sz::World world({{-500, -500, 0}, {500, -500, 0}, {500, 500, 0}, {-500, -500, 0}, {500, 500, 0}, {-500, 500, 0}});
    battle.enter(world, [](size_t) { return std::vector<sz::Vec3>(); });
    sz::Player player({0, 0, 0}, 0);
    int sounds = 0;
    const auto step = [&](const sz::Keys& keys) {
        player.step(world, keys);
        battle.step(world, player, keys);
        for (const sz::Noise& noise : battle.noises()) sounds += noise.name == "siege_fire";
    };
    const auto shell = [&]() -> const sz::Shot* {
        for (const sz::Shot& shot : battle.shots())
            if (shot.mine) return &shot;
        return nullptr;
    };
    step({});
    check(battle.arms().siege && battle.arms().gun() == std::string("w_siegecannon_gun"), "the cannon is in the hand");
    const int slugs = battle.arms().ammo[sz::kSlug];

    sz::Keys keys;
    keys.fire = true;
    for (int i = 0; i < 20 && !shell(); ++i) step(keys);
    const sz::Shot* flying = shell();
    if (!flying) return check(false, "it fires");
    check(flying->model == "w_siegecannon_bullet", "a shell of its own, not " + flying->model);
    check(battle.arms().ammo[sz::kSlug] == slugs - 10, "ten slugs a shell");
    check(sounds == 1, "its own sound, once: " + std::to_string(sounds));

    // Straight at what is aimed at, and from there it falls: 0.05 a tick, four ticks a step.
    float fall = flying->velocity.z;
    for (int i = 0; i < 5; ++i) {
        step(keys);
        flying = shell();
        if (!flying) return check(false, "still on its way");
        check(std::fabs(fall - flying->velocity.z - 0.2f) < 1e-4f, "it falls ever faster");
        fall = flying->velocity.z;
    }
    int since = 5;
    while (shell()) step(keys), ++since;
    const std::vector<sz::Enemy>& foes = battle.enemies();
    check(foes[0].health == 100 - 11 - 7, "the shell and its explosion: " + std::to_string(foes[0].health));
    check(foes[1].health == 100 - 7, "the explosion alone: " + std::to_string(foes[1].health));
    check(foes[2].health == 100, "out of its reach: " + std::to_string(foes[2].health));

    while (battle.arms().ammo[sz::kSlug] == slugs - 10 && since < 100) step(keys), ++since;
    check(since == 45, "the next after its delay, not " + std::to_string(since));
    check(sounds == 2, "a sound a shell");
}

RE_TEST(battle_weapons_on_a_floor) {
    const std::vector<sz::Instance> moving = {lying("piranha", "zpiranha", 30), lying("p_ammo_missile", "zpickup", 0),
                                              lying("w_plasma200_gun", "zplasma200", 0)};
    sz::Battle battle(
        made_up_tables(), moving, [](const std::string&) { return sz::Box{{-10, -10, 0}, {10, 10, 40}}; },
        [](const std::string&) -> const sz::Instance* { return nullptr; });
    sz::World world({{-500, -500, 0}, {500, -500, 0}, {500, 500, 0}, {-500, -500, 0}, {500, 500, 0}, {-500, 500, 0}});
    battle.enter(world, [](size_t) { return std::vector<sz::Vec3>(); });
    sz::Player player({0, 0, 0}, 0);
    const auto step = [&](const sz::Keys& keys) {
        player.step(world, keys);
        battle.step(world, player, keys);
    };
    step({});
    check(battle.arms().plasma && battle.arms().ammo[sz::kMissile] == 27, "walking over picks up");

    sz::Keys keys;
    keys.fire = true;
    step(keys);
    check(battle.enemies()[0].health == 5 && battle.arms().ammo[sz::kSlug] == 100, "the fist, without ammunition");
    keys = {};
    keys.stomp = true;
    step(keys);
    check(battle.alive() == 0, "the stomp");

    for (int i = 0; i < 30; ++i) step({});
    keys = {};
    keys.switch_weapon = keys.fire = keys.rockets = true;
    const int rockets = battle.arms().ammo[sz::kMissile];
    step(keys);
    // The gun goes to the back, the other one comes: 15 steps each, and nothing fires until then.
    for (int i = 0; i < 14; ++i) step(keys);
    check(!battle.arms().energy_in_hand, "the old gun is still on its way to the back");
    step(keys);
    check(battle.arms().energy_in_hand && battle.arms().stowed() == std::string("w_avenger_gun"),
          "the guns trade places");
    keys = {};
    for (int i = 0; i < 14; ++i) step(keys);
    check(player.swapping(), "the new gun is on its way to the hand");
    step(keys);
    check(!player.swapping() && battle.arms().ammo[sz::kMissile] == rockets && battle.arms().ammo[sz::kSlug] == 100,
          "nothing fired meanwhile");
    keys.fire = true;
    step(keys);
    check(battle.arms().ammo[sz::kEnergy] == 20, "the arm has to come up first");
    // A click is enough: the shot follows once the arm is up, 10 steps after the pull.
    for (int i = 0; i < 9; ++i) step({});
    check(battle.arms().ammo[sz::kEnergy] == 20, "not before");
    step({});
    check(battle.arms().ammo[sz::kEnergy] == 19, "the energy weapon");
    for (int i = 0; i < 30; ++i) step({});
    check(battle.arms().ammo[sz::kEnergy] == 19, "one click, one shot");
    keys = {};
    keys.rockets = true;
    step(keys);
    check(battle.arms().ammo[sz::kMissile] == 26 && !battle.shots().empty(), "a rocket");
}

// As the original does: with one gun alone the hand is empty until the next press, and a press in the middle of a
// change starts it anew.
RE_TEST_DATA(battle_changes_guns_over_the_shoulder) {
    Mission mission(game_dir);
    sz::Player player = at_start(mission);
    mission.skip_opening(player);
    sz::Battle& battle = mission.battle;
    check(!battle.fma().running(), "the opening scene is over");
    const std::string sound = sz::battle_tables(game_dir)["zAvenger"]["ReadySound"];
    const auto step = [&](const sz::Keys& keys) {
        player.step(mission.world, keys);
        battle.step(mission.world, player, keys);
    };
    int ready = 0;
    const auto wait = [&](int steps, bool fire) {
        sz::Keys keys;
        keys.fire = fire;
        for (int i = 0; i < steps; ++i) {
            step(keys);
            for (const sz::Noise& noise : battle.noises()) ready += noise.name == sound;
        }
    };
    sz::Keys press;
    press.switch_weapon = true;
    const int slugs = battle.arms().ammo[sz::kSlug];
    step(press);
    wait(40, false);
    check(battle.arms().empty_handed() && battle.arms().gun() == std::string() && ready == 0 &&
              battle.arms().stowed() == std::string("w_avenger_gun"),
          "the only gun is on the back");
    wait(30, true);
    check(battle.arms().ammo[sz::kSlug] == slugs && player.overlay().weight == 0, "an empty hand does not fire");
    wait(1, false);
    step(press);
    wait(10, false);
    step(press);
    wait(10, false);
    check(battle.arms().empty_handed(), "the second press starts over");
    wait(6, false);
    check(!battle.arms().empty_handed() && ready == 1, "the gun is back in the hand and says so");
    wait(20, false);
    wait(20, true);
    check(battle.arms().ammo[sz::kSlug] < slugs, "and fires");
}

RE_TEST_DATA(battle_hud_shows_the_arms) {
    const sz::Hud hud(game_dir);
    sz::Arms arms;
    sz::Image full, low;
    hud.draw(full, arms, false);
    arms.health = 10;
    hud.draw(low, arms, false);
    check(full.width == 640 && full.height == 480 && full.pixels != low.pixels, "health is on the picture");

    // In widescreen the ammunition stays left, the health goes to the right edge and the sight stays in the middle.
    sz::Image wide;
    arms.health = 10;
    hud.draw(wide, arms, false, 854);
    const auto same = [&](int from, int to, int shift, int top) {
        for (int y = top; y < 480; ++y)
            for (int x = from; x < to; ++x)
                if (low.pixels[static_cast<size_t>(y) * 640 + x] !=
                    wide.pixels[static_cast<size_t>(y) * 854 + x + shift])
                    return false;
        return true;
    };
    check(wide.width == 854 && same(0, 200, 0, 300) && same(500, 640, 214, 400) && same(300, 340, 107, 200),
          "the HUD at the edges of the wider picture");

    // As in the original, all three rows stand there from the start, each with what fits in.
    sz::Image more;
    arms.health = 100;
    arms.ammo[sz::kEnergy] += 1;
    hud.draw(more, arms, false);
    check(!arms.plasma && more.pixels != full.pixels, "the energy row without its weapon");
    arms.ammo[sz::kEnergy] -= 1;
    arms.ammo_max[sz::kSlug] = 300;
    hud.draw(more, arms, false);
    check(more.pixels != full.pixels, "the maximum is on the picture");
}

// The intro is a level without a fight: the camera scenes lead through it to the number its zLevel ends on. The text of
// the prologue scrolls for as long as in recordings of the original, about 70 s, the city after it takes 62 s more.
RE_TEST_DATA(intro_plays_to_its_end) {
    Mission mission(game_dir, "m00_intro");
    sz::Player player(mission.scene.find("player_start_1")->matrix);
    int steps = 0;
    float text = 0;
    for (; steps < 6000 && mission.battle.next_level().empty(); ++steps) {
        mission.battle.step(mission.world, player, {});
        text = std::max(text, mission.battle.fma().scrolled());
    }
    check(mission.battle.next_level() == "m00", "ends: " + mission.battle.next_level());
    check(text > 65 && text < 72, "the prologue: " + std::to_string(text));
    check(steps > 130 * 30 && steps < 136 * 30, "seconds: " + std::to_string(steps / 30));
    for (const uint32_t number : {5901u, 5900u, 99999u}) {  // music, speech, end
        const std::vector<uint32_t>& all = mission.battle.numbers();
        check(std::find(all.begin(), all.end(), number) != all.end(), "number " + std::to_string(number));
    }
}

// The text of prologue.txt, green, comes from below and is gone before the city.
RE_TEST_DATA(intro_prologue_text) {
    const sz::Hud hud(game_dir);
    const auto green = [&](float seconds) {
        sz::Image out;
        hud.draw_scene(out, seconds);
        size_t count = 0;
        for (const uint32_t pixel : out.pixels) count += pixel != sz::kClear && (pixel >> 8 & 0xFF) > 0x40;
        return count;
    };
    check(green(0) == 0, "nothing yet");
    check(green(30) > 500, "text in the middle of it");
    check(green(75) == 0, "all gone");
}

// A shot starts at the end of the barrel of the gun as the mech holds it, a rocket at the launcher on its left
// shoulder, wherever the view tips them.
RE_TEST_DATA(battle_shots_start_at_the_posed_gun) {
    Mission mission(game_dir);
    const sz::Model* mech = mission.scene.model("a_slave0_live");
    const sz::Player start = at_start(mission);
    for (const bool two_handed : {false, true}) {
        mission.battle.carry([&] {
            sz::Arms arms = mission.battle.arms();
            arms.iron_roar = two_handed;
            return arms;
        }());
        float last_height = -1e9f;
        for (const float pitch : {-60.0f, -30.0f, 0.0f, 30.0f, 60.0f}) {
            sz::Player player = start;
            player.face(player.yaw(), pitch);
            for (int i = 0; i < 20; ++i) {
                player.hold_gun(two_handed ? "slave0_fireweap_type2_idle" : "slave0_fireweap_type1_idle", !two_handed);
                player.step(mission.world, {});
            }
            const auto node = [&](const std::string& part) {
                sz::Matrix at;
                check(mech && sz::part_world(*mech, sz::standing(player.position(), player.yaw()), part,
                                             player.animation(), player.animation_time(), player.animation_loops(),
                                             player.fade(), player.overlay(), at),
                      "the mech has " + part);
                return sz::transform({}, at);
            };
            const sz::Vec3 muzzle = mission.battle.shot_origin(mission.world, player, false);
            const sz::Vec3 rocket = mission.battle.shot_origin(mission.world, player, true);
            const sz::Vec3 grip = node("a_slave0_live_point_weap_master");
            const sz::Vec3 launcher = node("a_slave0_live_point_rocket");
            const sz::Vec3 feet = player.position();
            const float radians = player.yaw() * 0.01745329252f, up = pitch * 0.01745329252f;
            const sz::Vec3 view = {std::cos(radians) * std::cos(up), std::sin(radians) * std::cos(up), std::sin(up)};
            const sz::Vec3 barrel = {muzzle.x - grip.x, muzzle.y - grip.y, muzzle.z - grip.z};
            const float length = std::hypot(barrel.x, barrel.y, barrel.z);
            const float along = (barrel.x * view.x + barrel.y * view.y + barrel.z * view.z) / length;
            const auto left = [&](const sz::Vec3& p) {
                return std::cos(radians) * (p.y - feet.y) - std::sin(radians) * (p.x - feet.x);
            };
            std::printf(
                "  pitch %.0f: barrel %.1f long, %.2f along the view, muzzle z %.1f left %.1f, rocket z %.1f left "
                "%.1f\n",
                pitch, length, along, muzzle.z - feet.z, left(muzzle), rocket.z - feet.z, left(rocket));
            check(length > 10 && length < 30 && along > 0.9f, "the barrel points where the view does");
            check(muzzle.z > last_height, "and rises with it");
            last_height = muzzle.z;
            const float reach = std::hypot(rocket.x - launcher.x, rocket.y - launcher.y, rocket.z - launcher.z);
            check(reach < 10 && left(rocket) > 0 && left(muzzle) < 0,
                  "rocket from the left shoulder, shot from the right arm");
        }
    }
}

// zPlayer: one of two sounds a foot, each at a drawn rate, and others in water; strafing starts with an intro.
RE_TEST_DATA(battle_steps_sound_and_splash) {
    Mission mission(game_dir);
    sz::Player player = at_start(mission);
    mission.skip_opening(player);
    sz::Keys walk;
    walk.forward = true;
    const std::vector<sz::Noise> dry = listen(mission, player, walk, 120);
    check(times(dry, "a_slave0_step_left") > 1 && times(dry, "a_slave0_step_right") > 1, "both feet");
    int lowest = 100000, highest = -100000;
    for (const sz::Noise& noise : dry) {
        if (noise.name.rfind("a_slave0_step_", 0) != 0) continue;
        lowest = std::min(lowest, noise.rate);
        highest = std::max(highest, noise.rate);
        check(noise.channel != 0, "a step cuts off the last of its foot");
    }
    check(lowest >= -4000 && highest <= 3000 && lowest < highest, "the rates are drawn");

    // The shallow water of the first section.
    sz::Player wader({633, -3, 300}, 0);
    for (int i = 0; i < 60; ++i) wader.step(mission.world, {});
    const std::vector<sz::Noise> wet = listen(mission, wader, walk, 40);
    check(times(wet, "a_slave0_step_water_") > 0,
          "splashes at " + std::to_string(wader.position().x) + " " + std::to_string(wader.position().z));

    // Shots into it sound as under water.
    sz::Keys fire;
    fire.fire = true;
    wader.look(0, -30);
    const std::vector<sz::Noise> volley = listen(mission, wader, fire, 60);
    int under = 0;
    for (const sz::Noise& noise : volley)
        under += noise.name.rfind("e_ricochet_", 0) == 0 && noise.name.size() > 2 &&
                 noise.name.compare(noise.name.size() - 2, 2, "_w") == 0;
    check(under > 0, "a ricochet in water");

    sz::Keys side;
    side.right = true;
    const std::vector<sz::Noise> strafe = listen(mission, player, side, 20);
    check(times(strafe, "a_slave0_strafe_loop") > 0, "the strafe");
    for (const sz::Noise& noise : strafe)
        if (noise.name == "a_slave0_strafe_loop") check(noise.intro == "a_slave0_strafe_intro", "after its intro");
    check(times(listen(mission, player, {}, 10), "a_slave0_strafe_outro") == 0, "no outro, zPlayer reads none");
}

// zPlayer: the fist whistles as it swings and hits where the animation says so; the stomp has no sound of its own.
RE_TEST_DATA(battle_punch_and_stomp_sound_where_they_land) {
    for (const bool stomp : {false, true}) {
        Mission mission(game_dir);
        sz::Player player = at_start(mission);
        mission.skip_opening(player);
        const size_t enemy = beside(mission, 12, player);
        const float health = mission.battle.enemies()[enemy].health;
        sz::Keys press;
        press.stomp = stomp;
        press.fire = !stomp;
        const std::vector<sz::Noise> first = listen(mission, player, press, 1);
        check(times(first, "w_slave0_punch_whiff") == (stomp ? 0 : 1) && times(first, "w_slave0_punch_hit") == 0,
              "no hit yet");
        int step = 1;
        std::vector<sz::Noise> all;
        for (; step < 40 && times(all, "w_slave0_punch_hit") == 0; ++step) {
            check(mission.battle.enemies()[enemy].health == health, "unhurt until it lands");
            const std::vector<sz::Noise> now = listen(mission, player, {}, 1);
            all.insert(all.end(), now.begin(), now.end());
        }
        check(times(all, "w_slave0_punch_hit") == 1 && times(all, "a_slave0_land") == 0, "one hit sound");
        check(stomp ? step > 18 : step > 3, "after " + std::to_string(step) + " steps");
        check(mission.battle.enemies()[enemy].health < health, "and it hurts");
    }
}

// zPlayer looks once more when the fist gets there: who is out of its reach by then is not hit.
RE_TEST_DATA(battle_punch_misses_who_is_gone) {
    Mission mission(game_dir);
    sz::Player player = at_start(mission);
    mission.skip_opening(player);
    const size_t enemy = beside(mission, 28, player);
    const float health = mission.battle.enemies()[enemy].health;
    sz::Keys punch;
    punch.fire = true;
    check(times(listen(mission, player, punch, 1), "w_slave0_punch_whiff") == 1, "it is thrown");
    sz::Keys away;
    away.back = true;
    bool sparks = false;
    for (int step = 0; step < 30; ++step) {
        check(times(listen(mission, player, away, 1), "w_slave0_punch_hit") == 0, "nothing to hit");
        for (const sz::Blast& blast : mission.battle.blasts()) sparks |= blast.model == "w_slave_punchsparks";
    }
    check(sparks && mission.battle.enemies()[enemy].health == health, "only sparks");
}

// zShrieker and zStoneDog: each clicks with its own sound when it is empty and is loaded as it is taken.
RE_TEST_DATA(battle_launchers_sound_when_taken_and_when_empty) {
    Mission mission(game_dir, "m01_b");
    sz::Player player = at_start(mission);
    mission.skip_opening(player);
    sz::Keys launch;
    launch.rockets = true;
    sz::Arms empty = mission.battle.arms();
    empty.ammo[sz::kMissile] = 0;
    mission.battle.carry(empty);
    check(times(listen(mission, player, launch, 5), "w_shrieker_gun_dry") == 1, "a click, once a press");
    const auto& pickups = mission.battle.pickups();
    const auto dog = std::find_if(pickups.begin(), pickups.end(),
                                  [](const sz::Pickup& pickup) { return pickup.model == "w_stonedog_gun"; });
    check(dog != pickups.end(), "a StoneDog lies in m01_b");
    if (dog == pickups.end()) return;
    sz::Player there(dog->position, 0);
    const std::vector<sz::Noise> taken = listen(mission, there, {}, 3);
    check(mission.battle.arms().stone_dog && times(taken, "w_stonedog_gun_reload") == 1, "taken and loaded");
    listen(mission, there, {}, 1);
    check(times(listen(mission, there, launch, 5), "W_SHRIEKER_GUN_DRY") == 1,
          "its own click, spelled as in its table");

    Mission later(game_dir, "M05_A");
    const auto& lying = later.battle.pickups();
    const auto shrieker = std::find_if(lying.begin(), lying.end(),
                                       [](const sz::Pickup& pickup) { return pickup.model == "w_shrieker_gun"; });
    check(shrieker != lying.end(), "a Shrieker lies in m05_a");
    if (shrieker == lying.end()) return;
    sz::Arms dogs = later.battle.arms();
    dogs.stone_dog = true;
    later.battle.carry(dogs);
    sz::Player at(shrieker->position, 0);
    check(times(listen(later, at, {}, 3), "w_shrieker_clip_load") == 1 && !later.battle.arms().stone_dog,
          "taken in place of the StoneDog and loaded");
}

// zCommando: whatever kills one squishes it, and so does the mech that runs into it.
RE_TEST_DATA(battle_commandos_squish) {
    Mission mission(game_dir);
    sz::Battle& battle = mission.battle;
    sz::Player player = at_start(mission);
    battle.send(mission.enemy("h_apc_little_03").waits);
    const auto out = [&] {
        for (size_t i = 0; i < battle.enemies().size(); ++i)
            if (battle.enemies()[i].script == "zcommando" && battle.enemies()[i].there()) return i;
        return battle.enemies().size();
    };
    for (int step = 0; step < 30 * 120 && out() == battle.enemies().size(); ++step)
        battle.step(mission.world, player, {});
    for (const bool stomp : {false, true}) {
        const size_t commando = out();
        check(commando < battle.enemies().size(), "a commando is out");
        if (commando >= battle.enemies().size()) return;
        const sz::Vec3 at = battle.enemies()[commando].position;
        sz::Player mech({at.x + (stomp ? 30.0f : 5.0f), at.y, at.z}, 0);
        sz::Keys keys;
        keys.stomp = stomp;
        int squished = 0;
        for (int step = 0; step < 40 && battle.enemies()[commando].there(); ++step) {
            squished = times(listen(mission, mech, keys, 1), "a_ped_squish");
            keys = {};
        }
        check(!battle.enemies()[commando].there() && squished >= 1, stomp ? "stomped" : "run into");
        check(times(listen(mission, player, {}, 5), "a_ped_squish") == 0, "once");
    }
}

// zTitan (0x10002aa0, 0x10003ac0): the glows of its gun are hidden but for the antic of the rail shot and the slice of
// the blade, the blade's streak shows late in the slice, the launcher's fire only as the streaks leave.
RE_TEST(battle_titan_shows_its_effects) {
    using Parts = std::vector<std::string>;
    const Parts all = {"suck", "swell", "sweep", "a_titan_cluster_fire"};
    for (const char* animation : {"a_titan_idle", "a_titan_walkforward", "a_titan_fireweap_recoil", "a_titan_takehit",
                                  "a_titan_shellup", "a_titan_death"})
        check(sz::ZTitan::unseen(animation, 0) == all, animation);
    check(sz::ZTitan::unseen("a_titan_fireweap_antic", 60) == Parts{"sweep", "a_titan_cluster_fire"}, "the charge");
    check(sz::ZTitan::unseen("a_titan_saberslice", 100) == Parts{"sweep", "a_titan_cluster_fire"}, "the blade glows");
    check(sz::ZTitan::unseen("a_titan_saberslice", 200) == Parts{"a_titan_cluster_fire"}, "and streaks");
    check(sz::ZTitan::unseen("a_titan_shellup_fire_cluster", 0) == Parts{"suck", "swell", "sweep"}, "the launcher");
}

// The gun glows on the screen while the rail shot charges and no more once it is fired: the two glows are quads of less
// than half a unit, the scale keys of the antic make them a hundred times that.
RE_TEST_DATA(battle_titan_gun_glows_as_it_charges) {
    Mission mission(game_dir, "m01_b");
    sz::Battle& battle = mission.battle;
    const sz::Enemy& titan = mission.enemy("h_miniboss_titan");
    const size_t index = static_cast<size_t>(&titan - battle.enemies().data());
    check(titan.skin == 0, "a police titan keeps its first picture");
    const int actor = mission.scene.spawn(titan.model, true);
    mission.scene.skin(actor, titan.skin);
    sz::Window window(L"test", 640, 480);
    const auto renderer = sz::make_renderer(window.handle(), sz::RendererKind::Gdi);
    mission.scene.upload(*renderer);
    sz::Player away = at_start(mission);
    mission.skip_opening(away);
    battle.send(titan.waits);
    sz::Keys fire;
    fire.fire = true;
    for (int step = 0; step < 900 && (titan.coming || titan.waits || battle.fma().running()); ++step)
        battle.step(mission.world, away, battle.fma().running() && step % 2 ? fire : sz::Keys{});
    const float yaw = titan.yaw * 0.0174532925f;
    sz::Player player(
        {titan.position.x + 200 * std::cos(yaw), titan.position.y + 200 * std::sin(yaw), titan.position.z}, 0);
    // How many pixels change when the two glows are taken off the titan as it stands now.
    const auto glowing = [&](const sz::Visual& v) {
        const float turn = v.yaw * 0.0174532925f + 0.6f;
        const sz::Vec3 eye = {v.position.x + 120 * std::cos(turn), v.position.y + 120 * std::sin(turn),
                              v.position.z + 55};
        const sz::Camera camera = sz::camera_at(eye, v.yaw + 0.6f * 57.29578f + 180, -5);
        const auto picture = [&](std::vector<std::string> gone) {
            mission.scene.without(actor, std::move(gone));
            mission.scene.pose(actor, sz::standing(v.position, v.yaw), v.animation, v.time, v.loop);
            sz::Image image;
            if (renderer->begin_frame(0)) {
                mission.scene.draw(*renderer, camera, renderer->width(), renderer->height(), 0);
                renderer->end_frame(&image);
            }
            return image.pixels;
        };
        const std::vector<uint32_t> as_it_is = picture(sz::ZTitan::unseen(v.animation, v.time));
        const std::vector<uint32_t> bare = picture({"suck", "swell", "sweep", "a_titan_cluster_fire"});
        size_t changed = 0;
        for (size_t i = 0; i < as_it_is.size() && i < bare.size(); ++i) changed += as_it_is[i] != bare[i];
        return changed;
    };
    bool charged = false;
    for (int step = 0; step < 900; ++step) {
        sz::Arms arms = battle.arms();
        arms.health = 1000;
        battle.carry(arms);
        battle.step(mission.world, player, {});
        const sz::Visual v = battle.visuals()[index];
        if (!charged && v.animation == "a_titan_fireweap_antic" && v.time >= 112) {
            charged = true;
            const size_t pixels = glowing(v);
            check(pixels > 500, "the gun glows: " + std::to_string(pixels) + " pixels");
        }
        if (charged && v.animation == "a_titan_fireweap_recoil") {
            const size_t pixels = glowing(v);
            return check(pixels == 0, "and is dark after the shot: " + std::to_string(pixels) + " pixels");
        }
    }
    check(false, "no shot seen");
}

// An enemy keeps one livery whatever the clock says, and the flash of its gun grows with its shot and only then.
RE_TEST_DATA(battle_enemies_keep_their_livery_and_flash_as_they_shoot) {
    sz::Window window(L"test", 640, 480);
    const auto renderer = sz::make_renderer(window.handle(), sz::RendererKind::Gdi);
    for (const std::string script : {"zpiranha", "zsentinel1", "ztank"}) {
        // A scene of its own: it remembers the region its camera was last in.
        Mission mission(game_dir, script == "ztank" ? "m01_a" : "m02_a");
        sz::Battle& battle = mission.battle;
        sz::Player away = at_start(mission);
        mission.skip_opening(away);
        // The first of its kind that fires at who stands in front of it.
        size_t index = 0;
        sz::Visual shooter;
        sz::Vec3 seen_from = {};
        const auto fired = [&] { return shooter.over.shot && shooter.over.time < 8; };
        for (size_t i = 0; i < battle.enemies().size() && !fired(); ++i) {
            const sz::Enemy& enemy = battle.enemies()[i];
            if (enemy.script != script) continue;
            if (enemy.waits) battle.send(enemy.waits);
            if (!enemy.there()) continue;
            const float yaw = enemy.yaw * 0.0174532925f;
            sz::Player player(
                {enemy.position.x + 150 * std::cos(yaw), enemy.position.y + 150 * std::sin(yaw), enemy.position.z},
                enemy.yaw + 180);
            for (int step = 0; step < 900 && !fired(); ++step) {
                sz::Arms arms = battle.arms();
                arms.health = 1000;
                battle.carry(arms);
                battle.step(mission.world, player, {});
                index = i;
                shooter = battle.visuals()[i];
                seen_from = player.position();
            }
        }
        check(fired(), script + " fires with its flash");
        if (!fired()) return;
        const sz::Enemy& enemy = battle.enemies()[index];
        const int kept = mission.scene.spawn(enemy.model), runs = mission.scene.spawn(enemy.model);
        if (enemy.skin >= 0) mission.scene.skin(kept, enemy.skin);
        mission.scene.upload(*renderer);
        // From where it saw its target, nearer: nothing is between them.
        const sz::Vec3 at = shooter.position;
        const sz::Vec3 way = {seen_from.x - at.x, seen_from.y - at.y, seen_from.z - at.z};
        const sz::Camera camera = sz::camera_at({at.x + 0.6f * way.x, at.y + 0.6f * way.y, at.z + 0.6f * way.z + 25},
                                                std::atan2(-way.y, -way.x) * 57.29578f, 0);
        const sz::Model* body = mission.scene.model(enemy.model);
        const std::string still = body ? body->first_animation : std::string();
        const auto picture = [&](int actor, const sz::Overlay& over, double seconds) {
            mission.scene.pose(actor, sz::standing(at, shooter.yaw), still, 0, true, {}, over);
            sz::Image image;
            if (renderer->begin_frame(0)) {
                mission.scene.draw(*renderer, camera, renderer->width(), renderer->height(), seconds);
                renderer->end_frame(&image);
            }
            mission.scene.hide(actor);
            return image.pixels;
        };
        const auto differ = [](const std::vector<uint32_t>& a, const std::vector<uint32_t>& b) {
            size_t changed = 0;
            for (size_t i = 0; i < a.size() && i < b.size(); ++i) changed += a[i] != b[i];
            return changed;
        };
        if (script != "ztank") {  // it has one picture only
            // The level's own screens change too, the same in both pictures.
            const size_t held = differ(picture(kept, {}, 0), picture(kept, {}, 1.0 / 15));
            const size_t strobed = differ(picture(runs, {}, 0), picture(runs, {}, 1.0 / 15));
            check(strobed > held + 100, script + " keeps its livery: " + std::to_string(held) + " of " +
                                            std::to_string(strobed) + " pixels change");
        }
        size_t most = 0;
        for (int tick = 0; tick < 48; tick += 2) {
            sz::Overlay flash = shooter.over, bare = shooter.over;
            flash.time = bare.time = static_cast<float>(tick);
            bare.shot = false;
            most = std::max(most, differ(picture(kept, flash, 0), picture(kept, bare, 0)));
        }
        check(most > 30, script + " flashes: " + std::to_string(most) + " pixels");
        sz::Overlay done = shooter.over;
        done.time = 1000;
        check(differ(picture(kept, done, 0), picture(kept, {}, 0)) == 0, script + " is as before after it");
    }
}

// A turret is spawned with scale keys: its fire animation blows up the flash, standing it is as without them.
RE_TEST_DATA(battle_turret_flashes_only_as_it_fires) {
    sz::Window window(L"test", 640, 480);
    const auto renderer = sz::make_renderer(window.handle(), sz::RendererKind::Gdi);
    Mission mission(game_dir, "m03_b");
    const sz::Enemy* turret = nullptr;
    for (const sz::Enemy& enemy : mission.battle.enemies())
        if (enemy.script == "zturret") turret = &enemy;
    check(turret != nullptr, "there is a turret");
    if (!turret) return;
    const int grows = mission.scene.spawn(turret->model, true), rests = mission.scene.spawn(turret->model);
    mission.scene.upload(*renderer);
    const sz::Vec3 at = turret->position;
    const auto picture = [&](int actor, const char* animation, float ticks) {
        mission.scene.pose(actor, sz::standing(at, 0), animation, ticks, false);
        sz::Image image;
        if (renderer->begin_frame(0)) {
            mission.scene.draw(*renderer, sz::camera_at({at.x + 120, at.y + 40, at.z + 40}, 198, -12),
                               renderer->width(), renderer->height(), 0);
            renderer->end_frame(&image);
        }
        mission.scene.hide(actor);
        return image.pixels;
    };
    size_t most = 0;
    for (int tick = 0; tick < 30; tick += 2) {
        const auto a = picture(grows, "a_plasmaturret_fire", static_cast<float>(tick));
        const auto b = picture(rests, "a_plasmaturret_fire", static_cast<float>(tick));
        size_t changed = 0;
        for (size_t i = 0; i < a.size() && i < b.size(); ++i) changed += a[i] != b[i];
        most = std::max(most, changed);
    }
    check(most > 30, "it flashes: " + std::to_string(most) + " pixels");
    check(picture(grows, "a_plasmaturret_pop up", 1000) == picture(rests, "a_plasmaturret_pop up", 1000),
          "standing there is no flash");
}

// zTitan: one that waits in the air drops when its number comes and lands with a thud.
RE_TEST_DATA(battle_titan_drops_and_lands) {
    Mission mission(game_dir, "M07_A");
    sz::Battle& battle = mission.battle;
    sz::Player away({0, 0, 5000}, 0);
    const char* const name = "h_city_titan_02";
    const size_t index = static_cast<size_t>(&mission.enemy(name) - battle.enemies().data());
    const float high = mission.enemy(name).position.z;
    mission.skip_opening(away);
    for (int i = 0; i < 30; ++i) battle.step(mission.world, away, {});
    check(mission.enemy(name).position.z == high, "it hangs there until then");
    battle.send(137);
    int landed = -1, thuds = 0;
    float last = high;
    for (int step = 0; step < 300; ++step) {
        battle.step(mission.world, away, {});
        const float now = mission.enemy(name).position.z;
        const std::string animation = battle.visuals()[index].animation;
        if (now < last && landed < 0) check(animation == "a_titan_fall" || animation == "a_titan_land", animation);
        last = now;
        for (const sz::Noise& noise : battle.noises()) {
            if (noise.name != "a_sentinel_land_heavy") continue;
            ++thuds;
            landed = step;
            check(animation == "a_titan_land" && noise.at.z == now, "where it lands: " + animation);
        }
    }
    check(thuds == 1, "one thud: " + std::to_string(thuds));
    // Onto the roof 99.5 below, every step 20 / 120 * 4 units faster.
    check(high - last > 99 && high - last < 100, "down by " + std::to_string(high - last));
    check(landed >= 15 && landed <= 17, "after " + std::to_string(landed) + " steps");
    check(battle.visuals()[index].animation != "a_titan_land", "and then it is up");
}

// Shoots the gunship down and tells what was heard until then.
std::vector<sz::Noise> shot_down(Mission& mission, const sz::Enemy& ship) {
    std::vector<sz::Noise> heard;
    for (int step = 0; step < 90 && ship.dead < 0; ++step) {
        shoot_at(mission, ship.middle());
        heard.insert(heard.end(), mission.battle.noises().begin(), mission.battle.noises().end());
    }
    check(ship.dead >= 0, "shot");
    return heard;
}

// zHyena: what a gunship loads is word 12 of its values, word 9 is the group it is after. The bombers of m07_b have
// no torpedoes' or bombs' kit, two gunships of m15_a have the torpedoes'.
RE_TEST_DATA(battle_gunships_sound_as_their_kit_says) {
    {
        Mission mission(game_dir, "M07_B");
        sz::Player player = at_start(mission);
        mission.skip_opening(player);
        mission.battle.send(288);
        listen(mission, player, {}, 30);
        const sz::Enemy& ship = mission.enemy("h_b2_hyena_01");
        check(ship.there(), "it is on its way");
        const std::vector<sz::Noise> heard = shot_down(mission, ship);
        check(times(heard, "e_explosion_small_0") > 0 && times(heard, "e_explosion_generic_01") == 0, "as any car");
    }
    Mission mission(game_dir, "m15_a");
    sz::Player player = at_start(mission);
    mission.skip_opening(player);
    mission.battle.send(112);
    listen(mission, player, {}, 30);
    const sz::Enemy& ship = mission.enemy("h_flyby_hyena01");
    check(ship.there(), "it is on its way");
    const std::vector<sz::Noise> heard = shot_down(mission, ship);
    check(times(heard, "e_explosion_generic_01") > 0 && times(heard, "e_explosion_small_0") == 0, "its own sound");
}

// zHyena with torpedoes (word 11: 1) and bombs (2), which no level arms one with: the bomber of m07_b given them and
// guns_on and guns_off on its path. Damage, speed and fall of the bombs are those of SlaveZero.dat.
void check_weapon(const std::string& game_dir, uint32_t weapon) {
    const bool bombs = weapon == 2;
    const std::string what = bombs ? "bombs: " : "torpedoes: ";
    const std::string bullet = bombs ? "w_hyena_bomb_bullet" : "w_torpedo_bullet";
    constexpr float kOn = 100, kOff = 400;  // ticks on the path
    Mission mission(game_dir, "M07_B", [&](sz::Scene& scene, std::vector<sz::Instance>& moving) {
        for (sz::Instance& instance : moving) {
            if (instance.object != "h_b2_hyena_01") continue;
            for (const size_t at : {11, 12}) std::memcpy(instance.properties.data() + at * 4, &weapon, 4);
            const std::string name = sz::lower(reinterpret_cast<const char*>(instance.properties.data() + 72));
            const sz::Instance* path = scene.find(name);
            if (!path) throw std::runtime_error("no path " + name);
            sz::Model& model = const_cast<sz::Model&>(*scene.model(path->name));
            auto& track = const_cast<sz::Model*>(sz::animated_part(model))->tracks.begin()->second;
            track.events.push_back({kOn, "guns_on"});
            track.events.push_back({kOff, "guns_off"});
        }
    });
    sz::Battle& battle = mission.battle;
    sz::Player player = at_start(mission);
    mission.skip_opening(player);
    battle.send(288);
    const sz::Enemy& ship = mission.enemy("h_b2_hyena_01");
    std::vector<sz::Noise> heard;
    std::vector<sz::Shot> fired;
    std::vector<float> when;  // ticks on the path
    float flew = 0, hurt = 0;
    for (int step = 0; step < 300; ++step) {
        const std::vector<sz::Noise> now = listen(mission, player, {}, 1);
        heard.insert(heard.end(), now.begin(), now.end());
        for (const sz::Shot& shot : battle.shots())
            if (shot.model == bullet && shot.age == 1) {
                fired.push_back(shot);
                when.push_back(static_cast<float>(step + 1) * 4);
                if (hurt != 0) continue;
                // The mech in its way for the next step.
                sz::Player there({shot.position.x + shot.velocity.x, shot.position.y + shot.velocity.y,
                                  shot.position.z + shot.velocity.z + shot.gravity - 35},
                                 0);
                const float before = battle.arms().health;
                battle.step(mission.world, there, {});
                hurt = before - battle.arms().health;
                break;
            }
        if (ship.there()) flew = static_cast<float>(step + 1) * 4;
    }
    check(flew > kOff + 100, what + "still flying after guns_off, to " + std::to_string(flew));
    check(fired.size() >= 2, what + "fired " + std::to_string(fired.size()));
    if (fired.empty()) return;
    check(when.front() >= kOn && when.back() < kOff,
          what + "from " + std::to_string(when.front()) + " to " + std::to_string(when.back()));
    const sz::Shot& first = fired.front();
    check(first.damage == 20 && hurt == 20, what + "damage " + std::to_string(hurt));
    check(first.splash == (bombs ? 0 : 10) && first.splash_radius == (bombs ? 0 : 20), what + "around it");
    check(std::fabs(first.gravity - (bombs ? -0.16f : -4.2f)) < 0.001f,
          what + "falls " + std::to_string(first.gravity));
    // One step old: the speed it left with and one step of the fall.
    const float speed = bombs ? 8.0f : 18.0f;
    const float left_with = std::sqrt(first.velocity.x * first.velocity.x + first.velocity.y * first.velocity.y +
                                      std::pow(first.velocity.z - first.gravity, 2.0f));
    check(std::fabs(left_with - speed) < 0.01f, what + "speed " + std::to_string(left_with));
    check(times(heard, "w_firestreak_gun_fire") == (bombs ? 0 : static_cast<int>(fired.size())), what + "its sound");
}

RE_TEST_DATA(battle_gunship_torpedoes) {
    check_weapon(game_dir, 1);
}

RE_TEST_DATA(battle_gunship_bombs) {
    check_weapon(game_dir, 2);
}

// How far a shot is off the line to a point, in degrees.
float off(const sz::Shot& shot, const sz::Vec3& point) {
    const sz::Vec3 to = {point.x - shot.position.x, point.y - shot.position.y, point.z - shot.position.z};
    const float length = std::sqrt(to.x * to.x + to.y * to.y + to.z * to.z);
    const float fast = std::sqrt(shot.velocity.x * shot.velocity.x + shot.velocity.y * shot.velocity.y +
                                 shot.velocity.z * shot.velocity.z);
    const float cosine =
        (shot.velocity.x * to.x + shot.velocity.y * to.y + shot.velocity.z * to.z) / std::max(length * fast, 1e-3f);
    return std::acos(std::min(cosine, 1.0f)) * 57.29578f;
}

// zHyena set on an attack group (word 0 = 2, group in word 9): the bombers of m07_b go for the bridge of group 2 and
// for the player only once it is gone. Their own paths blow it up (trigger_1101).
RE_TEST_DATA(battle_bombers_go_for_their_group) {
    Mission mission(game_dir, "M07_B");
    sz::Battle& battle = mission.battle;
    sz::Player player = at_start(mission);
    mission.skip_opening(player);
    const sz::Prop* bridge = nullptr;
    for (const sz::Prop& prop : battle.props())
        if (prop.group == 2) bridge = &prop;
    check(bridge && !bridge->gone, "the bridge stands");
    if (!bridge) return;
    for (const uint32_t number : {288, 289, 290}) battle.send(number);
    // The mech stands just past the bridge's place, ahead of the bombers as they come.
    sz::Player there({bridge->at.x, bridge->at.y - 30, bridge->at.z}, 0);
    const sz::Vec3 mech = {there.position().x, there.position().y, there.position().z + 35};
    int before = 0, after = 0, astray = 0;
    for (int step = 0; step < 200; ++step) {
        battle.step(mission.world, there, {});
        for (const sz::Shot& shot : battle.shots()) {
            if (shot.model != "w_firestreak_bullet" || shot.age != 1 || shot.mine) continue;
            ++(bridge->gone ? after : before);
            // Nearer the line to its target than to the other one, however it spreads.
            astray += (off(shot, mech) < off(shot, bridge->at)) != bridge->gone;
        }
    }
    check(bridge->gone, "the bridge is gone");
    check(before > 0 && after > 0,
          "streaks before and after: " + std::to_string(before) + ", " + std::to_string(after));
    check(astray == 0, "not at their target: " + std::to_string(astray));
}

// A destructible answers the group query too (word 32): the two arbiters of m08_a (zPiranha, word 42 = 45) shoot at
// "shootme" and at the mech only once it is gone. No level takes it away, so the test gives it a number that does.
RE_TEST_DATA(battle_besiegers_go_for_a_destructible) {
    Mission mission(game_dir, "M08_A", [](sz::Scene&, std::vector<sz::Instance>& moving) {
        const uint32_t falls_to = 9999;
        for (sz::Instance& instance : moving)
            if (instance.object == "shootme") std::memcpy(&instance.properties.at(3 * 4), &falls_to, 4);
    });
    sz::Battle& battle = mission.battle;
    sz::Player player = at_start(mission);
    mission.skip_opening(player);
    const sz::Instance* shootme = mission.scene.find("shootme");
    check(shootme != nullptr, "shootme is there");
    if (!shootme) return;
    const sz::Vec3 thing = {shootme->matrix.m[12], shootme->matrix.m[13], shootme->matrix.m[14]};
    const sz::Vec3 first = mission.enemy("h_arbiter_23").position;
    sz::Player there({first.x - 250, first.y, first.z - 35}, 0);
    sz::Vec3 mech = {there.position().x, there.position().y, there.position().z + 35};
    const auto shots = [&](int& at_thing, int& at_mech) {
        for (int step = 0; step < 300; ++step) {
            battle.step(mission.world, there, {});
            for (const sz::Shot& shot : battle.shots()) {
                if (shot.mine || shot.age != 1) continue;
                bool theirs = false;
                for (const char* name : {"h_arbiter_23", "h_arbiter_24"}) {
                    const sz::Vec3 from = mission.enemy(name).position;
                    theirs |= std::hypot(shot.position.x - from.x, shot.position.y - from.y) < 80;
                }
                if (theirs) ++(off(shot, thing) < off(shot, mech) ? at_thing : at_mech);
            }
        }
    };
    battle.send(1192);
    int at_thing = 0, at_mech = 0;
    shots(at_thing, at_mech);
    check(at_thing > 0 && at_mech == 0,
          "while it stands: " + std::to_string(at_thing) + " at it, " + std::to_string(at_mech) + " at the mech");
    battle.send(9999);
    // They have walked up to it, between walls: the mech comes to a place near one of them that it sees.
    const sz::Enemy& arbiter = mission.enemy("h_arbiter_23");
    const sz::Vec3 eye = {arbiter.position.x, arbiter.position.y, arbiter.position.z + arbiter.height * 0.8f};
    for (int turn = 0; turn < 16; ++turn) {
        const float angle = static_cast<float>(turn) * 0.39f;
        mech = {eye.x + 150 * std::cos(angle), eye.y + 150 * std::sin(angle), arbiter.position.z};
        if (mission.world.ray(eye, mech) >= 1) break;
    }
    check(mission.world.ray(eye, mech) >= 1, "a place it sees");
    there = sz::Player({mech.x, mech.y, mech.z - 35}, 0);
    battle.step(mission.world, there, {});
    for (int i = 0; i < 30; ++i) battle.step(mission.world, there, {});  // what is in the air
    at_thing = at_mech = 0;
    shots(at_thing, at_mech);
    check(at_thing == 0 && at_mech > 0,
          "once it is gone: " + std::to_string(at_thing) + " at it, " + std::to_string(at_mech) + " at the mech");
}

// zHyena fires within its range (word 14, a float: 300 here) and within 45 degrees of its nose, not behind itself.
RE_TEST_DATA(battle_gunship_fires_only_ahead) {
    const auto streaks = [&](float along) {
        Mission mission(game_dir, "M07_B");
        sz::Battle& battle = mission.battle;
        sz::Player player = at_start(mission);
        mission.skip_opening(player);
        battle.send(1101);  // no bridge: the player is its target
        battle.send(288);
        const sz::Enemy& ship = mission.enemy("h_b2_hyena_01");
        sz::Player there = player;
        int out = 0;
        // The first half of its way, over the bridge.
        for (int step = 0; step < 100; ++step) {
            const float fast = std::max(std::hypot(ship.velocity.x, ship.velocity.y), 1e-3f);
            there = sz::Player({ship.position.x + ship.velocity.x / fast * along,
                                ship.position.y + ship.velocity.y / fast * along, ship.position.z - 35},
                               0);
            battle.step(mission.world, there, {});
            for (const sz::Shot& shot : battle.shots())
                out += shot.model == "w_firestreak_bullet" && shot.age == 1 && !shot.mine;
        }
        return out;
    };
    const int ahead = streaks(150), behind = streaks(-150), beyond = streaks(400);
    check(ahead > 0, "ahead: " + std::to_string(ahead));
    check(behind == 0, "behind: " + std::to_string(behind));
    check(beyond == 0, "out of range: " + std::to_string(beyond));
}

// zHover: four of them fly over m01_a, heard within 500; one that is hit tumbles, burns, blows up and comes again.
RE_TEST_DATA(battle_hovercars_rush_by) {
    Mission mission(game_dir);
    sz::Battle& battle = mission.battle;
    sz::Player player = at_start(mission);
    mission.skip_opening(player);
    std::vector<size_t> cars;
    for (size_t i = 0; i < battle.movers().size(); ++i)
        if (battle.movers()[i].hover) cars.push_back(i);
    check(cars.size() == 4, "hovercars: " + std::to_string(cars.size()));
    if (cars.empty()) return;
    const size_t car = cars[0];
    const auto rushes = [&] {
        int out = 0;
        for (const sz::Noise& noise : battle.noises())
            out += noise.name == "v_hovercar_A_doppler" && noise.loop == 5000 + static_cast<int>(car);
        return out;
    };
    const auto step_at = [&](float away) {
        const sz::Vec3 at = battle.movers()[car].position;
        sz::Player listener({at.x + away, at.y, at.z}, 0);
        battle.step(mission.world, listener, {});
    };
    step_at(0);
    const sz::Vec3 from = battle.movers()[car].position;
    step_at(300);
    const sz::Mover& flying = battle.movers()[car];
    check(rushes() == 1, "heard close by");
    const float gone = std::hypot(flying.position.x - from.x, flying.position.y - from.y);
    check(gone > 0.1f && gone < 60, "it moves: " + std::to_string(gone));
    check(std::fabs(std::remainder(
              std::atan2(flying.position.y - from.y, flying.position.x - from.x) * 57.29578f - flying.yaw, 360.0f)) < 1,
          "nose first");
    step_at(700);
    check(rushes() == 0, "not from far away");

    for (int step = 0; step < 90 && flying.dead < 0; ++step) shoot_at(mission, flying.position);
    check(flying.dead >= 0, "shot");
    check(flying.wreck() == "v_hovercar_a_dead" || flying.wreck() == "v_hovercar_b_dead", "its " + flying.wreck());
    int burning = 0, blown = 0, back = -1;
    const sz::Piece& piece = flying.piece;
    float threw_from = 0;
    for (int step = 0; step < 700 && back < 0; ++step) {
        if (piece.left > 0 && threw_from == 0) threw_from = piece.position.z;
        step_at(100);
        for (const sz::Blast& blast : battle.blasts()) {
            burning += blast.model == "e_explosion_aircar_01";
            blown += blast.model == "e_explosion_aircar";
        }
        check(flying.dead < 0 || rushes() == 0, "a shot one does not rush by");
        if (flying.dead < 0) back = step;
    }
    check(burning > 0 || back < 160, "it burns, unless it blew up at once");
    check(blown > 0, "it blew up");
    check(back > 0, "and flies again after " + std::to_string(back) + " steps");
    // Its wreck flies off and is drawn for as long as it lasts.
    float floor = -1e9f;
    mission.world.floor(piece.position.x, piece.position.y, piece.position.z + 1, 4, floor);
    check(piece.left > 0 && piece.position.z <= threw_from && piece.position.z - floor < 5,
          "landed, " + std::to_string(piece.position.z - floor) + " over the floor");
    const auto drawn = [&] {
        int out = 0;
        for (const sz::Visual& v : battle.visuals())
            out += v.shown && v.position.x == piece.position.x && v.position.y == piece.position.y &&
                   v.position.z == piece.position.z;
        return out;
    };
    check(drawn() == 1, "seen");
    for (int step = 0; step < 660 && piece.left > 0; ++step) step_at(100);
    check(piece.left == 0 && drawn() == 0, "gone");
}

// zPlayer and wHud: a click for a new kind of target, tracking, the lock after a while; hurt, the mech groans.
RE_TEST_DATA(battle_visor_sounds_on_an_enemy) {
    Mission mission(game_dir);
    sz::Player player = at_start(mission);
    mission.skip_opening(player);
    const size_t enemy = beside(mission, 12, player);
    const auto step = [&] {
        aim_at(mission.world, player, mission.battle.enemies()[enemy].middle());
        mission.battle.step(mission.world, player, {});
        return mission.battle.noises();
    };
    const std::vector<sz::Noise> first = step();
    check(times(first, "i_hud_reticule_switch") == 1 && times(first, "i_hud_reticule_track") == 1, "found one");
    int steps = 1;
    while (steps < 30 && times(step(), "i_hud_reticule_lock") == 0) ++steps;
    check(steps >= 15 && steps <= 17, "locked after " + std::to_string(steps) + " steps");
    sz::Player elsewhere({0, 0, 5000}, 0);
    mission.battle.step(mission.world, elsewhere, {});
    check(times(mission.battle.noises(), "i_hud_reticule_switch") == 1 &&
              times(mission.battle.noises(), "i_hud_reticule_lock") == 0,
          "lost it");

    check(times(listen(mission, player, {}, 150), "a_slave0_hit_0") > 0, "the mech is hit");
    sz::Arms hurt = mission.battle.arms();
    check(times(listen(mission, player, {}, 1), "i_hud_health_warn") == 0, "no warning yet");
    hurt.health = 15;
    mission.battle.carry(hurt);
    check(times(listen(mission, player, {}, 3), "i_hud_health_warn") == 3, "the warning goes on");
}

// zDoor, a jaw gate: intro, loop while it moves, outro. zPickup and zDestructible: orbs and machines hum.
RE_TEST_DATA(battle_doors_orbs_and_machines_sound) {
    Mission mission(game_dir);
    const sz::Instance* at = mission.scene.find("trigger_door_chunk");
    check(at != nullptr, "trigger_door_chunk");
    if (!at) return;
    sz::Player player({at->matrix.m[12], at->matrix.m[13], at->matrix.m[14]}, 0);
    mission.skip_opening(player);
    const std::vector<sz::Noise> heard = listen(mission, player, {}, 150);
    check(times(heard, "e_swr_door_jaw_open_loop") > 0 && times(heard, "e_swr_door_jaw_open_outro") == 1 &&
              times(heard, "e_swr_door_jaw_close") == 0 && times(heard, "e_swr_door_aperture") == 0,
          "the gate opens: " + std::to_string(times(heard, "e_swr_door_jaw_open_loop")) + " loop steps, " +
              std::to_string(times(heard, "e_swr_door_jaw_open_outro")) + " outro");
    for (const sz::Noise& noise : heard)
        if (noise.name == "e_swr_door_jaw_open_loop") check(noise.intro == "e_swr_door_jaw_open_intro", "its intro");
    check(times(heard, "P_HEALTH_IDLE_LOOP") > 0, "a health orb");
    check(times(heard, "m_m1_generator3_hum") > 0, "a generator");
}

// zTraffic: a car hoots once when the player is ahead of it and close.
RE_TEST_DATA(battle_a_car_hoots_at_who_is_in_its_way) {
    Mission mission(game_dir, "m01_b");
    sz::Battle& battle = mission.battle;
    sz::Player away({0, 0, 5000}, 0);
    for (int i = 0; i < 30; ++i) battle.step(mission.world, away, {});
    size_t car = battle.movers().size();
    for (size_t i = 0; i < battle.movers().size(); ++i)
        if (!battle.movers()[i].walker) car = i;
    check(car < battle.movers().size(), "a car");
    if (car >= battle.movers().size()) return;
    const sz::Mover before = battle.movers()[car];
    const float radians = before.yaw * 3.14159265f / 180;
    sz::Player ahead(
        {before.position.x + std::cos(radians) * 45, before.position.y + std::sin(radians) * 45, before.position.z}, 0);
    int hoots = 0;
    for (int i = 0; i < 5; ++i) {
        battle.step(mission.world, ahead, {});
        for (const sz::Noise& noise : battle.noises())
            hoots += noise.name.rfind("v_car_", 0) == 0 && noise.name.find("_honk") != std::string::npos &&
                     std::hypot(noise.at.x - before.position.x, noise.at.y - before.position.y) < 60;
    }
    check(hoots == 1, "once: " + std::to_string(hoots));
}

// A player who stands still beside an enemy of the eleventh mission does not get out.
RE_TEST_DATA(battle_the_eleventh_mission_can_be_lost) {
    Mission mission(game_dir, "m11_a");
    sz::Player opening = at_start(mission);
    mission.skip_opening(opening);
    sz::Player player = at_start(mission);
    check(beside(mission, 200, player) < mission.battle.enemies().size(), "an enemy to stand beside");
    for (int i = 0; i < 30 * 600 && !mission.battle.dead(); ++i) listen(mission, player, {}, 1);
    check(mission.battle.dead(), "the enemy shoots the player down");
    listen(mission, player, {}, 30 * 10);  // the wreck lies a while before a key counts
    sz::Keys fire;
    fire.fire = true;
    listen(mission, player, fire, 1);
    check(mission.battle.outcome() == sz::Outcome::Lost, "the mission is lost");
}

// Nobody guards the endoskeleton: the sentinels sent after it shoot it to pieces. They are military ones, one rocket
// every few seconds, and it is soon up the lift: it starts with 30 of its 90 health.
RE_TEST_DATA(battle_a_lost_endoskeleton_loses_the_twelfth_mission) {
    Mission mission(game_dir, "m12_a", [](sz::Scene&, std::vector<sz::Instance>& moving) {
        const float health = 30;
        for (sz::Instance& object : moving)
            if (object.name == "h_slaveskeleton07") std::memcpy(&object.properties.at(64), &health, 4);
    });
    harden(mission);
    sz::Player player = at_start(mission);
    mission.skip_opening(player);
    mission.battle.send(4710);  // h_slaveskeleton07 sets off
    mission.battle.send(200);   // and the two sentinels sent after it wake
    mission.battle.send(201);
    for (int i = 0; i < 30 * 600 && mission.battle.outcome() == sz::Outcome::Playing; ++i) {
        player.step(mission.world, {});
        mission.battle.step(mission.world, player, {});
    }
    check(came(mission.battle, 2345), "the endoskeleton is destroyed");
    check(mission.battle.outcome() == sz::Outcome::Lost, "the mission is lost");
    check(!mission.battle.dead(), "with the player alive");
}

// What the code bursts by name has to be among the effects that are loaded with a level.
RE_TEST(battle_named_effects_are_loaded) {
    const std::vector<std::string> names = sz::Battle::effect_models();
    for (const char* name : {"e_explosion_default", "w_valhalla_separation"})
        check(std::find(names.begin(), names.end(), name) != names.end(), std::string("loaded: ") + name);
}

// A gun that is missing in the list crashes the frame that draws it.
RE_TEST(battle_every_player_gun_is_loaded) {
    const std::set<std::string> loaded(std::begin(sz::kPlayerGuns), std::end(sz::kPlayerGuns));
    for (int bits = 0; bits < 1 << 11; ++bits) {
        sz::Arms arms;
        bool* const flags[] = {&arms.slug_gun, &arms.siege, &arms.cyclone, &arms.iron_roar, &arms.plasma,  &arms.dmat,
                               &arms.beam,     &arms.rail,  &arms.burst,   &arms.zulu,      &arms.valhalla};
        for (int i = 0; i < 11; ++i) *flags[i] = (bits >> i & 1) != 0;
        for (const bool stone_dog : {false, true}) {
            arms.stone_dog = stone_dog;
            for (const std::string model : {arms.ballistic(), arms.energy(), arms.launcher()})
                check(model.empty() || loaded.count(model) != 0, "loaded: " + model);
        }
    }
}
