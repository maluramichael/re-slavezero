#include "game/zboss5.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <stdexcept>

namespace sz {
namespace {

constexpr float kStep = 4, kDegrees = 57.29578f, kSecond = 120;  // ticks
constexpr float kFront = 45;                                     // degrees to either side it attacks without turning
constexpr float kWaveRest = 240;                                 // ticks between two blows on the ground
constexpr float kBlowAt = 285;                                   // "firewave" of boss5_seismic_attack
constexpr float kHeadMost = 89;
constexpr const char* kPaths[] = {"boss5_path_walk", "boss5_path_walk_125%", "boss5_path_walk_150%"};
constexpr float kPace[] = {1, 1.25f, 1.5f};

float turn_of(float degrees) {
    return std::remainder(degrees, 360.0f);
}

float toward(const Vec3& from, const Vec3& to) {
    return std::atan2(to.y - from.y, to.x - from.x) * kDegrees;
}

}  // namespace

SovKhan::SovKhan(const Dat& dat, const Model& body, const Instance& place)
    : body_(&body), position_{place.matrix.m[12], place.matrix.m[13], place.matrix.m[14]} {
    const Model* path = part_named(body, "a_boss5_path");
    const Model* center = part_named(body, "a_boss5_path_center");
    if (!path || !center) throw std::runtime_error(body.name + " misses a_boss5_path or its center");
    for (int i = 0; i < 3; ++i) {
        paths_[i] = ZPath(place.matrix, *path, kPaths[i]);
        if (!paths_[i]) throw std::runtime_error(body.name + " misses the path " + kPaths[i]);
    }
    const Vec3 middle = rotate({center->matrix.m[12], center->matrix.m[13], center->matrix.m[14]}, place.matrix);
    center_ = {position_.x + middle.x, position_.y + middle.y, position_.z + middle.z};
    yaw_ = std::atan2(place.matrix.m[1], place.matrix.m[0]) * kDegrees;

    const auto section = dat.find("zBoss5");
    const auto read = [&](const char* key, float otherwise = 0) {
        if (section == dat.end()) return otherwise;
        const auto value = section->second.find(key);
        return value == section->second.end() ? otherwise : static_cast<float>(std::atof(value->second.c_str()));
    };
    const auto number = [&](const char* key, float otherwise = 0) {
        return static_cast<uint32_t>(read(key, otherwise));
    };
    const auto range = [&](float* out, const std::string& key, float unit) {
        out[0] = read((key + " Min").c_str()) * unit;
        out[1] = read((key + " Max").c_str()) * unit;
    };
    health = full = read("Health", 10);
    bar_on = number("Health Meter Start Trigger");
    bar_off = number("Health Meter End Trigger");
    starts_ = number("Start Trigger");
    dies = number("Death Trigger", 46);
    podium_in_ = number("In Podium Trigger Received", 5625);
    podium_out_ = number("Out Podium Trigger Received", 5627);
    phase_[0] = read("Phase One Damage", 1);
    phase_[1] = read("Phase Two Damage", 1);
    phase_sends_[0] = number("Phase One End Trigger Sent", 667);
    phase_sends_[1] = number("Phase Two End Trigger Sent", 668);
    tolerance_ = read("Walking Tolerance", 45);
    // The file has two lines "Shot Delay Min" and no "Max": the script takes its own for the latter.
    delay_[0] = read("Shot Delay Min", 5) * kSecond;
    delay_[1] = read("Shot Delay Max", 10) * kSecond;
    last_shot_ = read("Attack Mode 1 Min Health");
    range(shot_delay_, "FM1 Shot Delay", kSecond);
    range(shots_, "FM1 Num Shots", 1);
    slug_damage = read("FM1 Bullet Damage");
    slug_speed = read("FM1 Shot Speed");
    slug_gravity = read("FM1 Shot Gravity");
    scatter_across = read("FM1 Horizontal Inaccuracy");
    scatter_up = read("FM1 Verticle Inaccuracy");
    range(rocket_delay_, "FM3 Shot Delay", kSecond);
    range(rockets_, "FM3 Num Shots", 1);
    rocket_damage = read("FM3 Missle Damage");
    rocket_splash = read("FM3 Missle Splatter Damage");
    rocket_radius = read("FM3 Missle Splatter Radius");
    rocket_speed = read("FM3 Missile Speed");
    rocket_yaw = read("FM3 MissileYawClipValue");
    rocket_pitch = read("FM3 MissilePitchClipValue");
    rocket_limit = read("FM3 MissileTurnTimeLimit") * kSecond;
    rocket_life = read("FM3 MissileLifespan") * kSecond;
    turn_most_ = read("FM4 Max Turn Rate", 60) / kSecond;
    turn_gain_ = read("FM4 Turn Acceleration", 30) / (kSecond * kSecond);
    turn_brake_ = read("FM4 Turn Decceleration", 50) / (kSecond * kSecond);
    range(beam_time_, "FM4 Beam Duration", kSecond);
    beam_damage = read("FM4 Beam Damage");
    wave_damage = read("FM6 Damage");
    wave_radius = read("FM6 Radius");
    wave_near_ = read("FM6 Max Attack Distance", 300);
    storm_sends_ = number("FM7 Trigger Sent", 9106);
    range(storm_time_, "FM7 Duration", kSecond);
    storm_[0] = read("FM7 Fire Health 1");
    storm_[1] = read("FM7 Fire Health 2");
    foot_damage = read("Foot Damage", 100);
    foot_range = read("Foot Range", 150);
}

void SovKhan::receive(uint32_t number) {
    if (number == podium_in_) in_podium_ = true;
    if (number == podium_out_) in_podium_ = false;
    if (number != starts_ || state_ != State::Waits) return;
    wait_ = delay_[0];
    go(State::Walk);
}

void SovKhan::weaken(float left) {
    const float share = left / full;
    health = full = left;
    phase_[0] *= share, phase_[1] *= share;
    last_shot_ *= share, storm_[0] *= share, storm_[1] *= share;
}

// zBoss5.dll (0x10001c70): the head alone, three stages, then it dies.
void SovKhan::hit(float amount) {
    if (state_ == State::Waits || state_ == State::Dead || health <= 0) return;
    deed_.sounds.push_back("Hit Sound");
    health -= amount;
    if (health <= 0) {
        health = 0;
        deed_.sends.push_back(dies);
        go(State::Dead);
        return;
    }
    if (stage_ < 2 && health <= (stage_ == 0 ? full : stage_from_) - phase_[stage_]) {
        deed_.sends.push_back(phase_sends_[stage_]);
        stage_from_ = health;
        ++stage_;
    }
}

void SovKhan::go(State state) {
    state_ = state;
    time_ = 0;
}

float SovKhan::ticks(const char* animation) const {
    const auto track = body_->tracks.find(animation);
    return track == body_->tracks.end() ? 0 : track->second.length;
}

const char* SovKhan::animation() const {
    switch (state_) {
        case State::Walk:
            return "boss5_walk_forward";
        case State::TurnIn:
        case State::TurnOut:
            return turn_to_ > 0 ? "a_boss5_idle_turn_left90" : "a_boss5_idle_turn_right90";
        case State::About:
            return "a_boss5_idle_turn_right180";
        case State::Antic:
        case State::Fire:
            switch (mode_) {
                case Mode::Gun:
                    return state_ == State::Antic ? "boss5_fire_gunarm_anitc" : "boss5_fire_gunarm_fast";
                case Mode::Rockets:
                    return state_ == State::Antic ? "boss5_fire_rocket_antic" : "boss5_fire_rocket_fire";
                case Mode::Beam:
                    return "boss5_fire_mouthbeam_antic";  // held at its end while it burns
                case Mode::Wave:
                    return "boss5_seismic_attack";
                default:
                    return state_ == State::Antic ? "boss5_darkmatter_storm" : "boss5_darkmatter_storm_idle";
            }
        default:
            return "boss5_idle";
    }
}

// Round the tower after the player (0x100044a0): it turns about when they are behind it.
void SovKhan::walk(const Vec3& player) {
    const float tick = kStep * kPace[stage_] / paths_[stage_].length();
    const auto place = [&](float round) {
        return paths_[stage_].at((round - std::floor(round)) * paths_[stage_].length());
    };
    round_ += way_ * tick;
    round_ -= std::floor(round_);
    position_ = place(round_);
    const Matrix turned = paths_[stage_].turned(round_ * paths_[stage_].length());
    yaw_ = std::atan2(turned.m[1], turned.m[0]) * kDegrees + (way_ < 0 ? 180.0f : 0.0f);
    const float behind = turn_of(toward(center_, player) - toward(center_, position_));
    const float ahead = turn_of(toward(center_, place(round_ + way_ * tick)) - toward(center_, position_));
    if (std::fabs(behind) > tolerance_ && behind * ahead < 0) go(State::About);
}

// zBoss5.dll (0x10003030): what it does when its pause is over.
SovKhan::Mode SovKhan::pick(const Vec3& player, const Chance& chance) {
    for (float& at : storm_) {
        if (health >= at) continue;
        at = 0;
        return Mode::Storm;
    }
    const float dx = player.x - position_.x, dy = player.y - position_.y, dz = player.z - position_.z;
    if (dx * dx + dy * dy + dz * dz <= wave_near_ * wave_near_) return Mode::Wave;
    if (in_podium_) return Mode::Rockets;
    if (health <= last_shot_) return Mode::Beam;
    return chance(0, 1) <= 0.5f ? Mode::Rockets : Mode::Gun;
}

void SovKhan::begin(Mode mode, const Chance& chance) {
    mode_ = mode;
    struck_ = false;
    if (mode == Mode::Gun) left_ = static_cast<int>(chance(shots_[0], shots_[1] + 1));
    if (mode == Mode::Wave) deed_.sounds.push_back("FM6 Wave Sound");
    if (mode == Mode::Beam) turn_ = {}, lift_ = {}, head_ = pitch_ = 0;
    go(State::Antic);
}

// The attack is over: back to the walk, past the turn back if it made one.
void SovKhan::done(const Chance& chance) {
    mode_ = Mode::None;
    head_ = pitch_ = 0;
    wait_ = chance(delay_[0], delay_[1]);
    go(turn_to_ != 0 ? State::TurnOut : State::Walk);
}

void SovKhan::fire(const Chance& chance) {
    shot_wait_ -= kStep;
    wait_ -= kStep;
    switch (mode_) {
        case Mode::Gun:
        case Mode::Rockets: {
            if (shot_wait_ > 0) return;
            if (left_ <= 0) return done(chance);
            --left_;
            const bool gun = mode_ == Mode::Gun;
            (gun ? deed_.slug : deed_.rocket) = true;
            if (!gun) deed_.sounds.push_back("FM3 Sound");
            shot_wait_ = gun ? chance(shot_delay_[0], shot_delay_[1]) : chance(rocket_delay_[0], rocket_delay_[1]);
            if (!gun) time_ = 0;  // the launcher kicks again
            return;
        }
        case Mode::Beam:
            if (wait_ > 0) return;
            deed_.sounds.push_back("FM4 Outro Sound");
            return done(chance);
        default:
            if (wait_ <= 0) done(chance);
    }
}

void SovKhan::step(const Vec3& player, const Chance& chance) {
    if (state_ == State::Waits || state_ == State::Dead) return;
    time_ += kStep;
    const float facing = turn_of(toward(position_, player) - yaw());
    switch (state_) {
        case State::Walk: {
            const float was = time_ - kStep, anim = ticks("boss5_walk_forward");
            for (const float at : {261.0f, 561.0f})  // "step"
                if (anim > 0 && std::fmod(was, anim) <= at && std::fmod(was, anim) + kStep > at)
                    deed_.sounds.push_back("Step Sound");
            wait_ -= kStep;
            walk(player);
            if (state_ == State::Walk && wait_ <= 0) {
                mode_ = pick(player, chance);
                go(State::Ready);
            }
            return;
        }
        case State::About:
            if (time_ < ticks("a_boss5_idle_turn_right180")) return;
            way_ = -way_;
            yaw_ += 180;
            return go(State::Walk);
        case State::Ready:
            if (std::fabs(facing) <= kFront) {
                turn_to_ = 0;
                return begin(mode_, chance);
            }
            turn_to_ = facing > 0 ? 90.0f : -90.0f;
            return go(State::TurnIn);
        case State::TurnIn:
        case State::TurnOut: {
            const bool in = state_ == State::TurnIn;
            const float length = std::max(ticks(animation()), kStep);
            const float share = std::min(time_ / length, 1.0f);
            turned_ = turn_to_ * (in ? share : 1 - share);
            if (share < 1) return;
            if (in) return begin(mode_, chance);
            turn_to_ = turned_ = 0;
            return go(State::Walk);
        }
        case State::Antic:
            if (mode_ == Mode::Wave && !struck_ && time_ >= kBlowAt) {
                struck_ = true;
                deed_.wave = true;
            }
            if (time_ < ticks(animation())) return;
            if (mode_ == Mode::Wave) return done(chance);
            shot_wait_ = 0;
            if (mode_ == Mode::Rockets) left_ = static_cast<int>(chance(rockets_[0], rockets_[1] + 1));
            if (mode_ == Mode::Beam) wait_ = chance(beam_time_[0], beam_time_[1]);
            if (mode_ == Mode::Storm) {
                deed_.sends.push_back(storm_sends_);
                wait_ = chance(storm_time_[0], storm_time_[1]);
            }
            // The beam goes on in the pose the antic ends in.
            if (mode_ == Mode::Beam)
                state_ = State::Fire;
            else
                go(State::Fire);
            return;
        case State::Fire:
            return fire(chance);
        default:
            return;
    }
}

// The mouth follows the player late: it gathers speed and brakes (0x100023a0).
void SovKhan::aim(const Vec3& emitter, const Vec3& target) {
    float round = yaw() + head_;
    const Vec3 way = {target.x - emitter.x, target.y - emitter.y, target.z - emitter.z};
    turn_.turn(round, toward(emitter, target), turn_most_, turn_gain_, turn_brake_);
    head_ = std::clamp(turn_of(round - yaw()), -kHeadMost, kHeadMost);
    lift_.turn(pitch_, std::atan2(way.z, std::hypot(way.x, way.y)) * kDegrees, turn_most_, turn_gain_, turn_brake_);
    pitch_ = std::clamp(turn_of(pitch_), -kHeadMost, kHeadMost);
}

SovKhan::Deed SovKhan::take() {
    Deed out;
    std::swap(out, deed_);
    return out;
}

}  // namespace sz
