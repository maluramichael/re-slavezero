// The script wGameScript: the two numbers that end a mission, and how it ended.
#pragma once
#include <cstdint>

namespace sz {

enum class Outcome { Playing, Won, Lost };
constexpr uint32_t kMissionLost = 17002, kMissionWon = 17003;

}  // namespace sz
