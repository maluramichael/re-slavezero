// Sound: the decoder and the mixer on made-up data, and with the game every sound and what a level plays.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "assets/language.h"
#include "assets/sound.h"
#include "assets/zip.h"
#include "audio/audio.h"
#include "audio/soundscape.h"
#include "game/battle.h"
#include "game/settings.h"
#include "re/test.h"
#include "scene/scene.h"

using re::test::check;

namespace {

// A .wv2 of these data bytes.
std::vector<uint8_t> wv2(int channels, const std::vector<uint8_t>& data) {
    std::vector<uint8_t> out = {'W', 'A', 'V', '2'};
    const auto put = [&](uint32_t value, int bytes) {
        for (int i = 0; i < bytes; ++i) out.push_back(static_cast<uint8_t>(value >> (8 * i)));
    };
    const auto size = static_cast<uint32_t>(data.size());
    put(0xC0000001u, 4);
    put(size * 4, 4);
    put(static_cast<uint32_t>(channels), 2);
    put(16, 2);
    put(22050, 4);
    put(size * 4, 4);
    put(size, 4);
    out.insert(out.end(), data.begin(), data.end());
    return out;
}

std::shared_ptr<const sz::Sound> tone(std::vector<int16_t> samples) {
    auto sound = std::make_shared<sz::Sound>();
    sound->samples = std::move(samples);
    return sound;
}

// Millibels, as DirectSound counts volume and balance.
int millibels(float gain) {
    return gain > 0 ? static_cast<int>(std::lround(2000 * std::log10(gain))) : -10000;
}

}  // namespace

// The original's mix (docs/exploration.md, "Ton").
RE_TEST(audio_mix) {
    const auto is = [](int got, int wanted, const std::string& what) {
        check(std::abs(got - wanted) <= 2, what + ": " + std::to_string(got) + " instead of " + std::to_string(wanted));
    };
    check(sz::distance_gain(300, 300, 1500) == 1, "all of it up to MinDis");
    is(millibels(sz::distance_gain(600, 300, 1500)), -1000, "10 dB less at twice the distance");
    check(sz::distance_gain(1500, 300, 1500) == 0, "nothing at MaxDis");
    is(millibels(sz::slider_gain(0.5f)), -1000, "a slider at half");
    check(sz::slider_gain(1) == 1 && sz::slider_gain(0) == 0, "the ends of a slider");
    const sz::Vec3 right{1, 0, 0};
    const auto balance = [&](float x, float y, float z) {
        const float pan = sz::side_pan({x, y, z}, right, 25);
        return pan < 0 ? millibels(1 + pan) : -millibels(1 - pan);
    };
    is(balance(0, 100, 0), 0, "ahead");
    is(balance(0, -100, 50), 0, "behind");
    is(balance(100, 173.2f, 0), 585, "30 degrees to the right");
    is(balance(-100, -173.2f, 900), -585, "the same behind on the left, the height does not count");
    is(balance(100, 0, 0), 1846, "Pan Skew 25: no more than at 65 degrees");
    sz::Mixer mixer;
    std::vector<std::string> lines;
    mixer.watch([&](const std::string& line) { lines.push_back(line); });
    mixer.play(tone({1}), 2 * sz::slider_gain(0.5f));
    check(lines.size() == 1 && lines[0].find("vol=-398") != std::string::npos,
          "louder than the file only until the slider is in: " + lines[0]);
}

// What the original made audible: tools/oracle.py sound_mix logs every sound with its volume and balance, and the
// camera of each frame. The engine gets the same camera and the same place and has to arrive at the same numbers:
// within 25 millibels of volume and 60 of balance in 99 of 100 lines (scripts run before or after the camera has moved
// in a frame, so the frame before and after count too). The misses left are the first play of the generator's hum,
// which the original starts before it has told the sound where it is.
RE_TEST_CASE_(audio_mix_like_original, true, SLAVEZERO_ORACLE "/sound_mix-1") {
    constexpr int kVolume = 25, kPan = 60;
    const std::string run = std::string(SLAVEZERO_ORACLE) + "/sound_mix-1";
    struct View {
        sz::Vec3 at, right;
    };
    std::map<int, View> cameras;
    std::ifstream game(run + "/game.log");
    for (std::string line; std::getline(game, line);) {
        const size_t at = line.find("camera ear-");
        if (at == std::string::npos) continue;
        std::istringstream words(line.substr(at + 11));
        int frame = 0;
        View view;
        std::string matrix;
        float c[16] = {};
        words >> frame >> view.at.x >> view.at.y >> view.at.z >> matrix;
        for (float& value : c) words >> value;
        view.right = {c[0], c[8], c[4]};  // columns right, up, forward with y up, the level has z up
        if (words && (view.at.x != 0 || view.at.y != 0)) cameras[frame] = view;
    }
    // The last line of a voice in a frame is what was heard of it there.
    struct Heard {
        std::string name;
        int volume = 0, pan = 0;
        sz::Vec3 at;
    };
    std::map<std::pair<int, std::string>, Heard> heard;
    std::ifstream sounds(run + "/sounds.log");
    for (std::string line; std::getline(sounds, line);) {
        std::istringstream words(line);
        int frame = 0;
        std::string kind, voice, word;
        Heard one;
        words >> frame >> kind >> voice >> one.name;
        bool placed = false;
        while (words >> word) {
            if (word.rfind("vol=", 0) == 0) one.volume = std::stoi(word.substr(4));
            if (word.rfind("pan=", 0) == 0) one.pan = std::stoi(word.substr(4));
            placed |= std::sscanf(word.c_str(), "at=%f,%f,%f", &one.at.x, &one.at.y, &one.at.z) == 3;
        }
        if (placed && std::isfinite(one.at.x + one.at.y + one.at.z)) heard[{frame, voice}] = one;
    }
    check(!cameras.empty() && !heard.empty(), "the run of tools/oracle.py sound_mix");

    sz::Audio audio(game_dir);
    sz::Settings options;  // as the scenario has them
    options.music = false;
    options.sfx_volume = 0.5f;
    audio.apply(options);
    audio.unplug();
    sz::Scene scene(game_dir, "m01_a", "", sz::battle_moves);
    const auto find = [&](const std::string& name) { return scene.find(name); };
    std::vector<sz::Instance> ambient;
    for (const sz::Instance& instance : scene.placed())
        if (instance.script == "zambientaudio") ambient.push_back(instance);
    std::vector<std::string> lines;
    audio.mixer().watch([&](const std::string& line) {
        if (line.rfind("play", 0) == 0) lines.push_back(line);
    });
    size_t all = 0, same = 0, ambience = 0, to_a_side = 0;
    std::string first_miss;
    for (const auto& entry : heard) {
        const int frame = entry.first.first;
        const Heard& original = entry.second;
        const std::string name = sz::lower(original.name);
        const bool around = name.find("_traffic_") != std::string::npos || name.find("_ambient_") != std::string::npos;
        bool matches = false, seen = false;
        for (int off = -1; off <= 1 && !matches; ++off) {
            const auto view = cameras.find(frame + off);
            if (view == cameras.end()) continue;
            seen = true;
            lines.clear();
            {
                sz::Soundscape level(audio, around ? ambient : std::vector<sz::Instance>{}, find);
                std::vector<sz::Noise> noises;
                if (!around) noises.push_back({original.name, original.at, false, 1});
                level.step(view->second.at, view->second.right, {}, noises);
            }
            matches = lines.empty() && original.volume <= -10000;
            for (const std::string& line : lines) {
                int volume = 0, pan = 0;
                const size_t at = line.find(" vol=");
                if (at == std::string::npos || sz::lower(line).find(name) == std::string::npos ||
                    std::sscanf(line.c_str() + at, " vol=%d pan=%d", &volume, &pan) != 2)
                    continue;
                matches |= std::abs(volume - original.volume) <= kVolume &&
                           (original.volume <= -10000 || std::abs(pan - original.pan) <= kPan);
            }
        }
        if (!seen) continue;
        ++all;
        same += matches;
        ambience += around && matches;
        to_a_side += std::abs(original.pan) > 500 && matches;
        if (!matches && first_miss.empty())
            first_miss = std::to_string(frame) + " " + name + " vol=" + std::to_string(original.volume) +
                         " pan=" + std::to_string(original.pan) + (lines.empty() ? ", silent" : ", " + lines[0]);
    }
    std::printf("  mix against the original: %zu of %zu sounds, %zu of them ambience; first miss: %s\n", same, all,
                ambience, first_miss.c_str());
    check(all > 2000 && same * 100 >= all * 99,
          std::to_string(same) + " of " + std::to_string(all) + ", first: " + first_miss);
    check(ambience > 0 && to_a_side > 100, "ambience and sounds from the side are part of it");
}

// Ambience plays only without music (wDSound.dll 0x10004bd0).
RE_TEST_DATA(audio_ambience_only_without_music) {
    sz::Audio audio(game_dir);
    sz::Scene scene(game_dir, "m01_a", "", sz::battle_moves);
    const auto find = [&](const std::string& name) { return scene.find(name); };
    std::vector<sz::Instance> ambient;
    for (const sz::Instance& instance : scene.placed())
        if (instance.script == "zambientaudio") ambient.push_back(instance);
    check(!ambient.empty(), "m01_a has ambience");
    if (ambient.empty()) return;
    const sz::Vec3 ear{ambient[0].matrix.m[12], ambient[0].matrix.m[13], ambient[0].matrix.m[14]};
    for (const bool music : {true, false}) {
        sz::Settings options;
        options.music = music;
        audio.apply(options);
        audio.unplug();
        sz::Soundscape level(audio, ambient, find);
        level.step(ear, {1, 0, 0}, {}, {});
        check((audio.mixer().voices() == 0) == music, std::string(music ? "with" : "without") + " music: " +
                                                          std::to_string(audio.mixer().voices()) + " voices");
    }
}

RE_TEST(audio_adpcm) {
    // Code 7 then code 0 from rest: up by 11, then by 2. The high half of a byte comes first.
    const sz::Sound mono = sz::read_sound(wv2(1, {0x70}));
    check(mono.channels == 1 && mono.rate == 22050, "format");
    check(mono.samples == std::vector<int16_t>({11, 13}), "mono samples");
    // Stereo: the first half of a chunk is left, the second right.
    const sz::Sound both = sz::read_sound(wv2(2, {0x70, 0xF0}));
    check(both.samples == std::vector<int16_t>({11, -11, 13, -9}), "stereo samples");
    bool thrown = false;
    try {
        sz::read_sound({'W', 'A', 'V', '2', 0, 0});
    } catch (const std::runtime_error&) {
        thrown = true;
    }
    check(thrown, "a cut header is refused");
}

// A line of speech is as long as its samples, read from the header alone (level loading asks for every line). A chunk
// of 500 bytes holds the left half and then the right one: of an odd number of bytes in stereo the last one is left
// over.
RE_TEST(audio_length_from_the_header) {
    const std::vector<uint8_t> long_one(1001);  // two whole chunks and one byte
    std::vector<uint8_t> cut = wv2(2, long_one);
    cut[8] = 100;  // the header allows 50 samples, fewer than the data holds
    cut[9] = 0;
    const std::vector<std::pair<std::vector<uint8_t>, int>> files = {
        {wv2(1, {0x70}), 2},      {wv2(2, {0x70, 0xF0}), 2}, {wv2(2, {1, 2, 3}), 2},
        {wv2(1, long_one), 2002}, {wv2(2, long_one), 1000},  {cut, 25}};
    for (const auto& [file, frames] : files) {
        const sz::Sound sound = sz::read_sound(file);
        const double expected = frames / 22050.0;
        check(sz::sound_seconds_of(file) == expected && sound.frames() == static_cast<size_t>(frames),
              std::to_string(file.size()) + " bytes, " + std::to_string(sound.channels) +
                  " channels: " + std::to_string(frames) + " frames expected, the header says " +
                  std::to_string(sz::sound_seconds_of(file) * 22050) + ", decoded " + std::to_string(sound.frames()));
    }
    bool thrown = false;
    try {
        sz::sound_seconds_of({'W', 'A', 'V', '2', 0, 0});
    } catch (const std::runtime_error&) {
        thrown = true;
    }
    check(thrown, "a cut header is refused");
}

RE_TEST(audio_wav) {
    const std::vector<uint8_t> file = {
        'R', 'I',  'F',  'F', 38, 0,    0,    0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16,  0, 0, 0, 1, 0,   1,
        0,   0x11, 0x2B, 0,   0,  0x11, 0x2B, 0, 0,   1,   0,   8,   0,   'd', 'a', 't', 'a', 2, 0, 0, 0, 128, 255};
    const sz::Sound sound = sz::read_sound(file);
    check(sound.rate == 11025 && sound.channels == 1, "format");
    check(sound.samples == std::vector<int16_t>({0, 127 * 256}), "8 bit samples");
}

// The lines the comparison with the original reads (tools/sounds.py).
RE_TEST(audio_mixer_watch) {
    sz::Mixer mixer;
    std::vector<std::string> lines;
    mixer.watch([&](const std::string& line) { lines.push_back(line); });
    const sz::Vec3 at{1, -2, 3};
    const int once = mixer.play(tone({1000}), 0.1f);
    const int loop = mixer.play(tone({1}), 1, 0.9f, true, &at);
    mixer.set(loop, 1, 0.9f);  // nothing new, no line
    mixer.set(loop, 0, 0);
    int16_t out[8] = {};
    mixer.mix(out, 4);
    mixer.stop(loop);
    mixer.stop(once);  // over already, no line
    const std::vector<std::string> expected = {"play #1  loop=0 vol=-2000 pan=0",
                                               "play #2  loop=1 vol=0 pan=2000 at=1,-2,3",
                                               "set #2  loop=1 vol=-10000 pan=0", "end #1 ", "stop #2 "};
    for (size_t i = 0; i < expected.size(); ++i)
        check(i < lines.size() && lines[i] == expected[i],
              "line " + std::to_string(i) + ": " + expected[i] + " is " + (i < lines.size() ? lines[i] : "missing"));
    check(lines.size() == expected.size(), "no further lines: " + std::to_string(lines.size()));
}

RE_TEST(audio_mixer) {
    sz::Mixer mixer;
    const int once = mixer.play(tone({1000, 2000}), 1);
    const int held = mixer.play(tone({100}), 1, 1, true);  // right ear only, without end
    int16_t out[8] = {};
    mixer.mix(out, 4);
    check(out[0] == 1000 && out[1] == 1100, "both at the first moment, the pan keeps one off the left");
    check(out[2] == 2000 && out[3] == 2100, "second moment");
    check(out[4] == 0 && out[5] == 100, "the first one is over, the loop goes on");
    check(!mixer.playing(once) && mixer.playing(held), "what is still playing");
    mixer.stop(held);
    check(mixer.voices() == 0, "stopped");
    mixer.play(tone({30000}), 1);
    mixer.play(tone({30000}), 1);
    mixer.mix(out, 1);
    check(out[0] == 32767, "clipped, not wrapped");
    mixer.set_output_gain(0.5f);
    mixer.play(tone({30000}), 1);
    mixer.play(tone({30000}), 1);
    mixer.mix(out, 1);
    check(out[0] == 30000, "the gain counts before the cut");
    mixer.set_output_gain(1);
    mixer.play(tone({7, 8}), 1);
    mixer.pause(true);
    mixer.mix(out, 1);
    check(out[0] == 0 && mixer.voices() == 1, "paused: silent, and the voice waits");
    mixer.pause(false);
    mixer.mix(out, 1);
    check(out[0] == 7, "where it was");
    mixer.carry_on(mixer.play(tone({9, 10}), 1));
    mixer.pause(true);
    mixer.mix(out, 1);
    check(out[0] == 9, "a voice told to carry on plays through the pause, alone");
}

// A script's offset in Hz on top of the file's rate (AudioSetFrequency).
RE_TEST(audio_mixer_rate) {
    sz::Mixer mixer;
    std::vector<std::string> lines;
    mixer.watch([&](const std::string& line) { lines.push_back(line); });
    mixer.play(tone({1, 2, 3, 4}), 1, 0, false, nullptr, sz::Mixer::kRate);
    int16_t out[8] = {};
    mixer.mix(out, 4);
    check(out[0] == 1 && out[2] == 3 && out[4] == 0, "twice as fast");
    check(!lines.empty() && lines[0] == "play #1  loop=0 vol=0 pan=0 rate=44100", lines.empty() ? "" : lines[0]);
}

// What Soundscape does with a lasting noise, its intro, its channel and its distance.
RE_TEST_DATA(audio_intros_channels_and_placed_loops) {
    sz::Audio audio(game_dir);
    std::vector<std::string> lines;
    audio.mixer().watch([&](const std::string& line) { lines.push_back(line); });
    sz::Soundscape level(audio, {}, [](const std::string&) -> const sz::Instance* { return nullptr; });
    std::vector<int16_t> mixed(2 * sz::Mixer::kRate / 30);
    const auto run = [&](int steps, const std::vector<sz::Noise>& noises) {
        for (int i = 0; i < steps; ++i) {
            level.step({}, {1, 0, 0}, {}, noises);
            audio.mixer().mix(mixed.data(), mixed.size() / 2);
        }
    };
    const auto started = [&](const std::string& name) {
        return std::count_if(lines.begin(), lines.end(), [&](std::string line) {
            for (char& c : line) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            return line.rfind("play", 0) == 0 && line.find(name) != std::string::npos;
        });
    };
    const sz::Noise strafe{"a_slave0_strafe_loop", {}, true, 2, 0, 0, "a_slave0_strafe_intro"};
    run(1, {strafe});
    check(started("strafe_intro") == 1 && started("strafe_loop") == 0, "the intro first");
    run(150, {strafe});
    check(started("strafe_intro") == 1 && started("strafe_loop") == 1 && audio.mixer().voices() == 1, "then the loop");
    run(1, {});
    check(audio.mixer().voices() == 0, "it stops with the noise");

    const sz::Noise step{"a_slave0_step_left", {}, true, 0, 1000, 1};
    run(1, {step});
    run(1, {step});
    check(audio.mixer().voices() == 1, "a channel holds one");
    run(150, {});

    sz::Noise hum{"m_m1_generator3_hum", {100000, 0, 0}, false, 3000};
    run(3, {hum});
    check(audio.mixer().voices() == 0, "out of earshot it takes no voice");
    hum.at = {};
    run(3, {hum});
    check(audio.mixer().voices() == 1 && started("generator3_hum") == 1, "near, it starts");
}

RE_TEST_DATA(audio_all_sounds) {
    long long read = 0, spoken = 0;
    // The lines of speech also as level loading gets their length, by name from the archive of the language.
    const std::string speech = sz::speech_archive(game_dir);
    const auto line_seconds = sz::sound_seconds(game_dir);
    for (const char* name : {"audio", "ambient", "music", "vo"}) {
        const std::string path = game_dir + "/Data/" + name + ".zip";
        check(std::filesystem::exists(path), path + " is missing: tools/setup.py fetches it");
        if (!std::filesystem::exists(path)) continue;
        sz::ZipArchive archive(path);
        for (const sz::ZipEntry& entry : archive.entries()) try {
                // One of the archives holds a log file of the game's tools too.
                if (sz::lower(entry.name).find(".wv2") == std::string::npos &&
                    sz::lower(entry.name).find(".wav") == std::string::npos)
                    continue;
                const std::vector<uint8_t> data = archive.read(entry);
                const sz::Sound sound = sz::read_sound(data);
                check(sound.frames() > 0, entry.name + " has no samples");
                const double length = sz::sound_seconds_of(data);
                // In float, as the battle takes it, the same as the division of the decoded frames in float was.
                const float decoded = static_cast<float>(sound.frames()) / static_cast<float>(sound.rate);
                check(static_cast<float>(length) == decoded,
                      entry.name + ": the length from the header is not the decoded one");
                if (path == speech) {
                    const float line = line_seconds(entry.name.substr(0, entry.name.find_last_of('.')));
                    check(line == decoded, entry.name + ": the length of the line is " + std::to_string(line) +
                                               " s, decoded " + std::to_string(decoded) + " s");
                    ++spoken;
                }
                ++read;
            } catch (const std::runtime_error& error) {
                check(false, entry.name + ": " + error.what());
            }
    }
    check(read > 900, "sounds read: " + std::to_string(read));
    check(spoken > 500 || speech != game_dir + "/Data/vo.zip", "lines of speech: " + std::to_string(spoken));
    // The names the mission's tables give are there.
    sz::Audio audio(game_dir);
    const sz::Dat dat = sz::battle_tables(game_dir);
    for (const char* section : {"zPlayer", "zAvenger", "zIronRoar", "zPlasma200", "zShrieker", "zStoneDog", "zPickup",
                                "zPiranha (Police)", "zSentinel1 (Industrial)", "zSentinel1 (Military)", "zTank",
                                "zAPC", "zHyena", "zFireFly", "zTitan (Police)", "zBullet"}) {
        const auto found = dat.find(section);
        check(found != dat.end(), std::string("no section ") + section);
        if (found == dat.end()) continue;
        for (const auto& entry : found->second) {
            const std::string& key = entry.first;
            if (key.find("Sound") == std::string::npos || key.find("Pitch") != std::string::npos ||
                key.find("Type") != std::string::npos)
                continue;
            check(audio.sound(entry.second) != nullptr, section + (" " + key) + " = " + entry.second);
        }
    }
}

RE_TEST_DATA(audio_level) {
    sz::Audio audio(game_dir);
    sz::Scene scene(game_dir, "m01_a", "", sz::battle_moves);
    sz::Soundscape level(audio, scene.placed(), [&](const std::string& name) { return scene.find(name); });
    const sz::Vec3 ear{}, right{1, 0, 0};
    const auto run = [&](uint32_t number, int steps) {
        level.step(ear, right, {number}, {});
        for (int i = 1; i < steps; ++i) level.step(ear, right, {}, {});
    };
    run(5900, 1);
    check(level.music() == "trainstoppingpt1mix", "first music: " + level.music());
    // A camera scene halves the music, 10 dB on the original's curve, and it stays there afterwards.
    const float loud = audio.music();
    level.duck(true);
    check(loud > 0.5f && audio.music() == 0.5f, "quieter in a scene: " + std::to_string(audio.music()));
    check(std::abs(2000 * std::log10(audio.music_gain()) + 1000) < 1, "half the slider is 1000 millibels");
    level.duck(false);
    check(audio.music() == 0.5f, "and stays: " + std::to_string(audio.music()));
    sz::Settings settings;
    settings.music_volume = 0.9f;
    audio.apply(settings);
    check(audio.music() == 0.9f, "a moved slider counts again");
    settings.music = false;
    audio.apply(settings);
    check(audio.music() == 0, "music off");
    level.duck(true);
    check(audio.music() == 0.5f, "a scene plays it all the same");
    level.duck(false);
    check(audio.music() == 0, "and off again");
    // The video without music: not even a scene plays it, and the ambience takes its place.
    audio.mute_music(true);
    audio.apply(sz::Settings{});
    level.duck(true);
    check(audio.music() == 0, "muted, also in a scene");
    level.duck(false);
    audio.mute_music(false);
    audio.apply(sz::Settings{});
    check(audio.music() > 0, "and back");
    audio.apply(sz::Settings{});
    run(5901, 1);
    check(level.music() == "aircitymix", "the mission's music: " + level.music());
    // A line of speech plays from its start, and a cut takes it away.
    level.speak({"vo_m1cgw_li_01a", 1});
    check(level.speech() == "vo_m1cgw_li_01a" && audio.mixer().voices() > 0, "speech: " + level.speech());
    const auto voices = audio.mixer().voices();
    level.speak({"", 2});
    check(level.speech().empty() && audio.mixer().voices() == voices - 1, "speech cut off");

    sz::Scene menu(game_dir, "m00_startup", "r_startup_menu");
    sz::Soundscape behind(audio, menu.placed(), [&](const std::string& name) { return menu.find(name); });
    behind.play_first();
    check(behind.music() == "amb2mix", "menu music: " + behind.music());
}

// Every level of the game: what plays after each of its music numbers. "number:pieces", '+' between two that play at
// once, nothing after the colon: silence. Levels that are not in the list have no music.
RE_TEST_DATA(audio_music_of_every_level) {
    const std::map<std::string, std::string> levels = {
        {"credits", "5900:endingbmix 5901:lite90mix"},
        {"m00_intro", "5901:resmix 5900:new_intro_test"},
        {"m00_startup", "4100:amb2mix"},
        {"m01_a", "5900:trainstoppingpt1mix 5901:aircitymix 5902:trainstoppingpt4mix"},
        {"m01_b", "8504:aircitymix 9:trainstoppingpt4mix"},
        {"m02_a", "5900:holdpositionpt2 5901:holdpositionpt2+gravel2mix 5902:gravel2mix"},
        {"m02_b", "5901:gravel2mix 5902:gravel2mix 5900:gravel2mix"},
        {"m03_a", "5613:chugmix 5901:chugbossmix"},
        {"m03_b", "1122:chugmix"},
        {"m03_c", "4300:chugmix 4300:chugmix 12011:chugbossmix 4300:chugbossmix"},
        {"m04_a", "5900:surfermix 5901:junglemix"},
        {"m04_b", "5901:junglemix"},
        {"m05_a", "5900:sovkhanmix 5901:dathangmix 5902:dathangbossmix"},
        {"m05_b", "5901:dathangmix 5902:dathangbossmix"},
        {"m06_a", "5901:dathangmix 5902:dathangbossmix"},
        {"m07_a", "5900:mlobeebopmix 5901:beebop140mix 5902:"},
        {"m07_b", "5901:beebop140mix 5902:"},
        {"m07_c", "5901:beebop140mix 5902:trainstoppingpt1mix"},
        {"m08_a", "5900:135mix"},
        {"m08_b", "5900:135mix"},
        {"m08_c", "5900:135mix"},
        {"m09_a", "5900:scarysovkhanmix 5901:sleepwalkmix"},
        {"m09_b", "5901:sleepwalkmix"},
        {"m09_c", "5901:sleepwalkmix"},
        {"m11_a", "5700:militarymix"},
        {"m11_b", "5700:militarymix"},
        {"m11_c", "5700:militarymix"},
        {"m12_a", "5700:stealthmix"},
        {"m12_b", "5700:stealthmix"},
        {"m12_c", "5700:stealthmix"},
        {"m13_a", "5800:gapmix 5801:"},
        {"m13_b", "5800:gapmix 5801:"},
        {"m13_c", "5800:gapmix 9150:gapmix+gapbossmix 9101:gapmix 5801:"},
        {"m14_a", "5801:resmix"},
        {"m14_b", "4107:resmix"},
        {"m14_c", "50:resmix"},
        {"m15_a", "5801:finalhivemix"},
        {"m15_b", "4113:finalhivemix 45:"},
        {"m15_c", "4113:finalhivemix 45:finalhivebossmix"},
    };
    sz::Audio audio(game_dir);
    size_t seen = 0;
    for (const auto& file : std::filesystem::directory_iterator(game_dir + "/Missions")) {
        if (sz::lower(file.path().extension().string()) != ".zip") continue;
        const std::string name = sz::lower(file.path().stem().string());
        std::vector<sz::Instance> placed;
        sz::ZipArchive archive(file.path().string());
        for (const sz::ZipEntry& entry : archive.entries()) {
            const std::string region = sz::lower(entry.name);
            if (region.size() < 4 || region.compare(region.size() - 4, 4, ".reg") != 0) continue;
            for (const sz::Instance& instance : sz::read_region(archive.read(entry)).instances)
                if (instance.script == "zjukebox") placed.push_back(instance);
        }
        const auto expected = levels.find(name);
        check((expected != levels.end()) == !placed.empty(), name + ": music objects " + std::to_string(placed.size()));
        if (expected == levels.end()) continue;
        ++seen;
        sz::Soundscape level(audio, placed, [](const std::string&) -> const sz::Instance* { return nullptr; });
        check(level.music().empty(), name + " plays before its number: " + level.music());
        std::istringstream steps(expected->second);
        for (std::string step; steps >> step;) {
            const size_t colon = step.find(':');
            level.catch_up({static_cast<uint32_t>(std::stoul(step.substr(0, colon)))});
            std::vector<std::string> wanted, got;
            std::istringstream names(step.substr(colon + 1)), playing(level.music());
            for (std::string one; std::getline(names, one, '+');) wanted.push_back(one);
            for (std::string one; playing >> one;) got.push_back(one);
            std::sort(wanted.begin(), wanted.end());
            std::sort(got.begin(), got.end());
            check(got == wanted, name + " after " + step.substr(0, colon) + ": " + level.music());
            for (const std::string& one : got) check(audio.sound(one) != nullptr, name + ": no sound " + one);
        }
    }
    check(seen == levels.size(), "levels of the list found: " + std::to_string(seen));
}

// The loop of the rain starts once and plays until the rain is switched off.
RE_TEST_DATA(audio_rain_plays_until_it_is_switched_off) {
    sz::Audio audio(game_dir);
    sz::Scene scene(game_dir, "m03_a");
    check(audio.sound("e_rain_ambient_01") != nullptr, "no sound of rain");
    sz::Soundscape level(audio, {}, [&](const std::string& name) { return scene.find(name); });
    std::vector<int16_t> mixed(2 * sz::Mixer::kRate / 30);
    const auto run = [&](int steps) {
        const size_t before = audio.mixer().heard();
        for (int i = 0; i < steps; ++i) {
            std::vector<sz::Noise> noises;
            scene.weather_noises(i / 30.0, noises);
            level.step({}, {1, 0, 0}, {}, noises);
            audio.mixer().mix(mixed.data(), mixed.size() / 2);
        }
        return static_cast<double>(audio.mixer().heard() - before) / sz::Mixer::kRate;
    };
    check(run(30) == 0, "a sound before the rain");
    scene.hear(4100, 0);
    const double heard = run(600);
    check(heard > 19 && audio.mixer().voices() == 1,
          std::to_string(heard) + " of 20 s, voices: " + std::to_string(audio.mixer().voices()));
    scene.hear(161, 0);
    run(1);
    check(audio.mixer().voices() == 0, "it plays on after the rain");
}

namespace {

// Loudness of a stretch of a mix, both ears.
double loudness(const std::vector<int16_t>& mixed, double from, double to) {
    const auto at = [&](double seconds) {
        return std::min(static_cast<size_t>(seconds * sz::Mixer::kRate) * 2, mixed.size());
    };
    double sum = 0;
    for (size_t i = at(from); i < at(to); ++i) sum += static_cast<double>(mixed[i]) * mixed[i];
    return std::sqrt(sum / static_cast<double>(std::max<size_t>(at(to) - at(from), 1)));
}

// A twentieth of a second of noise, the same every time.
std::shared_ptr<const sz::Sound> burst() {
    std::vector<int16_t> samples(sz::Mixer::kRate / 20);
    uint32_t seed = 1;
    for (int16_t& sample : samples) {
        seed = seed * 1103515245u + 12345u;
        sample = static_cast<int16_t>(static_cast<int>(seed >> 16 & 0x7FFF) - 0x4000);
    }
    return tone(std::move(samples));
}

}  // namespace

// The echo of a room: only for the voices that ask for it, as long as the environment says, and nothing without one.
RE_TEST(audio_reverb) {
    const auto mixed = [&](int environment, bool echoes, double seconds) {
        sz::Mixer mixer;
        mixer.reverb(sz::reverb_preset(environment));
        mixer.play(burst(), 1, 0, false, nullptr, 0, echoes);
        std::vector<int16_t> out(static_cast<size_t>(seconds * sz::Mixer::kRate) * 2);
        // In pieces, as a device takes them.
        for (size_t at = 0; at < out.size(); at += 1470)
            mixer.mix(&out[at], std::min<size_t>(1470, out.size() - at) / 2);
        return out;
    };
    check(!sz::reverb_preset(-1) && !sz::reverb_preset(26) && sz::reverb_preset(25), "26 environments");
    const std::vector<int16_t> plain = mixed(-1, true, 1);
    const std::shared_ptr<const sz::Sound> sound = burst();
    bool same = true;
    for (size_t i = 0; i < plain.size(); ++i)
        same = same && plain[i] == (i / 2 < sound->samples.size() ? sound->samples[i / 2] : 0);
    check(same, "without a room the mix is the sound, sample for sample");
    check(mixed(5, false, 1) == plain, "a voice that does not echo stays as it was");
    for (int environment = 0; environment < 26; ++environment) {
        const sz::ReverbPreset& preset = *sz::reverb_preset(environment);
        const std::string name = "environment " + std::to_string(environment);
        const double start = 0.05 + preset.reflections_delay + preset.late_delay + 0.06;
        const double length = std::min(preset.decay, 3.0f);
        const std::vector<int16_t> out = mixed(environment, true, start + length + 0.1);
        const double first = loudness(out, start, start + length / 10);
        const double later = loudness(out, start + length / 2, start + length * 0.6);
        // -60 dB over `decay`; the high notes are gone sooner.
        const double lost = 20 * std::log10(std::max(first, 0.01) / std::max(later, 0.01));
        const double wanted = 30 * length / preset.decay;
        // Next to nothing behind carpets and padding (1, 4 and 11).
        check(first > 0.1, name + " has a tail: " + std::to_string(first));
        check(first < 9000, name + " is quieter than the sound: " + std::to_string(first));
        if (later > 2)  // below that the steps of 16 bits decide
            check(lost > wanted * 0.7 && lost < wanted * 1.3 + 14,
                  name + " loses " + std::to_string(lost) + " dB instead of " + std::to_string(wanted));
        std::printf("  %2d: %.0f after the sound, -%.1f dB (%.1f) after %.2f s\n", environment, first, lost, wanted,
                    length / 2);
    }
    // Paused, the echo waits with the voices; switched off it ends.
    sz::Mixer mixer;
    mixer.reverb(sz::reverb_preset(5));
    mixer.play(burst(), 1, 0, false, nullptr, 0, true);
    std::vector<int16_t> out(sz::Mixer::kRate / 5 * 2);
    const auto next = [&] {
        mixer.mix(out.data(), out.size() / 2);
        return loudness(out, 0, 1);
    };
    next();
    mixer.pause(true);
    check(next() == 0, "silent in a pause");
    mixer.pause(false);
    check(next() > 1, "and on again after it");
    mixer.reverb(nullptr);
    check(next() == 0, "nothing left once it is off");
}

// The numbers of m01_a choose the environment of reverb.dat; the option and the modern mode decide whether it is heard.
RE_TEST_DATA(audio_reverb_of_a_level) {
    sz::Scene scene(game_dir, "m01_a", "", sz::battle_moves);
    const auto find = [&](const std::string& name) { return scene.find(name); };
    const sz::Noise shot{"e_explosion_small_01", {200, 0, 0}};
    // A second and a half with an explosion at its start, after these numbers.
    const auto play = [&](bool option, bool modern, const std::vector<uint32_t>& numbers, const sz::Noise& noise,
                          int* room) {
        sz::Audio audio(game_dir);
        sz::Settings settings;
        settings.music = settings.ambient = false;
        settings.reverb = option;
        settings.modern = modern;
        audio.apply(settings);
        audio.unplug();
        std::vector<sz::Instance> rooms;
        for (const sz::Instance& instance : scene.placed())
            if (instance.script == "zreverb") rooms.push_back(instance);
        check(rooms.size() == 6, "rooms of m01_a: " + std::to_string(rooms.size()));
        sz::Soundscape level(audio, rooms, find);
        for (const uint32_t number : numbers) level.step({}, {1, 0, 0}, {number}, {});
        if (room) *room = audio.environment();
        std::vector<int16_t> out(static_cast<size_t>(sz::Mixer::kRate) / 30 * 2 * 150);
        for (size_t at = 0; at < out.size(); at += out.size() / 150) {
            level.step({}, {1, 0, 0}, {}, at == 0 ? std::vector<sz::Noise>{noise} : std::vector<sz::Noise>{});
            audio.mixer().mix(&out[at], out.size() / 300);
        }
        return out;
    };
    const std::vector<int16_t> plain = play(false, true, {}, shot, nullptr);
    check(loudness(plain, 0, 1) > 10, "the explosion is heard");
    int room = 0;
    check(play(false, true, {55000}, shot, &room) == plain && room == -1, "off: the same samples");
    check(play(true, false, {55000}, shot, &room) == plain && room == -1, "nor in the original mode");
    check(play(true, true, {}, shot, &room) == plain && room == -1, "nor before the first number");
    // As reverb.dat has them; h_reverb_start (4100) is not in it: generic.
    const std::pair<uint32_t, int> wanted[] = {{4100, 0},   {55000, 5},  {55001, 14},
                                               {55003, 20}, {55004, 16}, {55005, 18}};
    std::vector<std::vector<int16_t>> heard;
    for (const auto& [number, environment] : wanted) {
        heard.push_back(play(true, true, {number}, shot, &room));
        check(room == environment, std::to_string(number) + " leads to " + std::to_string(room));
        check(heard.back() != plain, std::to_string(number) + " is heard");
    }
    for (size_t i = 1; i < heard.size(); ++i) check(heard[i] != heard[i - 1], "every room sounds different");
    play(true, true, {55000, 55003}, shot, &room);
    check(room == 20, "the last number counts");
    // The tail: the explosion is over, the stone room is not.
    size_t end = plain.size();
    while (end > 0 && plain[end - 1] == 0) --end;
    const double over = static_cast<double>(end) / 2 / sz::Mixer::kRate;
    const double tail = loudness(heard[1], over, over + 0.3);
    check(over < 4.5 && tail > 1, "a tail of " + std::to_string(tail) + " after " + std::to_string(over) + " s");
    sz::Noise own = shot;
    own.own = true;
    check(play(true, true, {55000}, own, nullptr) == play(false, true, {}, own, nullptr), "the player's own stay dry");
}
