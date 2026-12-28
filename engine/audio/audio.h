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

// The original's mix (wDSound.dll, docs/exploration.md "Ton"): volume, slider, base volume and distance are hundredths
// of a decibel that add up, and the sum is cut at full (the mixer does that) and at silence.
// What is left of a sound `away` from the camera: all up to `full`, then 10 dB less per doubling, nothing at `reach`.
float distance_gain(float away, float full, float reach);
// The balance for a sound `to` away from the camera, whose right is `right`: -1 (left) to 1, as Mixer takes it. Only
// the heading counts, ahead and behind are both the middle, and `skew` degrees (audio.dat "Pan Skew") before the side
// it stops growing.
float side_pan(const Vec3& to, const Vec3& right, float skew);
// A volume slider of the options, 0 to 1, as a gain.
float slider_gain(float slider);

struct SoundSetting {
    float gain = 1;
    float full = 300, reach = 1500;  // full up to the one, not heard beyond the other
    bool loop = false;
    bool echoes = false;  // where there is a reverb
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
    // No music at all, not even in a camera scene: effects, ambience and speech stay. Counts from the next apply() on,
    // and for every one after it.
    void mute_music(bool muted) { music_muted_ = muted; }
    // The music slider as it counts now, 0: off.
    float music() const;
    // The same as a gain, on the original's curve.
    float music_gain() const;
    // A camera scene starts or ends. While it runs the music is at half at most, even with "Music On" off. After it
    // the music stays there until the slider is moved, as in the original (docs/exploration.md, "Ton").
    void scene(bool running);
    // A zReverb of this name got its number: its environment of reverb.dat from now on, empty: none. Heard only with
    // the option and in the modern mode.
    void room(const std::string& name);
    // The "EAX Environment" that is heard, -1: none.
    int environment() const { return reverb_on_ ? environment_ : -1; }
    float pan_skew() const { return pan_skew_; }
    bool ambient() const { return ambient_ && !scene_; }  // a camera scene switches to music

private:
    struct Entry {
        size_t archive = 0;
        std::string name;
    };
    std::vector<std::unique_ptr<ZipArchive>> archives_;
    std::map<std::string, Entry> entries_;  // by name in lower case, without the ending
    std::map<std::string, std::shared_ptr<const Sound>> read_;
    Dat settings_;                      // audio.dat, sections in lower case
    std::map<std::string, int> rooms_;  // reverb.dat by name in lower case
    int environment_ = -1;
    bool reverb_on_ = false;
    float base_ = 0, pan_skew_ = 30, effects_ = 1, slider_ = 1;
    bool ambient_ = true, audio_on_ = true, music_on_ = true, scene_ = false, halved_ = false, music_muted_ = false;
    Mixer mixer_;
    std::unique_ptr<Speaker> speaker_;  // after mixer_: ends before it
};

}  // namespace sz
