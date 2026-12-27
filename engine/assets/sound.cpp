#include "assets/sound.h"

#include <algorithm>
#include <cstring>
#include <map>
#include <memory>
#include <stdexcept>

#include "assets/bytes.h"
#include "assets/language.h"
#include "assets/level.h"
#include "assets/zip.h"
#include "re/log.h"

namespace sz {
namespace {

// The tables of IMA ADPCM.
constexpr int kSteps[89] = {7,     8,     9,     10,    11,    12,    13,    14,    16,    17,    19,   21,    23,
                            25,    28,    31,    34,    37,    41,    45,    50,    55,    60,    66,   73,    80,
                            88,    97,    107,   118,   130,   143,   157,   173,   190,   209,   230,  253,   279,
                            307,   337,   371,   408,   449,   494,   544,   598,   658,   724,   796,  876,   963,
                            1060,  1166,  1282,  1411,  1552,  1707,  1878,  2066,  2272,  2499,  2749, 3024,  3327,
                            3660,  4026,  4428,  4871,  5358,  5894,  6484,  7132,  7845,  8630,  9493, 10442, 11487,
                            12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};
constexpr int kIndex[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
// The game reads so many bytes at a time; of a stereo file the first half of them is left, the second right.
constexpr size_t kChunk = 500;
// The files have 11025 to 44100; the mixer adds to the rate as a signed number.
constexpr int kMostRate = 192000;

struct Adpcm {
    int value = 0, index = 0;
    int16_t next(int code) {
        const int step = kSteps[index];
        int change = step >> 3;
        if (code & 4) change += step;
        if (code & 2) change += step >> 1;
        if (code & 1) change += step >> 2;
        value = std::max(-32768, std::min(32767, code & 8 ? value - change : value + change));
        index = std::max(0, std::min(88, index + kIndex[code & 7]));
        return static_cast<int16_t>(value);
    }
};

// Without the samples of a last moment that lacks a channel: the mixer reads all channels of each.
size_t whole_frames(size_t samples, int channels) {
    return samples - samples % static_cast<size_t>(channels);
}

Sound read_wv2(const std::vector<uint8_t>& data) {
    constexpr size_t kHeader = 28;
    constexpr uint32_t kAdpcm = 0xC0000001;
    if (data.size() < kHeader || u32(&data[4]) != kAdpcm) throw std::runtime_error("not an ADPCM .wv2 file");
    Sound out;
    out.channels = u16(&data[12]);
    out.rate = static_cast<int>(u32(&data[16]));
    if (out.channels < 1 || out.channels > 2 || u16(&data[14]) != 16 || out.rate <= 0 || out.rate > kMostRate)
        throw std::runtime_error("unknown .wv2 format");
    const size_t most = std::min<size_t>(u32(&data[8]) / 2, (data.size() - kHeader) * 2);
    out.samples.resize(most);
    Adpcm state[2];
    size_t at = 0;  // samples written
    for (size_t from = kHeader; from < data.size() && at < most; from += kChunk) {
        const size_t bytes = std::min(kChunk, data.size() - from) / static_cast<size_t>(out.channels);
        for (int channel = 0; channel < out.channels; ++channel) {
            const uint8_t* in = &data[from + bytes * static_cast<size_t>(channel)];
            size_t to = at + static_cast<size_t>(channel);
            for (size_t i = 0; i < bytes * 2 && to < most; ++i, to += static_cast<size_t>(out.channels))
                out.samples[to] = state[channel].next(i % 2 ? in[i / 2] & 15 : in[i / 2] >> 4);  // high half first
        }
        at += bytes * 2 * static_cast<size_t>(out.channels);
    }
    out.samples.resize(whole_frames(std::min(at, most), out.channels));
    return out;
}

Sound read_wav(const std::vector<uint8_t>& data) {
    Sound out;
    int bits = 0;
    for (size_t at = 12; at + 8 <= data.size();) {
        const size_t size = std::min<size_t>(u32(&data[at + 4]), data.size() - at - 8);
        const uint8_t* body = data.data() + at + 8;
        if (std::memcmp(&data[at], "fmt ", 4) == 0 && size >= 16) {
            out.channels = u16(body + 2);
            out.rate = static_cast<int>(u32(body + 4));
            bits = u16(body + 14);
            if (u16(body) != 1 || out.channels < 1 || out.channels > 2 || out.rate <= 0 || out.rate > kMostRate ||
                (bits != 8 && bits != 16))
                throw std::runtime_error("unknown .wav format");
        } else if (std::memcmp(&data[at], "data", 4) == 0 && bits) {
            out.samples.resize(whole_frames(bits == 16 ? size / 2 : size, out.channels));
            if (bits == 8)
                for (size_t i = 0; i < out.samples.size(); ++i)
                    out.samples[i] = static_cast<int16_t>((body[i] - 128) * 256);
            else if (!out.samples.empty())  // memcpy wants a pointer even for nothing
                std::memcpy(out.samples.data(), body, out.samples.size() * 2);
            return out;
        }
        at += 8 + size + (size & 1);
    }
    throw std::runtime_error("a .wav file without samples");
}

}  // namespace

Sound read_sound(const std::vector<uint8_t>& data) {
    if (data.size() >= 4 && std::memcmp(data.data(), "WAV2", 4) == 0) return read_wv2(data);
    if (data.size() >= 12 && std::memcmp(data.data(), "RIFF", 4) == 0 && std::memcmp(&data[8], "WAVE", 4) == 0)
        return read_wav(data);
    throw std::runtime_error("not a sound file");
}

std::function<float(const std::string&)> sound_seconds(const std::string& game) {
    std::shared_ptr<ZipArchive> archive;
    std::map<std::string, std::string> entries;  // by name in lower case, without the ending
    try {
        archive = std::make_shared<ZipArchive>(speech_archive(game));
        for (const ZipEntry& entry : archive->entries()) {
            const std::string file = lower(entry.name);
            entries.emplace(file.substr(0, file.find_last_of('.')), entry.name);
        }
    } catch (const std::runtime_error& error) {
        re::log_line("no speech: %s", error.what());
    }
    return [archive, entries](const std::string& name) {
        const auto found = entries.find(lower(name));
        if (found == entries.end()) return 0.0f;
        try {
            const Sound sound = read_sound(archive->read(found->second));
            return static_cast<float>(sound.frames()) / static_cast<float>(sound.rate);
        } catch (const std::runtime_error&) {
            return 0.0f;
        }
    };
}

}  // namespace sz
