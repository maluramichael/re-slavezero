// Saved games. A step of a section depends on nothing but the keys and the view of the player (no clock, chance from a
// fixed seed), so a saved game is what the player came in with and what went into every step since: playing that again
// brings back the same section to the bit.
// ponytail: loading plays the section again (a second or so for ten minutes of play), and after a change of the rules
// it no longer ends where it did: then the section starts anew. Write the state itself once either hurts.
#pragma once
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "game/battle.h"
#include "game/zplayer.h"

namespace sz {

class Save {
public:
    Save() = default;
    // A section as it starts.
    Save(std::string level, const Arms& carried, bool first_person, Difficulty difficulty = Difficulty::Medium)
        : level_(std::move(level)), carried_(carried), first_person_(first_person), difficulty_(difficulty) {}

    // One step of the game, written down: the player, who takes no keys when dead, then the fight.
    void step(World& world, Player& player, Battle& battle, const Keys& held);
    // After a loaded game: the radio line of now starts over, and the next step writes that down.
    void rehear(Battle& battle) {
        battle.rehear();
        reheard_ = true;
    }
    // The steps again, on a player and a fight as they were before the first. False: they did not end where they had.
    // `after` gets the number of steps played after each one, and ends the replay with false.
    bool replay(World& world, Player& player, Battle& battle, const std::function<bool(size_t)>& after = {}) const;

    const std::string& level() const { return level_; }
    const Arms& carried() const { return carried_; }
    bool first_person() const { return first_person_; }  // the view the section started with
    Difficulty difficulty() const { return difficulty_; }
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
    Difficulty difficulty_ = Difficulty::Medium;
    std::vector<Step> steps_;
    Vec3 end_;  // where the player stood after the last step, and with what
    float end_health_ = 0;
    bool reheard_ = false;
};

// The named saved games in `folder` (ending in a slash), savegame01.sav to savegame99.sav, by number.
std::vector<std::string> saved_slots(const std::string& folder);
// The first of those names that is still free; empty: all are taken.
std::string free_slot(const std::string& folder);
// As the lists of the menu name a saved game: the mission as `levels` (SlaveZero.dat, "Mission Chunk Names") calls it,
// then when the file was written. Empty: not a saved game.
std::string save_title(const std::string& path, const std::map<std::string, std::string>& levels);

}  // namespace sz
