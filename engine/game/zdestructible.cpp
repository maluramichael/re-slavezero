#include "game/zdestructible.h"

#include <cstdlib>

namespace sz {
namespace {

constexpr size_t kName = 236;  // where the object's values name its entry

}  // namespace

HealthMeter health_meter(const Instance& instance, const Dat& dat) {
    std::string name;
    for (size_t i = kName; i < instance.properties.size() && instance.properties[i]; ++i)
        name += static_cast<char>(instance.properties[i]);
    HealthMeter meter;
    const auto section = dat.find(name);
    if (section == dat.end()) return meter;
    const auto value = [&](const char* key) {
        const auto found = section->second.find(key);
        return found == section->second.end() ? std::string() : found->second;
    };
    meter.on = static_cast<uint32_t>(std::atoi(value("Health Meter Start Trigger").c_str()));
    meter.off = static_cast<uint32_t>(std::atoi(value("Health Meter End Trigger").c_str()));
    meter.texture = value("Mini Boss Health Texture");
    return meter;
}

}  // namespace sz
