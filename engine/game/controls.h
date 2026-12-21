// Which keys do what: the original's szOptions.ini, section [Controls], and the modern additions.
#pragma once
#include <set>
#include <string>
#include <vector>

#include "game/zplayer.h"

namespace sz {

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
        const char* name;
        bool Keys::* held;
        std::vector<int> codes;
    };
    std::vector<Action> actions_;
    float sensitivity_ = 0.25f;  // degrees per count at Mouse Sensitivity 1
    bool up_ = false, first_person_ = false, modern_ = false;
};

}  // namespace sz
