#include "game/zdestructible.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "game/zbuilding.h"

namespace sz {
namespace {

constexpr size_t kName = 236;                                  // where the object's values name its entry
constexpr size_t kRadius = 30, kDamage = 31, kWreckName = 51;  // words of its values
constexpr float kStepTicks = 4;

const Dat::mapped_type* entry(const Instance& instance, const Dat& dat) {
    std::string name;
    for (size_t i = kName; i < instance.properties.size() && instance.properties[i]; ++i)
        name += static_cast<char>(instance.properties[i]);
    const auto section = dat.find(name);
    return section == dat.end() ? nullptr : &section->second;
}

// The tick of the event in the animation "death" of a model or one of its parts, below 0: it has none.
float event_time(const Model& model, const char* name) {
    const auto death = model.tracks.find("death");
    if (death != model.tracks.end())
        for (const Event& event : death->second.events)
            if (event.name == name) return event.time;
    for (const Model& child : model.children) {
        const float time = event_time(child, name);
        if (time >= 0) return time;
    }
    return -1;
}

float real(const Instance& instance, size_t index) {
    const uint32_t bits = word(instance, index);
    float value = 0;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

}  // namespace

HealthMeter health_meter(const Instance& instance, const Dat& dat) {
    HealthMeter meter;
    const auto* section = entry(instance, dat);
    if (!section) return meter;
    const auto value = [&](const char* key) {
        const auto found = section->find(key);
        return found == section->end() ? std::string() : found->second;
    };
    meter.on = static_cast<uint32_t>(std::atoi(value("Health Meter Start Trigger").c_str()));
    meter.off = static_cast<uint32_t>(std::atoi(value("Health Meter End Trigger").c_str()));
    meter.texture = value("Mini Boss Health Texture");
    return meter;
}

uint32_t ambient(const Instance& instance, const Dat& dat) {
    const auto* section = entry(instance, dat);
    const auto value = [&](const char* key) {
        float share = 0.2f;
        if (section) {
            const auto found = section->find(key);
            if (found != section->end()) share = static_cast<float>(std::atof(found->second.c_str()));
        }
        return static_cast<uint32_t>(std::lround(std::min(std::max(share, 0.0f), 1.0f) * 255));
    };
    // The script answers its keys Red, Blue, Green in the order of the message's three floats (red, green, blue), so
    // the entry's "Blue" value lights the green channel and its "Green" the blue one.
    return value("Red Ambient Value") << 16 | value("Blue Ambient Value") << 8 | value("Green Ambient Value");
}

bool takes_splash(const Instance& instance, const Dat& dat) {
    const auto* section = entry(instance, dat);
    if (!section) return true;
    const auto found = section->find("Accept Splatter Damage");
    return found == section->end() || std::atoi(found->second.c_str()) != 0;
}

WreckBlast wreck_blast(const Instance& instance, const std::function<const Model*(const std::string&)>& model) {
    WreckBlast blast;
    std::string wreck = ZBuilding::text(instance, kWreckName);
    if (wreck.empty()) {
        wreck = instance.name;
        const size_t live = wreck.find("live");
        if (live == std::string::npos) return blast;
        wreck.replace(live, 4, "dead");
    }
    const Model* dead = model ? model(wreck) : nullptr;
    const float time = dead ? event_time(*dead, "radius_damage") : -1;
    if (time < 0) return blast;
    blast.radius = real(instance, kRadius);
    blast.damage = real(instance, kDamage);
    blast.step = static_cast<int>(time / kStepTicks) + 1;
    return blast;
}

}  // namespace sz
