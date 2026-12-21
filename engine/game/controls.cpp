#include "game/controls.h"

#include <windows.h>

#include <cctype>
#include <cstdlib>
#include <map>
#include <sstream>

namespace sz {
namespace {

// The names the file uses; letters and digits stand for themselves.
int code_of(const std::string& name) {
    static const std::map<std::string, int> kNames = {{"LEFT", VK_LEFT},
                                                      {"RIGHT", VK_RIGHT},
                                                      {"UP", VK_UP},
                                                      {"DOWN", VK_DOWN},
                                                      {"END", VK_END},
                                                      {"HOME", VK_HOME},
                                                      {"INSERT", VK_INSERT},
                                                      {"DELETE", VK_DELETE},
                                                      {"PAGEUP", VK_PRIOR},
                                                      {"PAGEDOWN", VK_NEXT},
                                                      {"SPACE", VK_SPACE},
                                                      {"ENTER", VK_RETURN},
                                                      {"TAB", VK_TAB},
                                                      {"SHIFT", VK_SHIFT},
                                                      {"CONTROL", VK_CONTROL},
                                                      {"LEFT_MOUSE", VK_LBUTTON},
                                                      {"RIGHT_MOUSE", VK_RBUTTON},
                                                      {"MIDDLE_MOUSE", VK_MBUTTON}};
    if (name.size() == 1 && std::isalnum(static_cast<unsigned char>(name[0])))
        return std::toupper(static_cast<unsigned char>(name[0]));
    const auto found = kNames.find(name);
    return found == kNames.end() ? 0 : found->second;
}

}  // namespace

Controls::Controls(const std::string& ini, bool modern)
    : actions_{{"FORWARD", &Keys::forward, {'W'}},
               {"BACKWARD", &Keys::back, {'S'}},
               {"STRAFE_LEFT", &Keys::left, {'A'}},
               {"STRAFE_RIGHT", &Keys::right, {'D'}},
               {"TURN_LEFT", &Keys::turn_left, {VK_LEFT}},
               {"TURN_RIGHT", &Keys::turn_right, {VK_RIGHT}},
               {"LOOK_UP", &Keys::look_up, {VK_UP}},
               {"LOOK_DOWN", &Keys::look_down, {VK_DOWN}},
               {"CENTER_LOOK", &Keys::center, {VK_END}},
               {"FIRE1", &Keys::fire, {VK_LBUTTON}},
               {"FIRE2", &Keys::rockets, {VK_RBUTTON}},
               {"STOMP", &Keys::stomp, {'F'}},
               {"SWITCH_WEAPON", &Keys::switch_weapon, {'C'}},
               {"VIEW", &Keys::view, {}},
               {"JUMP", &Keys::jump, {'E'}}} {
    std::istringstream in(ini);
    std::set<const Action*> read;
    bool inverted = false;
    for (std::string line; std::getline(in, line);) {
        const size_t equals = line.find('=');
        if (equals == std::string::npos) continue;
        const std::string name = line.substr(0, equals);
        std::string value = line.substr(equals + 1);
        while (!value.empty() && (value.back() == '\r' || value.back() == ' ')) value.pop_back();
        if (name == "Invert Mouse") inverted = value != "0";
        if (name == "Fly Mode") first_person_ = value == "3";
        if (name == "Mouse Sensitivity") sensitivity_ = 0.25f * static_cast<float>(std::atof(value.c_str()));
        for (Action& action : actions_) {
            // NAME_1, NAME_2, NAME_3: what the file says replaces the default.
            if (name.size() != std::string(action.name).size() + 2 ||
                name.rfind(std::string(action.name) + "_", 0) != 0)
                continue;
            if (read.insert(&action).second) action.codes.clear();
            if (const int code = code_of(value)) action.codes.push_back(code);
        }
    }
    up_ = modern != inverted;
    modern_ = modern;
    if (modern) {
        actions_.back().codes.push_back(VK_SPACE);  // jump
        // The original changes the view only in its options menu; this stands in for that page.
        actions_[actions_.size() - 2].codes.push_back('V');
    }
}

Keys Controls::keys(const std::set<int>& held) const {
    Keys keys;
    for (const Action& action : actions_)
        for (const int code : action.codes)
            if (held.count(code)) keys.*action.held = true;
    return keys;
}

}  // namespace sz
