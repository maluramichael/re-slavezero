// What one level sounds like: its music (zjukebox), ambience (zambientaudio), placed sounds (z3daudio), rooms
// (zreverb), the noises of the fight and the speech that game/zvoiceover.h says. Fed once a step; stands for those
// scripts.
#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "assets/level.h"
#include "audio/audio.h"
#include "audio/noise.h"
#include "game/zvoiceover.h"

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
    // Tells whether a camera scene runs (Audio::scene).
    void duck(bool scene) {
        if (scene == ducked_) return;
        ducked_ = scene;
        audio_.scene(scene);
        levels();
    }
    // The level's first music without waiting for its number: behind the menu.
    void play_first();
    // Numbers that came while nothing was heard (a loaded game): only the music and the room follow them.
    void catch_up(const std::vector<uint32_t>& numbers);
    // The line of speech of now; one that has not started here yet is played from its start.
    void speak(const Voice& voice);
    // One step of a thirtieth of a second: `ear` and `right` are the camera's, `numbers` the level's new ones.
    void step(const Vec3& ear, const Vec3& right, const std::vector<uint32_t>& numbers,
              const std::vector<Noise>& noises);

    // The names of what is playing now; more than one music piece has a space between them.
    std::string music() const;
    const std::string& speech() const { return speech_name_; }

private:
    struct Track {
        uint32_t starts = 0, stops = 0;
        std::string name;
        bool playing = false, gone = false;  // gone: stopped, it never starts again
        int voice = 0;
    };
    // A sound at a place: ambience (fades between near and far) or z3daudio (as audio.dat has it).
    struct Spot {
        uint32_t starts = 0, stops = 0;
        std::string name;
        Vec3 at;
        float full = 0, reach = 0;  // of ambience; reach 0: z3daudio
        float arc = 0;              // of ambience: heard only this many degrees around `front`, 0: all round
        Vec3 front;
        bool on = false;
        int voice = 0;
    };

    // A Noise that lasts: its voice, 0 while out of earshot, and whether that is still its intro.
    struct Lasting {
        int voice = 0;
        bool intro = false;
    };

    void number(uint32_t number);
    void jukebox(uint32_t number);
    void enter(uint32_t number);
    float placed_gain(const SoundSetting& setting, const Vec3& at, float& pan) const;
    // 0: nothing plays, for want of the sound or, if it is not a loop, because it is out of earshot.
    int start(const std::string& name, const Vec3& at, bool own, bool loop, int rate = 0);
    void lasting(const Noise& noise, std::map<int, Lasting>& kept);

    Audio& audio_;
    std::vector<Track> tracks_;
    std::vector<Spot> spots_;
    std::multimap<uint32_t, std::string> rooms_;  // zreverb by its number
    std::map<int, Lasting> loops_;                // by Noise::loop
    std::map<int, int> channels_;                 // Noise::channel to voice
    std::string speech_name_;
    int speech_voice_ = 0;
    uint32_t spoken_ = 0;  // Voice::starts heard last
    bool ducked_ = false;
    Vec3 ear_, right_;
};

}  // namespace sz
