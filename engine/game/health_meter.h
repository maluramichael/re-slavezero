// The health meter of a boss, a generator or a base: its label slides in from above, then the bar fills up to the
// health that is left and from there on follows it. As DisplayHealthMeter does it (slavezero.exe 0x00409970), in the
// steps of the battle; Hud::draw_events draws it.
#pragma once
#include <algorithm>
#include <cstdint>
#include <string>

namespace sz {

struct HealthMeter {
    static constexpr float kLabelHeight = 32;  // of every label among the textures, in rows
    static constexpr float kTop = 10;          // the row the label comes to rest at
    static constexpr float kFillTicks = 600;   // from empty to full
    static constexpr float kHurtTicks = 60;    // the label shrinks back after a hit
    static constexpr float kBrightTicks = 30;  // the meter is opaque after a hit

    uint32_t on = 0, off = 0;  // the numbers that show and hide it, 0: there is none
    std::string texture;       // its label
    bool shown = false;
    float width = 0;             // of the full bar, 1: as wide as the screen
    float top = -kLabelHeight;   // the row the label is at, in 480; it comes down one a tick
    float share = 0;             // the length of the bar, 1: full
    float hurt = 0, bright = 0;  // ticks left of the two after a hit
    float last = 0;              // the health it saw last

    // One step of the battle. Hidden, it stands still.
    void step(float health, float full, float ticks) {
        if (!shown) return;
        hurt = std::max(hurt - ticks, 0.0f);
        bright = std::max(bright - ticks, 0.0f);
        if (health < last) hurt = kHurtTicks, bright = kBrightTicks;
        last = health;
        if (top < kTop) {
            top = std::min(top + ticks, kTop);
            return;
        }
        const float left = health / full, most = ticks / kFillTicks;
        share = std::clamp(left, share - most, share + most);
    }
};

}  // namespace sz
