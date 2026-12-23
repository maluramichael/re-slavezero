#include "audio/soundscape.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>

namespace sz {
namespace {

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
        } else if (instance.script == "zreverb") {
            rooms_.emplace(word(instance, 4), instance.name);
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
    audio_.room({});
    for (const Track& track : tracks_) audio_.mixer().stop(track.voice);
    audio_.mixer().stop(speech_voice_);
    for (const Spot& spot : spots_) audio_.mixer().stop(spot.voice);
    for (const auto& loop : loops_) audio_.mixer().stop(loop.second.voice);
}

// The player's own sounds come from nowhere, the others fall off with the distance and lean to their side.
float Soundscape::placed_gain(const SoundSetting& setting, const Vec3& at, float& pan) const {
    const Vec3 to = {at.x - ear_.x, at.y - ear_.y, at.z - ear_.z};
    const float away = std::sqrt(to.x * to.x + to.y * to.y + to.z * to.z);
    pan = side_pan(to, right_, audio_.pan_skew());
    return setting.gain * distance_gain(away, setting.full, setting.reach);
}

int Soundscape::start(const std::string& name, const Vec3& at, bool own, bool loop, int rate) {
    const SoundSetting setting = audio_.setting(name, own);
    float pan = 0;
    const float gain = own ? setting.gain : placed_gain(setting, at, pan);
    // A loop that is out of earshot now may come near.
    if (gain <= 0 && !loop) return 0;
    return audio_.mixer().play(audio_.sound(name), gain * audio_.effects(), pan, loop, own ? nullptr : &at, rate,
                               setting.echoes);
}

// Keeps a lasting noise going: its intro first, then the loop, which stops out of earshot and starts again near.
void Soundscape::lasting(const Noise& noise, std::map<int, Lasting>& kept) {
    Lasting one;
    const auto found = loops_.find(noise.loop);
    const bool fresh = found == loops_.end();
    if (!fresh) {
        one = found->second;
        loops_.erase(found);
    }
    if (one.intro && !audio_.mixer().playing(one.voice)) one = {};
    if (fresh && !noise.intro.empty()) {
        one.voice = start(noise.intro, noise.at, noise.own, false, noise.rate);
        one.intro = one.voice != 0;
    }
    const SoundSetting setting = audio_.setting(one.intro ? noise.intro : noise.name, noise.own);
    float pan = 0;
    const float gain = noise.own ? setting.gain : placed_gain(setting, noise.at, pan);
    if (one.voice) {
        audio_.mixer().set(one.voice, gain * audio_.effects(), pan);
        if (gain <= 0 && !one.intro) {
            audio_.mixer().stop(one.voice);
            one.voice = 0;
        }
    } else if (gain > 0) {
        one.voice = start(noise.name, noise.at, noise.own, true, noise.rate);
    }
    kept[noise.loop] = one;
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
    for (const uint32_t n : numbers) {
        jukebox(n);
        enter(n);
    }
}

// The last zReverb that got its number is the room (zReverb.dll 0x100012f0).
void Soundscape::enter(uint32_t number) {
    if (number == 0) return;
    const auto [first, last] = rooms_.equal_range(number);
    for (auto room = first; room != last; ++room) audio_.room(room->second);
}

void Soundscape::number(uint32_t number) {
    jukebox(number);
    enter(number);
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

void Soundscape::speak(const Voice& voice) {
    speech_name_ = voice.line;
    if (voice.starts == spoken_) return;
    spoken_ = voice.starts;
    audio_.mixer().stop(speech_voice_);
    speech_voice_ = 0;
    const std::shared_ptr<const Sound> sound = voice.line.empty() ? nullptr : audio_.sound(voice.line);
    if (sound)
        speech_voice_ = audio_.mixer().play(sound, audio_.setting(voice.line, true).gain * audio_.effects(), 0, false);
}

void Soundscape::step(const Vec3& ear, const Vec3& right, const std::vector<uint32_t>& numbers,
                      const std::vector<Noise>& noises) {
    ear_ = ear;
    right_ = right;
    for (const uint32_t n : numbers) number(n);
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
    std::map<int, Lasting> kept;
    for (const Noise& noise : noises) {
        if (noise.name.empty()) continue;
        if (noise.loop != 0) {
            lasting(noise, kept);
            continue;
        }
        if (noise.channel) audio_.mixer().stop(channels_[noise.channel]);
        const int voice = start(noise.name, noise.at, noise.own, false, noise.rate);
        if (noise.channel) channels_[noise.channel] = voice;
    }
    for (const auto& gone : loops_) audio_.mixer().stop(gone.second.voice);
    loops_ = std::move(kept);
}

}  // namespace sz
