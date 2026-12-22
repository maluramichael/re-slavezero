// Sound on SDL2 (anvil::sdl): its thread pulls from the mixer, by the clock in background mode or without a device.
#include "platform/speaker.h"
#include "re/sdl/audio_output.h"

namespace sz {

struct Speaker::Device {
    explicit Device(Mixer& mixer)
        : out(
              Mixer::kRate, [&mixer](int16_t* samples, size_t frames) { mixer.mix(samples, frames); },
              "SLAVEZERO_BACKGROUND") {}
    re::sdl::AudioOutput out;
};

Speaker::Speaker(Mixer& mixer) : device_(std::make_unique<Device>(mixer)) {}
Speaker::~Speaker() = default;

bool Speaker::sounds() const {
    return device_->out.has_output();
}

}  // namespace sz
