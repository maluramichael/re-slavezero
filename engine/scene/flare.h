// The flare of a lamp in the lens: its glow and, on the line from it through the middle of the picture, nine ghosts, as
// slavezero.exe draws them (0x423400).
#pragma once
#include <vector>

#include "assets/level.h"

namespace sz {

struct Camera;

// How strong the flare of the lamp at `place` is for this camera, 0 to 1; walls in between are not looked at. 0: too
// far away, outside the view, or a spot that shines elsewhere.
float flare_strength(const Lamp& lamp, const Matrix& place, const Camera& camera);

// A square of e_lensflare, in shares of the picture's width and height.
struct Ghost {
    int frame = 0;  // of the texture: glow, disc, ring
    float x = 0, y = 0, size = 0, opacity = 0;
    Vec3 color;
};
// Those of a lamp seen at (x, y) of the picture, back to front.
std::vector<Ghost> flare_ghosts(const Lamp& lamp, float strength, float x, float y);

}  // namespace sz
