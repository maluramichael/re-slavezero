// The fight of the first mission in the engine alone, no window: the rules one by one, then the autopilot against all
// its enemies with the keys and the mouse.
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "assets/zip.h"
#include "game/autopilot.h"
#include "game/battle.h"
#include "game/collision.h"
#include "game/controls.h"
#include "game/messages.h"
#include "game/wcamera.h"
#include "game/whud.h"
#include "re/test.h"
#include "scene/scene.h"

using re::test::check;

namespace {

// The first mission as the engine plays it, without a window.
struct Mission {
    explicit Mission(const std::string& game_dir)
        : scene(game_dir, "m01_a", "", sz::battle_moves),
          world(scene.solid()),
          battle(
              tables(game_dir), scene.moving(), [this](const std::string& model) { return scene.box(model); },
              [this](const std::string& name) { return scene.find(name); }, scene.placed(),
              [this](const std::string& name) { return scene.model(name); }) {
        battle.enter(
            world, [this](size_t object) { return scene.solid_of(object); },
            [this](const std::string& model) { return scene.balls(model); },
            [this](size_t object) { return scene.ruin_of(object); });
    }
    static sz::Dat tables(const std::string& game_dir) {
        sz::ZipArchive archive(game_dir + "/Data/dat.zip");
        return sz::read_dat(archive.read("SlaveZero.dat"));
    }
    const sz::Enemy& enemy(const std::string& name) const {
        for (const sz::Enemy& e : battle.enemies())
            if (e.name == name) return e;
        throw std::runtime_error("no enemy " + name);
    }
    // The player is put into the ball of a trigger and stays there for that many steps.
    void walk_in(const std::string& trigger, int steps) {
        const sz::Instance* at = scene.find(trigger);
        if (!at) throw std::runtime_error("no trigger " + trigger);
        sz::Player player({at->matrix.m[12], at->matrix.m[13], at->matrix.m[14]}, 0);
        for (int i = 0; i < steps; ++i) battle.step(world, player, {});
    }

    sz::Scene scene;
    sz::World world;
    sz::Battle battle;
};

}  // namespace

RE_TEST_DATA(battle_autopilot_beats_m01_a) {
    Mission mission(game_dir);
    sz::Scene& scene = mission.scene;
    sz::World& world = mission.world;
    sz::Battle& battle = mission.battle;
    const sz::Instance* start = scene.find("player_start_1");
    check(start != nullptr, "start of the player");
    if (!start) return;
    check(battle.enemies().size() == 39 && battle.pickups().size() == 51,
          "enemies and pickups of the mission: " + std::to_string(battle.enemies().size()) + " " +
              std::to_string(battle.pickups().size()));

    check(scene.balls("v_m99_live").size() == 1 && std::abs(scene.balls("v_m99_live")[0].radius - 23.4f) < 0.1f,
          "the tank is in the way with one ball of 23.4");
    const sz::Controls controls("", true);
    sz::Autopilot pilot(controls);
    sz::Player player(start->matrix);
    player.step(world, {});
    // One piranha stands outside the level, over nothing, where no walk, jump or shot gets to it. Three hyenas wait
    // for a number nothing in this section sends.
    const auto beatable = [](const sz::Enemy& enemy) {
        return enemy.name != "h_a_piranha24" && enemy.name != "h_v_hyena07" && enemy.name != "h_v_hyena08" &&
               enemy.name != "h_v_hyena09";
    };
    const auto left = [&] {
        size_t count = 0;
        for (const sz::Enemy& enemy : battle.enemies()) count += enemy.dead < 0 && beatable(enemy);
        return count;
    };
    int step = 0;
    size_t alive = battle.alive();
    for (; step < 30 * 60 * 20 && left() > 0 && !pilot.given_up(); ++step) {
        const sz::Pad pad = pilot.step(world, player, battle);
        player.look(controls.yaw(pad.dx), controls.pitch(pad.dy));
        const sz::Keys keys = battle.dead() ? sz::Keys{} : controls.keys(pad.held);
        player.step(world, keys);
        battle.step(world, player, keys);
        if (battle.alive() != alive || step % 900 == 0) {
            alive = battle.alive();
            const sz::Vec3& p = player.position();
            std::printf("  %5.1f s: %zu enemies, health %.0f, ammo %d %d %d, deaths %d, at %.0f %.0f %.0f\n",
                        static_cast<double>(step) / 30, alive, battle.arms().health, battle.arms().ammo[0],
                        battle.arms().ammo[1], battle.arms().ammo[2], battle.deaths(), p.x, p.y, p.z);
        }
    }
    for (const sz::Enemy& enemy : battle.enemies())
        if (enemy.dead < 0)
            std::printf("  left: %s %s at %.0f %.0f %.0f waits %u away %d\n", enemy.script.c_str(), enemy.name.c_str(),
                        enemy.position.x, enemy.position.y, enemy.position.z, enemy.waits, enemy.away);
    check(left() == 0, "all enemies beaten, the hyenas among them: " + std::to_string(left()) + " left");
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
    // A place to stand from which the camera sees it.
    const sz::Vec3 middle = house->middle();
    sz::Player player({0, 0, 0}, 0);
    bool found = false;
    for (int way = 0; way < 64 && !found; ++way) {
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
        found = house->holds(battle.aim(mission.world, player).point, 3);
    }
    check(found, "a spot to shoot at " + name);
    check(!battle.wanted(*inside), "shut inside");
    sz::Keys keys;
    keys.rockets = true;
    const size_t changes = battle.changes();
    for (int i = 0; i < 30 * 20 && !house->gone; ++i) battle.step(mission.world, player, keys);
    check(house->gone && battle.changes() > changes, name + " fell");
    check(battle.wanted(*inside), "what it held can be taken");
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

// Without game data: a floor, a piranha in front of the player and two things to pick up.
RE_TEST(battle_weapons_on_a_floor) {
    const auto lying = [](const char* model, const char* script, float x) {
        sz::Instance out;
        out.name = model;
        out.script = script;
        out.matrix.m[0] = out.matrix.m[5] = out.matrix.m[10] = out.matrix.m[15] = 1;
        out.matrix.m[12] = x;
        return out;
    };
    const std::vector<sz::Instance> moving = {lying("piranha", "zpiranha", 30), lying("p_ammo_missile", "zpickup", 0),
                                              lying("w_plasma200_gun", "zplasma200", 0)};
    // Values made up for this test; the game's own stay in the installation.
    sz::Dat dat;
    const auto put = [&](const char* section, std::initializer_list<const char*> keys, const char* value) {
        for (const char* key : keys) dat[section][key] = value;
    };
    put("zAvenger", {"BulletDamage", "BulletSpeed", "FireDelayS"}, "1");
    put("zIronRoar", {"BulletDamage", "BulletSpeed", "FireDelay"}, "1");
    put("zPlasma200", {"ShotDamage", "ShotStartSpeed", "FireDelay", "ShotMaxSpeed"}, "1");
    put("zShrieker", {"MissileDamage", "MissileSpeed", "FireDelay", "MissileSplatterDamage", "MissileSplatterRadius"},
        "1");
    put("zPlayer", {"Punch Hand Damage"}, "15");
    put("zPlayer", {"Punch Hand Range", "Stomp Radius"}, "50");
    put("zPlayer", {"Stomp Damage"}, "10");
    put("zPlayer", {"Max Slug Ammo", "Max Energy Ammo", "Max Missile Ammo"}, "200");
    put("zPlayer", {"Num Slug Pickup", "Num Energy Pickup", "Num Missile Pickup"}, "7");
    const char* piranha = "zPiranha (Industrial)";
    put(piranha, {"Health"}, "20");
    put(piranha,
        {"Shot Damage", "Shot Speed", "Shot Delay Min", "Shot Delay Max", "Death Radius", "Death Radius Damage"}, "1");
    sz::Battle battle(
        dat, moving, [](const std::string&) { return sz::Box{{-10, -10, 0}, {10, 10, 40}}; },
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
    keys.switch_weapon = true;
    step(keys);
    keys = {};
    keys.fire = true;
    step(keys);
    check(battle.arms().energy_in_hand && battle.arms().ammo[sz::kEnergy] == 19, "the energy weapon");
    keys = {};
    keys.rockets = true;
    step(keys);
    check(battle.arms().ammo[sz::kMissile] == 26 && !battle.shots().empty(), "a rocket");
}

RE_TEST_DATA(battle_hud_shows_the_arms) {
    const sz::Hud hud(game_dir);
    sz::Arms arms;
    sz::Image full, low;
    hud.draw(full, arms, false);
    arms.health = 10;
    hud.draw(low, arms, false);
    check(full.width == 640 && full.height == 480 && full.pixels != low.pixels, "health is on the picture");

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
