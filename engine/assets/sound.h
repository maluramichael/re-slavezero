// The game's sounds: .wv2 (music, speech, ambience: IMA ADPCM) and the PCM .wav files of the effects
// (docs/exploration.md, "Ton").
#pragma once
#include <cstdint>
#include <functional>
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

constexpr size_t kWv2Header = 28;  // bytes

// The length in seconds read_sound() would decode from a file of `size` bytes that begins with `start`. A .wv2 file
// needs only its header (kWv2Header bytes), any other one is read whole by `whole`. Throws as read_sound().
double sound_seconds_of(const std::vector<uint8_t>& start, size_t size,
                        const std::function<std::vector<uint8_t>()>& whole);

// The length in seconds of a line of speech of the game in `game` by name, 0: no such line.
std::function<float(const std::string&)> sound_seconds(const std::string& game);

}  // namespace sz
