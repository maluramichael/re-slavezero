// The script zTank: its gun is a beam that hits at once, along where the turret points. The turret lags behind the
// player: that is what lets them get out of the way.
#pragma once
#include <algorithm>
#include <cmath>

namespace sz {

// One axis of the turret as the engine's GetLagYaw (0x409110) turns it: at a speed of its own that grows while it goes
// the right way and is braked after it went past the player or has to turn back.
struct Lag {
    float speed = 0;  // degrees a tick
    bool braking = false;
    int side = 0;  // 1: down the angle

    // One step of four ticks from `angle` towards `wanted`, in degrees.
    void turn(float& angle, float wanted, float most, float gain, float brake) {
        speed = braking ? speed - brake : std::min(speed + gain, most);
        if (speed < 0) speed = 0, braking = false;
        const auto ahead = [&] {
            const float d = std::fmod(wanted - angle, 360.0f);
            return d < 0 ? d + 360 : d;
        };
        const int way = braking ? side : ahead() < 180 ? 0 : 1;
        angle += (way ? -speed : speed) * 4;
        const bool past = way ? ahead() < 180 : ahead() >= 180;
        if (!past && way != side && speed != 0) {
            braking = true;
            return;
        }
        side = way;
        braking = past;
    }
};

struct ZTank {
    static constexpr float kRange = 1000;  // the beam's

    ZTank() = default;
    // The turret's numbers in the object's values, words 18 to 20: its top speed (degrees a second), how fast it gets
    // there and how fast it stops (degrees a second, each second).
    ZTank(float top, float speeds_up, float slows_down)
        : most(top / 120), gain(speeds_up / 3600), brake(slows_down / 3600) {}
    float most = 0, gain = 0, brake = 0;  // degrees a tick, and what a step adds or takes
    Lag yaw, pitch;
    float raised = 0;  // the pitch of the gun, degrees, up positive
};

}  // namespace sz
