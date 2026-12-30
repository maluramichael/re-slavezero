// Measures that the fight and the autopilot share.
#pragma once
#include <cmath>

#include "assets/level.h"

namespace sz {

inline float flat(const Vec3& a, const Vec3& b) {
    return std::hypot(a.x - b.x, a.y - b.y);
}
// Degrees from -180 to 180.
inline float turn_of(float degrees) {
    return std::remainder(degrees, 360.0f);
}

}  // namespace sz
