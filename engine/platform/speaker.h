// What the mixer makes, to the sound card (waveOut, as Windows XP has it) from a thread of its own.
#pragma once
#include <memory>

#include "audio/mixer.h"

namespace sz {

class Speaker {
public:
    // In background mode, or without a sound card, nothing is heard, but the mixer is emptied at the card's speed all
    // the same: sounds end and the log can tell what would have been heard. `mixer` has to outlive it.
    explicit Speaker(Mixer& mixer);
    ~Speaker();
    Speaker(const Speaker&) = delete;
    Speaker& operator=(const Speaker&) = delete;

    bool sounds() const;

private:
    struct Device;
    std::unique_ptr<Device> device_;
};

}  // namespace sz
