// The script zTraffic: the cars that drive along the streets, each round after round on its path. Where the level file
// puts them is not where they drive: the cars of one path are spread over its round. ponytail: the original starts each
// after a wait by chance, and they avoid each other, can be shot down and fall.
#pragma once
#include <cmath>
#include <cstddef>

namespace sz {

struct ZTraffic {
    // Where on a path of `length` ticks car `number` of `count` is after `driven` ticks.
    static float along(float driven, float length, size_t number, size_t count) {
        return std::fmod(driven + length * static_cast<float>(number) / static_cast<float>(count), length);
    }
};

}  // namespace sz
