// What the mixer makes, to the sound card (waveOut, as Windows XP has it) from a thread of its own.
#pragma once
#include <memory>

#include "audio/mixer.h"

namespace sz {

class Speaker {
public:
    // In background mode, or without a sound card, it stays silent. `mixer` has to outlive it.
    explicit Speaker(Mixer& mixer);
    ~Speaker();
    Speaker(const Speaker&) = delete;
    Speaker& operator=(const Speaker&) = delete;

    bool sounds() const { return device_ != nullptr; }

private:
    struct Device;
    std::unique_ptr<Device> device_;
};

}  // namespace sz
