// The player mech: walking, turning, jumping and which animation it shows. Behaviour as in the original's zPlayer.dll,
// values in docs/exploration.md.
#pragma once
#include <string>

#include "game/collision.h"

namespace sz {

// What the player holds during one step.
struct Keys {
    bool forward = false, back = false, left = false, right = false;  // left and right: strafing
    bool turn_left = false, turn_right = false, look_up = false, look_down = false, center = false;
    bool jump = false;
    bool fire = false, rockets = false, stomp = false, switch_weapon = false;  // the battle's
    bool view = false;                                                         // the other camera
};

// The place of something standing at `position` and facing `yaw` (degrees); pitched and rolled, it tumbles.
Matrix standing(const Vec3& position, float yaw, float pitch = 0, float roll = 0);

class Player {
public:
    // The game runs on ticks of 1/120 s; one step is the four of a 30 Hz frame of the original.
    static constexpr int kTicks = 4;
    static constexpr float kStepSeconds = kTicks / 120.0f;

    enum class State { Idle, Walk, Back, Turn, StrafeLeft, StrafeRight, Air };

    // `position` are the feet; yaw in degrees, 0 along +x, positive to the left.
    Player(const Vec3& position, float yaw);
    // Where a start object of a level says (player_start_1).
    explicit Player(const Matrix& start);

    // The mouse, at any time: degrees, positive turns left and looks up.
    void look(float yaw, float pitch);
    // As look(), but to these angles to the bit: a saved game plays the same.
    void face(float yaw, float pitch);
    void step(const World& world, const Keys& keys);
    // Carried up or down by what it stands on: a lift.
    void ride(float dz) { position_.z += dz; }
    // Set down by a scene: from here on this is also where a fall out of the level leads back to.
    void put(const Vec3& feet, float yaw) {
        position_ = start_ = feet;
        yaw_ = yaw;
        fall_ = 0;
        hanging_ = false;
        pulled_ = 0;
    }
    // Shows this animation for `ticks` in place of the one of its movement: a punch, a stomp, dying.
    void act(const char* animation, float ticks);
    // The gun arm, laid over the upper body while the legs go on. The trigger brings it up into `pose`, the aim of
    // the gun in hand; true: it is up and may fire. It goes down kKeepUp ticks after the trigger was last pulled.
    // With a one handed gun the left arm goes on as before.
    bool hold_gun(const char* pose, bool one_handed);
    // A pull that brought the arm up and has not fired yet: it fires even when the trigger is let go.
    bool owes_shot() const { return owes_ && keep_up_ > 0; }
    // A shot from the raised gun: its recoil plays on the arm.
    void shoot(const char* animation);
    // The arm down again at once, after a camera scene; a change of guns ends too.
    void drop_gun();
    // Changing guns: the upper body puts the one in the hand on its back, over whatever the legs do; again in the
    // middle of it, it starts over. Not while it stomps or pulls itself up.
    void stow_gun();
    // The gun is at the back: what was there goes into the hand now, with draw_gun().
    bool stowed() const { return swap_ == Swap::Stow && overlay_.swap_time >= kSwap; }
    // `pose`: the aim of the new gun, for an arm that was up before; nullptr: the hand stays empty.
    void draw_gun(const char* pose, bool one_handed);
    // From stow_gun() until the other gun is ready: nothing fires.
    bool swapping() const { return swap_ != Swap::None; }

    // In ticks, as zPlayer.dll has them: from the pull to the first shot, and how long the arm stays up after.
    static constexpr float kRaise = 40, kKeepUp = 500;
    // The length of the animations of a change of guns; they play at twice the speed.
    static constexpr float kSwap = 117, kSwapSpeed = 2;

    const Vec3& position() const { return position_; }
    float yaw() const { return yaw_; }
    float shake() const { return shake_; }  // how far the camera is thrown off, to the right and up
    // Shakes the camera up to `strength` units, dying down over `ticks`: a landing, a building that falls.
    void quake(float strength, float ticks);
    // Looking out of the mech's head in place of following it; Keys::view changes it.
    bool first_person() const { return first_person_; }
    void set_first_person(bool on) { first_person_ = on; }
    float pitch() const { return pitch_; }  // positive up
    // Leaning into a turn while walking, degrees, positive to the right: the mech and the picture behind it alike.
    // `share` of the way through the last step, as the picture is drawn between two of them.
    float lean(float share = 1) const { return leant_ + (lean_ - leant_) * share; }
    // How far the head is turned to the left, to where the mouse is heading.
    float glance(float share = 1) const { return glanced_ + (glance_ - glanced_) * share; }
    // Where it stands with its feet at `at`, turned and leaning.
    Matrix place(const Vec3& at, float share = 1) const { return standing(at, yaw_, 0, lean(share)); }
    State state() const { return state_; }
    // From a ledge, by the hands: forward or jump pull it up.
    bool hanging() const { return hanging_; }
    // For Scene::pose.
    const std::string& animation() const { return animation_; }
    float animation_time() const { return time_; }
    bool animation_loops() const { return loops_; }
    const Fade& fade() const { return fade_; }  // out of the animation before
    // The raised gun, and the upper body tipped with the view; a dying mech lies as its animation says.
    Overlay overlay(float share = 1) const {
        Overlay out = overlay_;
        const bool dying = animation_ == "slave0_death";
        out.tilt = dying ? 0 : pitch_;
        out.glance = dying ? 0 : glance(share);
        out.chest = "a_slave0_live_body_torso";
        out.head = "a_slave0_live_head_skull";
        return out;
    }
    // The animation of the jets on its back (a_slave0_jets), named as the mech's one; "slave0_hide": they are off.
    const std::string& jets() const { return jets_; }
    float jets_time() const { return jets_time_; }
    bool jets_loop() const { return jets_.find("apex") != std::string::npos; }

private:
    void move(const World& world, const Keys& keys);
    void fly(const World& world, bool roofed, float ceiling, bool grounded, float floor);
    void shake_camera();
    void keep_to_floor(bool grounded, float floor);
    void stride(const World& world, const Keys& keys, bool roofed, float ceiling);
    void pose_on_ground(const Keys& keys, float turned);
    void play_strafe(State was);
    void come_to_rest(State was);
    bool no_head_room(const World& world, const Vec3& to) const;
    void sway(const Keys& keys);
    void hang(const Keys& keys);
    bool ledge_in_reach(const World& world, float& height) const;
    void thrust(State was);
    void burn(const std::string& animation);
    void play(const char* animation, float speed, bool loops);
    void change(const char* animation);
    void swap(float ticks);

    Vec3 position_, start_;
    float yaw_, pitch_ = 0, fall_ = 0;  // fall_: upward speed per tick
    bool hoisting_ = false;             // pulling itself onto ledge_
    Vec3 ledge_{};
    bool hanging_ = false;  // by the hands from a ledge; state_ stays Air
    Vec3 over_{};           // the way over onto it, fixed when it takes hold; z: the height of the ledge
    float pulled_ = 0;      // ticks into the pull up from there, 0: not begun
    float walked_ = 0;      // way of the last step over the ground
    // lean() and glance(), and what they were a step earlier.
    float lean_ = 0, leant_ = 0, glance_ = 0, glanced_ = 0;
    float faced_;           // yaw at the end of the last step: what is off it since, the mouse turned
    float swung_[2] = {};   // the mouse in the two steps before, degrees to the right
    bool walking_ = false;  // the last step walked forward or back
    float shake_ = 0, quake_ = 0, quaked_ = 0;  // quake_: ticks left, quaked_: since the last new offset
    float quake_strength_ = 0, quake_ticks_ = 0;
    uint32_t noise_ = 1;
    bool first_person_ = false, view_held_ = false;
    State state_ = State::Idle;
    std::string animation_;
    float time_ = 0, speed_ = 1, acting_ = 0;  // acting_: ticks left of what act() shows
    bool loops_ = true;
    std::string jets_ = "slave0_hide";
    float jets_time_ = 1;  // key 0 of the animations is the model at rest
    Fade fade_;
    Overlay overlay_;
    float keep_up_ = 0, raised_ = 0;  // ticks left with the arm up, ticks since it started up
    bool owes_ = false;
    enum class Swap { None, Stow, Draw };
    Swap swap_ = Swap::None;
    float fade_ticks_ = 0;  // how long the change takes
};

}  // namespace sz
