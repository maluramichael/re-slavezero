// Puts the sounds that are playing together into stereo at 22050 Hz. Safe to call while another thread mixes.
#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "assets/level.h"
#include "assets/sound.h"
#include "audio/reverb.h"

namespace sz {

class Mixer {
public:
    static constexpr int kRate = 22050;
    static constexpr size_t kMostVoices = 64;

    // `gain` 0 to 1, `pan` -1 (left) to 1. Returns a number for the voice, 0: too many are playing already. `at` is
    // where in the level it comes from, only for the log. `rate` Hz come on top of the rate of the sound. `echoes`: the
    // reverb hears it.
    int play(std::shared_ptr<const Sound> sound, float gain, float pan = 0, bool loop = false, const Vec3* at = nullptr,
             int rate = 0, bool echoes = false);
    // The room the echoing voices are in, nullptr: none, at once. Without one the mix is exactly that of the voices.
    void reverb(const ReverbPreset* room);
    // Told of every start, change and end of a voice, one line each, as the oracle writes them of the original
    // (docs/oracle.md, "Sound log"). Volume and balance are in millibels, as DirectSound takes them.
    void watch(std::function<void(const std::string&)> watch);
    void set(int voice, float gain, float pan);
    void stop(int voice);
    // Silence, and every voice stays where it is, but for those told to carry on.
    void pause(bool paused);
    void carry_on(int voice);
    bool playing(int voice) const;
    size_t voices() const;
    // The next `frames` moments, left and right behind each other.
    void mix(int16_t* out, size_t frames);
    // On the whole mix, before it is cut to 16 bit.
    void set_output_gain(float gain) { output_gain_ = gain; }
    // Frames mix() has made so far (pauses not counted), and those of them that were not silence.
    size_t mixed() const;
    size_t heard() const;

private:
    struct Voice {
        int id = 0;
        std::shared_ptr<const Sound> sound;
        double at = 0;  // frame of `sound`
        float left = 0, right = 0;
        bool loop = false, carries = false;  // carries: plays through a pause
        bool echoes = false;
        int volume = 0, pan = 0;  // millibels, as last reported
        int rate = 0;             // Hz it plays at
    };
    void report(const char* what, const Voice& voice, bool values, const Vec3* at = nullptr) const;
    std::function<void(const std::string&)> watch_;
    mutable std::mutex lock_;
    std::vector<Voice> voices_;
    std::vector<float> sum_, echoing_;
    std::unique_ptr<Reverb> reverb_;
    float output_gain_ = 1;
    int ids_ = 0;
    size_t mixed_ = 0, heard_ = 0;
    bool paused_ = false;
};

}  // namespace sz
