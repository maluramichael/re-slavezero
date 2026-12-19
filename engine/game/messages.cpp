#include "game/messages.h"

#include <algorithm>
#include <cstdlib>

#include "game/zfma.h"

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

Messages::Messages(const std::vector<Instance>& placed, const std::function<const Model*(const std::string&)>& model) {
    for (const Instance& instance : placed) {
        if (instance.script == "zcounter") counters_.emplace_back(instance);
        if (instance.script == "zfma" && word(instance, kFmaSort) == kFmaDirector) {
            const Model* found = model(instance.name);
            if (const Track* track = found ? director_track(*found) : nullptr)
                timers_.emplace_back(*track, word(instance, kFmaStarts));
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
    for (size_t i = 0; i < sent_.size() && i < kMostNumbers; ++i) {
        const uint32_t number = sent_[i];
        for (ZTrigger& trigger : triggers_) trigger.receive(number);
        for (ZCounter& counter : counters_) counter.receive(number, sent_);
        for (ZTimer& timer : timers_) timer.receive(number);
    }
    std::vector<uint32_t> out;
    out.swap(sent_);
    return out;
}

}  // namespace sz
