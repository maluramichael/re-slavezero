// The game's sounds: .wv2 (music, speech, ambience: IMA ADPCM) and the PCM .wav files of the effects
// (docs/exploration.md, "Ton").
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace sz {

struct Sound {
    std::string name;  // as the archive has it, without the ending; for the sound log
    int channels = 1, rate = 22050;
    std::vector<int16_t> samples;  // the channels of a moment behind each other
    size_t frames() const { return samples.size() / static_cast<size_t>(channels); }
};

// A .wv2 or a PCM .wav file. Throws std::runtime_error on anything else.
Sound read_sound(const std::vector<uint8_t>& data);

}  // namespace sz
