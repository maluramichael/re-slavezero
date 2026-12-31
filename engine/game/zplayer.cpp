#include "game/zplayer.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace sz {
namespace {

// Per tick.
constexpr float kForward = 1.4f, kBackward = 0.5f, kStrafe = 1.4f;
constexpr float kJump = 3.28f, kGravity = 0.05f;
constexpr float kSettle = 0.6667f;  // how fast the feet go down a small step
constexpr float kTurn = 1.0f;       // degrees, turning and looking with keys
constexpr float kPitchLimit = 70;
// The body: two balls above each other, the upper one ending below what the game counts as height.
constexpr float kRadius = 16, kHeight = 70;
constexpr float kNiche = 60;  // lower than this over a floor, and a jump into it ends for good
const std::vector<float> kBalls = {16.19f, 44.45f};
constexpr float kStepUp = 25;  // highest step the mech walks up
// Falling past a ledge it hangs on to it (slavezero.exe 0x0041b560, zPlayer.dll 0x100028f0): looked for so far ahead,
// to the left and up, in a ball this big; hung from that far below it, if that is this much above the feet. The pull up
// takes slave0_hoist: up, then this far over (its a_slave0_path).
constexpr float kGrabAhead = 20, kGrabLeft = 10, kGrabUp = 75, kGrabBall = 5, kGrabLeast = 60;
constexpr float kPull = 61, kPullOver = 42;  // ticks: all of it, and when it starts going forward
// What is higher it pulls itself onto, walking into it: this high at most, this fast per tick, this far ahead.
constexpr float kHoistReach = 33, kHoist = 1, kHoistAhead = 20.7f;
constexpr float kSnap = 5;     // this far below the feet the floor takes them at once, more on a slope
constexpr float kLost = 5000;  // ponytail: this far below its start it is put back; death comes with health
// Upward speed below which a fall is hard enough for its own landing.
constexpr float kHardLanding = -6;
// The camera trembles after coming down faster than this: a new offset every other step, this far at first, fading.
constexpr float kShakeFall = -3, kShake = 6, kShakeTicks = 80, kShakeHold = 6;
constexpr float kRadians = 3.14159265f / 180;
// Leaning into a turn: per degree turned, at most, and what is left of it a step after the turn.
constexpr float kLean = 0.1f, kLeanMost = 5, kLeanLeft = (1.01f - Player::kTicks / 120.0f) * 0.8f;
// The head: per degree the mouse turned, at most, and what is left of it each step.
constexpr float kGlance = 0.5f, kGlanceMost = 45, kGlanceLeft = 0.8f;
// How long the gun arm takes up and down, measured on the original's pictures.
constexpr float kArmUp = 8, kArmDown = 20;
// How long a change of guns blends in and out, as zPlayer.dll asks for.
constexpr float kSwapIn = 25, kSwapOut = 20;

// No step in any of four directions gets the body anywhere.
bool pinned(const World& world, const Vec3& at) {
    for (const Vec3 step : {Vec3{1, 0, 0}, Vec3{-1, 0, 0}, Vec3{0, 1, 0}, Vec3{0, -1, 0}}) {
        const Vec3 end = world.slide(at, step, kBalls, kRadius);
        if (std::fabs(end.x - at.x) + std::fabs(end.y - at.y) > 0.5f) return false;
    }
    return true;
}

}  // namespace

Player::Player(const Vec3& position, float yaw) : position_(position), start_(position), yaw_(yaw), faced_(yaw) {
    play("slave0_idle01", 1, true);
}

Player::Player(const Matrix& start)
    : Player({start.m[12], start.m[13], start.m[14]}, std::atan2(start.m[1], start.m[0]) / kRadians) {}

Matrix standing(const Vec3& position, float yaw, float pitch, float roll) {
    const float c = std::cos(yaw * kRadians), s = std::sin(yaw * kRadians);
    const Matrix turned = {{c, s, 0, 0, -s, c, 0, 0, 0, 0, 1, 0, position.x, position.y, position.z, 1}};
    if (pitch == 0 && roll == 0) return turned;
    const float a = std::cos(pitch * kRadians), b = std::sin(pitch * kRadians);
    const float d = std::cos(roll * kRadians), e = std::sin(roll * kRadians);
    const Matrix rolled = {{1, 0, 0, 0, 0, d, e, 0, 0, -e, d, 0, 0, 0, 0, 1}};
    const Matrix pitched = {{a, 0, b, 0, 0, 1, 0, 0, -b, 0, a, 0, 0, 0, 0, 1}};
    return multiply(multiply(rolled, pitched), turned);
}

void Player::quake(float strength, float ticks) {
    quake_ = quake_ticks_ = ticks;
    quake_strength_ = strength;
    quaked_ = kShakeHold;
}

void Player::look(float yaw, float pitch) {
    yaw_ = std::fmod(yaw_ + yaw, 360.0f);
    pitch_ = std::max(-kPitchLimit, std::min(kPitchLimit, pitch_ + pitch));
}

void Player::face(float yaw, float pitch) {
    yaw_ = yaw;
    pitch_ = pitch;
}

void Player::act(const char* animation, float ticks) {
    change(animation);
    speed_ = 1;
    loops_ = false;
    time_ = 0;
    acting_ = ticks;
}

bool Player::hold_gun(const char* pose, bool one_handed) {
    overlay_.except = one_handed ? "a_slave0_live_arm_l_tendon" : "";  // as zPlayer excludes it for type 1
    if (keep_up_ <= 0) {
        raised_ = 0;
        owes_ = true;
        overlay_.animation = pose;
        overlay_.from = "a_slave0_live_body_torso";
        overlay_.time = 1;  // key 0 of these animations is the figure at rest, the aim starts at 1
    }
    keep_up_ = kKeepUp;
    return raised_ >= kRaise;
}

void Player::shoot(const char* animation) {
    owes_ = false;
    overlay_.animation = animation;
    overlay_.time = 1;
}

void Player::drop_gun() {
    keep_up_ = overlay_.weight = overlay_.swap_weight = 0;
    owes_ = false;
    swap_ = Swap::None;
}

// As zPlayer.dll (0x100079c5, 0x1000218e, 0x100020fc). Its slave0_fireweap_stow02 and _unstow02 are for the Plasma 400
// and the siege cannon, which no mission of the engine has yet.
void Player::stow_gun() {
    if (hoisting_ || (acting_ > 0 && animation_ == "slave0_stomp")) return;
    overlay_.swap_fade = {};
    if (overlay_.swap_weight > 0) overlay_.swap_fade = {overlay_.swap, overlay_.swap_time, false, 0};
    overlay_.swap = "slave0_fireweap_stow01";
    overlay_.swap_from = "a_slave0_live_body_mid";
    overlay_.swap_time = 1;  // key 0 is the figure at rest
    swap_ = Swap::Stow;
}

void Player::draw_gun(const char* pose, bool one_handed) {
    overlay_.swap = "slave0_fireweap_unstow01";
    overlay_.swap_time = 1;
    overlay_.swap_fade = {};
    swap_ = Swap::Draw;
    if (!pose) {
        keep_up_ = 0;
        owes_ = false;
    } else if (keep_up_ > 0) {
        overlay_.animation = pose;
        overlay_.time = 1;
        overlay_.except = one_handed ? "a_slave0_live_arm_l_tendon" : "";
    }
}

void Player::swap(float ticks) {
    if (swapping()) overlay_.swap_time = std::min(overlay_.swap_time + ticks * kSwapSpeed, kSwap);
    if (swap_ == Swap::Draw && overlay_.swap_time >= kSwap) {
        swap_ = Swap::None;
        if (raised_ < kRaise) raised_ = 0;  // the way up starts over with the new gun
    }
    // A stomp or a punch shows in place of it.
    const bool shows = swapping() && acting_ <= 0;
    overlay_.swap_weight = std::clamp(overlay_.swap_weight + (shows ? ticks / kSwapIn : -ticks / kSwapOut), 0.0f, 1.0f);
    overlay_.swap_fade.weight = std::min(overlay_.swap_fade.weight + ticks / kSwapIn, 1.0f);
}

void Player::play(const char* animation, float speed, bool loops) {
    if (acting_ > 0 || animation_ == animation) return;
    change(animation);
    speed_ = speed;
    loops_ = loops;
    time_ = 0;
}

// The new pose takes over from the old one in as many ticks as the original asks for: mostly 20.
// ponytail: the old pose stands still meanwhile, and a change during a change starts from the newer one alone.
void Player::change(const char* animation) {
    const std::string next = animation;
    const auto has = [&](const char* word) { return next.find(word) != std::string::npos; };
    if (!animation_.empty() && next != animation_) {
        fade_ = {animation_, time_, loops_, 0};
        fade_ticks_ = has("strafe") ? 15.0f : has("land") || has("fall") || has("stomp") ? 10.0f : 20.0f;
    }
    animation_ = next;
}

void Player::burn(const std::string& animation) {
    if (jets_ == animation) return;
    jets_ = animation;
    jets_time_ = 1;
}

// As zPlayer.dll: the jets fire when the mech strafes and when it pulls itself up, not when it jumps. Strafing off a
// ledge they stay on until it lands; let go of the key standing, the flames die down.
// ponytail: without the original's blend between the two, 70 ticks into "slave0_flaredown".
void Player::thrust(State was) {
    const bool strafed = jets_.find("strafe") != std::string::npos;
    if (hoisting_ || pulled_ > 0) {
        burn("slave0_hoist");
    } else if (animation_ == "slave0_death") {
        burn("slave0_hide");
    } else if (hanging_) {
        burn("slave0_hide");
    } else if (state_ == State::Air) {
        // What they were doing goes on; a strafe that began on the ground still reaches its apex.
        const size_t launch = jets_.find("launch");
        if (launch != std::string::npos && jets_time_ >= 73) burn(jets_.substr(0, launch) + "apex");
    } else if (state_ == State::StrafeLeft || state_ == State::StrafeRight) {
        // A punch in between shows in place of the strafe and leaves them as they are.
        if (animation_.find("strafe") != std::string::npos && animation_.find("land") == std::string::npos)
            burn(animation_);
    } else if (was != State::Air && (state_ == State::Idle || state_ == State::Turn) &&
               (strafed || jets_ == "slave0_flaredown")) {
        burn("slave0_flaredown");
    } else {
        burn("slave0_hide");
    }
}

void Player::step(const World& world, const Keys& keys) {
    const State was = state_;
    jets_time_ += static_cast<float>(kTicks);
    sway(keys);
    move(world, keys);
    walking_ = keys.forward != keys.back && !hoisting_ && !hanging_;
    faced_ = yaw_;
    thrust(was);
}

// As zPlayer.dll (0x10006f90, 0x100096d0), once per frame of 4 ticks: the original's do not scale with the frame rate.
void Player::sway(const Keys& keys) {
    // From the angles and not from look(), so that a saved game, which holds only them, sways the same.
    const float mouse = -std::remainder(yaw_ - faced_, 360.0f);
    const float mean = (swung_[0] + swung_[1] + mouse) / 3;
    swung_[0] = swung_[1];
    swung_[1] = mouse;

    leant_ = lean_;
    const bool walks = walking_ && state_ != State::Air && !hoisting_;
    const float turn = keys.turn_left != keys.turn_right ? (keys.turn_right ? kTurn : -kTurn) * kTicks : mean;
    lean_ = walks && turn != 0 ? std::clamp(lean_ + turn * kLean, -kLeanMost, kLeanMost) : lean_ * kLeanLeft;

    glanced_ = glance_;
    if (hoisting_ || hanging_) return;
    // Past its limit it goes back there a step later, as the original's.
    glance_ = std::fabs(glance_) > kGlanceMost ? std::copysign(kGlanceMost, glance_)
                                               : (glance_ - mouse * kGlance) * kGlanceLeft;
}

void Player::move(const World& world, const Keys& keys) {
    const float ticks = static_cast<float>(kTicks);
    time_ += ticks * speed_;
    if (fade_.weight < 1) fade_.weight = std::min(fade_.weight + ticks / fade_ticks_, 1.0f);
    if (keys.view && !view_held_) first_person_ = !first_person_;
    view_held_ = keys.view;
    acting_ = std::max(acting_ - ticks, 0.0f);
    overlay_.time += ticks;
    swap(ticks);
    if (keep_up_ > 0) {
        if (!swapping()) raised_ += ticks;
        keep_up_ -= ticks;
    }
    // A punch or a stomp shows in place of the raised arm.
    const bool up = keep_up_ > 0 && acting_ <= 0;
    overlay_.weight = std::min(std::max(overlay_.weight + (up ? ticks / kArmUp : -ticks / kArmDown), 0.0f), 1.0f);

    const float turned = static_cast<float>(keys.turn_left - keys.turn_right) * kTurn * ticks;
    look(turned, static_cast<float>(keys.look_up - keys.look_down) * kTurn * ticks);
    if (keys.center) pitch_ = 0;

    // ponytail: the original plays slave0_hoist and takes about as long; here the mech only moves the same way.
    if (hoisting_) {
        position_.z = std::min(ledge_.z, position_.z + ticks * kHoist);
        if (position_.z >= ledge_.z) position_ = ledge_;
        hoisting_ = position_.z < ledge_.z;
        walked_ = 0;
        return;
    }
    if (hanging_) {
        hang(keys);
        walked_ = 0;
        return;
    }

    float ceiling = 0;
    const bool roofed = world.ceiling(position_.x, position_.y, position_.z + kRadius, kRadius, ceiling);

    if (keys.jump && state_ != State::Air && (!roofed || position_.z + kHeight < ceiling)) {
        state_ = State::Air;
        fall_ = kJump;
        play("slave0_jump_big_rise", 1, false);
        burn("slave0_hide");
    }

    float floor = 0;
    // The lower ball carries: a floor holds the mech until it is a radius past its edge.
    const bool grounded = world.floor(position_.x, position_.y, position_.z + kStepUp, kRadius, floor);
    if (state_ == State::Air) fly(world, roofed, ceiling, grounded, floor);
    shake_camera();
    if (state_ != State::Air) keep_to_floor(grounded, floor);
    stride(world, keys, roofed, ceiling);
    if (state_ != State::Air) pose_on_ground(keys, turned);
}

// In the air: it lands, catches a ledge or falls on.
void Player::fly(const World& world, bool roofed, float ceiling, bool grounded, float floor) {
    const float ticks = static_cast<float>(kTicks);
    const float old = fall_;
    fall_ -= ticks * kGravity;
    if (roofed && fall_ > 0 && ceiling < position_.z + ticks * fall_ + kHeight) fall_ = 0;
    if (grounded && fall_ <= 0 && position_.z + ticks * fall_ < floor) {
        const bool hard = fall_ < kHardLanding;
        if (old < kShakeFall) {
            quake(kShake, kShakeTicks);
            quake_ += ticks;  // counted down once below, in this step
        }
        position_.z = floor;
        fall_ = 0;
        state_ = State::Idle;
        play(hard ? "slave0_medium fall" : "slave0_jump_big_land", 1, false);
    } else if (float edge = 0; fall_ < 0 && ledge_in_reach(world, edge)) {
        position_.z = edge - kGrabUp;
        fall_ = 0;
        hanging_ = true;
        over_ = {std::cos(yaw_ * kRadians) * kGrabAhead, std::sin(yaw_ * kRadians) * kGrabAhead, edge};
        play("slave0_jump_hang_idle", 1, true);
    } else {
        position_.z += ticks * old;
        if (position_.z < start_.z - kLost) {
            position_ = start_;
            fall_ = 0;
        }
        if (animation_ != "slave0_jump_big_fall") {
            if (fall_ <= 1 && animation_ == "slave0_jump_big_rise") play("slave0_jump_big_apex", 1, false);
            if (fall_ < 0 && time_ >= 40) play("slave0_jump_big_fall", 1, false);
        }
    }
}

void Player::shake_camera() {
    if (quake_ <= 0) return;
    const float ticks = static_cast<float>(kTicks);
    quake_ -= ticks;
    quaked_ += ticks;
    if (quake_ <= 0) {
        shake_ = 0;
    } else if (quaked_ >= kShakeHold) {
        quaked_ = 0;
        noise_ = noise_ * 214013 + 2531011;
        shake_ = (static_cast<float>(noise_ >> 16 & 0x7fff) / 16383.5f - 1) * quake_strength_ * quake_ / quake_ticks_;
    }
}

// On the ground: off an edge into the air, down a slope, or on the floor.
void Player::keep_to_floor(bool grounded, float floor) {
    const float above = grounded ? position_.z - floor : kStepUp + 1;
    if (above > kStepUp) {
        state_ = State::Air;
        fall_ = 0;
        play("slave0_jump_big_fall", 1, false);
    } else if (above > std::max(kSnap, walked_ + 0.1f)) {  // a slope up to 45 degrees is walked down
        position_.z = std::max(floor, position_.z - std::min(static_cast<float>(kTicks) * kSettle, 20.0f));
    } else {
        position_.z = floor;
    }
}

// Forward along the view, to the side across it; both together are faster than one, as in the original.
void Player::stride(const World& world, const Keys& keys, bool roofed, float ceiling) {
    const float ticks = static_cast<float>(kTicks);
    const bool forward = keys.forward && !keys.back, back = keys.back && !keys.forward;
    const bool left = keys.left && !keys.right, right = keys.right && !keys.left;
    const float radians = yaw_ * kRadians;
    const float ahead = (forward ? kForward : back ? -kBackward : 0) * ticks;
    const float aside = (right ? kStrafe : left ? -kStrafe : 0) * ticks;
    const Vec3 move = {std::cos(radians) * ahead + std::sin(radians) * aside,
                       std::sin(radians) * ahead - std::cos(radians) * aside, 0};

    walked_ = std::hypot(move.x, move.y);
    if (move.x == 0 && move.y == 0) return;
    const Vec3 flat = world.slide(position_, move, kBalls, kRadius);
    Vec3 to = flat;
    float floor = 0;
    // Something in the way on the ground: perhaps only a step.
    const auto progress = [&](const Vec3& end) {
        return (end.x - position_.x) * move.x + (end.y - position_.y) * move.y;
    };
    if (state_ != State::Air && progress(flat) < 0.999f * (move.x * move.x + move.y * move.y)) {
        const Vec3 high = world.slide({position_.x, position_.y, position_.z + kStepUp}, move, kBalls, kRadius);
        if (progress(high) > progress(flat) + 0.001f) to = high;
        const float x = position_.x + std::cos(radians) * kHoistAhead;
        const float y = position_.y + std::sin(radians) * kHoistAhead;
        if (forward && (!roofed || position_.z + kHoistReach + kHeight < ceiling) && progress(to) <= 0 &&
            world.floor(x, y, position_.z + kHoistReach, kRadius, floor) && floor > position_.z + kStepUp) {
            ledge_ = {x, y, floor};
            hoisting_ = true;
        }
    }
    // Not in the air onto a floor the mech has no head room over: landing there lifts it into a niche it never gets
    // out of again (M04_A).
    float under = 0, over = 0;
    if (state_ == State::Air && world.floor(to.x, to.y, position_.z + kStepUp, kRadius, under) && under > position_.z &&
        world.ceiling(to.x, to.y, under + kRadius, kRadius, over) && under + kNiche > over)
        to = position_;
    const Vec3 before = position_;
    position_.x = to.x;
    position_.y = to.y;
    if (state_ != State::Air && world.floor(to.x, to.y, position_.z + kStepUp, kRadius, floor) && floor > position_.z) {
        position_.z = floor;
        // Not up into a crack no step leads out of again (M04_A); assumption: the original collides the way up.
        if (pinned(world, position_)) position_ = before;
    }
}

// What it does on the ground, by the keys, and the animation of that. Strafing wins over walking in what is shown.
void Player::pose_on_ground(const Keys& keys, float turned) {
    const bool forward = keys.forward && !keys.back, back = keys.back && !keys.forward;
    const bool left = keys.left && !keys.right, right = keys.right && !keys.left;
    const State was = state_;
    state_ = left          ? State::StrafeLeft
             : right       ? State::StrafeRight
             : forward     ? State::Walk
             : back        ? State::Back
             : turned != 0 ? State::Turn
                           : State::Idle;
    switch (state_) {
        case State::Walk:
            play("slave0_run", 1.2f, true);
            break;
        case State::Back:
            play("slave0_walk_backwards", 1.3f, true);
            break;
        case State::Turn:
            play("slave0_walk", 1, true);
            break;
        case State::StrafeLeft:
        case State::StrafeRight: {
            const bool to_left = state_ == State::StrafeLeft;
            const char* launch = to_left ? "slave0_strafe_left_launch" : "slave0_strafe_right_launch";
            const char* apex = to_left ? "slave0_strafe_left_apex" : "slave0_strafe_right_apex";
            if (was != state_) play(launch, 0.9f, false);
            if (animation_ == launch && time_ >= 73) play(apex, 0.9f, true);
            break;
        }
        default:
            come_to_rest(was);
            break;
    }
}

void Player::come_to_rest(State was) {
    if (was == State::StrafeLeft) play("slave0_strafe_left_land", 0.9f, false);
    if (was == State::StrafeRight) play("slave0_strafe_right_land", 0.9f, false);
    if (was == State::Walk || was == State::Back || was == State::Turn) play("slave0_idle01", 1, true);
    // Landings play to their end first.
    const float length = animation_ == "slave0_jump_big_land" ? 161.0f
                         : animation_ == "slave0_medium fall" ? 193.0f
                                                              : 33.0f;
    if (!loops_ && time_ >= length) play("slave0_idle01", 1, true);
}

// ponytail: whatever has a floor there is a ledge; the original takes the level and buildings, no other object.
bool Player::ledge_in_reach(const World& world, float& height) const {
    const float c = std::cos(yaw_ * kRadians), s = std::sin(yaw_ * kRadians);
    const float x = position_.x + c * kGrabAhead - s * kGrabLeft, y = position_.y + s * kGrabAhead + c * kGrabLeft;
    const float up = position_.z + kGrabUp;
    float over = 0;
    // The ball has to be free, and the floor under it high enough, with head room as for a jump.
    if (!world.floor(x, y, up + kGrabBall, kGrabBall, height) || height > up - kGrabBall ||
        height <= position_.z + kGrabLeast)
        return false;
    if (world.ceiling(x, y, height + kRadius, kRadius, over) && height + kNiche > over) return false;
    // And the way over onto it is free, or the pull up ends inside a wall (M02_B).
    const Vec3 top = {position_.x, position_.y, height}, ahead = {c * kGrabAhead, s * kGrabAhead, 0};
    const Vec3 end = world.slide(top, ahead, kBalls, kRadius);
    return std::hypot(end.x - top.x - ahead.x, end.y - top.y - ahead.y) < 0.1f;
}

// Forward or jump pull it up, back lets it go.
// ponytail: straight up and then over; the original follows the curve of a_slave0_path, which bends back on the way.
void Player::hang(const Keys& keys) {
    const float ticks = static_cast<float>(kTicks);
    if (pulled_ == 0 && !keys.jump && !(keys.forward && !keys.back)) {
        if (keys.back && !keys.forward) {
            hanging_ = false;
            play("slave0_jump_big_fall", 1, false);
        }
        return;
    }
    if (pulled_ == 0) play("slave0_hoist", 1, false);
    const float before = std::max(pulled_ - kPullOver, 0.0f);
    pulled_ = std::min(pulled_ + ticks, kPull);
    const float share = (std::max(pulled_ - kPullOver, 0.0f) - before) / (kPull - kPullOver);
    position_.x += over_.x * share;
    position_.y += over_.y * share;
    position_.z = over_.z - kGrabUp * (1 - std::min(pulled_ / kPullOver, 1.0f));
    if (pulled_ < kPull) return;
    hanging_ = false;
    pulled_ = 0;
    state_ = State::Idle;
    play("slave0_idle01", 1, true);
}

}  // namespace sz
