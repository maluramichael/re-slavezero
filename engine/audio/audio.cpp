#include "audio/audio.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <stdexcept>

#include "assets/language.h"
#include "assets/level.h"
#include "re/log.h"

namespace sz {
namespace {

float value(const std::map<std::string, std::string>& from, const char* key, float fallback) {
    const auto found = from.find(key);
    return found == from.end() ? fallback : static_cast<float>(std::atof(found->second.c_str()));
}

// 3322 * log10(ratio) millibels as a gain. wDSound.dll takes them from a table with steps of a thousandth of the ratio
// (0x10007070) and cuts off the fraction.
float table_gain(float ratio) {
    if (ratio >= 1) return 1;
    const int step = static_cast<int>((1 - std::max(ratio, 0.0f)) * 1000);
    if (step >= 1000) return 0;
    return std::pow(10.0f, static_cast<float>(static_cast<int>(3322 * std::log10(1 - step * 0.001))) / 2000);
}

}  // namespace

float distance_gain(float away, float full, float reach) {
    if (away <= full) return 1;
    return away < reach ? table_gain(full / away) : 0;
}

float side_pan(const Vec3& to, const Vec3& right, float skew) {
    const float length = std::hypot(to.x, to.y) * std::hypot(right.x, right.y);
    if (length <= 0) return 0;
    const float side = (to.x * right.x + to.y * right.y) / length;
    // Degrees away from the line ahead and behind.
    const float angle = std::min(std::asin(std::min(1.0f, std::fabs(side))) * 57.29578f, 90 - skew);
    const float quiet = 1 - table_gain(1 - angle / 90);  // what the far ear loses
    return side < 0 ? -quiet : quiet;
}

float slider_gain(float slider) {
    return table_gain(slider);
}

Audio::Audio(const std::string& game, const std::string& own) {
    const std::string data = game + "/Data/";
    for (const std::string& path :
         {data + "audio.zip", data + "ambient.zip", data + "music.zip", speech_archive(game)}) {
        try {
            auto archive = std::make_unique<ZipArchive>(path);
            for (const ZipEntry& entry : archive->entries()) {
                const std::string file = lower(entry.name);
                entries_.emplace(file.substr(0, file.find_last_of('.')), Entry{archives_.size(), entry.name});
            }
            archives_.push_back(std::move(archive));
        } catch (const std::runtime_error& error) {
            re::log_line("no sounds from %s: %s", path.c_str(), error.what());
        }
    }
    try {
        ZipArchive tables(game + "/Data/dat.zip");
        for (const auto& section : read_dat(tables.read("audio.dat"))) {
            auto& keys = settings_[lower(section.first)];
            for (const auto& key : section.second) keys[lower(key.first)] = key.second;
        }
    } catch (const std::runtime_error& error) {
        re::log_line("no audio.dat: %s", error.what());
    }
    try {
        ZipArchive tables(game + "/Data/dat.zip");
        for (const auto& section : read_dat(tables.read("reverb.dat")))
            for (const auto& key : section.second)
                if (lower(key.first) == "eax environment") rooms_[lower(section.first)] = std::atoi(key.second.c_str());
    } catch (const std::runtime_error& error) {
        re::log_line("no reverb.dat: %s", error.what());
    }
    base_ = value(settings_["audio manager"], "base volume", 600);  // the defaults of wDSound.dll
    pan_skew_ = value(settings_["audio manager"], "pan skew", 30);
    apply(Settings::load(game, own));
}

void Audio::apply(const Settings& settings) {
    effects_ = settings.audio ? slider_gain(settings.sfx_volume) : 0;
    if (settings.music_volume != slider_) halved_ = false;  // a moved slider ends what a scene left behind
    slider_ = settings.music_volume;
    audio_on_ = settings.audio;
    music_on_ = settings.music && !music_muted_;
    ambient_ = settings.audio && settings.ambient && !music_on_;  // only without music (0x10004bd0)
    const bool reverb = settings.modern && settings.reverb;
    if (reverb != reverb_on_) mixer_.reverb(reverb ? reverb_preset(environment_) : nullptr);
    reverb_on_ = reverb;
    if (settings.audio && !speaker_) speaker_ = std::make_unique<Speaker>(mixer_);  // off again only goes quiet
}

void Audio::room(const std::string& name) {
    int next = -1;
    if (!name.empty()) {
        // One the file does not have is 0, generic (zReverb.dll 0x10001380).
        const auto found = rooms_.find(lower(name));
        next = found == rooms_.end() ? 0 : found->second;
        if (!reverb_preset(next)) return;  // the original only complains
    }
    if (next == environment_) return;
    environment_ = next;
    if (reverb_on_) mixer_.reverb(reverb_preset(environment_));
}

void Audio::scene(bool running) {
    scene_ = running;
    halved_ = halved_ || running;
}

float Audio::music() const {
    if (!audio_on_ || music_muted_ || (!music_on_ && !scene_)) return 0;
    return scene_ || halved_ ? std::min(slider_, 0.5f) : slider_;
}

// wDSound.dll turns the slider into 3322 * log10 millibels: half of it is 10 dB quieter.
float Audio::music_gain() const {
    return std::pow(music(), 3322.0f / 2000);
}

std::shared_ptr<const Sound> Audio::sound(const std::string& name) {
    const std::string key = lower(name);
    const auto cached = read_.find(key);
    if (cached != read_.end()) return cached->second;
    std::shared_ptr<const Sound> out;
    const auto found = entries_.find(key);
    if (found != entries_.end()) {
        // ponytail: whole tracks in memory, a few MB each; stream them if that ever hurts.
        try {
            auto read = std::make_shared<Sound>(read_sound(archives_[found->second.archive]->read(found->second.name)));
            read->name = found->second.name.substr(0, found->second.name.find_last_of('.'));
            out = std::move(read);
        } catch (const std::runtime_error& error) {
            re::log_line("cannot read sound %s: %s", key.c_str(), error.what());
        }
    } else {
        re::log_line("no sound %s", key.c_str());
    }
    return read_[key] = out;
}

SoundSetting Audio::setting(const std::string& name, bool flat, float millibels) const {
    const std::string key = lower(name);
    auto found = settings_.find(flat ? key + " (2d)" : key);
    if (found == settings_.end()) found = settings_.find(flat ? key : key + " (2d)");
    SoundSetting out;
    float volume = 0;
    if (found != settings_.end()) {
        volume = value(found->second, "volume", 0);
        out.full = value(found->second, "mindis", out.full);
        out.reach = value(found->second, "maxdis", out.reach);
        out.loop = value(found->second, "loop", 0) != 0;
    }
    // Only sounds in the level are the card's (wDSound.dll 0x10003b90), and not those kept from it.
    out.echoes = !flat && (found == settings_.end() || value(found->second, "force software", 0) == 0);
    // Millibels above the "Base Volume" of audio.dat. More than 1 is only cut off once slider and distance are in.
    out.gain = std::pow(10.0f, (volume + millibels - base_) / 2000);
    return out;
}

}  // namespace sz
