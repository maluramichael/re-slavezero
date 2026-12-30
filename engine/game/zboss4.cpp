#include "game/zboss4.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace sz {
namespace {

constexpr float kStep = 4, kDegrees = 57.29578f;
// Lengths of a_boss4_shift_out and _in, _fire_dmat_antic, _fire_dmat_fire and _mouthbeam, and when the fire one shoots.
constexpr float kShift = 121, kAntic = 81, kFire = 181, kWindup = 221, kShotAt = 93;
constexpr float kStrafeTime = 240, kHeadMost = 89;

float turn_of(float degrees) {
    return std::remainder(degrees, 360.0f);
}

float apart(const Vec3& a, const Vec3& b) {
    return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
}

float toward(const Vec3& from, const Vec3& to) {
    return std::atan2(to.y - from.y, to.x - from.x) * kDegrees;
}

}  // namespace

Maloar::Maloar(const Dat& dat, const Vec3& home, const std::array<Matrix, 4>& points)
    : position_(home), home_(home), points_(points) {
    const auto read = [&](const char* key) {
        const auto section = dat.find("zBoss4");
        if (section == dat.end()) return 0.0f;
        const auto value = section->second.find(key);
        return value == section->second.end() ? 0.0f : static_cast<float>(std::atof(value->second.c_str()));
    };
    constexpr float kSecond = 120;  // ticks
    health = full = read("Health");
    bar_on = static_cast<uint32_t>(read("Health Meter Start Trigger"));
    bar_off = static_cast<uint32_t>(read("Health Meter End Trigger"));
    bar_width = read("Health Meter Screen Percentage") / 100;
    starts_ = static_cast<uint32_t>(read("Start Trigger"));
    dies = static_cast<uint32_t>(read("Death Trigger"));
    breeds_ = static_cast<uint32_t>(read("Recluse Trigger Received"));
    recluses = static_cast<int>(read("Max Spawned Recluse"));
    move_delay_ = read("Movement Delay") * kSecond;
    approach_ = read("Approach Distance");
    tolerance_ = 50;  // "Distance Tolerance", which the file lacks: the script's own
    leash_ = read("Movement Radius");
    speed_ = read("Movement Speed") / kSecond;
    turn_ = read("Turn Rate") / kSecond;
    close_ = read("Phase Distance");
    clear_ = read("Phase Distance Tolerance");
    phase_health_ = read("Phase Health");
    delay_min_ = read("Shot Delay Min") * kSecond;
    delay_max_ = read("Shot Delay Max") * kSecond;
    range_ = read("Attack Range");
    gun_ = read("DMAT Health");
    shot_damage = read("DMAT Damage");
    shot_speed = read("DMAT Speed");
    shot_gravity = read("DMAT Gravity");
    scatter_across = read("DMAT Horizontal Inaccuracy");
    scatter_up = read("DMAT Vertical Inaccuracy");
    beam_damage = read("Beam Damage");
    beam_min_ = read("Beam Duration Min") * kSecond;
    beam_max_ = read("Beam Duration Max") * kSecond;
    // As Lag::turn takes them: degrees a tick, and what each step of four ticks adds and takes (0x10002880).
    turn_most_ = read("Beam Turn Rate Max") / kSecond;
    turn_gain_ = read("Beam Acceleration") * kStep / (kSecond * kSecond);
    turn_brake_ = read("Beam Decceleration") * kStep / kSecond;  // sic
}

void Maloar::go(State state) {
    state_ = state;
    time_ = 0;
}

void Maloar::receive(uint32_t number) {
    if (state_ == State::Dormant && number == starts_) {
        attack_wait_ = 0;  // it has run down while the boss waited: the first attack comes at once
        go(State::Idle);
        return;
    }
    // zBoss4.dll (0x10001cf0): no recluse while it waits or shifts out.
    if (number == breeds_ && state_ != State::Dormant && state_ != State::ShiftOut && !dead()) deed_.recluse = true;
}

Maloar::Deed Maloar::take() {
    Deed out = std::move(deed_);
    deed_ = {};
    return out;
}

void Maloar::turn(const Vec3& player) {
    const float off = turn_of(toward(position_, player) - yaw_);
    yaw_ += std::clamp(off, -turn_ * kStep, turn_ * kStep);
    head_ += std::clamp(std::clamp(off, -kHeadMost, kHeadMost) - head_, -kStep, kStep);
}

// zBoss4.dll (0x10004400): when its time has come and the player is in range.
bool Maloar::attack(float away) {
    if (attack_wait_ >= 0 || away > range_) return false;
    if (has_gun()) {
        go(State::Antic);
    } else {
        go(State::Windup);
    }
    return true;
}

// zBoss4.dll (0x10004310): a walk back or to a side for two seconds. It takes the place even of an attack just begun.
void Maloar::strafe(const Chance& chance) {
    if (strafe_wait_ >= 0) return;
    strafe_wait_ = kStrafeTime;
    const int way = static_cast<int>(chance(0, 2.999f));
    forward_ = way == 0 ? -speed_ : 0;
    if (way != 0) side_ = way == 1 ? -speed_ : speed_;  // back keeps the side of the last one
    walking_ = way == 0 ? "a_boss4_walk_backward" : way == 1 ? "a_boss4_walk_right" : "a_boss4_walk_left";
    go(State::Strafe);
}

void Maloar::rest() {
    move_wait_ = move_delay_;
    walking_ = "a_boss4_idle";
    go(State::Idle);
}

void Maloar::shift() {
    deed_.sounds.push_back("Phase Sound");
    go(State::ShiftOut);
}

void Maloar::step(const Vec3& player, const Walk& walk, const Chance& chance) {
    if (state_ == State::Dormant || dead()) return;
    time_ += kStep;
    attack_wait_ -= kStep;
    strafe_wait_ -= kStep;
    const float away = apart(position_, player);
    const auto move = [&](float forward, float side) {
        const float c = std::cos(yaw_ / kDegrees), s = std::sin(yaw_ / kDegrees);
        const Vec3 to = walk(position_, {position_.x + (forward * c - side * s) * kStep,
                                         position_.y + (forward * s + side * c) * kStep, position_.z});
        if (apart(to, home_) > leash_) return false;
        position_ = to;
        return true;
    };
    switch (state_) {
        case State::Idle:
            turn(player);
            if (attack(away)) return strafe(chance);
            // ponytail: its band round the distance it likes is empty ("Approach Lag Distance" is 0).
            move_wait_ -= kStep;
            if (move_wait_ < 0)
                go(State::Walk);
            else
                strafe(chance);
            break;
        case State::Walk: {
            turn(player);
            if (attack(away)) return;
            if (std::fabs(away - approach_) <= tolerance_ / 8) return rest();
            if (away < approach_ && away < close_) return shift();
            const bool near = away < approach_;
            walking_ = near ? "a_boss4_walk_backward" : "a_boss4_walk_forward";
            if (!move(near ? -speed_ : speed_, 0)) return rest();
            break;
        }
        case State::Strafe:
            turn(player);
            if (away < close_) return shift();
            if (!move(forward_, side_)) strafe_wait_ = -1;
            if (strafe_wait_ < 0) {
                rest();
                strafe_wait_ = chance(180, 360);
            }
            break;
        case State::ShiftOut:
            if (time_ >= kShift) {
                // To a point clear of where it stands and of the player (0x10002430).
                size_t to = 0;
                const size_t first = static_cast<size_t>(chance(0, 3.999f));
                for (size_t i = 0; i < points_.size(); ++i) {
                    to = (first + i) % points_.size();
                    const Vec3 at = {points_[to].m[12], points_[to].m[13], points_[to].m[14]};
                    if (apart(at, position_) > clear_ && apart(at, player) > clear_) break;
                }
                position_ = {points_[to].m[12], points_[to].m[13], points_[to].m[14]};
                yaw_ = toward(position_, player);
                lag_ = {};
                head_ = 0;
                pitch_ = 10;
                go(State::ShiftIn);
            }
            break;
        case State::ShiftIn:
            if (time_ >= kShift) go(State::Windup);  // every shift ends in a beam
            break;
        case State::Windup:
            if (time_ >= kWindup) {
                lag_ = {};
                burn_ = chance(beam_min_, beam_max_);
                go(State::Beam);
            }
            break;
        case State::Beam:
            burn_ -= kStep;
            if (burn_ < 0) {
                deed_.sounds.push_back("Mouth Outro Sound");
                attack_wait_ = chance(delay_min_, delay_max_);
                rest();
            }
            break;
        case State::Antic:
            if (time_ >= kAntic) go(State::Fire);
            break;
        case State::Fire:
            turn(player);
            if (time_ >= kShotAt && time_ - kStep < kShotAt) {
                deed_.shot = true;
                deed_.sounds.push_back("DMAT Fire Sound");
            }
            if (time_ >= kFire) {
                attack_wait_ = chance(delay_min_, delay_max_);
                rest();
            }
            break;
        default:
            break;
    }
}

// zBoss4.dll (0x10002880): the head lags behind the player, its body stands still, and it reaches 89 degrees round.
void Maloar::aim(const Vec3& emitter, const Vec3& target) {
    float wanted = turn_of(toward(emitter, target) - yaw_);
    wanted = std::clamp(wanted, -kHeadMost, kHeadMost);
    lag_.turn(head_, head_ + turn_of(wanted - head_), turn_most_, turn_gain_, turn_brake_);
    head_ = std::clamp(turn_of(head_), -kHeadMost, kHeadMost);
    const float flat = std::hypot(target.x - emitter.x, target.y - emitter.y);
    pitch_ = (std::atan2(target.z - emitter.z, flat) * kDegrees + 15 * pitch_) / 16;
}

void Maloar::hit(float amount) {
    if (dead() || amount <= 0) return;
    health -= amount;
    if (gun_ > 0) {
        gun_ -= amount;
        if (gun_ <= 0) deed_.broke = true;
    }
    if (health > 0) {
        deed_.sounds.push_back("Hit Sound");
        return;
    }
    deed_.died = true;
    go(State::Dead);
}

// zBoss4.dll (0x10001cf0), OnTarget of slavezero.exe 0x004061c0: within about 32 degrees.
void Maloar::dodge(const Vec3& from, const Vec3& way) {
    if ((state_ != State::Idle && state_ != State::Walk) || health > phase_health_) return;
    const Vec3 to = {position_.x - from.x, position_.y - from.y, position_.z + 50 - from.z};
    const float length = std::sqrt(to.x * to.x + to.y * to.y + to.z * to.z);
    if (to.x * way.x + to.y * way.y + to.z * way.z >= 0.85f * length) shift();
}

const char* Maloar::animation() const {
    switch (state_) {
        case State::Walk:
        case State::Strafe:
            return walking_;
        case State::ShiftOut:
            return "a_boss4_shift_out";
        case State::ShiftIn:
            return "a_boss4_shift_in";
        case State::Windup:
        case State::Beam:
            return "a_boss4_mouthbeam";
        case State::Antic:
            return "a_boss4_fire_dmat_antic";
        case State::Fire:
            return "a_boss4_fire_dmat_fire";
        default:
            return "a_boss4_idle";
    }
}

bool Maloar::loops() const {
    return state_ == State::Idle || state_ == State::Walk || state_ == State::Strafe;
}

}  // namespace sz
