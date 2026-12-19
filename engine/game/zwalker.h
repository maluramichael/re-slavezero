// The script zWalker: a loader robot that walks its path to and fro. With the player close and in sight it hurries,
// and any hit destroys it.
#pragma once
#include <cmath>

namespace sz {

struct ZWalker {
    static constexpr float kClose = 80;  // of the script: that near it runs
    static constexpr float kRun = 2;     // times as fast, of the script

    // Where on a path of `length` ticks it is after `walked` of them: there and back.
    static float along(float walked, float length) {
        const float at = std::fmod(walked, 2 * length);
        return at > length ? 2 * length - at : at;
    }
};

}  // namespace sz
