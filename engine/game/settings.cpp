#include "game/settings.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <sstream>

namespace sz {
namespace {

std::string read_all(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

}  // namespace

Settings Settings::read(const std::string& text) {
    return read(text, Settings());
}

Settings Settings::read(const std::string& text, Settings out) {
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        const size_t equals = line.find('=');
        if (equals == std::string::npos) continue;
        std::string key = line.substr(0, equals), value = line.substr(equals + 1);
        while (!value.empty() && (value.back() == '\r' || value.back() == ' ')) value.pop_back();
        const bool on = std::atof(value.c_str()) != 0;
        const float number = static_cast<float>(std::atof(value.c_str()));
        if (key == "Audio On") out.audio = on;
        if (key == "Music On") out.music = on;
        if (key == "Ambient On") out.ambient = on;
        if (key == "Music Volume") out.music_volume = std::clamp(number, 0.0f, 1.0f);
        if (key == "SFX Volume") out.sfx_volume = std::clamp(number, 0.0f, 1.0f);
        if (key == "Mouse Sensitivity") out.mouse_speed = std::clamp(number, 0.25f, 3.0f);
        if (key == "Invert Mouse") out.invert_mouse = on;
        if (key == "Fly Mode") out.first_person = value == "3";
        if (key == "Modern Controls") out.modern = on;
        if (key == "Fullscreen") out.fullscreen = on;
        if (key == "Resolution") out.resolution = std::clamp(std::atoi(value.c_str()), 0, 4320);
        if (key == "Gamma") out.gamma = std::clamp(number, 0.1f, 20.0f);  // the original takes 0 to 20
        if (key == "Skip Movies") out.skip_movies = on;
    }
    return out;
}

std::string options_text(const std::string& game, const std::string& own) {
    return read_all(game + "/szOptions.ini") + "\r\n" + (own.empty() ? std::string() : read_all(own));
}

Settings Settings::load(const std::string& game, const std::string& own) {
    return read(options_text(game, own));
}

std::string Settings::text() const {
    char out[512];
    std::snprintf(out, sizeof out,
                  "[Audio]\r\nAudio On=%d\r\nMusic On=%d\r\nAmbient On=%d\r\nMusic Volume=%f\r\nSFX Volume=%f\r\n"
                  "[Controls]\r\nMouse Sensitivity=%f\r\nInvert Mouse=%d\r\nFly Mode=%d\r\nModern Controls=%d\r\n"
                  "[Video]\r\nFullscreen=%d\r\nResolution=%d\r\nSkip Movies=%d\r\nGamma=%f\r\n",
                  audio, music, ambient, music_volume, sfx_volume, mouse_speed, invert_mouse, first_person ? 3 : 0,
                  modern, fullscreen, resolution, skip_movies, gamma);
    return out;
}

bool Settings::save(const std::string& own) const {
    std::ofstream out(own, std::ios::binary);
    out << text();
    return static_cast<bool>(out);
}

}  // namespace sz
