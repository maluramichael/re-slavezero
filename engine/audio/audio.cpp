#include "audio/audio.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <stdexcept>

#include "assets/level.h"
#include "re/log.h"

namespace sz {
namespace {

float value(const std::map<std::string, std::string>& from, const char* key, float fallback) {
    const auto found = from.find(key);
    return found == from.end() ? fallback : static_cast<float>(std::atof(found->second.c_str()));
}

}  // namespace

Audio::Audio(const std::string& game, const std::string& own) {
    for (const char* name : {"audio", "ambient", "music", "vo"}) {
        try {
            auto archive = std::make_unique<ZipArchive>(game + "/Data/" + name + ".zip");
            for (const ZipEntry& entry : archive->entries()) {
                const std::string file = lower(entry.name);
                entries_.emplace(file.substr(0, file.find_last_of('.')), Entry{archives_.size(), entry.name});
            }
            archives_.push_back(std::move(archive));
        } catch (const std::runtime_error& error) {
            re::log_line("no sounds from %s.zip: %s", name, error.what());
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
    base_ = value(settings_["audio manager"], "base volume", 0);
    apply(Settings::load(game, own));
}

void Audio::apply(const Settings& settings) {
    effects_ = settings.audio ? settings.sfx_volume : 0;
    if (settings.music_volume != slider_) halved_ = false;  // a moved slider ends what a scene left behind
    slider_ = settings.music_volume;
    audio_on_ = settings.audio;
    music_on_ = settings.music;
    ambient_ = settings.audio && settings.ambient;
    if (settings.audio && !speaker_) speaker_ = std::make_unique<Speaker>(mixer_);  // off again only goes quiet
}

void Audio::scene(bool running) {
    scene_ = running;
    halved_ = halved_ || running;
}

float Audio::music() const {
    if (!audio_on_ || (!music_on_ && !scene_)) return 0;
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
    // Volumes are millibels below the "Base Volume" of audio.dat (assumed).
    out.gain = std::min(1.0f, std::pow(10.0f, (volume + millibels - base_) / 2000));
    return out;
}

}  // namespace sz
