#include "game/zvoiceover.h"

#include <cctype>
#include <cstring>

namespace sz {
namespace {

constexpr float kTicksPerSecond = 120;
constexpr size_t kName = 12;  // byte of the values where the name of the sound begins

}  // namespace

ZVoiceOvers::ZVoiceOvers(const std::vector<Instance>& placed, const std::function<float(const std::string&)>& seconds) {
    for (const Instance& instance : placed) {
        if (instance.script != "zvoiceover") continue;
        Line line;
        line.starts = word(instance, 0);
        // Word 1 only tells wDSound to turn the music down, by "VO Volume Decrement" of audio.dat, which is 0.
        line.priority = word(instance, 2);
        line.repeats = word(instance, 11) != 0;
        line.next = word(instance, 12);
        const uint32_t pause = word(instance, 13);
        float pause_seconds = 0;
        std::memcpy(&pause_seconds, &pause, 4);
        line.pause = pause_seconds * kTicksPerSecond;
        for (size_t at = kName;
             at < instance.properties.size() && std::isprint(static_cast<unsigned char>(instance.properties[at])); ++at)
            line.name += static_cast<char>(instance.properties[at]);
        line.name = lower(line.name);
        line.length = seconds ? seconds(line.name) * kTicksPerSecond : 0;
        lines_.push_back(line);
    }
}

void ZVoiceOvers::receive(uint32_t number) {
    if (number == 0) return;
    if (number == kSilence) {
        // Every line that plays stops and forgets its next one; pauses already running go on.
        for (Line& line : lines_)
            if (line.playing) line.left = 0, line.next = 0;
        if (speaking_ >= 0) {
            speaking_ = -1;
            voice_.line.clear();
            ++voice_.starts;
        }
        return;
    }
    for (size_t i = 0; i < lines_.size(); ++i) {
        Line& line = lines_[i];
        // A line that plays, has gone, or waits to hand over once and for all does not listen.
        if (line.starts != number || line.playing || line.gone || (line.waiting && !line.repeats)) continue;
        if (speaking_ >= 0) {
            Line& now = lines_[static_cast<size_t>(speaking_)];
            if (now.priority < line.priority) continue;
            now.left = 0;  // cut off, it still ends as any other and hands over
        }
        speaking_ = static_cast<int>(i);
        line.playing = true;
        line.left = line.length;
        voice_.line = line.name;
        ++voice_.starts;
    }
}

void ZVoiceOvers::step(float ticks, std::vector<uint32_t>& sent) {
    for (size_t i = 0; i < lines_.size(); ++i) {
        Line& line = lines_[i];
        if (line.waiting) {
            line.wait -= ticks;
            if (line.wait < 0) {
                line.waiting = false;
                sent.push_back(line.next);
                if (!line.repeats && !line.playing) line.gone = true;
            }
        }
        if (!line.playing) continue;
        line.left -= ticks;
        // As the original: a line is over in the step its last samples go out, the next one comes a step later.
        if (line.left > ticks) continue;
        line.playing = false;
        if (speaking_ == static_cast<int>(i)) {
            speaking_ = -1;
            voice_.line.clear();  // the sound ends by itself: no new start
        }
        if (static_cast<int32_t>(line.next) > 0) {
            line.waiting = true;
            line.wait = line.pause;
        } else if (!line.repeats) {
            line.gone = true;
        }
    }
}

void ZVoiceOvers::again() {
    if (speaking_ >= 0) lines_[static_cast<size_t>(speaking_)].left = lines_[static_cast<size_t>(speaking_)].length;
}

void ZVoiceOvers::numbers(std::vector<uint32_t>& starts, std::vector<uint32_t>& sends) const {
    for (const Line& line : lines_) {
        starts.push_back(line.starts);
        if (static_cast<int32_t>(line.next) > 0) sends.push_back(line.next);
    }
}

}  // namespace sz
