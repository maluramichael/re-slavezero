// Recorded runs of the mission sections, tests/replays/<section>.replay: a saved game (game/savegame.h) with the
// state the section was in every 900 steps and after its last one. test_replay.cpp plays them again.
#pragma once
#include <cstdint>
#include <string>

#include "game/savegame.h"

// With SLAVEZERO_RECORD set, writes the file of this section from what the autopilot just played, with the chances
// (`seed`) and the health of the bosses (`boss`) it played with.
void record_replay(const std::string& game_dir, const sz::Save& save, uint32_t seed = 0, float boss = 0);
