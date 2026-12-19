#include "game/zcounter.h"

#include "game/messages.h"

namespace sz {

ZCounter::ZCounter(const Instance& instance)
    : hears_(word(instance, 0)),
      count_(word(instance, 1)),
      sends_(word(instance, 2)),
      left_(count_),
      again_(word(instance, 3) != 0) {}

void ZCounter::receive(uint32_t number, std::vector<uint32_t>& out) {
    if (ends_scripts(number)) left_ = 0;
    if (left_ == 0 || number != hears_) return;
    --left_;
    if (left_ > 0) return;
    out.push_back(sends_);
    if (again_) left_ = count_;
}

}  // namespace sz
