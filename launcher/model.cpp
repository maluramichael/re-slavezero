#include "model.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <sstream>

#include "game/controls.h"
#include "platform/system.h"

namespace sz::launcher {
namespace {

std::vector<std::string> words(const std::string& text) {
    std::istringstream in(text);
    std::vector<std::string> out;
    for (std::string word; in >> word;) {
        std::transform(word.begin(), word.end(), word.begin(),
                       [](char c) { return static_cast<char>(std::toupper(static_cast<unsigned char>(c))); });
        out.push_back(word);
    }
    return out;
}

// "0.500000" as "0.5", "1.000000" as "1"; everything else as it is.
std::string short_number(std::string value) {
    if (value.find('.') == std::string::npos) return value;
    while (value.back() == '0') value.pop_back();
    if (value.back() == '.') value.pop_back();
    return value;
}

}  // namespace

const std::vector<Row>& rows() {
    constexpr Store S = Store::Setting, B = Store::Binding, W = Store::Switch;
    constexpr Kind C = Kind::Check, T = Kind::Text, L = Kind::Choice;
    static const std::vector<Row> kRows = {
        {W, Tab::Game, Kind::Folder, "-data", "Game folder", nullptr},
        {S, Tab::Game, C, "Skip Movies", "Skip movies", nullptr},
        {S, Tab::Game, C, "Audio On", "Sound", nullptr},
        {S, Tab::Game, C, "Music On", "Music", nullptr},
        {S, Tab::Game, C, "Ambient On", "Ambient sound", nullptr},
        {S, Tab::Game, T, "Music Volume", "Music volume (0 to 1)", nullptr},
        {S, Tab::Game, T, "SFX Volume", "Effects volume (0 to 1)", nullptr},
        {S, Tab::Game, C, "Reverb", "Reverb (with modern controls)", nullptr},

        {S, Tab::Video, C, "Fullscreen", "Fullscreen (borderless)", nullptr},
        {S, Tab::Video, L, "Resolution", "Resolution", nullptr},
        {S, Tab::Video, C, "Widescreen", "Widescreen (more to the sides)", nullptr},
        {S, Tab::Video, T, "Gamma", "Gamma (1 off, original 1.866667)", nullptr},
        {S, Tab::Video, L, "Renderer", "Renderer", "auto=Automatic|d3d9=Direct3D 9|gdi=Software (GDI)"},

        {S, Tab::Controls, C, "Modern Controls", "Modern controls", nullptr},
        {S, Tab::Controls, C, "Invert Mouse", "Invert mouse", nullptr},
        {S, Tab::Controls, C, "Fly Mode", "First person view", "3"},
        {S, Tab::Controls, T, "Mouse Sensitivity", "Mouse speed (0.25 to 3)", nullptr},
        {B, Tab::Controls, T, "FORWARD", "Forward", nullptr},
        {B, Tab::Controls, T, "BACKWARD", "Backward", nullptr},
        {B, Tab::Controls, T, "STRAFE_LEFT", "Strafe left", nullptr},
        {B, Tab::Controls, T, "STRAFE_RIGHT", "Strafe right", nullptr},
        {B, Tab::Controls, T, "TURN_LEFT", "Turn left", nullptr},
        {B, Tab::Controls, T, "TURN_RIGHT", "Turn right", nullptr},
        {B, Tab::Controls, T, "LOOK_UP", "Look up", nullptr},
        {B, Tab::Controls, T, "LOOK_DOWN", "Look down", nullptr},
        {B, Tab::Controls, T, "CENTER_LOOK", "Look ahead", nullptr},
        {B, Tab::Controls, T, "JUMP", "Jump", nullptr},
        {B, Tab::Controls, T, "FIRE1", "Fire", nullptr},
        {B, Tab::Controls, T, "FIRE2", "Rockets", nullptr},
        {B, Tab::Controls, T, "STOMP", "Stomp", nullptr},
        {B, Tab::Controls, T, "SWITCH_WEAPON", "Change weapon", nullptr},
        {B, Tab::Controls, T, "VIEW", "Change view", nullptr},

        {W, Tab::Developer, T, "-level", "Start in a mission (m01_a)", nullptr},
        {W, Tab::Developer, T, "-camera", "Free camera (x,y,z,yaw,pitch)", nullptr},
        {W, Tab::Developer, T, "-autopilot", "Autopilot (seconds unseen)", nullptr},
        {W, Tab::Developer, L, "-controls", "Controls for this start", "=As set|modern=Modern|classic=Classic"},
        {W, Tab::Developer, L, "-renderer", "Renderer for this start",
         "=As set|auto=Automatic|d3d9=Direct3D 9|gdi=GDI"},
        {W, Tab::Developer, T, "-res", "Window size (1600x1200)", nullptr},
        {W, Tab::Developer, C, "-skipintro", "Skip movies this time", nullptr},
        {W, Tab::Developer, C, "-background", "Run invisibly", nullptr},
        {W, Tab::Developer, T, "-shot", "Write one picture (bmp) and end", nullptr},
        {W, Tab::Developer, T, "-scenario", "Play an oracle scenario", nullptr},
        {W, Tab::Developer, T, "-soundlog", "Sound log of the scenario", nullptr},
    };
    return kRows;
}

std::vector<std::pair<std::string, std::string>> choices(const Row& row) {
    std::vector<std::pair<std::string, std::string>> out;
    if (!row.extra) {
        for (const int lines : kResolutions)
            out.emplace_back(std::to_string(lines),
                             lines ? std::to_string(lines * 4 / 3) + "x" + std::to_string(lines) : "Automatic");
        return out;
    }
    std::istringstream in(row.extra);
    for (std::string choice; std::getline(in, choice, '|');) {
        const size_t equals = choice.find('=');
        out.emplace_back(choice.substr(0, equals), choice.substr(equals + 1));
    }
    return out;
}

Values game_values(const std::string& game, const std::string& own) {
    const std::string ini = options_text(game, own);
    const IniValues settings = ini_values(Settings::read(ini).text());
    Values values;
    for (const Row& row : rows()) {
        if (row.store != Store::Setting) continue;
        const auto found = settings.find(row.id);
        if (found != settings.end()) values[row.id] = short_number(found->second);
    }
    for (const Binding& binding : key_bindings(ini)) {
        std::string keys;
        for (const std::string& key : binding.keys) keys += (keys.empty() ? "" : " ") + key;
        values[binding.action] = keys;
    }
    return values;
}

IniValues changed_lines(const Values& before, const Values& now) {
    IniValues lines;
    for (const Row& row : rows()) {
        const auto value = now.find(row.id), old = before.find(row.id);
        if (row.store == Store::Switch || value == now.end() || (old != before.end() && old->second == value->second))
            continue;
        if (row.store == Store::Setting) {
            lines[row.id] = value->second;
            continue;
        }
        const std::vector<std::string> keys = words(value->second);
        for (size_t i = 0; i < 3; ++i)
            lines[row.id + ("_" + std::to_string(i + 1))] = i < keys.size() ? keys[i] : "NONE";
    }
    return lines;
}

std::string quoted(const std::string& argument) {
    if (!argument.empty() && argument.find_first_of(" \t\"") == std::string::npos) return argument;
    std::string out = "\"";
    size_t backslashes = 0;
    for (const char c : argument) {
        if (c == '\\') {
            ++backslashes;
            continue;
        }
        // Backslashes count only before a quote: there each one is doubled, and one more for the quote itself.
        out.append(c == '"' ? 2 * backslashes + 1 : backslashes, '\\');
        out += c;
        backslashes = 0;
    }
    out.append(2 * backslashes, '\\');
    return out + "\"";
}

std::string arguments(const Values& values) {
    std::string out;
    for (const Row& row : rows()) {
        const auto value = values.find(row.id);
        if (row.store != Store::Switch || value == values.end() || value->second.empty()) continue;
        if (row.kind == Kind::Check && value->second == "0") continue;
        if (!out.empty()) out += ' ';
        out += row.id;
        if (row.kind != Kind::Check) out += " " + quoted(value->second);
    }
    return out;
}

std::string problem(const std::string& game, const Values& values) {
    for (const std::string file : {"Data\\dat.zip", "Data\\textures.zip", "Missions"}) {
        std::string path = game + "/" + file;
        std::replace(path.begin(), path.end(), '\\', '/');
        if (!file_exists(path))
            return "The game folder has no " + file + ": choose the folder with the files of your game.";
    }
    for (const Row& row : rows()) {
        const auto value = values.find(row.id);
        if (value == values.end()) continue;
        // The game would read "0,5" as 0.
        if (row.store == Store::Setting && row.kind == Kind::Text) {
            char* end = nullptr;
            std::strtod(value->second.c_str(), &end);
            if (value->second.empty() || *end)
                return std::string(row.label) + ": a number is needed, with a point as in 0.5.";
        }
        if (row.store != Store::Binding) continue;
        const std::vector<std::string> keys = words(value->second);
        if (keys.size() > 3) return std::string(row.label) + ": at most three keys.";
        for (const std::string& key : keys)
            if (!is_key_name(key)) return std::string(row.label) + ": no key is called " + key + ".";
    }
    return {};
}

}  // namespace sz::launcher
