// The game's sounds by name (audio.zip, ambient.zip, music.zip, vo.zip), how audio.dat wants them played, and what
// plays them. A missing archive or name is silence, not an error.
#pragma once
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "assets/menu_data.h"
#include "assets/sound.h"
#include "assets/zip.h"
#include "audio/mixer.h"
#include "game/settings.h"
#include "platform/speaker.h"

namespace sz {

struct SoundSetting {
    float gain = 1;
    float full = 300, reach = 1500;  // full up to the one, not heard beyond the other
    bool loop = false;
};

class Audio {
public:
    // `own` is the engine's settings file (Settings), may be missing.
    explicit Audio(const std::string& game, const std::string& own = {});

    // nullptr: no such sound, or one that cannot be read.
    std::shared_ptr<const Sound> sound(const std::string& name);
    // `flat`: not placed in the level, the entry "(2D)" of audio.dat. `millibels` come on top.
    SoundSetting setting(const std::string& name, bool flat, float millibels = 0) const;
    Mixer& mixer() { return mixer_; }
    // No device takes from the mixer from here on (until the next apply()): the caller mixes, step by step.
    void unplug() { speaker_.reset(); }
    // The sound options, at once.
    void apply(const Settings& settings);
    float effects() const { return effects_; }
    // The music slider as it counts now, 0: off.
    float music() const;
    // The same as a gain, on the original's curve.
    float music_gain() const;
    // A camera scene starts or ends. While it runs the music is at half at most, even with "Music On" off. After it
    // the music stays there until the slider is moved, as in the original (docs/exploration.md, "Ton").
    void scene(bool running);
    bool ambient() const { return ambient_; }

private:
    struct Entry {
        size_t archive = 0;
        std::string name;
    };
    std::vector<std::unique_ptr<ZipArchive>> archives_;
    std::map<std::string, Entry> entries_;  // by name in lower case, without the ending
    std::map<std::string, std::shared_ptr<const Sound>> read_;
    Dat settings_;  // audio.dat, sections in lower case
    float base_ = 0, effects_ = 1, slider_ = 1;
    bool ambient_ = true, audio_on_ = true, music_on_ = true, scene_ = false, halved_ = false;
    Mixer mixer_;
    std::unique_ptr<Speaker> speaker_;  // after mixer_: ends before it
};

}  // namespace sz
