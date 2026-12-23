#include "game/zdoor.h"

#include <algorithm>
#include <cstring>
#include <string>

#include "game/messages.h"

namespace sz {

ZDoor::ZDoor(const Instance& instance, const Model* model)
    : model_(model), place_(instance.matrix), number_(word(instance, 1)) {
    time_ = length();  // shut: at the end of closing
    touch_ = word(instance, 0) != 0;
    stays_ = word(instance, 2) != 0;
    float seconds = 0;
    const uint32_t raw = word(instance, 3);
    std::memcpy(&seconds, &raw, sizeof(seconds));
    delay_ = seconds > 0 && seconds < 1000 ? seconds * 120 : 0;  // zDoor.dll 0x100012b0
}

// zDoor.dll 0x100016d0: the damage of a hit, message 0x3f4.
void ZDoor::shot() {
    if (!touch_) return;
    left_ = delay_;
    if (open_ || time_ < length()) return;
    open_ = true;
    time_ = 0;
}

const Track* ZDoor::track(const char* animation) const {
    const Model* part = model_ ? animated_part(*model_) : nullptr;
    if (!part) return nullptr;
    const auto found = part->tracks.find(animation);
    return found == part->tracks.end() ? nullptr : &found->second;
}

float ZDoor::length() const {
    const Track* playing = track(animation());
    return playing ? playing->length : 0;
}

void ZDoor::receive(uint32_t number) {
    if (ends_scripts(number)) silent_ = true;
    if (number == 0 || number != number_) return;
    if (stuck_) {
        stuck_ = false;
        return;
    }
    // While it opens it does not listen; while it closes it turns round where it is.
    if (open_ && time_ < length()) return;
    // One without a closing animation stays open: s_miltekdoorgen02 of m03_b hears the death of the Nemesis twice.
    if (open_ && !track("door_close")) return;
    const float done = length() > 0 ? time_ / length() : 1;
    open_ = !open_;
    time_ = open_ ? (1 - done) * length() : 0;
}

void ZDoor::step(float ticks, std::vector<uint32_t>& out) {
    if (!moving()) {
        if (!touch_ || stays_ || !open_ || stuck_) return;
        left_ -= ticks;
        if (left_ > 0) return;
        open_ = false;
        time_ = 0;
    }
    const Track& playing = *track(animation());
    const float end = length(), from = kFirstTick + time_;
    float to = time_ + ticks < end ? from + ticks : 1e9f;
    for (const Event& event : playing.events)
        if (open_ && event.name == "door_halt" && event.time >= from && event.time < to) {
            to = event.time + 1;  // the event itself is over: it does not jam there twice
            stuck_ = true;
        }
    if (!silent_) send_between(playing, from, to, out);
    time_ = std::min(stuck_ ? to - kFirstTick : time_ + ticks, end);
}

void ZDoor::can_send(std::set<uint32_t>& out) const {
    if (number_ == 0 && !touch_) return;
    for (const char* animation : {"door_open", "door_close"}) {
        std::vector<uint32_t> sent;
        if (const Track* played = track(animation)) send_between(*played, kFirstTick, 1e9f, sent);
        out.insert(sent.begin(), sent.end());
    }
}

// The animation of the model's own part, which Scene::pose() leaves to the caller.
Matrix ZDoor::place() const {
    Matrix out = place_;
    if (!model_) return out;
    const Vec3 offset = rotate(part_pose(*model_, animation(), time_, false).offset, place_);
    out.m[12] += offset.x;
    out.m[13] += offset.y;
    out.m[14] += offset.z;
    return out;
}

}  // namespace sz
