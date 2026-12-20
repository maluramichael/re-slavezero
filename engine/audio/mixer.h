// Puts the sounds that are playing together into stereo at 22050 Hz. Safe to call while another thread mixes.
#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

#include "assets/sound.h"

namespace sz {

class Mixer {
public:
    static constexpr int kRate = 22050;
    static constexpr size_t kMostVoices = 64;

    // `gain` 0 to 1, `pan` -1 (left) to 1. Returns a number for the voice, 0: too many are playing already.
    int play(std::shared_ptr<const Sound> sound, float gain, float pan = 0, bool loop = false);
    void set(int voice, float gain, float pan);
    void stop(int voice);
    // Silence, and every voice stays where it is.
    void pause(bool paused);
    bool playing(int voice) const;
    size_t voices() const;
    // The next `frames` moments, left and right behind each other.
    void mix(int16_t* out, size_t frames);

private:
    struct Voice {
        int id = 0;
        std::shared_ptr<const Sound> sound;
        double at = 0;  // frame of `sound`
        float left = 0, right = 0;
        bool loop = false;
    };
    mutable std::mutex lock_;
    std::vector<Voice> voices_;
    std::vector<float> sum_;
    int ids_ = 0;
    bool paused_ = false;
};

}  // namespace sz
