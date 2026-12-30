#include "game/battle.h"

#include <cmath>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

#include "game/battle_internal.h"

namespace sz {
namespace {

constexpr int kLeftFoot = 1, kRightFoot = 2;  // Noise::channel of the feet: a new step cuts off the last one
constexpr int kLockSteps = 15;                // zHud: 60 ticks on one target until the reticule locks
constexpr float kLowArmour = 20;              // and it warns from here down

void events_of(const Model& model, const std::string& animation, float from, float to, std::vector<std::string>& out) {
    const auto found = model.tracks.find(animation);
    if (found != model.tracks.end()) events_between(found->second, from, to, out);
    for (const Model& child : model.children) events_of(child, animation, from, to, out);
}

// The events the animation of a model has passed since the last call, over the end of its loop too.
std::vector<std::string> passed(const Model* model, const std::string& animation, float time, bool loops,
                                std::string& last, float& at) {
    std::vector<std::string> out;
    const float length = model ? length_of(*model, animation.c_str()) : 0;
    const float now = length > 0 && loops ? std::fmod(time, length) : time;
    const float from = last == animation ? at : 0;
    last = animation;
    at = now;
    if (!model || length <= 0) return out;  // no model: length is 0 too, the analyzer cannot see that
    if (now >= from) {
        events_of(*model, animation, from, now, out);
    } else {
        events_of(*model, animation, from, 1e9f, out);
        events_of(*model, animation, 0, now, out);
    }
    return out;
}
}  // namespace

std::string Battle::named(const char* section, const std::string& key) const {
    const auto found = dat_.find(section);
    if (found == dat_.end()) return {};
    const auto value = found->second.find(key);
    return value == found->second.end() ? std::string() : value->second;
}

void Battle::noise(std::string name, const Vec3& at, bool own, int loop) {
    noise({std::move(name), at, own, loop});
}

void Battle::noise(Noise heard) {
    if (!heard.name.empty()) noises_.push_back(std::move(heard));
}

int Battle::chance(int low, int high) {
    chance_ = chance_ * 1664525u + 1013904223u;
    return low + static_cast<int>((chance_ >> 16) % static_cast<uint32_t>(high - low + 1));
}

int Battle::pitched(const char* section, const std::string& low, const std::string& high) {
    const int from = std::atoi(named(section, low).c_str()), to = std::atoi(named(section, high).c_str());
    return to > from ? chance(from, to) : from;
}

// GetRandomExplosionName of the original's scripts.
std::string Battle::random_explosion(const char* section) {
    std::string type = named(section, "Explosion Type");
    if (type.empty()) type = named(section, "Explosion Sound Type");
    if (type.empty()) return {};
    const int sort = std::atoi(type.c_str());
    const std::string name = sort == 1   ? "e_explosion_glass_0"
                             : sort == 2 ? "e_explosion_big_0"
                                         : "e_explosion_small_0";
    return name + std::to_string(chance(1, sort == 1 ? 3 : 5));
}

// A gunship that loads the sounds of torpedoes or bombs takes theirs for its own explosions too (zHyena.dll
// 0x10001520, 0x10001920).
std::string Battle::explosion_sound(const Mind& mind) {
    if (mind.hyena.kit == ZHyena::Weapon::Streaks) return random_explosion(mind.section);
    const bool bombs = mind.hyena.kit == ZHyena::Weapon::Bombs;
    const std::string sound = named("zHyena", bombs ? "Bomb Explosion Sound" : "Torpedo Explosion Sound");
    return sound.empty() ? "e_explosion_generic_01" : sound;  // the script's own, the file names none for torpedoes
}

void Battle::blast_noise(const std::string& sound, const std::string& blast, const Vec3& at) {
    if (sound.empty() || blast.empty()) return;
    for (const float ticks : find_model_ ? explosion_times(blast, find_model_) : std::vector<float>{0}) {
        const Noise one{sound, at, false, 0, pitched("zExplosion", "ExplosionSoundPitchMin", "ExplosionSoundPitchMax")};
        const int steps = static_cast<int>(ticks) / 4;
        if (steps == 0)
            noise(one);
        else
            later_.emplace_back(steps, one);
    }
}

// The reticule clicks when it takes or loses an enemy, tracks the one it has and locks on it after a while (zPlayer,
// wHud).
void Battle::visor(const World& world, const Player& player) {
    const int enemy = aim(world, player).enemy;
    if ((enemy >= 0) != (aimed_ >= 0)) noise(named("zPlayer", "ReticuleChangeSound"), {}, true);
    if (enemy >= 0 && enemy != aimed_) {
        noise(named("wHud", "Reticule Track Sound"), {}, true);
        aimed_for_ = 0;
    }
    aimed_ = enemy;
    if (enemy >= 0 && ++aimed_for_ > kLockSteps) noise(named("wHud", "Reticule Lock Sound"), {}, true, kLockLoop);
}

// What goes on sounding: rockets and plasma in flight, health orbs, machines, the warning of a mech near its end.
void Battle::lasting_noises() {
    for (Shot& shot : shots_) {
        const bool plasma = shot.model == "w_plasma200_bullet" || shot.model.rfind("w_plasmaburst", 0) == 0 ||
                            shot.model == "w_boss2_plasma_bullet" || shot.model == "w_arbiter_bullet" ||
                            shot.model == "w_boss3_plasmarepeater_bullet",
                   guided = shot.model == "w_stonedog_bullet" || shot.model == "w_boss2_rocket_bullet";
        if (shot.as || (!plasma && !guided && shot.model != "w_shrieker_bullet" && shot.model != "w_valhalla_bullet"))
            continue;
        const char* section = plasma ? "zPlasmaBullet" : guided ? "zGuidedRocket" : "zRocket";
        if (!shot.serial) {
            shot.serial = ++serials_;
            shot.pitch = guided ? pitched(section, "Fly Pitch Min", "Fly Pitch Max")
                                : pitched(section, "FlyPitchMin", "FlyPitchMax");
        }
        // zRocket and zGuidedRocket name their sound themselves.
        noise({plasma ? named(section, "FlySound") : std::string("w_shrieker_bullet_loop"), shot.position, false,
               kShotLoop + shot.serial, shot.pitch});
    }
    for (size_t i = 0; i < pickups_.size(); ++i) {
        const Pickup& pickup = pickups_[i];
        if (!pickup.taken && !pickup.girder && pickup.model.rfind("p_health", 0) == 0)
            noise(named("zPickup", "IdleSound"), pickup.position, false, kIdleLoop + static_cast<int>(i));
    }
    for (size_t i = 0; i < props_.size(); ++i)
        if (!props_[i].gone) noise(props_[i].hum, props_[i].at, false, kHumLoop + static_cast<int>(i));
    // The patter of the ghost spiders, on the channels after the props'.
    for (size_t i = 0; i < enemies_.size(); ++i)
        if (enemies_[i].there() && enemies_[i].script == "zghostspider") {
            // In the air it beeps instead, on the mech it is still.
            const Ghost::Does does = minds_[i].ghost.does;
            if (does == Ghost::Does::Jump)
                noise(named(minds_[i].section, "Warning Sound"), enemies_[i].position, false,
                      kBeepLoop + static_cast<int>(i));
            else if (does != Ghost::Does::Cling)
                noise(named(minds_[i].section, "Step Land Sound"), enemies_[i].position, false,
                      kHumLoop + static_cast<int>(props_.size() + i));
        }
    if (!dead() && !fma().running() && arms_.health <= kLowArmour)
        noise("i_hud_health_warn", {}, true, kWarnLoop);  // wHud names it itself
}

// What the animation of the mech says: its steps, in water other ones, and where a punch or a stomp hits.
void Battle::step_noises(const Player& player, const Vec3& feet, const std::string& animation, float time, bool loops) {
    for (const std::string& event : passed(mech_, animation, time, loops, heard_, heard_at_)) {
        if (event == "punch") punch_lands(player);
        if (event == "stomp") stomp_lands(player);
        const bool left = event == "left_step";
        if (!left && event != "right_step") continue;
        float surface = 0;
        const bool wet =
            water_.floor(feet.x, feet.y, feet.z + kPlayerHeight, kPlayerRadius, surface) && surface > feet.z;
        const std::string side = left ? "StepSoundLeft" : "StepSoundRight";
        noise({named("zPlayer", wet ? "Water" + side : side), feet, true, 0,
               pitched("zPlayer", side + "PitchMin", side + "PitchMax"), left ? kLeftFoot : kRightFoot});
    }
}

// The player's steps, jumps and strafing, as zPlayer sounds them.
void Battle::move_noises(const Player& player) {
    const Vec3& feet = player.position();
    step_noises(player, feet, player.animation(), player.animation_time(), player.animation_loops());
    const auto strafes = [](Player::State s) {
        return s == Player::State::StrafeLeft || s == Player::State::StrafeRight;
    };
    const Player::State now = player.state();
    if (state_ == Player::State::Air && now != state_) noise(named("zPlayer", "LandSound"), feet, true);
    // The loop follows its intro; zPlayer reads no outro.
    if (strafes(now))
        noise(
            {named("zPlayer", "StrafeLoopSound"), feet, true, kStrafeLoop, 0, 0, named("zPlayer", "StrafeIntroSound")});
    state_ = now;
}

// Engines and the steps of the enemies.
void Battle::enemy_noises() {
    for (size_t i = 0; i < enemies_.size(); ++i) {
        const Enemy& enemy = enemies_[i];
        Mind& mind = minds_[i];
        if (!enemy.there() || enemy.waits) continue;
        const int engine = kEngineLoop + static_cast<int>(i);
        if (enemy.coming || enemy.script == "zhyena")
            noise(named(mind.section, "Engine Sound"), enemy.middle(), false, engine);
        noise(named(mind.section, "Fly Sound"), enemy.middle(), false, engine);
        if (mind.flies) noise(named(mind.section, "Thrust Sound"), enemy.middle(), false, engine);
        if (mind.burst > 1 && enemy.script == "zblackwidow")
            noise(named(mind.section, "Fire Sound Loop"), enemy.middle(), false, engine);
        for (const std::string& event :
             passed(mind.body, mind.animation, mind.time, mind.loop, mind.heard, mind.heard_at))
            if (event.find("step") != std::string::npos) noise(named(mind.section, "Step Sound"), enemy.position);
    }
}

}  // namespace sz
