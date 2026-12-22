// The level's scripts talk in numbers: one sends one, and everyone who waits for it acts (docs/exploration.md,
// "Auslöser"). This hands them round among zTrigger, zCounter, zTimer, zAnimPlayer, zVoiceOver and the directors of
// zFMA; the enemies take theirs from step().
#pragma once
#include <cstdint>
#include <functional>
#include <set>
#include <string>
#include <vector>

#include "assets/level.h"
#include "game/zanimplayer.h"
#include "game/zcounter.h"
#include "game/zfma.h"
#include "game/ztimer.h"
#include "game/ztrigger.h"
#include "game/zvoiceover.h"

namespace sz {

// What zPlayer sends when the mech falls to its death and when it dies; both end counters and timers.
constexpr uint32_t kPlayerFell = 17001, kPlayerDied = 17004;
constexpr bool ends_scripts(uint32_t number) {
    return number == kPlayerFell || number == kPlayerDied;
}
// The number of an animation event "trigger_<number>", 0: another event.
uint32_t event_number(const std::string& event);
// The original starts an animation at its tick 1 (StartAnimation, slavezero.exe 0x004016e0): an event at 0 never comes.
constexpr float kFirstTick = 1;
// Adds the numbers of a track's events from `from` to before `to`.
void send_between(const Track& track, float from, float to, std::vector<uint32_t>& out);

class Messages {
public:
    Messages() = default;
    // `placed` is every object of the level, `model` gives a template by name, nullptr: none. The templates have to
    // outlive this. `seconds`: the length of a line of speech (ZVoiceOvers).
    Messages(const std::vector<Instance>& placed, const std::function<const Model*(const std::string&)>& model,
             const std::function<float(const std::string&)>& seconds = {});
    void send(uint32_t number) { sent_.push_back(number); }
    const std::vector<ZTrigger>& triggers() const { return triggers_; }
    const ZFma& fma() const { return fma_; }
    void skip_scene() { fma_.skip(sent_); }
    std::vector<std::string> take_orders() { return fma_.take_orders(); }
    const ZVoiceOvers& voices() const { return voices_; }
    ZVoiceOvers& voices() { return voices_; }
    // Every number one of these may send.
    void can_send(std::set<uint32_t>& out) const;
    bool take_left(Matrix& out) { return fma_.take_left(out); }
    // A step of a thirtieth of a second; `feet` are the player's, nullptr: nobody touches a trigger. Returns every
    // number sent since the last call.
    std::vector<uint32_t> step(const Vec3* feet);

private:
    std::vector<ZTrigger> triggers_;
    std::vector<ZCounter> counters_;
    std::vector<ZTimer> timers_;
    std::vector<ZAnimPlayer> players_;
    ZFma fma_;
    ZVoiceOvers voices_;
    std::vector<uint32_t> sent_;
};

}  // namespace sz
