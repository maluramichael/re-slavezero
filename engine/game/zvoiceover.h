// The script zVoiceOver: the lines of a level. A number starts one, a more important line (smaller priority) is not
// cut off, and after its end a line sends its number, so the radio goes on (docs/exploration.md, "Ton"). One object
// for all lines of the level, as they share the one that speaks. Here and not with the sound: other scripts wait for
// the numbers lines send, and a saved game has to bring them back at the same step.
#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "assets/level.h"

namespace sz {

// What is being said.
struct Voice {
    std::string line;     // name of the sound, empty: nothing
    uint32_t starts = 0;  // goes up whenever a line starts or is cut off without a successor
};

class ZVoiceOvers {
public:
    // The number that cuts the radio off, as camera scenes do.
    static constexpr uint32_t kSilence = 17005;

    ZVoiceOvers() = default;
    // `seconds` gives the length of a line by name, 0: no such sound (it is over at once).
    ZVoiceOvers(const std::vector<Instance>& placed, const std::function<float(const std::string&)>& seconds);
    void receive(uint32_t number);
    // `ticks` later; the numbers that are due are added to `sent`.
    void step(float ticks, std::vector<uint32_t>& sent);
    const Voice& voice() const { return voice_; }
    // A loaded game: the line of now is heard from its start, as in the original, so it lasts that long again.
    void again();
    // The start number of every line, and the number it sends afterwards.
    void numbers(std::vector<uint32_t>& starts, std::vector<uint32_t>& sends) const;

private:
    struct Line {
        uint32_t starts = 0, priority = 0, next = 0;
        bool repeats = false;
        float pause = 0, length = 0;  // ticks: before `next`, and of the sound
        float left = 0, wait = 0;     // ticks of the sound and of the pause still to come
        bool playing = false, waiting = false, gone = false;
        std::string name;
    };

    std::vector<Line> lines_;
    int speaking_ = -1;  // the line that is heard
    Voice voice_;
};

}  // namespace sz
