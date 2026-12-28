// The video of the autopilot, -showcase-record: 1920x1080 at the 30 steps a second of the game, with the sound of a
// mixer that has no device. The picture and the mixing are the game's (main.cpp); this holds what belongs to the video.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include <re/video_recorder.h>

#include "audio/mixer.h"
#include "gfx/renderer.h"

namespace sz {

struct ShowcaseOptions {
    std::string file;       // -showcase-record, empty: no video
    double speed = 1;       // -showcase-speed: only every so many steps give a picture
    double seconds = 0;     // -showcase-seconds: the video ends after that much, 0: when the run does
    bool no_music = false;  // -showcase-nomusic
};

class Showcase {
public:
    static constexpr int kWidth = 1920, kHeight = 1080, kFps = 30;

    // Throws std::runtime_error if the video cannot be started (ffmpeg has to be in the PATH).
    explicit Showcase(const ShowcaseOptions& options);

    // Once per step of the game: whether it gives a picture of the video. `at_1x`: it does in any case, for what runs
    // by the step count and has to be seen and heard whole (a line of the radio, a camera scene).
    bool due(bool at_1x) {
        const bool picture = pacer_.step();
        return picture || at_1x;
    }
    // The picture of this step and the sound that goes with it, mixed here. Throws if it cannot be written.
    void add(const Image& picture, Mixer& mixer);
    // Writes the file. Throws if that fails.
    void finish();

    // Seconds of the video so far; whether it has reached -showcase-seconds.
    double seconds() const { return static_cast<double>(recorder_.frames()) / kFps; }
    bool over() const { return options_.seconds > 0 && seconds() >= options_.seconds; }

    // The section that is played now: the caption names it.
    void section(const std::string& level);
    const std::string& caption() const { return caption_; }

private:
    ShowcaseOptions options_;
    re::VideoRecorder recorder_;
    re::VideoPacer pacer_;
    std::vector<int16_t> sound_;
    std::string caption_;
};

}  // namespace sz
