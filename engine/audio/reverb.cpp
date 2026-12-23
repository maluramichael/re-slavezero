#include "audio/reverb.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace sz {
namespace {

// The public values of the EAX environments in their order (docs/quellen.md).
constexpr ReverbPreset kPresets[] = {
    {0.8913f, 1.49f, 0.83f, 0.05f, 0.007f, 1.2589f, 0.011f, 1.0f},    // 0 generic
    {0.001f, 0.17f, 0.1f, 0.25f, 0.001f, 1.2691f, 0.002f, 1.0f},      // 1 paddedcell
    {0.5929f, 0.4f, 0.83f, 0.1503f, 0.002f, 1.0629f, 0.003f, 1.0f},   // 2 room
    {0.2512f, 1.49f, 0.54f, 0.6531f, 0.007f, 3.2734f, 0.011f, 1.0f},  // 3 bathroom
    {0.001f, 0.5f, 0.1f, 0.2051f, 0.003f, 0.2805f, 0.004f, 1.0f},     // 4 livingroom
    {0.7079f, 2.31f, 0.64f, 0.4411f, 0.012f, 1.1003f, 0.017f, 1.0f},  // 5 stoneroom
    {0.5781f, 4.32f, 0.59f, 0.4032f, 0.02f, 0.717f, 0.03f, 1.0f},     // 6 auditorium
    {0.5623f, 3.92f, 0.7f, 0.2427f, 0.02f, 0.9977f, 0.029f, 1.0f},    // 7 concerthall
    {1.0f, 2.91f, 1.3f, 0.5f, 0.015f, 0.7063f, 0.022f, 1.0f},         // 8 cave
    {0.4477f, 7.24f, 0.33f, 0.2612f, 0.02f, 1.0186f, 0.03f, 1.0f},    // 9 arena
    {0.3162f, 10.05f, 0.23f, 0.5f, 0.02f, 1.256f, 0.03f, 1.0f},       // 10 hangar
    {0.01f, 0.3f, 0.1f, 0.1215f, 0.002f, 0.1531f, 0.03f, 1.0f},       // 11 carpetedhallway
    {0.7079f, 1.49f, 0.59f, 0.2458f, 0.007f, 1.6615f, 0.011f, 1.0f},  // 12 hallway
    {0.7612f, 2.7f, 0.79f, 0.2472f, 0.013f, 1.5758f, 0.02f, 1.0f},    // 13 stonecorridor
    {0.7328f, 1.49f, 0.86f, 0.25f, 0.007f, 0.9954f, 0.011f, 0.3f},    // 14 alley
    {0.0224f, 1.49f, 0.54f, 0.0525f, 0.162f, 0.7682f, 0.088f, 0.3f},  // 15 forest
    {0.3981f, 1.49f, 0.67f, 0.073f, 0.007f, 0.1427f, 0.011f, 0.5f},   // 16 city
    {0.0562f, 1.49f, 0.21f, 0.0407f, 0.3f, 0.1919f, 0.1f, 0.27f},     // 17 mountains
    {0.3162f, 1.49f, 0.83f, 0.0f, 0.061f, 1.7783f, 0.025f, 1.0f},     // 18 quarry
    {0.1f, 1.49f, 0.5f, 0.0585f, 0.179f, 0.1089f, 0.1f, 0.21f},       // 19 plain
    {1.0f, 1.65f, 1.5f, 0.2082f, 0.008f, 0.2652f, 0.012f, 1.0f},      // 20 parkinglot
    {0.3162f, 2.81f, 0.14f, 1.6387f, 0.014f, 3.2471f, 0.021f, 0.8f},  // 21 sewerpipe
    {0.01f, 1.49f, 0.1f, 0.5963f, 0.007f, 7.0795f, 0.011f, 1.0f},     // 22 underwater
    {1.0f, 8.39f, 1.39f, 0.876f, 0.002f, 3.1081f, 0.03f, 0.5f},       // 23 drugged
    {0.631f, 17.23f, 0.56f, 0.1392f, 0.02f, 0.4937f, 0.03f, 0.6f},    // 24 dizzy
    {0.8404f, 7.56f, 0.91f, 0.4864f, 0.02f, 2.4378f, 0.03f, 0.5f},    // 25 psychotic
};
constexpr float kRoom = 0.3162f;  // "Room" of every one of them, -10 dB
constexpr float kHigh = 5000;     // Hz, the reference of all the "high" values
constexpr float kPi = 3.14159265f;

// The delays of the tail at 22050 Hz: primes, so that their echoes do not fall together.
constexpr size_t kLengths[] = {557, 617, 691, 773, 853, 947, 1049, 1151};
constexpr float kLengthRate = 22050;
// The first echoes: seconds after the first of them, and left or right.
constexpr float kSpread[] = {0, 0.0031f, 0.0067f, 0.0113f, 0.0149f, 0.0197f};

// The filter y += (x - y) * (1 - low) that leaves `gain` of kHigh.
float low_pass(float gain, float rate) {
    gain = std::clamp(gain, 0.001f, 1.0f);
    if (gain > 0.999f) return 0;
    const float g = gain * gain, c = std::cos(2 * kPi * std::min(kHigh / rate, 0.49f));
    // (1 - a)^2 / (1 - 2 a c + a^2) = g, the solution below 1.
    const float half = (1 - g * c) / (1 - g);
    return std::clamp(half - std::sqrt(std::max(half * half - 1, 0.0f)), 0.0f, 0.9999f);
}

size_t size_above(size_t frames) {
    size_t size = 1;
    while (size <= frames) size *= 2;
    return size;
}

// Too quiet to matter: numbers that never quite reach 0 are slow to calculate with.
float settled(float value) {
    return std::fabs(value) < 1e-6f ? 0 : value;
}

float between(float a, float b, float share) {
    return a + (b - a) * share;
}

}  // namespace

const ReverbPreset* reverb_preset(int environment) {
    return environment >= 0 && environment < static_cast<int>(std::size(kPresets)) ? &kPresets[environment] : nullptr;
}

Reverb::Reverb(int rate) : rate_(static_cast<float>(rate)) {
    float longest = 0;
    for (const ReverbPreset& preset : kPresets)
        longest = std::max(longest, preset.reflections_delay + std::max(preset.late_delay, kSpread[kTaps - 1]));
    past_.assign(size_above(static_cast<size_t>(longest * rate_) + 1), 0.0f);
    for (size_t i = 0; i < kLines; ++i)
        lines_[i].assign(
            std::max<size_t>(static_cast<size_t>(static_cast<float>(kLengths[i]) * rate_ / kLengthRate), 1), 0.0f);
}

void Reverb::set(const ReverbPreset& preset) {
    Values next;
    next.low = low_pass(preset.high, rate_);
    next.early_at = static_cast<size_t>(preset.reflections_delay * rate_);
    next.late_at = static_cast<size_t>((preset.reflections_delay + preset.late_delay) * rate_);
    next.early = kRoom * preset.reflections / std::sqrt(static_cast<float>(kTaps));
    const float turn = std::clamp(preset.diffusion, 0.0f, 1.0f) * kPi / 4;
    next.turn_cos = std::cos(turn);
    next.turn_sin = std::sin(turn);
    float kept = 0;
    for (size_t i = 0; i < kLines; ++i) {
        const float seconds = static_cast<float>(lines_[i].size()) / rate_;
        next.keep[i] = std::pow(10.0f, -3 * seconds / preset.decay);
        // What the high notes lose on top. A ratio above 1 would have them outlast the low ones: the air sees to that.
        const float ratio = std::min(preset.decay_high, 1.0f);
        next.damp[i] = low_pass(std::pow(10.0f, -3 * seconds / preset.decay * (1 / ratio - 1)), rate_);
        kept += next.keep[i] * next.keep[i] / static_cast<float>(kLines);
    }
    // A long tail holds more than a short one: `late` is the loudness of all of it.
    next.late = kRoom * preset.late * std::sqrt((1 - kept) / static_cast<float>(kLines));
    from_ = fresh_ ? next : to_;
    to_ = next;
    faded_ = 0;
    fresh_ = false;
}

void Reverb::add(const float* in, float* out, size_t frames) {
    const float step = 1 / (0.05f * rate_);
    for (size_t n = 0; n < frames; ++n) {
        const float share = std::min(static_cast<float>(faded_) * step, 1.0f);
        if (share < 1) ++faded_;
        input_low_ = settled(between(in[n], input_low_, between(from_.low, to_.low, share)));
        past_[at_ & (past_.size() - 1)] = input_low_;

        float sides[2] = {};
        for (size_t tap = 0; tap < kTaps; ++tap) {
            const size_t spread = static_cast<size_t>(kSpread[tap] * rate_);
            float echo = before(to_.early_at + spread) * to_.early * share;
            if (share < 1) echo += before(from_.early_at + spread) * from_.early * (1 - share);
            sides[tap & 1] += echo;
        }
        float fed = before(to_.late_at) * share;
        if (share < 1) fed += before(from_.late_at) * (1 - share);

        std::array<float, kLines> now;
        for (size_t i = 0; i < kLines; ++i) {
            const float old = lines_[i][at_ % lines_[i].size()];
            lows_[i] = settled(between(old, lows_[i], between(from_.damp[i], to_.damp[i], share)));
            now[i] = lows_[i] * between(from_.keep[i], to_.keep[i], share);
        }
        const float late = between(from_.late, to_.late, share);
        for (size_t i = 0; i < kLines; ++i) sides[i & 1] += (i & 2 ? -late : late) * now[i];
        // Every delay feeds all the others, without gain or loss: three rounds of turning pairs.
        const float c = between(from_.turn_cos, to_.turn_cos, share), s = between(from_.turn_sin, to_.turn_sin, share);
        for (size_t apart = 1; apart < kLines; apart *= 2)
            for (size_t i = 0; i < kLines; ++i) {
                if (i & apart) continue;
                const float a = now[i], b = now[i + apart];
                now[i] = a * c - b * s;
                now[i + apart] = a * s + b * c;
            }
        for (size_t i = 0; i < kLines; ++i) lines_[i][at_ % lines_[i].size()] = now[i] + fed;
        ++at_;
        out[n * 2] += sides[0];
        out[n * 2 + 1] += sides[1];
    }
}

}  // namespace sz
