#include "game/controls.h"

#include <cctype>
#include <cstdlib>
#include <map>

#include "game/settings.h"
#include "platform/keys.h"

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

struct Known {
    const char* name;
    bool Keys::* held;
    const char* key;  // the default, "": none
};
constexpr Known kActions[] = {{"FORWARD", &Keys::forward, "W"},
                              {"BACKWARD", &Keys::back, "S"},
                              {"STRAFE_LEFT", &Keys::left, "A"},
                              {"STRAFE_RIGHT", &Keys::right, "D"},
                              {"TURN_LEFT", &Keys::turn_left, "LEFT"},
                              {"TURN_RIGHT", &Keys::turn_right, "RIGHT"},
                              {"LOOK_UP", &Keys::look_up, "UP"},
                              {"LOOK_DOWN", &Keys::look_down, "DOWN"},
                              {"CENTER_LOOK", &Keys::center, "END"},
                              {"FIRE1", &Keys::fire, "LEFT_MOUSE"},
                              {"FIRE2", &Keys::rockets, "RIGHT_MOUSE"},
                              {"STOMP", &Keys::stomp, "F"},
                              {"SWITCH_WEAPON", &Keys::switch_weapon, "C"},
                              {"VIEW", &Keys::view, ""},
                              {"JUMP", &Keys::jump, "E"}};

}  // namespace

bool is_key_name(const std::string& name) {
    return code_of(name) != 0;
}

std::vector<Binding> key_bindings(const std::string& ini) {
    const IniValues values = ini_values(ini);
    std::vector<Binding> bindings;
    for (const Known& action : kActions) {
        Binding binding = {action.name, {}};
        bool said = false;
        for (const char* number : {"_1", "_2", "_3"}) {
            const auto found = values.find(binding.action + number);
            if (found == values.end()) continue;
            said = true;
            if (is_key_name(found->second)) binding.keys.push_back(found->second);
        }
        if (!said && *action.key) binding.keys.push_back(action.key);
        bindings.push_back(std::move(binding));
    }
    return bindings;
}

Controls::Controls(const std::string& ini, bool modern) {
    const IniValues values = ini_values(ini);
    bool inverted = false;
    for (const auto& [name, value] : values) {
        if (name == "Invert Mouse") inverted = value != "0";
        if (name == "Fly Mode") first_person_ = value == "3";
        if (name == "Mouse Sensitivity") sensitivity_ = 0.25f * static_cast<float>(std::atof(value.c_str()));
    }
    const std::vector<Binding> bindings = key_bindings(ini);
    for (size_t i = 0; i < bindings.size(); ++i) {
        Action action = {kActions[i].held, {}};
        for (const std::string& key : bindings[i].keys) action.codes.push_back(code_of(key));
        actions_.push_back(std::move(action));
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
