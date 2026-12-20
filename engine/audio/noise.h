// A sound the game makes: what Battle reports and Soundscape plays.
#pragma once
#include <string>

#include "assets/level.h"

namespace sz {

struct Noise {
    std::string name;  // of the sound, as the game's tables have it
    Vec3 at;
    bool own = false;  // the player's: not placed in the level
    int loop = 0;      // above 0: lasts as long as a noise of this number comes every step
};

}  // namespace sz
