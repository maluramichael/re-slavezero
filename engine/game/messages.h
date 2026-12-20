// The level's scripts talk in numbers: one sends one, and everyone who waits for it acts (docs/exploration.md,
// "Auslöser"). This hands them round among zTrigger, zCounter, zTimer and the directors of zFMA; the enemies take
// theirs from step().
#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "assets/level.h"
#include "game/zcounter.h"
#include "game/zfma.h"
#include "game/ztimer.h"
#include "game/ztrigger.h"

namespace sz {

// The two numbers that end counters and timers.
constexpr bool ends_scripts(uint32_t number) {
    return number == 17001 || number == 17004;
}
// The number of an animation event "trigger_<number>", 0: another event.
uint32_t event_number(const std::string& event);

class Messages {
public:
    Messages() = default;
    // `placed` is every object of the level, `model` gives a template by name, nullptr: none. The templates have to
    // outlive this.
    Messages(const std::vector<Instance>& placed, const std::function<const Model*(const std::string&)>& model);
    void send(uint32_t number) { sent_.push_back(number); }
    const std::vector<ZTrigger>& triggers() const { return triggers_; }
    const ZFma& fma() const { return fma_; }
    void skip_scene() { fma_.skip(sent_); }
    // A step of a thirtieth of a second; `feet` are the player's, nullptr: nobody touches a trigger. Returns every
    // number sent since the last call.
    std::vector<uint32_t> step(const Vec3* feet);

private:
    std::vector<ZTrigger> triggers_;
    std::vector<ZCounter> counters_;
    std::vector<ZTimer> timers_;
    ZFma fma_;
    std::vector<uint32_t> sent_;
};

}  // namespace sz
