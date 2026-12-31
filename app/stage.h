// What a mission puts into the scene: each frame the state of sz::Battle becomes poses of sz::Scene.
#pragma once
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "game/battle.h"
#include "game/whud.h"
#include "scene/scene.h"

// A mission with its fight: the things the scene has to move, and the numbers of the battle. Before upload().
struct Stage {
    static constexpr int kShots = 24;  // of one template at a time

    Stage(sz::Scene& into, const std::string& game, sz::Difficulty difficulty = sz::Difficulty::Medium);

    sz::ZExplosion::Find models() const;

    // What is to be seen of the explosions and the rain, for this camera; the drops `share` of the way through a step.
    void flash(const sz::Camera& camera, float share);

    // Puts everything where the battle has it; the mech `share` of the way through a step.
    void pose(const sz::Player& mech, const sz::Vec3& at, float share);
    void pose_mech(const sz::Player& mech, const sz::Vec3& at, float share);
    void pose_visuals(const std::vector<sz::Visual>& visuals);
    // Parts of an enemy's figure that are not to be seen now.
    void hide_parts(const sz::Enemy& enemy, const sz::Visual& v, int thing);
    void light_enemies(const std::vector<sz::Visual>& visuals);
    void glow_pickups(const std::vector<sz::Visual>& visuals);
    void pose_props();
    void pose_trains();
    void pose_shots();

    // The boat with its animation, and while it moves its wake.
    void sail(const sz::Boat& boat, const std::array<int, 4>& actors);

    // Argilus out of its scenes, where the battle has it, without its chains and lift and the armour it lost.
    void argilus(const sz::Boss& boss);

    // Sangonar where its mind has it, unseen under the acid. Its scenes pose it themselves.
    void sangonar(const sz::Boss2& boss);

    // Maloar where its mind has it. Its scenes pose it themselves, and dead it is theirs.
    void maloar(const sz::Boss4& boss);

    // The SovKhan where its mind has it. Waiting or dead it is the scenes', which bring their own.
    void sovkhan(const sz::Boss5& boss);

    uint32_t car_light(const sz::Mover& mover) const;

    // The original asks every figure for its ambient light before it draws it (message 0x40a).
    void light(int actor, const sz::FigureLight& as, const sz::Vec3& feet, bool floor = true);

    // What the camera scenes move: at its own place, or where the running scene has it.
    void cast(const sz::Player& mech);

    sz::Scene& scene;
    sz::Battle battle;
    sz::Hud hud;
    int player = 0, jets = 0;
    std::map<std::string, int> guns;  // by model, the one in the hand is shown
    std::vector<int> things;          // one for each Visual of the battle
    std::vector<int> props;
    std::vector<sz::Glow> glows;            // one for each pickup
    std::vector<int> boss_effects;          // the beam, the charge and the ring of Argilus
    std::vector<int> boss2_effects;         // of Sangonar
    std::vector<int> boss4_effects;         // of Maloar
    std::vector<int> boss5_effects;         // of the SovKhan
    std::vector<std::array<int, 4>> boats;  // the boat, its wake patch and its two sprays
    std::vector<int> trains;
    std::vector<int> lamps;  // one for each zWarningLights
    std::map<std::string, std::vector<int>> shots;
    sz::ZExplosion explosions;
    struct Floor {
        sz::Vec3 at;
        uint32_t color = 0;
        bool asked = false, found = false;
    };
    std::map<int, Floor> floors;  // by actor: most stand still, and looking for their floor takes a moment
};
