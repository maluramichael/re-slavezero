// A level as the engine plays it without a window, for the tests of the fight and for the replays.
#pragma once
#include <functional>
#include <stdexcept>
#include <string>
#include <vector>

#include "assets/sound.h"
#include "game/battle.h"
#include "game/collision.h"
#include "game/controls.h"
#include "scene/scene.h"

// A level as the engine plays it, without a window.
struct Mission {
    // `change` makes up what no level has, in the data the battle then reads.
    using Change = std::function<void(sz::Scene&, std::vector<sz::Instance>&)>;
    explicit Mission(const std::string& game_dir, const std::string& level = "m01_a", const Change& change = {},
                     sz::Difficulty difficulty = sz::Difficulty::Medium)
        : scene(game_dir, level, "", sz::battle_moves),
          world(scene.solid()),
          moving(changed(scene, change)),
          battle(
              sz::battle_tables(game_dir, difficulty), moving,
              [this](const std::string& model) { return scene.box(model); },
              [this](const std::string& name) { return scene.find(name); }, scene.placed(),
              [this](const std::string& name) { return scene.model(name); }, sz::sound_seconds(game_dir)) {
        battle.enter(
            world, [this](size_t object) { return scene.solid_of(object); },
            [this](const std::string& model) { return scene.balls(model); },
            [this](size_t object) { return scene.ruin_of(object); }, scene.water());
    }
    const sz::Enemy& enemy(const std::string& name) const {
        for (const sz::Enemy& e : battle.enemies())
            if (e.name == name) return e;
        throw std::runtime_error("no enemy " + name);
    }
    // Past the scene the level starts with, as a player who presses fire is.
    void skip_opening(sz::Player& player) {
        sz::Keys fire;
        fire.fire = true;
        battle.step(world, player, {});
        if (battle.fma().running()) battle.step(world, player, fire);
    }
    // The player is put into the ball of a trigger and stays there for that many steps.
    void walk_in(const std::string& trigger, int steps) {
        const sz::Instance* at = scene.find(trigger);
        if (!at) throw std::runtime_error("no trigger " + trigger);
        sz::Player player({at->matrix.m[12], at->matrix.m[13], at->matrix.m[14]}, 0);
        skip_opening(player);
        for (int i = 0; i < steps; ++i) battle.step(world, player, {});
    }

    static std::vector<sz::Instance> changed(sz::Scene& scene, const Change& change) {
        std::vector<sz::Instance> out = scene.moving();
        if (change) change(scene, out);
        return out;
    }

    sz::Scene scene;
    sz::World world;
    std::vector<sz::Instance> moving;
    sz::Battle battle;
};

// A player at the start of a level, as the game puts them there.
inline sz::Player at_start(Mission& mission) {
    const sz::Instance* start = mission.scene.find("player_start_1");
    if (!start) throw std::runtime_error("no start of the player");
    sz::Player player(start->matrix);
    player.step(mission.world, {});
    return player;
}
