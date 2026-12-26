#include "game/zraider.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <vector>

namespace sz {
namespace {

constexpr float kTicksPerStep = 4, kTicksPerSecond = 120;

}  // namespace

// zRaider.dll (0x100012b0): word 0 the sort, 1 the number that wakes it, 2 the one it sends at its death, 3 nothing: it
// comes in along its path first, 13 how far it fires, 20 what it gives up.
ZRaider::ZRaider(const Instance& instance, const Dat& dat, const Model* model) : model_(model) {
    section = word(instance, 0) == 0 ? "zRaider (Police)" : "zRaider (Military)";
    const auto read = [&](const char* key) {
        const auto found = dat.find(section);
        if (found != dat.end()) {
            const auto value = found->second.find(key);
            if (value != found->second.end()) return static_cast<float>(std::atof(value->second.c_str()));
        }
        throw std::runtime_error("SlaveZero.dat misses [" + section + "] " + key);
    };
    health = read("Health");
    damage = read("Shot Damage");
    splash = read("Shot Splatter Damage");
    splash_radius = read("Shot Splatter Radius");
    start_speed = read("Shot Start Speed");
    max_speed = read("Shot Max Speed");
    climb_ticks = read("Shot Acceleration") * kTicksPerSecond;
    aside = read("Horizontal Shot Inaccuracy");
    high = read("Vertical Shot Inaccuracy");
    delay_ = read("Shot Delay Max") * kTicksPerSecond;
    gain_ = kTicksPerStep / std::max(read("Acceleration") * kTicksPerSecond, kTicksPerStep);
    wakes = word(instance, 1);
    dies = word(instance, 2);
    enters = word(instance, 3) == 0;
    const uint32_t bits = word(instance, 13);
    std::memcpy(&range_, &bits, 4);
    item = word(instance, 20);
    wait_ = delay_;
}

ZRaider::Deed ZRaider::step(const Sight& sight) {
    Deed deed;
    time_ += kTicksPerStep;
    wait_ -= kTicksPerStep;
    if (fires_) {
        float length = 0;
        if (model_) {
            const auto track = model_->tracks.find(animation());
            if (track != model_->tracks.end()) {
                length = track->second.length;
                std::vector<std::string> events;
                events_between(track->second, time_ - kTicksPerStep, time_, events);
                for (const std::string& event : events) deed.rockets += event == "fire";
            }
        }
        if (time_ < length) return deed;
        if (!model_) deed.rockets = 2;  // without the animation there is no event to wait for
        fires_ = false;
        time_ = 0;
        wait_ = delay_;
        return deed;
    }
    const bool shoots = wait_ <= 0 && sight.sees && sight.distance <= range_;
    const bool turns = sight.way != 0 && sight.way != way_;
    // It slows down before it stops to fire, turns round or stays where it is.
    pace_ = std::clamp(pace_ + (shoots || turns || sight.way == 0 ? -gain_ : gain_), 0.0f, 1.0f);
    if (pace_ <= 0) {
        if (shoots) {
            fires_ = true;
            time_ = 0;
            return deed;
        }
        if (turns) way_ = sight.way;
    }
    deed.advance = static_cast<float>(way_) * pace_ * kTicksPerStep;
    return deed;
}

}  // namespace sz
