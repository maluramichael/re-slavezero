// A sound the game makes: what Battle reports and Soundscape plays.
#pragma once
#include <string>

#include "assets/level.h"

namespace sz {

constexpr int kRainLoop = 3;  // Noise::loop of the rain; Battle's numbers stand in battle.cpp

struct Noise {
    std::string name;  // of the sound, as the game's tables have it
    Vec3 at;
    bool own = false;     // the player's: not placed in the level
    int loop = 0;         // above 0: lasts as long as a noise of this number comes every step
    int rate = 0;         // Hz added to the rate of the file
    int channel = 0;      // above 0: cuts off what plays on this channel, as a script's one buffer of a sound does
    std::string intro{};  // of a loop: played once before it, the loop starts when this is over
};

}  // namespace sz
