#include "game/zjammer.h"

#include <algorithm>

namespace sz {
namespace {

// Times in ticks, as zJammer.dll has them (0x10003530, 0x10004f50).
constexpr float kStep = 4, kRunTime = 120, kDodgeWait = 180, kHover = 600, kFlinchWait = 240;
constexpr float kRunSpeed = 0.3833f;  // units a tick
constexpr float kRunTurn = 20;        // degrees, each way
constexpr float kTurnAStep = 6;       // ApplyTurn: 1.5 degrees a tick
// "Dodge Up Percentage": SlaveZero.dat spells it "Percent", so the script's own 60 holds.
constexpr float kTakeOffShare = 0.6f;
// Lengths of a_jammer_takeoff, a_jammer_takehit and a_jammer_takehit2.
constexpr float kTakeOffTime = 93, kHitTime = 85, kShortHitTime = 31;

const Model* named_part(const Model& model, const char* name) {
    if (lower(model.name) == name) return &model;
    for (const Model& child : model.children)
        if (const Model* found = named_part(child, name)) return found;
    return nullptr;
}

}  // namespace

ZJammer::ZJammer(bool military, bool runs, float keep, const Model* body)
    : ways_(body ? named_part(*body, "a_jammer_live_path") : nullptr), military_(military), runs_(runs), keep_(keep) {}

void ZJammer::go(State state) {
    state_ = state;
    time_ = 0;
}

// State 3 from the ground, state 0x10 in the air: aside to either side, or up.
void ZJammer::leap(const Roll& roll) {
    bool up = false;
    if (!airborne_) {
        airborne_ = true;
        up = roll() < kTakeOffShare;
    } else if (!twice_) {
        up = roll() < 1.0f / 3;  // once more, higher
        twice_ = up;
    }
    go(up ? State::TakeOff : roll() < 0.5f ? State::StrafeRight : State::StrafeLeft);
}

const char* ZJammer::way() const {
    if (state_ == State::StrafeLeft) return "a_jammer_path_strafe_left";
    if (state_ == State::StrafeRight) return "a_jammer_path_strafe_right";
    if (state_ != State::Climb) return nullptr;
    // The second climb takes the shorter way.
    if (twice_) return military_ ? "a_jammer_path1_set2" : "a_jammer_path1";
    return military_ ? "a_jammer_path2_set2" : "a_jammer_path2";
}

Vec3 ZJammer::along(float time) const {
    const char* name = way();
    return ways_ && name ? part_pose(*ways_, name, time, false).offset : Vec3{};
}

ZJammer::Deed ZJammer::step(const Sight& sight, const Roll& roll) {
    Deed deed;
    time_ += kStep;
    dodge_ -= kStep;
    flinch_ -= kStep;
    if (airborne_ && !leaping()) hover_ -= kStep;
    switch (state_) {
        case State::Fight: {
            if (!sight.aimed || !runs_ || dodge_ > 0 || sinks()) break;
            if (!airborne_ && roll() >= 0.5f) {
                dodge_ = kDodgeWait;
                leap(roll);
                break;
            }
            // Half the time back, and always when the player is nearer than it likes.
            back_ = roll() < 0.5f || sight.distance < keep_;
            turn_ = (roll() * 2 - 1) * kRunTurn;
            go(State::Run);
            break;
        }
        case State::Run:
            deed.turn = std::max(-kTurnAStep, std::min(kTurnAStep, turn_));
            turn_ -= deed.turn;
            deed.move.x = (back_ ? -kRunSpeed : kRunSpeed) * kStep;
            if (time_ >= kRunTime) {
                dodge_ = kDodgeWait;
                go(State::Fight);
            }
            break;
        case State::StrafeLeft:
        case State::StrafeRight:
        case State::Climb: {
            const Vec3 now = along(time_), before = along(time_ - kStep);
            deed.move = {now.x - before.x, now.y - before.y, now.z - before.z};
            const Track* track = nullptr;
            if (ways_) {
                const auto found = ways_->tracks.find(way());
                if (found != ways_->tracks.end()) track = &found->second;
            }
            if (!track || time_ >= track->length) stop();
            break;
        }
        case State::TakeOff:
            if (time_ >= kTakeOffTime) go(State::Climb);
            break;
        case State::Hit:
            if (time_ >= (shaken_ ? kShortHitTime : kHitTime)) leap(roll);
            break;
    }
    return deed;
}

void ZJammer::hurt(const Roll& roll) {
    if (state_ == State::Hit || flinch_ > 0) return;
    flinch_ = kFlinchWait;
    shaken_ = roll() < 0.5f;
    go(State::Hit);
}

void ZJammer::flies() {
    airborne_ = twice_ = true;
    hover_ = kHover;
}

void ZJammer::arrived() {
    if (airborne_) hover_ = kHover;
}

void ZJammer::stop() {
    if (!leaping()) return;
    if (hover_ <= 0) hover_ = kHover;
    go(State::Fight);
}

void ZJammer::land() {
    airborne_ = twice_ = false;
    hover_ = 0;
}

const char* ZJammer::animation() const {
    switch (state_) {
        case State::Run:
            if (airborne_) return back_ ? "a_jammer_flyback" : "a_jammer_flyforward";
            return back_ ? "a_jammer_walkback" : "a_jammer_runforward";
        case State::StrafeLeft:
            return "a_jammer_flyleft";
        case State::StrafeRight:
            return "a_jammer_flyright";
        case State::TakeOff:
            return "a_jammer_takeoff";
        case State::Climb:
            return "a_jammer_flyup";
        case State::Hit:
            return shaken_ ? "a_jammer_takehit2" : "a_jammer_takehit";
        case State::Fight:
            break;
    }
    return airborne_ ? "a_jammer_flyidle" : "a_jammer_idle_ground";
}

}  // namespace sz
