// The script zFMA, of which only the director is run: on its number it plays the animation of its model once and sends
// the number of every "trigger_<number>" event of it, as zTimer does. ponytail: no cameras, no actors and no skipping,
// the player plays on while it runs.
#pragma once
#include "assets/level.h"

namespace sz {

// The word of an object that holds its sort, and the sort of a director; the word with the number that starts it.
constexpr size_t kFmaSort = 1, kFmaStarts = 11;
constexpr uint32_t kFmaDirector = 2;

// What a director plays: its animation that is not the short one for skipping; nullptr: it has none.
inline const Track* director_track(const Model& model) {
    if (const Model* part = animated_part(model))
        for (const auto& track : part->tracks)
            if (track.first != "skip_fma_anim") return &track.second;
    return nullptr;
}

}  // namespace sz
