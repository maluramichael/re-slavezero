#include "audio/soundscape.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>

namespace sz {
namespace {

constexpr int kStepsPerSecond = 30;

// A name among the values of a script object, from byte `at`.
std::string text(const Instance& instance, size_t at) {
    std::string out;
    for (; at < instance.properties.size() && std::isprint(instance.properties[at]); ++at)
        out += static_cast<char>(instance.properties[at]);
    return lower(out);
}

float real(const Instance& instance, size_t index) {
    const uint32_t bits = word(instance, index);
    float out = 0;
    std::memcpy(&out, &bits, 4);
    return out;
}

Vec3 place_of(const Instance& instance) {
    return {instance.matrix.m[12], instance.matrix.m[13], instance.matrix.m[14]};
}

}  // namespace

Soundscape::Soundscape(Audio& audio, const std::vector<Instance>& placed,
                       const std::function<const Instance*(const std::string&)>& find)
    : audio_(audio) {
    for (const Instance& instance : placed) {
        if (instance.script == "zjukebox") {
            tracks_.push_back({word(instance, 0), word(instance, 9), text(instance, 4)});
        } else if (instance.script == "zvoiceover") {
            Line line;
            line.starts = word(instance, 0);
            line.millibels = static_cast<float>(static_cast<int32_t>(word(instance, 1)));
            line.priority = word(instance, 2);
            line.name = text(instance, 12);
            line.next = word(instance, 12);
            line.delay = real(instance, 13);
            lines_.push_back(line);
        } else if (instance.script == "zambientaudio") {
            Spot spot;  // no start number: it plays whenever the camera is near enough
            if (word(instance, 0) != 0) {
                // Heard only in front of the object, word 1 degrees to either side of its first axis.
                spot.arc = real(instance, 1);
                spot.front = {instance.matrix.m[0], instance.matrix.m[1], 0};
            }
            spot.full = real(instance, 2);
            spot.reach = std::max(real(instance, 3), 1.0f);
            spot.name = text(instance, 16);
            spot.at = place_of(instance);
            spot.on = true;
            spots_.push_back(spot);
        } else if (instance.script == "z3daudio") {
            Spot spot;
            spot.starts = word(instance, 0);
            spot.stops = word(instance, 1);
            spot.name = text(instance, 8);
            const Instance* at = find(text(instance, 40));
            spot.at = place_of(at ? *at : instance);
            spot.at.z += real(instance, 18);  // the height above the object (z3daudio.dll 0x10001510)
            spots_.push_back(spot);
        }
    }
}

Soundscape::~Soundscape() {
    duck(false);
    for (const Track& track : tracks_) audio_.mixer().stop(track.voice);
    audio_.mixer().stop(speech_voice_);
    for (const Spot& spot : spots_) audio_.mixer().stop(spot.voice);
    for (const auto& loop : loops_) audio_.mixer().stop(loop.second);
}

// The player's own sounds come from nowhere, the others fall off with the distance and lean to their side.
float Soundscape::placed_gain(const SoundSetting& setting, const Vec3& at, float& pan) const {
    const Vec3 to = {at.x - ear_.x, at.y - ear_.y, at.z - ear_.z};
    const float away = std::sqrt(to.x * to.x + to.y * to.y + to.z * to.z);
    pan = side_pan(to, right_, audio_.pan_skew());
    return setting.gain * distance_gain(away, setting.full, setting.reach);
}

int Soundscape::start(const std::string& name, const Vec3& at, bool own, bool loop) {
    const SoundSetting setting = audio_.setting(name, own);
    float pan = 0;
    float gain = own ? setting.gain : placed_gain(setting, at, pan);
    // A loop that is out of earshot now may come near.
    if (gain <= 0 && !loop) return 0;
    return audio_.mixer().play(audio_.sound(name), gain * audio_.effects(), pan, loop, own ? nullptr : &at);
}

// Every zJukeBox for itself, as in the original: its start number reaches it only while it has not played, its stop
// number ends it for the rest of the level, playing or not. Two can play at once.
void Soundscape::jukebox(uint32_t number) {
    if (number == 0) return;
    for (Track& track : tracks_) {
        if (track.gone) continue;
        if (track.starts == number && !track.playing) {
            track.playing = true;
        } else if (track.stops == number) {
            audio_.mixer().stop(track.voice);
            track.voice = 0;
            track.playing = false;
            track.gone = true;
        }
    }
    levels();
}

void Soundscape::levels() {
    for (Track& track : tracks_) {
        if (!track.playing) continue;
        const float gain = audio_.setting(track.name, true).gain * audio_.music_gain();
        if (track.voice) {
            audio_.mixer().set(track.voice, gain, 0);
        } else if (gain > 0) {
            track.voice = audio_.mixer().play(audio_.sound(track.name), gain, 0, true);
            audio_.mixer().carry_on(track.voice);  // the menu of a mission does not stop the music
        }
    }
}

std::string Soundscape::music() const {
    std::string out;
    for (const Track& track : tracks_)
        if (track.playing) out += (out.empty() ? "" : " ") + track.name;
    return out;
}

void Soundscape::play_first() {
    if (!tracks_.empty()) jukebox(tracks_.front().starts);
}

void Soundscape::catch_up(const std::vector<uint32_t>& numbers) {
    for (const uint32_t n : numbers) jukebox(n);
}

void Soundscape::number(uint32_t number) {
    jukebox(number);
    for (const Line& line : lines_) {
        // As zVoiceOver: a lower priority number is not cut off by a higher one.
        if (line.starts != number || (speaking_ > 0 && priority_ < line.priority)) continue;
        const std::shared_ptr<const Sound> sound = audio_.sound(line.name);
        if (!sound) continue;
        audio_.mixer().stop(speech_voice_);
        speech_voice_ = audio_.mixer().play(sound, audio_.setting(line.name, true).gain * audio_.effects(), 0, false);
        speech_name_ = line.name;
        priority_ = line.priority;
        next_ = line.next;
        speaking_ = static_cast<int>(sound->frames() * kStepsPerSecond / static_cast<size_t>(sound->rate)) + 1;
        waiting_ = static_cast<int>(line.delay * kStepsPerSecond);
    }
    for (Spot& spot : spots_) {
        if (number == 0) continue;
        if (spot.stops == number) {
            spot.on = false;
            audio_.mixer().stop(spot.voice);
            spot.voice = 0;
        }
        if (spot.starts != number) continue;
        if (spot.reach > 0) {
            spot.on = true;
        } else {
            const bool loop = audio_.setting(spot.name, false).loop;
            audio_.mixer().stop(spot.voice);
            spot.voice = start(spot.name, spot.at, false, loop);
            spot.on = loop;
        }
    }
}

void Soundscape::step(const Vec3& ear, const Vec3& right, const std::vector<uint32_t>& numbers,
                      const std::vector<Noise>& noises) {
    ear_ = ear;
    right_ = right;
    for (const uint32_t n : numbers) number(n);
    // The number a line sends when it is over starts the next one. It is counted in steps, not by the sound card.
    if (speaking_ > 0) {
        --speaking_;
        if (speaking_ == 0) speech_name_.clear();
    }
    if (speaking_ == 0 && next_ != 0 && waiting_-- <= 0) {
        const uint32_t next = next_;
        next_ = 0;
        number(next);
    }
    for (Spot& spot : spots_) {
        if (!spot.on) continue;
        float pan = 0;
        float gain = 0;
        if (spot.reach > 0) {
            const SoundSetting setting = audio_.setting(spot.name, true);
            const Vec3 to = {spot.at.x - ear.x, spot.at.y - ear.y, spot.at.z - ear.z};
            const float away = std::sqrt(to.x * to.x + to.y * to.y + to.z * to.z);
            // The original puts it straight ahead of the camera at its distance: always in the middle.
            const float facing = -(to.x * spot.front.x + to.y * spot.front.y) /
                                 std::max(std::hypot(to.x, to.y) * std::hypot(spot.front.x, spot.front.y), 1e-6f);
            const bool in_front = spot.arc <= 0 || facing >= std::cos(spot.arc / 57.29578f);
            gain = audio_.ambient() && in_front ? setting.gain * distance_gain(away, spot.full, spot.reach) : 0;
            if (gain > 0 && !spot.voice)
                spot.voice = audio_.mixer().play(audio_.sound(spot.name), gain * audio_.effects(), 0, true);
            if (gain <= 0) {
                audio_.mixer().stop(spot.voice);
                spot.voice = 0;
            }
        } else {
            gain = placed_gain(audio_.setting(spot.name, false), spot.at, pan);
        }
        if (spot.voice) audio_.mixer().set(spot.voice, gain * audio_.effects(), pan);
    }
    std::map<int, int> loops;
    for (const Noise& noise : noises) {
        if (noise.name.empty()) continue;
        if (noise.loop == 0) {
            start(noise.name, noise.at, noise.own, false);
            continue;
        }
        const auto running = loops_.find(noise.loop);
        if (running == loops_.end()) {
            loops[noise.loop] = start(noise.name, noise.at, noise.own, true);
            continue;
        }
        const SoundSetting setting = audio_.setting(noise.name, noise.own);
        float pan = 0;
        const float gain = noise.own ? setting.gain : placed_gain(setting, noise.at, pan);
        audio_.mixer().set(running->second, gain * audio_.effects(), pan);
        loops.insert(*running);
        loops_.erase(running);
    }
    for (const auto& gone : loops_) audio_.mixer().stop(gone.second);
    loops_ = std::move(loops);
}

}  // namespace sz
