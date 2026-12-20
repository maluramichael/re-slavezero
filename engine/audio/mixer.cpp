#include "audio/mixer.h"

#include <algorithm>
#include <cmath>

namespace sz {
namespace {

void volumes(float gain, float pan, float& left, float& right) {
    // The nearer ear keeps the full volume.
    left = gain * std::min(1.0f, 1 - pan);
    right = gain * std::min(1.0f, 1 + pan);
}

}  // namespace

int Mixer::play(std::shared_ptr<const Sound> sound, float gain, float pan, bool loop) {
    if (!sound || sound->samples.empty()) return 0;
    const std::lock_guard<std::mutex> held(lock_);
    if (voices_.size() >= kMostVoices) return 0;
    Voice voice;
    voice.id = ++ids_;
    voice.sound = std::move(sound);
    voice.loop = loop;
    volumes(gain, pan, voice.left, voice.right);
    voices_.push_back(std::move(voice));
    return ids_;
}

void Mixer::set(int id, float gain, float pan) {
    const std::lock_guard<std::mutex> held(lock_);
    for (Voice& voice : voices_)
        if (voice.id == id) volumes(gain, pan, voice.left, voice.right);
}

void Mixer::stop(int id) {
    const std::lock_guard<std::mutex> held(lock_);
    voices_.erase(std::remove_if(voices_.begin(), voices_.end(), [&](const Voice& v) { return v.id == id; }),
                  voices_.end());
}

bool Mixer::playing(int id) const {
    const std::lock_guard<std::mutex> held(lock_);
    return std::any_of(voices_.begin(), voices_.end(), [&](const Voice& v) { return v.id == id; });
}

void Mixer::pause(bool paused) {
    const std::lock_guard<std::mutex> held(lock_);
    paused_ = paused;
}

size_t Mixer::voices() const {
    const std::lock_guard<std::mutex> held(lock_);
    return voices_.size();
}

void Mixer::mix(int16_t* out, size_t frames) {
    const std::lock_guard<std::mutex> held(lock_);
    if (paused_) {
        std::fill(out, out + frames * 2, int16_t{0});
        return;
    }
    sum_.assign(frames * 2, 0.0f);
    for (Voice& voice : voices_) {
        const Sound& sound = *voice.sound;
        const size_t length = sound.frames(), channels = static_cast<size_t>(sound.channels);
        const double step = static_cast<double>(sound.rate) / kRate;
        for (size_t i = 0; i < frames; ++i) {
            if (voice.at >= static_cast<double>(length)) {
                if (!voice.loop) break;
                voice.at = std::fmod(voice.at, static_cast<double>(length));
            }
            const size_t frame = static_cast<size_t>(voice.at);
            const size_t next = frame + 1 < length ? frame + 1 : voice.loop ? 0 : frame;
            const float share = static_cast<float>(voice.at - static_cast<double>(frame));
            const auto sample = [&](size_t channel) {
                const float a = sound.samples[frame * channels + channel], b = sound.samples[next * channels + channel];
                return a + (b - a) * share;
            };
            const float left = sample(0);
            sum_[i * 2] += left * voice.left;
            sum_[i * 2 + 1] += (channels > 1 ? sample(1) : left) * voice.right;
            voice.at += step;
        }
    }
    voices_.erase(
        std::remove_if(voices_.begin(), voices_.end(),
                       [](const Voice& v) { return !v.loop && v.at >= static_cast<double>(v.sound->frames()); }),
        voices_.end());
    for (size_t i = 0; i < frames * 2; ++i)
        out[i] = static_cast<int16_t>(std::max(-32768.0f, std::min(32767.0f, sum_[i])));
}

}  // namespace sz
