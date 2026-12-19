#include "game/ztrigger.h"

#include <algorithm>
#include <cmath>

namespace sz {
namespace {

// The player as a standing cylinder; the original tests the balls of its model.
constexpr float kPlayerRadius = 16, kPlayerHeight = 70;

}  // namespace

ZTrigger::ZTrigger(const Instance& instance, const Ball& ball)
    : ball_(ball),
      forever_(word(instance, 0) != 0),
      left_(word(instance, 1)),
      sends_(word(instance, 2)),
      on_(word(instance, 3)),
      off_(word(instance, 4)) {
    enabled_ = on_ == 0;
}

bool ZTrigger::holds(const Vec3& feet) const {
    const float z = std::max(feet.z, std::min(ball_.at.z, feet.z + kPlayerHeight));
    const float dx = feet.x - ball_.at.x, dy = feet.y - ball_.at.y, dz = z - ball_.at.z;
    const float reach = ball_.radius + kPlayerRadius;
    return dx * dx + dy * dy + dz * dz <= reach * reach;
}

bool ZTrigger::touch(const Vec3& feet) {
    const bool touching = holds(feet);
    const bool entered = touching && !inside_;
    inside_ = touching;
    if (!entered || !enabled_ || (!forever_ && left_ == 0)) return false;
    if (!forever_) --left_;
    return true;
}

void ZTrigger::receive(uint32_t number) {
    if (on_ != 0 && number == on_) enabled_ = true;
    if (off_ != 0 && number == off_) {
        enabled_ = false;
        if (on_ == 0) forever_ = false, left_ = 0;  // for good
    }
}

}  // namespace sz
