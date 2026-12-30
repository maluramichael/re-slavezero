// The recorded runs of the mission sections, played again from their keys and mouse alone, without the autopilot and
// its planning. A change to the movement, the enemies, the weapons or the level flow ends them elsewhere. When the
// change is meant, record the sections again: uv run --no-project python -I tools/test.py --record [mission]
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <vector>

#include "mission.h"
#include "re/test.h"
#include "replay.h"

using re::test::check;

namespace {

constexpr size_t kEvery = 900;  // steps between two states

std::string replay_path(const std::string& level) {
    return std::string(SLAVEZERO_SOURCE) + "/tests/replays/" + level + ".replay";
}

// FNV-1a over the bytes: equal states only when equal to the bit.
struct Hash {
    template <class T>
    Hash& add(const T& value) {
        unsigned char bytes[sizeof(T)];
        std::memcpy(bytes, &value, sizeof(T));
        for (const unsigned char byte : bytes) sum = (sum ^ byte) * 16777619u;
        return *this;
    }
    uint32_t sum = 2166136261u;
};

// All that check_saved compares, in one line: the step, where the player is and with what, and a sum over every bit of
// that and of each enemy.
std::string state(size_t step, const sz::Battle& battle, const sz::Player& player) {
    const sz::Vec3& at = player.position();
    const sz::Arms& arms = battle.arms();
    Hash hash;
    hash.add(at.x).add(at.y).add(at.z).add(player.yaw()).add(arms.health).add(arms.ammo);
    hash.add(battle.outcome()).add(battle.alive());
    for (const char c : battle.next_level()) hash.add(c);
    for (const sz::Enemy& enemy : battle.enemies()) hash.add(enemy.position.x).add(enemy.position.y).add(enemy.health);
    std::ostringstream out;
    out << step << ' ' << at.x << ' ' << at.y << ' ' << at.z << ' ' << arms.health << ' ' << battle.alive() << ' '
        << hash.sum;
    return out.str();
}

// The section from its start with these keys; `take` gets each state and stops the run with false.
void play(const std::string& game_dir, const sz::Save& save, uint32_t seed, float boss,
          const std::function<bool(const std::string&)>& take) {
    Mission mission(game_dir, save.level());
    mission.battle.carry(save.carried());
    if (seed) mission.battle.seed(seed);
    if (boss > 0) mission.battle.weaken_bosses(boss);
    sz::Player player = at_start(mission);
    save.replay(mission.world, player, mission.battle, [&](size_t done) {
        return (done % kEvery != 0 && done != save.steps()) || take(state(done, mission.battle, player));
    });
}

void replayed(const std::string& game_dir, const std::string& level) {
    const std::string path = replay_path(level);
    sz::Save save;
    std::ifstream in(path, std::ios::binary);
    std::string line, word;
    while (std::getline(in, line) && line.rfind("expect ", 0) != 0) {
    }
    uint32_t seed = 0;
    float boss = 0;
    const bool read = save.read(path) && save.level() == level && (std::istringstream(line) >> word >> seed >> boss);
    check(read, "recorded: tests/replays/" + level + ".replay");
    if (!read) return;
    std::vector<std::string> recorded;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();  // a checkout with CRLF
        recorded.push_back(line);
    }
    size_t same = 0;
    play(game_dir, save, seed, boss, [&](const std::string& now) {
        if (same < recorded.size() && now == recorded[same]) return ++same, true;
        check(false, "differs (step x y z health enemies sum): " + now + ", recorded " +
                         (same < recorded.size() ? recorded[same] : "nothing"));
        return false;
    });
    check(!recorded.empty() && same == recorded.size(), "as recorded at " + std::to_string(same) + " of " +
                                                            std::to_string(recorded.size()) + " states, " +
                                                            std::to_string(save.steps()) + " steps");
}

}  // namespace

void record_replay(const std::string& game_dir, const sz::Save& save, uint32_t seed, float boss) {
    if (!std::getenv("SLAVEZERO_RECORD")) return;
    std::vector<std::string> states;
    play(game_dir, save, seed, boss, [&](const std::string& line) {
        states.push_back(line);
        return true;
    });
    const std::string path = replay_path(save.level());
    check(save.write(path), "recorded " + save.level());
    std::ofstream out(path, std::ios::binary | std::ios::app);
    out << "expect " << seed << ' ' << boss << '\n';
    for (const std::string& line : states) out << line << '\n';
}

// One case per section, so that each runs in a process of its own (tools/test.py). The states are those of the Release
// build with v141_xp that records them: v143 with AddressSanitizer ends some sections elsewhere, from the last digit
// of a float on.
#if defined(_MSC_VER) && _MSC_VER < 1920 && !defined(_DEBUG)
#define REPLAY(level)               \
    RE_TEST_DATA(replay_##level) {  \
        replayed(game_dir, #level); \
    }
#else
#define REPLAY(level)                                                 \
    RE_TEST_NEEDS(replay_##level, "the Release build with v141_xp") { \
        replayed(game_dir, #level);                                   \
    }
#endif
REPLAY(m01_a)
REPLAY(m01_b)
REPLAY(m02_a)
REPLAY(m02_b)
REPLAY(m03_a)
REPLAY(m03_b)
REPLAY(m03_c)
REPLAY(m04_a)
REPLAY(m04_b)
REPLAY(m05_a)
REPLAY(m05_b)
REPLAY(m06_a)
REPLAY(m07_a)
REPLAY(m07_b)
REPLAY(m07_c)
REPLAY(m08_a)
REPLAY(m08_b)
REPLAY(m08_c)
REPLAY(m09_a)
REPLAY(m09_b)
REPLAY(m09_c)
REPLAY(m11_a)
REPLAY(m11_b)
REPLAY(m11_c)
REPLAY(m12_a)
REPLAY(m12_b)
REPLAY(m12_c)
REPLAY(m14_a)
REPLAY(m14_b)
REPLAY(m15_a)
REPLAY(m15_b)
REPLAY(m15_c)
