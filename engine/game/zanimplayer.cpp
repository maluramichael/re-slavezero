#include "game/zanimplayer.h"

#include <algorithm>

#include "game/messages.h"
#include "game/zbuilding.h"

namespace sz {
namespace {

constexpr size_t kMode = 1, kAnimation = 3;  // words
// Mode 0 goes away after its animation, 1 stays as it is, 2 starts over.
constexpr uint32_t kLoops = 2;

}  // namespace

ZAnimPlayer::ZAnimPlayer(const Instance& instance, const Model& model)
    : model_(&model),
      place_(instance.matrix),
      animation_(ZBuilding::text(instance, kAnimation)),
      hears_(word(instance, kHears)),
      mode_(word(instance, kMode)),
      time_(kFirstTick) {
    const Model* part = animated_part(model);
    if (!part) return;
    const auto found = part->tracks.find(animation_);
    if (found != part->tracks.end()) track_ = &found->second;
}

void ZAnimPlayer::receive(uint32_t number) {
    if (ends_scripts(number)) silent_ = true;
    if (number != 0 && number == hears_ && !running_) ++signals_;
}

void ZAnimPlayer::step(float ticks, std::vector<uint32_t>& out) {
    if (!track_ || gone_) return;
    if (!running_) {
        if (signals_ == 0) return;
        --signals_;
        running_ = true;
    }
    const float last = track_->length - 1;  // where the original ends an animation
    const float to = time_ + ticks;
    if (to <= last) return play(to, out);
    play(1e9f, out);
    if (!running_) return;  // a halt at the very end
    if (mode_ == kLoops) {
        time_ = kFirstTick;
        play(kFirstTick + to - last, out);
    } else {
        gone_ = true;
    }
}

void ZAnimPlayer::play(float to, std::vector<uint32_t>& out) {
    // The halts come in the order of their ticks, whatever the order in the file.
    float halt = to;
    for (const Event& event : track_->events) {
        if (event.name != "anim_halt" || event.time < time_ || event.time >= halt) continue;
        halt = event.time;
    }
    const bool halts = halt < to && signals_ == 0;
    const float until = halts ? halt + 1 : to;
    if (halt < to && !halts) --signals_;
    if (!silent_) send_between(*track_, time_, until, out);
    time_ = until;
    if (halts) running_ = false;
}

void ZAnimPlayer::can_send(std::set<uint32_t>& out) const {
    std::vector<uint32_t> sent;
    if (track_) send_between(*track_, kFirstTick, 1e9f, sent);
    out.insert(sent.begin(), sent.end());
}

float ZAnimPlayer::time() const {
    return track_ ? std::min(time_, track_->length) : 0;
}

Matrix ZAnimPlayer::place() const {
    Matrix out = place_;
    if (!track_) return out;
    const Vec3 offset = rotate(part_pose(*model_, animation_, time(), false).offset, place_);
    out.m[12] += offset.x;
    out.m[13] += offset.y;
    out.m[14] += offset.z;
    return out;
}

}  // namespace sz
