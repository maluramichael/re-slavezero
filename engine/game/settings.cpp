#include "game/settings.h"

#include "re/perf.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <set>
#include <sstream>

#include "game/controls.h"
#include "platform/system.h"

namespace sz {
namespace {

// `line` without its end as "key=value"; false: it is none.
bool split(std::string line, std::string& key, std::string& value) {
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
    const size_t equals = line.find('=');
    if (equals == std::string::npos) return false;
    key = line.substr(0, equals);
    value = line.substr(equals + 1);
    return true;
}

// FIRE1_1 to FIRE1_3 and so on for every action.
bool binds_a_key(const std::string& name) {
    static const std::set<std::string> kNames = [] {
        std::set<std::string> names;
        for (const Binding& binding : key_bindings(""))
            for (const char* number : {"_1", "_2", "_3"}) names.insert(binding.action + number);
        return names;
    }();
    return kNames.count(name) != 0;
}

}  // namespace

IniValues ini_values(const std::string& text) {
    IniValues values;
    std::istringstream in(text);
    std::string key, value;
    for (std::string line; std::getline(in, line);)
        if (split(line, key, value)) values[key] = value;
    return values;
}

std::string with_values(const std::string& text, const IniValues& values) {
    std::string out, key, value;
    IniValues missing = values;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const auto found = split(line, key, value) ? values.find(key) : values.end();
        if (found != values.end()) {
            line = key + "=" + found->second;
            missing.erase(key);
        }
        out += line + "\r\n";
    }
    for (const auto& [name, added] : missing) out.append(name).append("=").append(added).append("\r\n");
    return out;
}

std::string file_text(const std::string& path) {
    std::ifstream in(stream_name(path), std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

Settings Settings::read(const std::string& text) {
    return read(text, Settings());
}

Settings Settings::read(const std::string& text, Settings out) {
    for (const auto& [key, value] : ini_values(text)) {
        const bool on = std::atof(value.c_str()) != 0;
        const float number = static_cast<float>(std::atof(value.c_str()));
        if (std::isnan(number)) continue;  // "nan" passes every clamp
        if (key == "Audio On") out.audio = on;
        if (key == "Music On") out.music = on;
        if (key == "Ambient On") out.ambient = on;
        if (key == "Music Volume") out.music_volume = std::clamp(number, 0.0f, 1.0f);
        if (key == "SFX Volume") out.sfx_volume = std::clamp(number, 0.0f, 1.0f);
        if (key == "Reverb") out.reverb = on;
        if (key == "Mouse Sensitivity") out.mouse_speed = std::clamp(number, 0.25f, 3.0f);
        if (key == "Invert Mouse") out.invert_mouse = on;
        if (key == "Fly Mode") out.first_person = value == "3";
        if (key == "Modern Controls") out.modern = on;
        if (key == "Fullscreen") out.fullscreen = on;
        if (key == "Resolution") out.resolution = std::clamp(std::atoi(value.c_str()), 0, 4320);
        if (key == "Widescreen") out.widescreen = on;
        if (key == "Gamma") out.gamma = std::clamp(number, 0.1f, 20.0f);  // the original takes 0 to 20
        if (key == "Master Bumpmapping") out.bump_mapping = on;
        if (key == "Skip Movies") out.skip_movies = on;
        if (key == "Renderer") out.renderer = value == "d3d9" || value == "gdi" ? value : "auto";
        if (key == "Menu Key") out.menu_key = std::clamp(std::atoi(value.c_str()), 1, 12);
        if (key == "Cheats") out.cheats = on;
        // Unknown words end up as anvil's defaults.
        if (key == "performance_display")
            out.performance_display = re::perf::kLevelNames[static_cast<int>(re::perf::level_from(value))];
        if (key == "performance_corner")
            out.performance_corner = re::perf::kCornerNames[static_cast<int>(re::perf::corner_from(value))];
        if (binds_a_key(key)) out.keys[key] = value;
    }
    return out;
}

const char* values_file(Difficulty difficulty) {
    return difficulty == Difficulty::Easy   ? "SlaveZeroEasy.dat"
           : difficulty == Difficulty::Hard ? "SlaveZeroHard.dat"
                                            : "SlaveZero.dat";
}

std::string options_text(const std::string& game, const std::string& own) {
    return file_text(game + "/szOptions.ini") + "\r\n" + (own.empty() ? std::string() : file_text(own));
}

Settings Settings::load(const std::string& game, const std::string& own) {
    return read(options_text(game, own));
}

std::string Settings::text() const {
    char out[512];
    std::snprintf(out, sizeof out,
                  "[Audio]\r\nAudio On=%d\r\nMusic On=%d\r\nAmbient On=%d\r\nMusic Volume=%f\r\nSFX Volume=%f\r\n"
                  "Reverb=%d\r\n"
                  "[Controls]\r\nMouse Sensitivity=%f\r\nInvert Mouse=%d\r\nFly Mode=%d\r\nModern Controls=%d\r\n"
                  "Menu Key=%d\r\n"
                  "[Video]\r\nFullscreen=%d\r\nResolution=%d\r\nWidescreen=%d\r\nSkip Movies=%d\r\nGamma=%f\r\n"
                  "Master Bumpmapping=%d\r\n"
                  "[Testing]\r\nCheats=%d\r\n[Video]\r\n",
                  audio, music, ambient, music_volume, sfx_volume, reverb, mouse_speed, invert_mouse,
                  first_person ? 3 : 0, modern, menu_key, fullscreen, resolution, widescreen, skip_movies, gamma,
                  bump_mapping, cheats);
    // Behind the fixed lines: the renderer is a word, the keys are as many as the file has.
    std::string all = out;
    all += "Renderer=" + renderer + "\r\n";
    all += "performance_display=" + performance_display + "\r\n";
    all += "performance_corner=" + performance_corner + "\r\n";
    if (!keys.empty()) all += "[Controls]\r\n";
    for (const auto& [name, key] : keys) all.append(name).append("=").append(key).append("\r\n");
    return all;
}

bool Settings::save(const std::string& own) const {
    const std::string old = file_text(own);
    std::ofstream out(stream_name(own), std::ios::binary);
    out << (old.empty() ? text() : with_values(old, ini_values(text())));
    return static_cast<bool>(out);
}

}  // namespace sz
