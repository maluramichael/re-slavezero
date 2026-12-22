// The script zCounter: sends its number after it has heard another one often enough.
#pragma once
#include <cstdint>
#include <vector>

#include "assets/level.h"

namespace sz {

class ZCounter {
public:
    explicit ZCounter(const Instance& instance);
    uint32_t sends() const { return sends_; }
    // A number of the level; what it sends itself is added to `out`.
    void receive(uint32_t number, std::vector<uint32_t>& out);

private:
    uint32_t hears_, count_, sends_, left_;
    bool again_;
};

}  // namespace sz
