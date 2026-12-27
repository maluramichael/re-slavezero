#include "game/controls.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <map>

#include "game/settings.h"
#include "platform/keys.h"

namespace sz {
namespace {

// The names the file uses; letters and digits stand for themselves.
const std::map<std::string, int>& named_keys() {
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
    return kNames;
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

int key_code(const std::string& name) {
    if (name.size() == 1 && std::isalnum(static_cast<unsigned char>(name[0])))
        return std::toupper(static_cast<unsigned char>(name[0]));
    const auto found = named_keys().find(name);
    return found == named_keys().end() ? 0 : found->second;
}

std::string key_name(int code) {
    if ((code >= 'A' && code <= 'Z') || (code >= '0' && code <= '9')) return std::string(1, static_cast<char>(code));
    for (const auto& [name, value] : named_keys())
        if (value == code) return name;
    return {};
}

bool is_key_name(const std::string& name) {
    return key_code(name) != 0;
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
        if (name == "Mouse Sensitivity") {
            const float number = static_cast<float>(std::atof(value.c_str()));
            // "nan" or "inf" here would turn the player to nowhere with the first move of the mouse.
            if (std::isfinite(number)) sensitivity_ = 0.25f * number;
        }
    }
    const std::vector<Binding> bindings = key_bindings(ini);
    for (size_t i = 0; i < bindings.size(); ++i) {
        Action action = {kActions[i].held, {}};
        for (const std::string& key : bindings[i].keys) action.codes.push_back(key_code(key));
        actions_.push_back(std::move(action));
    }
    up_ = modern != inverted;
    modern_ = modern;
    if (modern) {
        // Not a key the player has given to something else.
        const auto add = [&](Action& action, int code) {
            const auto has = [code](const Action& other) {
                return std::find(other.codes.begin(), other.codes.end(), code) != other.codes.end();
            };
            if (std::none_of(actions_.begin(), actions_.end(), has)) action.codes.push_back(code);
        };
        add(actions_.back(), VK_SPACE);  // jump
        // The original changes the view only in its options menu; this stands in for that page.
        add(actions_[actions_.size() - 2], 'V');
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
