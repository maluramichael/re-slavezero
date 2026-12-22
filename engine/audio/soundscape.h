// What one level sounds like: its music (zjukebox), speech (zvoiceover), ambience (zambientaudio), placed sounds
// (z3daudio) and the noises of the fight. Fed once a step; stands for those scripts.
#pragma once
#include <algorithm>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "assets/level.h"
#include "audio/audio.h"
#include "audio/noise.h"

namespace sz {

class Soundscape {
public:
    // `placed` is every object of the level, `find` gives one by name. `audio` has to outlive this.
    Soundscape(Audio& audio, const std::vector<Instance>& placed,
               const std::function<const Instance*(const std::string&)>& find);
    ~Soundscape();  // stops what it started
    Soundscape(const Soundscape&) = delete;
    Soundscape& operator=(const Soundscape&) = delete;

    // The music at the volume the options have now.
    void levels();
    // While a camera scene runs the music is turned down to half, as zFMA does.
    void duck(bool scene) {
        if (scene == ducked_) return;
        ducked_ = scene;
        levels();
    }
    // Of the music: the option's, turned down during a scene.
    float music_volume() const { return ducked_ ? std::min(audio_.music(), 0.5f) : audio_.music(); }
    // The level's first music without waiting for its number: behind the menu.
    void play_first();
    // Numbers that came while nothing was heard (a loaded game): only the music follows them.
    void catch_up(const std::vector<uint32_t>& numbers);
    // One step of a thirtieth of a second: `ear` and `right` are the camera's, `numbers` the level's new ones.
    void step(const Vec3& ear, const Vec3& right, const std::vector<uint32_t>& numbers,
              const std::vector<Noise>& noises);

    // The names of what is playing now.
    const std::string& music() const { return music_name_; }
    const std::string& speech() const { return speech_name_; }

private:
    struct Track {
        uint32_t starts = 0, stops = 0;
        std::string name;
    };
    struct Line {
        uint32_t starts = 0, priority = 0, next = 0;
        float millibels = 0, delay = 0;  // seconds before `next`
        std::string name;
    };
    // A sound at a place: ambience (fades between near and far) or z3daudio (as audio.dat has it).
    struct Spot {
        uint32_t starts = 0, stops = 0;
        std::string name;
        Vec3 at;
        float full = 0, reach = 0;  // of ambience; reach 0: z3daudio
        bool on = false;
        int voice = 0;
    };

    void number(uint32_t number);
    void jukebox(uint32_t number);
    float placed_gain(const SoundSetting& setting, const Vec3& at, float& pan) const;
    int start(const std::string& name, const Vec3& at, bool own, bool loop);

    Audio& audio_;
    std::vector<Track> tracks_;
    std::vector<Line> lines_;
    std::vector<Spot> spots_;
    std::map<int, int> loops_;  // Noise::loop to voice
    std::string music_name_, speech_name_;
    int music_voice_ = 0, speech_voice_ = 0;
    uint32_t music_stops_ = 0, priority_ = 0, next_ = 0;
    int speaking_ = 0, waiting_ = 0;  // steps
    bool ducked_ = false;
    Vec3 ear_, right_;
};

}  // namespace sz
