// The player in the engine alone, no window: fixed routes through the start of m01_a, with the speeds and the jump
// measured in the original (docs/exploration.md).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

#include "game/collision.h"
#include "game/controls.h"
#include "game/wcamera.h"
#include "game/zplayer.h"
#include "re/test.h"
#include "scene/scene.h"

using re::test::check;

namespace {

// A square floor or wall as two triangles.
void add_quad(std::vector<sz::Vec3>& out, sz::Vec3 a, sz::Vec3 b, sz::Vec3 c, sz::Vec3 d) {
    out.insert(out.end(), {a, b, c, a, c, d});
}

// A floor at height 0, a step 20 high at x = 100, a wall at x = 300 and a drop behind y = 500.
std::vector<sz::Vec3> course() {
    std::vector<sz::Vec3> out;
    add_quad(out, {-500, -500, 0}, {100, -500, 0}, {100, 500, 0}, {-500, 500, 0});
    add_quad(out, {100, -500, 20}, {400, -500, 20}, {400, 500, 20}, {100, 500, 20});
    add_quad(out, {100, -500, 0}, {100, 500, 0}, {100, 500, 20}, {100, -500, 20});
    add_quad(out, {300, -500, 0}, {300, 500, 0}, {300, 500, 300}, {300, -500, 300});
    return out;
}

void steps(sz::Player& player, const sz::World& world, const sz::Keys& keys, int count) {
    for (int i = 0; i < count; ++i) player.step(world, keys);
}

bool near_to(float value, float wanted, float slack) {
    return std::fabs(value - wanted) <= slack;
}

std::string at(const sz::Player& player) {
    const sz::Vec3& p = player.position();
    return std::to_string(p.x) + " " + std::to_string(p.y) + " " + std::to_string(p.z);
}

// One second is 30 steps: how far the feet get.
float speed(const sz::World& world, sz::Player player, const sz::Keys& keys) {
    const sz::Vec3 from = player.position();
    steps(player, world, keys, 30);
    return std::hypot(player.position().x - from.x, player.position().y - from.y);
}

// Highest point and number of steps in the air of one jump from where the player stands.
std::pair<float, int> jump(const sz::World& world, sz::Player& player, const sz::Keys& held) {
    const float ground = player.position().z;
    sz::Keys keys = held;
    keys.jump = true;
    player.step(world, keys);
    float high = player.position().z - ground;
    int count = 1;
    while (player.state() == sz::Player::State::Air && count < 200) {
        player.step(world, held);
        high = std::max(high, player.position().z - ground);
        ++count;
    }
    return {high, count};
}

}  // namespace

RE_TEST(player_moves_on_a_course) {
    const sz::World world(course());
    sz::Keys forward, back, right, turn;
    forward.forward = true;
    back.back = true;
    right.right = true;
    turn.turn_left = true;

    sz::Player player({0, 0, 0}, 90);  // facing +y
    player.step(world, {});
    check(near_to(speed(world, player, forward), 168, 0.1f), "forward 168 a second");
    check(near_to(speed(world, player, back), 60, 0.1f), "backward 60 a second");
    check(near_to(speed(world, player, right), 168, 0.1f), "sideways 168 a second");
    sz::Player strafing = player;
    steps(strafing, world, right, 5);
    check(strafing.position().x > 20 && near_to(strafing.position().y, 0, 0.1f), "right of +y is +x: " + at(strafing));

    steps(player, world, turn, 30);
    check(near_to(player.yaw(), 210, 0.1f), "turns 120 degrees a second: " + std::to_string(player.yaw()));

    const auto flown = jump(world, player, {});
    check(near_to(flown.first, 114.25f, 0.1f), "jumps 114.25 high: " + std::to_string(flown.first));
    float shook = std::fabs(player.shake());
    check(shook > 0 && shook <= 6, "the camera trembles on landing: " + std::to_string(shook));
    for (int i = 0; i < 24; ++i) {
        player.step(world, {});
        shook = std::max(shook, std::fabs(player.shake()));
    }
    check(shook <= 6 && player.shake() == 0, "and is still again after 80 ticks");
    check(near_to(static_cast<float>(flown.second), 34, 1), "lands after 34 frames: " + std::to_string(flown.second));

    sz::Player walker({0, 0, 0}, 0);  // facing +x
    walker.step(world, {});
    steps(walker, world, forward, 30);
    check(near_to(walker.position().z, 20, 0.1f) && walker.position().x > 150, "up a step of 20: " + at(walker));
    steps(walker, world, forward, 90);
    check(walker.position().x <= 284 && walker.position().x > 284 - 5.6f,
          "the wall stops it less than a step short: " + at(walker));
    steps(walker, world, back, 150);
    check(near_to(walker.position().z, 0, 0.1f), "down the step again: " + at(walker));

    // A vehicle's ball stops the mech like a wall; what is already in it can still get out.
    sz::World open{std::vector<sz::Vec3>{}};
    open.set_balls({{{50, 0, 16}, 20}});
    const float at_ball = open.slide({0, 0, 0}, {12, 0, 0}, {16}, 16).x,
                stuck = open.slide({12, 0, 0}, {12, 0, 0}, {16}, 16).x,
                leaving = open.slide({30, 0, 0}, {-12, 0, 0}, {16}, 16).x;
    check(at_ball == 12 && stuck == 12 && leaving == 18, "a ball is in the way: " + std::to_string(at_ball) + " " +
                                                             std::to_string(stuck) + " " + std::to_string(leaving));

    sz::Player faller({0, 450, 0}, 90);
    faller.step(world, {});
    steps(faller, world, forward, 30);
    check(faller.state() == sz::Player::State::Air && faller.position().z < -10,
          "off the edge it falls: " + at(faller));
}

// The jets play the mech's strafe and die down after it; a jump does not fire them.
RE_TEST(player_jets_fire_when_it_strafes_not_when_it_jumps) {
    const sz::World world(course());
    sz::Keys right, forward, leap;
    right.right = true;
    forward.forward = true;
    leap.jump = true;
    const auto check_jets = [](const sz::Player& player, const char* wanted, const char* when) {
        check(player.jets() == wanted, std::string(when) + ": " + player.jets());
    };

    sz::Player player({0, 0, 0}, 90);
    player.step(world, {});
    check_jets(player, "slave0_hide", "standing");
    player.step(world, right);
    check_jets(player, "slave0_strafe_right_launch", "starting to strafe");
    check(player.jets_time() == 1 && !player.jets_loop(), "from its first key, once");
    steps(player, world, right, 25);
    check_jets(player, "slave0_strafe_right_apex", "strafing on");
    check(player.jets_loop(), "the flames pulse as long as it strafes");
    steps(player, world, {}, 40);
    check_jets(player, "slave0_flaredown", "the key let go");
    player.step(world, forward);
    check_jets(player, "slave0_hide", "walking");
    player.step(world, leap);
    check_jets(player, "slave0_hide", "jumping");
    player.step(world, right);
    check_jets(player, "slave0_hide", "strafing in a jump");

    sz::Player faller({0, 450, 0}, 180);  // +y is on its right
    faller.step(world, {});
    steps(faller, world, right, 30);
    check(faller.state() == sz::Player::State::Air, "strafed off the edge: " + at(faller));
    check_jets(faller, "slave0_strafe_right_apex", "falling out of a strafe");
}

// The timing measured on the original (docs/exploration.md): 40 ticks from the pull to the first shot, the arm up
// until 500 ticks after it, then down over 20.
RE_TEST(player_gun_arm_comes_up_stays_up_and_goes_down) {
    const sz::World world(course());
    sz::Player player({0, 0, 0}, 90);
    const char* pose = "slave0_fireweap_type1_idle";
    const auto wait = [&](int steps) {
        for (int i = 0; i < steps; ++i) player.step(world, {});
    };
    check(player.overlay().weight == 0 && !player.owes_shot(), "lowered at the start");

    int steps = 0;
    while (!player.hold_gun(pose, true) && steps < 100) {
        player.step(world, {});
        ++steps;
    }
    check(steps * sz::Player::kTicks == static_cast<int>(sz::Player::kRaise), "the first shot after 40 ticks");
    check(player.overlay().weight == 1 && player.overlay().animation == pose &&
              player.overlay().from == "a_slave0_live_body_torso" &&
              player.overlay().except == "a_slave0_live_arm_l_tendon" && player.owes_shot(),
          "by then the torso aims, without the left arm");

    player.shoot("slave0_fireweap_type1_fire1");
    check(!player.owes_shot() && player.overlay().time == 1, "the recoil starts at the aim");
    wait(static_cast<int>(sz::Player::kKeepUp) / sz::Player::kTicks - 1);
    check(player.overlay().weight == 1, "still up just before 500 ticks");
    check(player.hold_gun(pose, true), "a second pull fires at once");
    wait(static_cast<int>(sz::Player::kKeepUp) / sz::Player::kTicks);
    wait(2);
    check(player.overlay().weight > 0 && player.overlay().weight < 1, "going down, not gone at once");
    wait(3);
    check(player.overlay().weight == 0, "down after 20 ticks");

    check(!player.hold_gun(pose, true), "and has to come up again");
    player.act("slave0_stomp", 120);
    wait(10);
    check(player.overlay().weight == 0, "a stomp shows instead of the raised arm");
}

// The timing of zPlayer.dll: 117 ticks at twice the speed to the back, the same again for the other gun.
RE_TEST(player_changes_guns_with_the_upper_body) {
    const sz::World world(course());
    sz::Player player({0, 0, 0}, 90);
    sz::Keys forward;
    forward.forward = true;
    const auto wait = [&](int steps) {
        for (int i = 0; i < steps; ++i) player.step(world, forward);
    };
    while (!player.hold_gun("slave0_fireweap_type1_idle", true)) player.step(world, forward);
    player.stow_gun();
    wait(7);
    check(player.overlay().swap == "slave0_fireweap_stow01" && player.overlay().swap_weight == 1 &&
              player.overlay().swap_from == "a_slave0_live_body_mid" && player.animation() == "slave0_run",
          "blended in over 25 ticks, above legs that run on");
    wait(7);
    check(!player.stowed(), "not yet at the back");
    wait(1);
    check(player.stowed(), "at the back after 58 ticks");
    player.draw_gun("slave0_fireweap_type2_idle", false);
    wait(1);
    check(player.overlay().swap == "slave0_fireweap_unstow01" && player.overlay().swap_weight == 1 && !player.stowed(),
          "the other gun without a blend");
    wait(14);
    check(!player.swapping() && player.overlay().animation == "slave0_fireweap_type2_idle" &&
              player.overlay().except.empty() && player.hold_gun("slave0_fireweap_type2_idle", false),
          "an arm that was up aims the new gun at once");
    wait(5);
    check(player.overlay().swap_weight == 0, "blended out over 20 ticks");

    player.stow_gun();
    wait(15);
    player.draw_gun(nullptr, false);
    wait(25);
    check(player.overlay().weight == 0 && !player.swapping(), "an empty hand does not aim");
    player.act("slave0_stomp", 120);
    player.stow_gun();
    check(!player.swapping(), "not during a stomp");
}

RE_TEST(player_keys_from_the_options_file) {
    const sz::Controls plain("", false);
    check(plain.keys({'W', 'E'}).forward && plain.keys({'E'}).jump && !plain.keys({' '}).jump, "the original's keys");
    check(plain.pitch(10) > 0, "classic: mouse down looks up, as the original with Invert Mouse=0");
    const sz::Controls modern(
        "[Controls]\r\nFORWARD_1=UP\r\nFORWARD_2=NONE\r\nJUMP_1=R\r\n[Settings]\r\n"
        "Invert Mouse=0\r\nMouse Sensitivity=2.000000\r\n",
        true);
    check(modern.keys({0x26}).forward && !modern.keys({'W'}).forward, "the file replaces a binding");
    check(modern.keys({'R'}).jump && modern.keys({' '}).jump && !modern.keys({'E'}).jump, "modern adds space");
    check(modern.pitch(10) < 0 && modern.yaw(10) == -5, "mouse down looks down, right turns right, twice as fast");
}

// Half way between two keys a part has turned and moved by half.
RE_TEST(player_animation_between_keys) {
    sz::Model part;
    sz::Track& track = part.tracks["wave"];
    track.length = 10;
    const sz::Quat quarter = {0, 0, 0.7071068f, 0.7071068f};  // around z
    track.turns = {{0, {}, {}}, {10, quarter, quarter}};
    track.moves = {{0, {0, 0, 0}, {}, {}}, {10, {2, 0, 0}, {}, {}}};
    const sz::Matrix half = sz::part_place(part, "wave", 5, false);
    check(near_to(half.m[0], 0.707f, 0.001f) && near_to(half.m[1], 0.707f, 0.001f) && near_to(half.m[12], 1, 0.001f),
          "half way");
    check(near_to(sz::part_place(part, "wave", 2.5f, false).m[12], 0.3125f, 0.001f),
          "eases out of a key without tangent");
    const sz::PartPose start = sz::part_pose(part, "wave", 0, false), end = sz::part_pose(part, "wave", 10, false);
    check(near_to(sz::blend(start, end, 0.25f).offset.x, 0.5f, 0.001f), "a quarter into a change of animation");
    check(near_to(sz::part_place(part, "wave", 15, true).m[12], 1, 0.001f), "starts over");
    check(near_to(sz::part_place(part, "wave", 15, false).m[1], 1, 0.001f), "or stays at its end");
    check(near_to(sz::part_place(part, "none", 5, false).m[0], 1, 0.001f), "an unknown animation leaves it in place");
}

// From the start of the first mission along the bridge as the original walked it (camera logged frame by frame), then
// into its sides and one jump.
RE_TEST_DATA(player_walks_m01_a) {
    sz::Scene scene(game_dir, "m01_a");
    const sz::Instance* start = scene.find("player_start_1");
    check(start != nullptr, "start of the player");
    if (!start) return;
    const sz::World world(scene.solid());
    sz::Player player(start->matrix);
    player.step(world, {});
    check(near_to(player.position().x, 1247.3f, 0.1f) && near_to(player.position().z, 238, 0.1f),
          "stands at the start: " + at(player));
    check(near_to(player.yaw(), 90, 0.1f), "faces along +y");
    const sz::Camera camera = sz::follow_camera(world, player.position(), player.yaw(), player.pitch());
    check(near_to(camera.position.z, 298, 0.1f) && near_to(camera.position.y, -2975.05f, 0.1f),
          "camera where the original's is: " + std::to_string(camera.position.y));

    // The options file picks the view, V changes it; out of the head the eye is where the original's was.
    check(sz::Controls("Fly Mode=3\r\n", true).first_person() && !sz::Controls("Fly Mode=0\n", true).first_person(),
          "Fly Mode 3 is the first person view");
    sz::Player viewer = player;
    viewer.step(world, sz::Controls("", true).keys({'V'}));
    viewer.step(world, sz::Controls("", true).keys({'V'}));
    check(viewer.first_person(), "V changes the view once however long it is held");
    const sz::Camera eye = sz::player_camera(world, viewer, viewer.position());
    check(near_to(eye.position.y - viewer.position().y, 2.4f, 0.1f) && near_to(eye.position.z, 238 + 63.4f, 0.1f),
          "out of the mech's head: " + std::to_string(eye.position.z));
    viewer.look(0, 90);
    const sz::Camera up = sz::player_camera(world, viewer, viewer.position());
    check(near_to(up.position.y - viewer.position().y, -12.3f, 0.1f) && near_to(up.forward.z, 0.99f, 0.01f),
          "looking up 98 degrees at a pitch of 70");

    sz::Keys forward, right, left;
    forward.forward = true;
    right.right = true;
    left.left = true;
    sz::Player runner = player;
    steps(runner, world, forward, 140);
    const sz::Camera behind = sz::follow_camera(world, runner.position(), runner.yaw(), runner.pitch());
    check(near_to(behind.position.y, -2191.0f, 0.2f) && near_to(behind.position.z, 298, 0.1f),
          "after 140 frames forward the original's camera was at y -2191: " + std::to_string(behind.position.y));
    // A beam 32 high crosses the street: walking into it the mech pulls itself up (original: feet 270.3).
    steps(runner, world, forward, 20);
    check(near_to(runner.position().z, 270.3f, 1) && near_to(runner.position().y, -2045.51f, 6),
          "then up onto what stands there, as the original: " + at(runner));

    // Strafing off the start: the original was at x 1135.24 after 20 frames and down on the same ledge after 25.
    sz::Player strafer = player;
    steps(strafer, world, left, 20);
    check(near_to(strafer.position().x, 1135.24f, 0.2f), "strafes as fast as the original: " + at(strafer));
    steps(strafer, world, left, 5);
    check(near_to(strafer.position().z, 223.6f, 0.1f), "on the ledge the original comes down to: " + at(strafer));

    // Where the original came to stand walking sideways into the walls: a step short of them, not pushed up to them.
    const std::pair<float, float> walls[] = {{-2699.0f, 1325.76f}, {-2502.94f, 1336.84f}, {-2045.51f, 1320.08f}};
    for (const auto& [y, x] : walls) {
        sz::Player walker({1247.3f, y, y > -2100 ? 270.3f : 238}, 90);
        walker.step(world, {});
        steps(walker, world, right, 20);
        check(near_to(walker.position().x, x, 0.2f), "stops where the original did: " + at(walker));
    }

    steps(strafer, world, right, 30);
    check(near_to(strafer.position().z, 238, 1), "and up onto the street again: " + at(strafer));

    steps(player, world, forward, 100);
    sz::Player east = player;
    steps(east, world, right, 150);
    check(east.position().x > 1290 && east.position().x < 1350 && near_to(east.position().z, 238, 1),
          "a wall ends the bridge to the right: " + at(east));

    const auto flown = jump(world, player, {});
    check(near_to(flown.first, 114.25f, 0.5f), "jumps 114.25 high: " + std::to_string(flown.first));
    check(near_to(static_cast<float>(flown.second), 34, 1) && near_to(player.position().z, 238, 1),
          "lands on the bridge after 34 frames: " + at(player));
}

// As zPlayer.dll: only the turn keys step the mech round, under the mouse it stands still and only its upper body
// follows the view.
RE_TEST(player_mouse_turns_and_tips_without_walking) {
    const sz::World world(course());
    sz::Player player({0, 0, 0}, 90);
    player.step(world, {});
    const std::string idle = player.animation();
    for (int i = 0; i < 30; ++i) {
        player.look(4, i % 2 ? 3.0f : -1.0f);
        player.step(world, {});
        check(player.state() == sz::Player::State::Idle && player.animation() == idle,
              "turned by the mouse it stands: " + player.animation());
    }
    check(player.pitch() != 0 && player.overlay().tilt == player.pitch(), "the upper body tips with the view");
    sz::Keys turn;
    turn.turn_left = true;
    player.step(world, turn);
    check(player.state() == sz::Player::State::Turn && player.animation() == "slave0_walk", "the turn keys step");
    player.act("slave0_death", 100);
    check(player.overlay().tilt == 0, "a dying mech lies as its animation says");
}

// As zPlayer.dll (0x100096d0): half of what the mouse turns, a fifth of it gone each step, 45 degrees at most.
RE_TEST(player_head_follows_the_mouse) {
    const sz::World world(course());
    sz::Player player({0, 0, 0}, 170);
    player.step(world, {});
    player.look(20, 0);  // over the seam of the angles
    player.step(world, {});
    check(near_to(player.glance(), 8, 0.01f), "20 degrees to the left: " + std::to_string(player.glance()));
    check(near_to(player.glance(0.5f), 4, 0.01f), "half of it half way through the step");
    check(player.overlay().glance == player.glance() && player.lean() == 0, "standing only the head turns");
    player.step(world, {});
    check(near_to(player.glance(), 6.4f, 0.01f), "and eases back: " + std::to_string(player.glance()));
    for (int i = 0; i < 40; ++i) {
        player.look(-30, 0);
        player.step(world, {});
        check(player.glance() < 0 && player.glance() > -60.1f, "to the right: " + std::to_string(player.glance()));
    }
    player.look(-30, 0);
    player.step(world, {});
    player.look(-30, 0);
    player.step(world, {});
    check(std::fabs(player.glance()) >= 45, "as far as it goes");
    steps(player, world, {}, 30);
    check(std::fabs(player.glance()) < 0.1f, "ahead again");
    sz::Keys turn;
    turn.turn_left = true;
    steps(player, world, turn, 10);
    check(std::fabs(player.glance()) < 0.1f, "the turn keys leave it");
}

// As zPlayer.dll (0x10006f90) and wCamera.dll: a tenth of the turn, 5 degrees at most, only while walking.
RE_TEST(player_leans_into_turns_while_walking) {
    const sz::World world(course());
    sz::Player player({0, 0, 0}, 0);
    sz::Keys turn, both;
    turn.turn_right = both.turn_right = both.forward = true;
    steps(player, world, turn, 10);
    check(player.lean() == 0, "not while it turns on the spot");
    steps(player, world, both, 1);
    check(player.lean() == 0, "nor in the first step");
    steps(player, world, both, 1);
    check(near_to(player.lean(), 0.4f, 0.001f), "4 degrees to the right lean it by 0.4");
    steps(player, world, both, 20);
    check(player.lean() == 5, "5 degrees at most");

    // Its left side comes up, the camera goes over to the same side; that one aims where it did.
    const sz::Matrix place = player.place(player.position());
    check(near_to(place.m[6], std::sin(5 * 0.01745329f), 0.001f), "the mech's left side is up");
    const sz::Camera leaning = sz::player_camera(world, player, player.position());
    const sz::Camera level = sz::follow_camera(world, player.position(), player.yaw(), player.pitch());
    check(near_to(leaning.right.z, -std::sin(5 * 0.01745329f), 0.001f), "the picture's right side is down");
    check(leaning.forward.x == level.forward.x && leaning.position.x == level.position.x &&
              leaning.position.z == level.position.z,
          "the camera stays where it is");
    sz::Player inside = player;
    inside.set_first_person(true);
    check(near_to(sz::player_camera(world, inside, inside.position()).right.z, 0, 0.001f), "not out of the head");

    sz::Keys forward;
    forward.forward = true;
    steps(player, world, forward, 1);
    check(near_to(player.lean(), 5 * 0.7813f, 0.01f), "straight on it comes up: " + std::to_string(player.lean()));
    steps(player, world, forward, 30);
    check(std::fabs(player.lean()) < 0.01f, "upright again");

    // The mouse counts as the mean of three steps. A saved game holds only the angles and must sway the same.
    sz::Player saved = player;
    for (int i = 0; i < 12; ++i) {
        player.look(i < 6 ? 6.3f : 0, 0);
        saved.face(player.yaw(), player.pitch());
        player.step(world, forward);
        saved.step(world, forward);
        if (i == 0) check(near_to(player.lean(), -0.21f, 0.01f), "a third at once: " + std::to_string(player.lean()));
        check(player.lean() == saved.lean() && player.glance() == saved.glance(), "the same to the bit");
    }
    check(player.lean() < 0, "to the left");
}

// The camera moves without a jump as the view goes up and down, through level, over the floor and before a wall.
RE_TEST(player_camera_path_is_smooth) {
    const sz::World world(course());
    for (const float x : {0.0f, 284.0f}) {  // in the open, and with the wall at x = 300 behind
        const float yaw = x == 0 ? 0.0f : 180.0f;
        sz::Vec3 last = sz::follow_camera(world, {x, 0, x == 0 ? 0.0f : 20.0f}, yaw, -70).position;
        float most = 0;
        for (int quarter = -279; quarter <= 280; ++quarter) {
            const float pitch = static_cast<float>(quarter) / 4;
            const sz::Vec3 now = sz::follow_camera(world, {x, 0, x == 0 ? 0.0f : 20.0f}, yaw, pitch).position;
            most = std::max(most, std::hypot(now.x - last.x, now.y - last.y, now.z - last.z));
            last = now;
        }
        check(most > 0 && most < 1.5f, "a quarter of a degree moves the camera by " + std::to_string(most));
    }
}

// A jump that falls short of a floor 130 up (it gets 114) catches its edge and hangs there; forward or jump pull the
// mech up, back drops it again (slavezero.exe 0x0041b560).
RE_TEST(player_hangs_from_a_ledge_and_pulls_up) {
    std::vector<sz::Vec3> out;
    add_quad(out, {-500, -500, 0}, {100, -500, 0}, {100, 500, 0}, {-500, 500, 0});
    add_quad(out, {100, -500, 130}, {400, -500, 130}, {400, 500, 130}, {100, 500, 130});
    add_quad(out, {100, -500, 0}, {100, 500, 0}, {100, 500, 130}, {100, -500, 130});
    const sz::World world(out);
    sz::Keys leap;
    leap.forward = leap.jump = true;

    for (const bool up : {true, false}) {
        sz::Player player({70, 0, 0}, 0);  // facing the wall
        player.step(world, {});
        player.step(world, leap);
        for (int i = 0; i < 60 && !player.hanging(); ++i) player.step(world, {});
        check(player.hanging() && near_to(player.position().z, 55, 0.1f), "hangs 75 below the edge: " + at(player));
        steps(player, world, {}, 30);
        check(player.hanging() && near_to(player.position().z, 55, 0.1f), "and stays there: " + at(player));
        sz::Keys keys;
        keys.forward = up;
        keys.back = !up;
        player.step(world, keys);
        keys.forward = false;  // once begun it goes on
        keys.back = false;
        steps(player, world, keys, 40);
        check(!player.hanging() && player.state() == sz::Player::State::Idle &&
                  near_to(player.position().z, up ? 130.0f : 0.0f, 0.1f) &&
                  (player.position().x > 90) == up,  // the ball of the body carries from 84 on
              std::string(up ? "up on the ledge: " : "back on the floor: ") + at(player));
    }

    // A wall on the ledge, where the body would end up: nothing to catch.
    add_quad(out, {105, -500, 130}, {105, 500, 130}, {105, 500, 300}, {105, -500, 300});
    const sz::World walled(out);
    sz::Player player({70, 0, 0}, 0);
    player.step(walled, {});
    player.step(walled, leap);
    bool caught = false;
    for (int i = 0; i < 60; ++i) {
        player.step(walled, {});
        caught = caught || player.hanging();
    }
    check(!caught, "not onto a ledge it does not fit on: " + at(player));
}
