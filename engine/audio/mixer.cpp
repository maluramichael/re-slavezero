#include "audio/mixer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace sz {
namespace {

void volumes(float gain, float pan, float& left, float& right) {
    // The nearer ear keeps the full volume. Nothing is louder than its file (DirectSound ends at 0 millibels).
    gain = std::min(gain, 1.0f);
    left = gain * std::min(1.0f, 1 - pan);
    right = gain * std::min(1.0f, 1 + pan);
}

// Hundredths of a decibel below full, as DirectSound counts them.
int millibels(float gain) {
    return gain > 0.00001f ? static_cast<int>(std::lround(2000 * std::log10(gain))) : -10000;
}

}  // namespace

void Mixer::watch(std::function<void(const std::string&)> watch) {
    const std::lock_guard<std::mutex> held(lock_);
    watch_ = std::move(watch);
}

void Mixer::report(const char* what, const Voice& voice, bool values, const Vec3* at) const {
    if (!watch_) return;
    char text[256];
    int length = std::snprintf(text, sizeof(text), "%s #%d %s", what, voice.id, voice.sound->name.c_str());
    if (values && length > 0 && length < static_cast<int>(sizeof(text)))
        length += std::snprintf(text + length, sizeof(text) - static_cast<size_t>(length), " loop=%d vol=%d pan=%d",
                                voice.loop ? 1 : 0, voice.volume, voice.pan);
    // As the original only when it is not the file's own.
    if (values && voice.rate != voice.sound->rate && length > 0 && length < static_cast<int>(sizeof(text)) &&
        std::strcmp(what, "play") == 0)
        length += std::snprintf(text + length, sizeof(text) - static_cast<size_t>(length), " rate=%d", voice.rate);
    if (at && length > 0 && length < static_cast<int>(sizeof(text)))
        std::snprintf(text + length, sizeof(text) - static_cast<size_t>(length), " at=%.0f,%.0f,%.0f", at->x, at->y,
                      at->z);
    watch_(text);
}

int Mixer::play(std::shared_ptr<const Sound> sound, float gain, float pan, bool loop, const Vec3* at, int rate,
                bool echoes) {
    if (!sound || sound->samples.empty()) return 0;
    const std::lock_guard<std::mutex> held(lock_);
    if (voices_.size() >= kMostVoices) return 0;
    Voice voice;
    voice.id = ++ids_;
    voice.sound = std::move(sound);
    voice.loop = loop;
    voice.echoes = echoes;
    voice.rate = std::max(voice.sound->rate + rate, 100);
    volumes(gain, pan, voice.left, voice.right);
    voice.volume = millibels(std::max(voice.left, voice.right));
    voice.pan = millibels(voice.right) - millibels(voice.left);
    report("play", voice, true, at);
    voices_.push_back(std::move(voice));
    return ids_;
}

void Mixer::reverb(const ReverbPreset* room) {
    const std::lock_guard<std::mutex> held(lock_);
    if (!room) {
        reverb_.reset();
        return;
    }
    if (!reverb_) reverb_ = std::make_unique<Reverb>(kRate);
    reverb_->set(*room);
}

void Mixer::set(int id, float gain, float pan) {
    const std::lock_guard<std::mutex> held(lock_);
    for (Voice& voice : voices_) {
        if (voice.id != id) continue;
        volumes(gain, pan, voice.left, voice.right);
        const int volume = millibels(std::max(voice.left, voice.right));
        const int balance = millibels(voice.right) - millibels(voice.left);
        if (volume == voice.volume && balance == voice.pan) continue;
        voice.volume = volume;
        voice.pan = balance;
        report("set", voice, true);
    }
}

void Mixer::stop(int id) {
    const std::lock_guard<std::mutex> held(lock_);
    voices_.erase(std::remove_if(voices_.begin(), voices_.end(),
                                 [&](const Voice& v) {
                                     if (v.id != id) return false;
                                     report("stop", v, false);
                                     return true;
                                 }),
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

void Mixer::carry_on(int id) {
    const std::lock_guard<std::mutex> held(lock_);
    for (Voice& voice : voices_)
        if (voice.id == id) voice.carries = true;
}

size_t Mixer::voices() const {
    const std::lock_guard<std::mutex> held(lock_);
    return voices_.size();
}

size_t Mixer::mixed() const {
    const std::lock_guard<std::mutex> held(lock_);
    return mixed_;
}

size_t Mixer::heard() const {
    const std::lock_guard<std::mutex> held(lock_);
    return heard_;
}

void Mixer::mix(int16_t* out, size_t frames) {
    const std::lock_guard<std::mutex> held(lock_);
    sum_.assign(frames * 2, 0.0f);
    if (reverb_) echoing_.assign(frames, 0.0f);
    for (Voice& voice : voices_) {
        if (paused_ && !voice.carries) continue;
        const Sound& sound = *voice.sound;
        const size_t length = sound.frames(), channels = static_cast<size_t>(sound.channels);
        const double step = static_cast<double>(voice.rate) / kRate;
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
            const float left = sample(0), right = channels > 1 ? sample(1) : left;
            sum_[i * 2] += left * voice.left;
            sum_[i * 2 + 1] += right * voice.right;
            // The room does not care for the side: as loud as the nearer ear has it.
            if (reverb_ && voice.echoes) echoing_[i] += (left + right) / 2 * std::max(voice.left, voice.right);
            voice.at += step;
        }
    }
    voices_.erase(std::remove_if(voices_.begin(), voices_.end(),
                                 [&](const Voice& v) {
                                     if (v.loop || v.at < static_cast<double>(v.sound->frames())) return false;
                                     report("end", v, false);
                                     return true;
                                 }),
                  voices_.end());
    if (reverb_ && !paused_) reverb_->add(echoing_.data(), sum_.data(), frames);
    for (size_t i = 0; i < frames * 2; ++i)
        out[i] = static_cast<int16_t>(std::max(-32768.0f, std::min(32767.0f, sum_[i] * output_gain_)));
    if (paused_) return;
    mixed_ += frames;
    for (size_t i = 0; i < frames; ++i) heard_ += out[i * 2] != 0 || out[i * 2 + 1] != 0;
}

}  // namespace sz
