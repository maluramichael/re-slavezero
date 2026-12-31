// The script zHover: a hovercar that flies its path round after round. Close to the player it is heard rushing by; any
// hit brings it down tumbling and burning, and a while after it blew up it sets out again from the start of its path.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

#include "assets/level.h"

namespace sz {

struct ZHover {
    // Constants of the script (zHover.dll 0x10001b70). Speeds are units a frame, as the original moves it.
    static constexpr float kHeard = 500;                     // from the player
    static constexpr float kGravity = 0.5f, kFastest = 10;   // of its fall
    static constexpr float kBurns = 1200;                    // ticks at most until it blows up
    static constexpr int kFlashMin = 120, kFlashMax = 300;   // ticks between two explosions on the way down
    static constexpr int kReturnMin = 30, kReturnMax = 600;  // ticks it stays away
    static constexpr int kAtOnce = 30, kAtWall = 10;         // chances in a hundred to blow up
    static constexpr float kLong = 120, kStill = 1;
    // Of the piece of its "_dead" model that flies off (zHover.dll 0x10001910, zEffect.dll 0x100011f0, 0x10001b20).
    // It keeps 0.98 of the car's speed and moves a sixth of that a tick; the rest is per step of 4 ticks.
    static constexpr float kPieceKeeps = 0.98f, kPieceShare = 1.0f / 6;
    static constexpr float kPieceFall = 4.8f;                           // faster each step: 5 * 0.06 a tick, a tick
    static constexpr float kPieceSpinMin = 20, kPieceSpinMax = 23.75f;  // drawn once, either way round
    static constexpr float kPieceTurn = 0.392f, kPieceTip = 0.667f;     // degrees a step of that: yaw and pitch
    static constexpr int kPieceMin = 1200, kPieceMax = 2640;            // ticks it lasts

    explicit ZHover(const Instance& instance)
        : backward(word(instance, 8) != 0),
          copies(static_cast<int>(std::min(word(instance, 9), 200u))) {}  // the game's most: 12
    bool backward;
    int copies;  // more of them on the same path

    // Where on a path of `length` ticks it is after `driven` ticks.
    static float along(float driven, float length, bool backward) {
        const float at = std::fmod(driven, length);
        return backward ? length - at : at;
    }
};

}  // namespace sz
