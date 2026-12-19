// Saved games. A step of a section depends on nothing but the keys and the view of the player (no clock, chance from a
// fixed seed), so a saved game is what the player came in with and what went into every step since: playing that again
// brings back the same section to the bit.
// ponytail: loading plays the section again (a second or so for ten minutes of play), and after a change of the rules
// it no longer ends where it did: then the section starts anew. Write the state itself once either hurts.
#pragma once
#include <string>
#include <vector>

#include "game/battle.h"
#include "game/zplayer.h"

namespace sz {

class Save {
public:
    Save() = default;
    // A section as it starts.
    Save(std::string level, const Arms& carried, bool first_person)
        : level_(std::move(level)), carried_(carried), first_person_(first_person) {}

    // One step of the game, written down: the player, who takes no keys when dead, then the fight.
    void step(World& world, Player& player, Battle& battle, const Keys& held);
    // The steps again, on a player and a fight as they were before the first. False: they did not end where they had.
    bool replay(World& world, Player& player, Battle& battle) const;

    const std::string& level() const { return level_; }
    const Arms& carried() const { return carried_; }
    bool first_person() const { return first_person_; }  // the view the section started with
    size_t steps() const { return steps_.size(); }
    // Back to the start of the section.
    void rewind() { steps_.clear(); }

    // False: the file cannot be written; a saved game that was there stays.
    bool write(const std::string& path) const;
    // False: there is no saved game, or the file is not one.
    bool read(const std::string& path);

private:
    struct Step {
        unsigned keys;
        float yaw, pitch;
    };

    std::string level_;
    Arms carried_;
    bool first_person_ = false;
    std::vector<Step> steps_;
    Vec3 end_;  // where the player stood after the last step, and with what
    float end_health_ = 0;
};

}  // namespace sz
