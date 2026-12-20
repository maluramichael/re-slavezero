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

// The keys of one section of an .ini file, in lower case.
std::map<std::string, std::string> ini_section(const std::string& path, const std::string& section) {
    std::ifstream in(path, std::ios::binary);
    std::map<std::string, std::string> out;
    bool inside = false;
    for (std::string line; std::getline(in, line);) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (!line.empty() && line.front() == '[') {
            inside = lower(line) == "[" + section + "]";
        } else if (const size_t equals = line.find('='); inside && equals != std::string::npos) {
            out[lower(line.substr(0, equals))] = line.substr(equals + 1);
        }
    }
    return out;
}

float value(const std::map<std::string, std::string>& from, const char* key, float fallback) {
    const auto found = from.find(key);
    return found == from.end() ? fallback : static_cast<float>(std::atof(found->second.c_str()));
}

}  // namespace

Audio::Audio(const std::string& game) {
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
    const auto options = ini_section(game + "/szOptions.ini", "audio");
    const bool on = value(options, "audio on", 1) != 0;
    effects_ = on ? value(options, "sfx volume", 1) : 0;
    music_ = on && value(options, "music on", 1) != 0 ? value(options, "music volume", 1) : 0;
    ambient_ = on && value(options, "ambient on", 1) != 0;
    if (on) speaker_ = std::make_unique<Speaker>(mixer_);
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
            out = std::make_shared<Sound>(read_sound(archives_[found->second.archive]->read(found->second.name)));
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
