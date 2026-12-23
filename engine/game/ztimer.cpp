#include "game/ztimer.h"

#include "game/messages.h"

namespace sz {
namespace {

// The four modes: 0 runs once, 2 can be stopped and started again, 1 and 3 begin anew at their end for good. Their
// stop number is only heard while they do not run (zTimer.dll 0x10001330), so it never ends a looping one.
constexpr uint32_t kAgain = 2, kLoops = 1, kLoopsToo = 3;

}  // namespace

ZTimer::ZTimer(const Instance& instance, const Track& track)
    : track_(&track), starts_(word(instance, 0)), stops_(word(instance, 1)), mode_(word(instance, 2)) {}

void ZTimer::receive(uint32_t number) {
    if (ends_scripts(number) || (mode_ == kAgain && number == stops_)) running_ = false;
    if (running_ || gone_ || number != starts_) return;
    running_ = true;
    time_ = 0;
}

void ZTimer::step(float ticks, std::vector<uint32_t>& out) {
    if (!running_) return;
    const bool ends = time_ + ticks >= track_->length;
    send_between(*track_, time_, ends ? 1e9f : time_ + ticks, out);
    time_ += ticks;
    if (!ends) return;
    if (mode_ == kLoops || mode_ == kLoopsToo) {
        time_ = 0;
        return;
    }
    running_ = false;
    gone_ = mode_ != kAgain;
}

void ZTimer::can_send(std::set<uint32_t>& out) const {
    for (const Event& event : track_->events) out.insert(event_number(event.name));
}

}  // namespace sz
