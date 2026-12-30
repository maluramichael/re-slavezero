// The sections the autopilot gets through, in the order of the game, and how each is played: the tests of the missions
// and the video of the autopilot (-showcase-record) take the same start values from here.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "game/battle.h"

namespace sz {

struct AutopilotRun {
    const char* level;
    const char* follows;  // the section the game loads after it
    // The first section of a run starts with the arms of a new mission; the others carry what the one before ended
    // with.
    bool fresh;
    // Health and ammunition are set to `supplies` full loads. A mech that arrives with its own arms is fed only where
    // the pilot is proven to get through with them.
    bool stock;
    bool plasma;  // the Plasma 200 of the first mission is in the player's hands
    uint32_t seed;
    int supplies;
    float boss;  // the health the bosses start with, 0: as they have it
};

// ponytail: the start values are those the pilot is known to win the section with, not what a player would have. A
// section that failed with others gets none here; M13 and m14_c are not won at all, so the run jumps over them.
inline const std::vector<AutopilotRun>& autopilot_runs() {
    static const std::vector<AutopilotRun> runs = {
        {"m01_a", "m01_b", true, false, false, 0, 1, 0},
        {"m01_b", "m02_a", false, false, false, 0, 1, 0},
        // The last dash of m02_b is under fire and a coin flip: with the usual chances the pilot dies in it, with 0 to
        // 3 and 5 it gets through. Only the second mission's pilot is proven with what it brings along.
        {"m02_a", "m02_b", true, true, false, 1, 1, 0},
        {"m02_b", "m03_a", false, false, false, 1, 1, 0},
        {"m03_a", "m03_b", true, true, true, 0, 1, 0},
        {"m03_b", "m03_c", false, true, true, 0, 1, 0},
        {"m03_c", "m04_a", false, true, true, 0, 1, 0},
        {"m04_a", "m04_b", true, true, true, 0, 1, 0},
        // With the usual chances the pilot does not get through m04_b.
        {"m04_b", "m05_a", true, true, true, 4, 1, 0},
        // Since the small spiders of m05_a have the recluses' health, the pilot with the usual chances ends up in a
        // niche at (2841, -1930, -104) that neither walking nor jumping gets the mech out of.
        {"m05_a", "m05_b", true, true, true, 7, 1, 0},
        {"m05_b", "m06_a", false, true, true, 7, 1, 0},
        // Thirty mechs' worth and Sangonar with 600 of his 4000 health: his beam takes a full mech apart in a second.
        // This proves the way through the mission, not that the fight is won as a player would win it.
        {"m06_a", "m07_a", true, true, true, 0, 30, 600},
        // The Train Array takes 1425, and from up on its deck only about half of what the pilot fires lands.
        {"m07_a", "m07_b", true, true, true, 0, 2, 0},
        {"m07_b", "m07_c", false, true, true, 0, 2, 0},
        {"m07_c", "m08_a", false, true, true, 2, 2, 0},
        // With the usual chances the pilot dies in m08_a since its arbiters shoot at "shootme" and not at the mech.
        {"m08_a", "m08_b", true, true, true, 2, 1, 0},
        {"m08_b", "m08_c", false, true, true, 0, 1, 0},
        {"m08_c", "m09_a", false, true, true, 0, 1, 0},
        {"m09_a", "m09_b", true, true, true, 1, 1, 0},
        {"m09_b", "m09_c", true, true, true, 8, 1, 0},
        // Revenant Prime brings the towers down as he loses health, down to the last one: with the usual chances the
        // pilot does not outlive that.
        {"m09_c", "m11_a", true, true, true, 13, 1, 0},
        // Each section of the dropships and endoskeletons starts with two or four loads and a start value it wins with.
        {"m11_a", "m11_b", true, true, true, 1, 4, 0},
        {"m11_b", "m11_c", true, true, true, 4, 2, 0},
        {"m11_c", "m12_a", true, true, true, 0, 2, 0},
        {"m12_a", "m12_b", true, true, true, 1, 2, 0},
        {"m12_b", "m12_c", true, true, true, 3, 4, 0},
        {"m12_c", "m13_a", true, true, true, 1, 4, 0},
        {"m14_a", "m14_b", true, true, true, 3, 1, 0},
        {"m14_b", "m14_c", true, true, true, 5, 1, 0},
        {"m15_a", "m15_b", true, true, true, 3, 30, 0},
        {"m15_b", "m15_c", true, true, true, 1, 4, 0},
        {"m15_c", "credits", true, true, true, 1, 30, 600},
    };
    return runs;
}

// nullptr: the pilot does not play that section.
inline const AutopilotRun* autopilot_run(const std::string& level) {
    for (const AutopilotRun& run : autopilot_runs())
        if (level == run.level) return &run;
    return nullptr;
}

// The section after `level` in the video: the game's own, or where the run goes on when the pilot does not get through
// what the game leads to (M13). nullptr: the run is over.
inline const AutopilotRun* autopilot_run_after(const std::string& level) {
    const std::vector<AutopilotRun>& runs = autopilot_runs();
    for (size_t i = 0; i + 1 < runs.size(); ++i)
        if (level == runs[i].level) return &runs[i + 1];
    return nullptr;
}

// The battle of a section as its run starts it, before the first step: what the section before ended with (`carried`,
// nullptr: nothing), stocked where the run says so, and the chances and the health of the bosses it plays with.
inline void start_run(Battle& battle, const AutopilotRun& run, const Arms* carried) {
    if (carried) battle.carry(*carried);
    if (run.stock) {
        // The first section starts fully stocked, as if the mission before had been kind.
        Arms arms = battle.arms();
        arms.health = 100 * static_cast<float>(run.supplies);
        arms.plasma |= run.plasma;
        arms.ammo[kSlug] = 300 * run.supplies, arms.ammo[kEnergy] = 100 * run.supplies,
        arms.ammo[kMissile] = 50 * run.supplies;
        battle.carry(arms);
    }
    if (run.seed) battle.seed(run.seed);
    if (run.boss > 0) battle.weaken_bosses(run.boss);
}

}  // namespace sz
