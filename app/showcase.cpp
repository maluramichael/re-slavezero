#include "showcase.h"

#include <cstdio>
#include <stdexcept>

#include "re/log.h"

namespace sz {

Showcase::Showcase(const ShowcaseOptions& options) : options_(options), pacer_(options.speed) {
    re::VideoFormat format;
    format.width = kWidth;
    format.height = kHeight;
    format.fps = kFps;
    format.audio_rate = Mixer::kRate;
    if (!recorder_.open(options.file, format)) throw std::runtime_error("no video: " + recorder_.error());
    re::log_line("recording %s at speed %.1f%s", options.file.c_str(), options.speed,
                 options.no_music ? ", without music" : "");
}

void Showcase::add(const Image& picture, Mixer& mixer) {
    if (picture.width != kWidth || picture.height != kHeight ||
        picture.pixels.size() != static_cast<size_t>(kWidth) * kHeight)
        throw std::runtime_error("the picture is " + std::to_string(picture.width) + "x" +
                                 std::to_string(picture.height) + ", not 1920x1080");
    const size_t pairs = recorder_.samples_due();
    sound_.assign(pairs * 2, 0);
    mixer.mix(sound_.data(), pairs);
    // 0x00RRGGBB in memory is blue, green, red, a byte that counts for nothing.
    if (!recorder_.frame(picture.pixels.data(), picture.pixels.size() * sizeof(uint32_t), sound_.data()))
        throw std::runtime_error("no video: " + recorder_.error());
}

void Showcase::finish() {
    if (!recorder_.finish()) throw std::runtime_error("no video: " + recorder_.error());
    re::log_line("video written: %s, %.1f s", options_.file.c_str(), seconds());
}

void Showcase::section(const std::string& level) {
    int mission = 0;
    char part = 0;
    if (level == "credits")
        caption_ = "End credits";
    else if (std::sscanf(level.c_str(), "m%d_%c", &mission, &part) == 2)
        caption_ = "Mission " + std::to_string(mission) + ", section " + static_cast<char>(part - 'a' + 'A');
    else
        caption_ = level;
}

}  // namespace sz
