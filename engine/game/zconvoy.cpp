#include "game/zconvoy.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "game/messages.h"

namespace sz {
namespace {

constexpr float kTicks = 4;  // a step
// A boat that slows loses a quarter of its speed a step and stands below half; starting again it gains a quarter.
constexpr float kSlows = 0.75f, kStands = 0.5f, kGathers = 1.25f;

std::string text_at(const Instance& instance, size_t index) {
    std::string out;
    for (size_t i = index * 4; i < instance.properties.size() && instance.properties[i] && out.size() < 32; ++i)
        out += static_cast<char>(instance.properties[i]);
    return out;
}

}  // namespace

Boat::Boat(const Instance& instance, size_t object, const ZPath& first, std::vector<Ball> of_model)
    : moving(object),
      model(instance.name),
      engine(text_at(instance, 14)),
      go(word(instance, 1)),
      sinks(word(instance, 2)),
      type(static_cast<int>(word(instance, 5))),
      balls(std::move(of_model)),
      path(first) {
    if (instance.properties.size() >= 4) std::memcpy(&health, instance.properties.data(), 4);
    const Matrix& m = instance.matrix;
    position = path ? path.at(0) : Vec3{m.m[12], m.m[13], m.m[14]};
    yaw = std::atan2(m.m[1], m.m[0]) * 57.29578f;
}

std::vector<Ball> Boat::placed(const Vec3& at) const {
    const float turn = yaw / 57.29578f, c = std::cos(turn), s = std::sin(turn);
    std::vector<Ball> out;
    out.reserve(balls.size());
    for (const Ball& ball : balls)
        out.push_back({{at.x + c * ball.at.x - s * ball.at.y, at.y + s * ball.at.x + c * ball.at.y, at.z + ball.at.z},
                       ball.radius});
    return out;
}

void Convoy::receive(uint32_t number) {
    for (Boat& boat : boats)
        if (boat.go == number && !boat.sunk) ++boat.skips;
}

bool Convoy::in_the_way(const Boat& boat, const Vec3& to, const Vec3& player, float radius, float height) const {
    const std::vector<Ball> now = boat.placed(boat.position), then = boat.placed(to);
    for (size_t i = 0; i < then.size(); ++i) {
        const float apart = std::hypot(then[i].at.x - player.x, then[i].at.y - player.y);
        if (apart < then[i].radius + radius && apart < std::hypot(now[i].at.x - player.x, now[i].at.y - player.y) &&
            std::fabs(then[i].at.z - (player.z + height / 2)) < then[i].radius + height / 2)
            return true;
    }
    return false;
}

void Convoy::step(const Vec3* player, float radius, float height, const std::map<std::string, ZPath>& paths,
                  std::vector<uint32_t>& out) {
    if (blocker_ >= 0 && --wait_ <= 0) {
        const Vec3& at = boats[static_cast<size_t>(blocker_)].position;
        if (!player || std::hypot(at.x - player->x, at.y - player->y) >= Boat::kBack) blocker_ = -1;
    }
    for (size_t i = 0; i < boats.size(); ++i) {
        Boat& boat = boats[i];
        if (boat.sunk || !boat.path) continue;
        if (boat.halted) {
            if (!boat.skips) continue;
            --boat.skips;
            boat.halted = false;
        }
        if (blocker_ >= 0) {
            boat.share *= kSlows;
            if (boat.share < kStands) boat.share = 0;
        } else {
            boat.share = boat.share > 0 ? std::min(boat.share * kGathers, 1.0f) : kStands;
        }
        if (boat.share <= 0) continue;
        const float from = boat.walked, ahead = from + kTicks * boat.share;
        const bool arrived = ahead >= boat.path.length();
        const Vec3 to = boat.path.at(ahead);
        if (player && blocker_ < 0 && in_the_way(boat, to, *player, radius, height)) {
            blocker_ = static_cast<int>(i);
            wait_ = Boat::kWaitSteps;
            continue;
        }
        const float x = to.x - boat.position.x, y = to.y - boat.position.y;
        if (std::hypot(x, y) > 0.05f && std::hypot(x, y) < 50) boat.yaw = std::atan2(y, x) * 57.29578f;
        boat.position = to;
        boat.walked = ahead;
        ++boat.driven;
        std::vector<std::string> events;
        boat.path.events(from, arrived ? 1e9f : ahead, events);
        for (const std::string& event : events) {
            if (const uint32_t number = event_number(event)) out.push_back(number);
            if (event == "path_halt") {
                if (boat.skips)
                    --boat.skips;
                else
                    boat.halted = true;
            }
            if (event.rfind("path_next_", 0) == 0) boat.next = lower(event.substr(10));
        }
        if (!arrived) continue;
        const auto found = paths.find(boat.next);
        boat.next.clear();
        if (found == paths.end()) {
            boat.path = ZPath();
            continue;
        }
        boat.path = found->second;
        boat.walked = 0;
    }
}

void Convoy::sink(size_t boat) {
    boats[boat].sunk = true;
    if (blocker_ == static_cast<int>(boat)) blocker_ = -1;
}

}  // namespace sz
