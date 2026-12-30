#include "game/zboss1.h"

#include <algorithm>
#include <cstdlib>
#include <stdexcept>

namespace sz {
namespace {

constexpr float kTicksPerStep = 4, kTicksPerSecond = 120;
constexpr float kRingTicks = 80;  // w_boss1_waveattack spreads that long

// The events of an animation lie in the tracks of the parts: the blow lands where the hand is.
bool has(const Model& part, const char* animation, const char* event, float from, float to) {
    const auto track = part.tracks.find(animation);
    if (track != part.tracks.end())
        for (const Event& e : track->second.events)
            if (e.name == event && e.time >= from && e.time < to) return true;
    for (const Model& child : part.children)
        if (has(child, animation, event, from, to)) return true;
    return false;
}

}  // namespace

Argilus::Argilus(const Dat& dat, const Model* model) : model_(model) {
    const auto read = [&](const char* key) {
        const auto section = dat.find("zBoss1");
        if (section != dat.end()) {
            const auto value = section->second.find(key);
            if (value != section->second.end()) return static_cast<float>(std::atof(value->second.c_str()));
        }
        throw std::runtime_error(std::string("SlaveZero.dat misses [zBoss1] ") + key);
    };
    health = full = read("Health");
    enrage_at_ = read("Enraged Health");
    armour_[kHead] = read("Head Armor");
    armour_[kBody] = read("Body Armor");
    armour_[kLegs] = read("Leg Armor");
    turn_most = read("Max Turn Rate");
    turn_gain = read("Turn Acceleration");
    turn_brake = read("Turn Decceleration");  // so spelled in the file
    hand_range_ = read("Hand Attack Range");
    hand_damage = read("Hand Damage");
    beam_ticks_ = read("Beam Duration Min") * kTicksPerSecond;
    beam_damage = read("Beam Damage");
    wave_damage = read("Wave Damage");
    // The dat calls the ring's number "Plasma Trigger"; the other "Plasma" values are never used.
    beam_ = static_cast<uint32_t>(read("Beam Trigger"));
    wave_ = static_cast<uint32_t>(read("Plasma Trigger"));
    enrage_sends_ = static_cast<uint32_t>(read("Enraged Trigger"));
    death_sends_ = static_cast<uint32_t>(read("Death Trigger"));
    bar_on = static_cast<uint32_t>(read("Health Meter Start Trigger"));
    bar_off = static_cast<uint32_t>(read("Health Meter End Trigger"));
    bar_width = read("Health Meter Screen Percentage") / 100;
}

float Argilus::armour() const {
    float left = 0;
    for (const float part : armour_) left += std::max(part, 0.0f);
    return left;
}

void Argilus::intro(float time, std::vector<const char*>& sounds) const {
    if (!model_) return;
    const auto passed_in_it = [&](const char* event) {
        return has(*model_, "a_boss1_intro", event, time - kTicksPerStep, time);
    };
    if (passed_in_it("intro_chains_break")) sounds.push_back("Intro Chains Sound");
    if (passed_in_it("intro_roar")) sounds.push_back("Intro Roar Sound");
}

const char* Argilus::animation() const {
    switch (state_) {
        case State::Waiting:
        case State::Idle:
            return enraged_ ? "a_boss1_enrg_idle" : "a_boss1_idle";
        case State::Hand:
            return enraged_ ? "a_boss1_enrg_handattack" : "a_boss1_handattack";
        case State::Antic:
            return enraged_ ? "a_boss1_enrg_fireweap_antic" : "a_boss1_fireweap_antic";
        case State::Recoil:
            return "a_boss1_fireweap_recoil";
        case State::Firing:
            return "a_boss1_fireweap_idlefire";
        case State::Follow:
            return "a_boss1_fireweap_fllwthrgh";
        case State::Wave:
            return "a_boss_enrg_360_fire";  // the same before it is enraged
        case State::Enraging:
        case State::Dead:
            return "a_boss1_enraged";  // dead it keeps its pose, the outro takes over
    }
    return "";
}

float Argilus::length() const {
    if (!model_) return 0;
    const auto track = model_->tracks.find(animation());
    return track == model_->tracks.end() ? 0 : track->second.length;
}

bool Argilus::passed(const char* event) const {
    return model_ && has(*model_, animation(), event, time_ - kTicksPerStep, time_);
}

void Argilus::go(State state) {
    state_ = state;
    time_ = fired_ = 0;
}

void Argilus::receive(uint32_t number) {
    if (state_ != State::Idle) return;
    if (number == beam_) go(State::Antic);
    if (number == wave_) go(State::Wave);
}

Argilus::Deed Argilus::step(float distance, std::vector<const char*>& sounds) {
    Deed deed;
    if (ring_ >= 0) {
        ring_ += kTicksPerStep;
        if (ring_ > kRingTicks) ring_ = -1;
    }
    if (state_ == State::Waiting || state_ == State::Dead) return deed;
    if (state_ == State::Idle) {
        if (distance < hand_range_) {
            go(State::Hand);
            sounds.push_back("Hand Attack Sound");
        }
    }
    const bool sound_due = time_ == 0;
    time_ += kTicksPerStep;
    const bool over = time_ >= length();
    deed.turns = state_ != State::Enraging;
    switch (state_) {
        case State::Hand:
            if (passed("hit")) {
                deed.hand = true;
                sounds.push_back("Hand Hit Sound");
            }
            break;
        case State::Antic:
            if (sound_due) sounds.push_back("Fire1 Intro Sound");
            if (over) go(State::Recoil);
            return deed;
        case State::Recoil:
            if (over) go(State::Firing);
            return deed;
        case State::Firing:
            deed.beam = true;
            fired_ += kTicksPerStep;
            if (time_ >= length()) time_ = 0;
            if (fired_ >= beam_ticks_) {
                sounds.push_back("Fire1 Outro Sound");
                go(State::Follow);
            }
            return deed;
        case State::Wave:
            if (sound_due) sounds.push_back("Wave Sound");
            if (passed("wave")) deed.ring = true, ring_ = 0;
            break;
        default:
            break;
    }
    if (!over) return deed;
    if (state_ == State::Idle)
        time_ = 0;
    else
        go(State::Idle);
    return deed;
}

void Argilus::hit(Part part, float amount, std::vector<const char*>& sounds, std::vector<uint32_t>& sends) {
    if (state_ == State::Waiting || state_ == State::Dead) return;
    // The hit that breaks the armour does not reach the health.
    if (armour_[part] > 0) {
        armour_[part] -= amount;
        sounds.push_back("Armor Hit Sound");
        return;
    }
    health -= amount;
    sounds.push_back("Meat Hit Sound");
    if (health <= 0) {
        sends.push_back(death_sends_);
        go(State::Dead);
        ring_ = -1;
    } else if (!enraged_ && health <= enrage_at_) {
        enraged_ = true;
        sounds.push_back("Aggravated Roar Sound");
        sends.push_back(enrage_sends_);
        go(State::Enraging);
    }
}

}  // namespace sz
