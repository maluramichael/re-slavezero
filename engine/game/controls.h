// Which keys do what: the original's szOptions.ini, section [Controls], and the modern additions.
#pragma once
#include <set>
#include <string>
#include <vector>

#include "game/zplayer.h"

namespace sz {

// An action of [Controls] with the names of the keys that do it: LEFT_MOUSE, SPACE, W ...
struct Binding {
    std::string action;
    std::vector<std::string> keys;
};

// Every action of the game: what `ini` says as NAME_1, NAME_2, NAME_3, else the original's default.
std::vector<Binding> key_bindings(const std::string& ini);
// The file knows a key of this name.
bool is_key_name(const std::string& name);
// The virtual key code of a name, 0: none; and the name of a code, empty: the file has none for it.
int key_code(const std::string& name);
std::string key_name(int code);

class Controls {
public:
    // `ini` is the text of szOptions.ini, empty: the original's defaults. `modern` adds space for jumping and looks up
    // when the mouse goes up (with Invert Mouse=0; the original then looks down).
    Controls(const std::string& ini, bool modern);

    // From the virtual key codes held down; the mouse goes to Player::look.
    Keys keys(const std::set<int>& held) const;
    // Degrees to turn left and look up for a mouse move in counts.
    float yaw(int dx) const { return -static_cast<float>(dx) * sensitivity_; }
    float pitch(int dy) const { return static_cast<float>(up_ ? -dy : dy) * sensitivity_; }
    // The file's "Fly Mode" is 3: the original then looks out of the mech's head.
    bool first_person() const { return first_person_; }
    // The modern additions (see the constructor) are on.
    bool modern() const { return modern_; }

private:
    struct Action {
        bool Keys::* held;
        std::vector<int> codes;
    };
    std::vector<Action> actions_;
    float sensitivity_ = 0.25f;  // degrees per count at Mouse Sensitivity 1
    bool up_ = false, first_person_ = false, modern_ = false;
};

}  // namespace sz
