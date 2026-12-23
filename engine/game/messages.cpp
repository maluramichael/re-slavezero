#include "game/messages.h"

#include <algorithm>
#include <cstdlib>

namespace sz {
namespace {

constexpr float kTicks = 4;  // a step
// Counters that set each other off would otherwise never end.
constexpr size_t kMostNumbers = 1000;

}  // namespace

uint32_t event_number(const std::string& event) {
    if (event.rfind("trigger_", 0) != 0) return 0;
    return static_cast<uint32_t>(std::strtoul(event.c_str() + 8, nullptr, 10));
}

void send_between(const Track& track, float from, float to, std::vector<uint32_t>& out) {
    std::vector<std::string> events;
    events_between(track, from, to, events);
    for (const std::string& event : events)
        if (const uint32_t number = event_number(event)) out.push_back(number);
}

namespace {

// Widens low .. high by every corner of the model's mesh.
void corners(const Model& model, const Matrix& place, Vec3& low, Vec3& high) {
    for (const Vec3& vertex : model.vertices) {
        const Vec3 at = transform(vertex, place);
        low = {std::min(low.x, at.x), std::min(low.y, at.y), std::min(low.z, at.z)};
        high = {std::max(high.x, at.x), std::max(high.y, at.y), std::max(high.z, at.z)};
    }
    for (const Model& child : model.children) corners(child, multiply(child.matrix, place), low, high);
}

}  // namespace

Messages::Messages(const std::vector<Instance>& placed, const std::function<const Model*(const std::string&)>& model,
                   const std::function<float(const std::string&)>& seconds)
    : fma_(placed, model), voices_(placed, seconds) {
    for (const Instance& instance : placed) {
        if (instance.script == "zcounter") counters_.emplace_back(instance);
        if (instance.script == "zanimplayer") {
            if (const Model* found = model(instance.name)) players_.emplace_back(instance, *found);
            continue;
        }
        if (instance.script != "ztrigger" && instance.script != "ztimer") continue;
        const Model* found = model(instance.name);
        if (!found) continue;
        if (instance.script == "ztrigger") {
            if (!found->balls.empty()) {
                const Ball& ball = found->balls.front();
                triggers_.emplace_back(instance, Ball{transform(ball.at, instance.matrix), ball.radius});
                continue;
            }
            Vec3 low = {1e9f, 1e9f, 1e9f}, high = {-1e9f, -1e9f, -1e9f};
            corners(*found, instance.matrix, low, high);
            if (low.x <= high.x) triggers_.emplace_back(instance, low, high);
        } else if (const Model* part = animated_part(*found)) {
            timers_.emplace_back(instance, part->tracks.begin()->second);
        }
    }
}

std::vector<uint32_t> Messages::step(const Vec3* feet) {
    for (ZTrigger& trigger : triggers_)
        if (feet && trigger.touch(*feet)) send(trigger.sends());
    for (ZTimer& timer : timers_) timer.step(kTicks, sent_);
    for (ZAnimPlayer& player : players_) player.step(kTicks, sent_);
    voices_.step(kTicks, sent_);
    fma_.step(sent_);
    for (size_t i = 0; i < sent_.size() && i < kMostNumbers; ++i) {
        const uint32_t number = sent_[i];
        for (ZTrigger& trigger : triggers_) trigger.receive(number);
        for (ZCounter& counter : counters_) counter.receive(number, sent_);
        for (ZTimer& timer : timers_) timer.receive(number);
        for (ZAnimPlayer& player : players_) player.receive(number);
        fma_.receive(number);
        voices_.receive(number);
    }
    std::vector<uint32_t> out;
    out.swap(sent_);
    return out;
}

void Messages::can_send(std::set<uint32_t>& out) const {
    for (const ZTrigger& trigger : triggers_) out.insert(trigger.sends());
    for (const ZCounter& counter : counters_) out.insert(counter.sends());
    for (const ZTimer& timer : timers_) timer.can_send(out);
    for (const ZAnimPlayer& player : players_) player.can_send(out);
    fma_.can_send(out);
    std::vector<uint32_t> starts, sends;
    voices_.numbers(starts, sends);
    out.insert(sends.begin(), sends.end());
}

}  // namespace sz
