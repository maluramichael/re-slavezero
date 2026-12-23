// The echo of a room for the placed sounds, in place of the 3D sound card the original leaves it to
// (docs/exploration.md, "Ton"). Not the card's sound: a small network of delays driven by the numbers EAX publishes for
// its environments.
#pragma once
#include <array>
#include <cstddef>
#include <vector>

namespace sz {

// One environment. Gains are linear, times in seconds.
struct ReverbPreset {
    float high = 1;                                // what is left of 5000 Hz on the way in
    float decay = 1, decay_high = 1;               // time to -60 dB, and that of 5000 Hz as a share of it
    float reflections = 0, reflections_delay = 0;  // the first echoes
    float late = 0, late_delay = 0;                // the tail, and how long after the first echoes it starts
    float diffusion = 1;                           // 1: a smooth tail, 0: single echoes
};

// "EAX Environment" of reverb.dat, 0 (generic) to 25 (psychotic); nullptr: there is no such number.
const ReverbPreset* reverb_preset(int environment);

class Reverb {
public:
    explicit Reverb(int rate);
    // Changes over in a few hundredths of a second; what is still echoing goes on in the new room.
    void set(const ReverbPreset& preset);
    // Adds the echo of `in` (mono) to `out`, left and right behind each other.
    void add(const float* in, float* out, size_t frames);

private:
    static constexpr size_t kLines = 8, kTaps = 6;
    struct Values {
        float low = 0;  // of the filter on the way in
        float early = 0, late = 0;
        size_t early_at = 0, late_at = 0;  // frames behind the input
        float turn_cos = 1, turn_sin = 0;
        std::array<float, kLines> keep{}, damp{};  // of each delay: its gain per round and its filter
    };
    float before(size_t frames) const { return past_[(at_ - frames) & (past_.size() - 1)]; }

    float rate_;
    Values from_, to_;
    size_t faded_ = 0;  // frames since set()
    bool fresh_ = true;
    size_t at_ = 0;
    float input_low_ = 0;
    std::vector<float> past_;  // the input
    std::array<std::vector<float>, kLines> lines_;
    std::array<float, kLines> lows_{};
};

}  // namespace sz
