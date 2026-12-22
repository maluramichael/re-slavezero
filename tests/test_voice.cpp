// The radio: zVoiceOver (game/zvoiceover.h) with made up lines and with the levels of the game.
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <set>

#include "assets/sound.h"
#include "game/battle.h"
#include "game/zvoiceover.h"
#include "re/test.h"
#include "scene/scene.h"

using re::test::check;

namespace {

sz::Instance line(uint32_t starts, uint32_t priority, const char* name, uint32_t next, float pause, bool repeats) {
    sz::Instance out;
    out.script = "zvoiceover";
    out.properties.assign(14 * 4, 0);
    const auto put = [&](size_t index, const void* value) { std::memcpy(&out.properties[index * 4], value, 4); };
    const uint32_t again = repeats;
    put(0, &starts);
    put(2, &priority);
    std::memcpy(&out.properties[12], name, std::strlen(name));
    put(11, &again);
    put(12, &next);
    put(13, &pause);
    return out;
}

// Four ticks, as a step of the game; what the lines send goes back to them.
void run(sz::ZVoiceOvers& radio, int steps) {
    for (int i = 0; i < steps; ++i) {
        std::vector<uint32_t> sent;
        radio.step(4, sent);
        for (const uint32_t number : sent) radio.receive(number);
    }
}

// Level, its lines, and the start numbers that nothing in the engine sends (docs/exploration.md, "Ton").
constexpr const char* kSilent = R"(
M04_A 10: 26
M04_B 20: 70 2991
M05_A 44: 3103 3500 3600 5108 5113 5115 5116 5128 5132 5133 5134 5135 5139 5143 5153
M05_B 38: 5110 5111 5112 5113 5114 5122 5124 5125 5128 5136 5138 5139 5143 5152 5153
M07_A 10: 104 5120 5121
M07_B 10: 1203 5104 5105 5112 5113
M07_C 16: 1203 5110 5111 5112 5113 5120
M08_A 2:
M08_B 4: 3636
M08_C 17: 1102
M09_A 23: 5106 5108 5109 5110 5112 5113 5114 5115 5116
M09_B 17: 174 5100 5102 5104 5105 5106 5108 5109 5110 5112 5113 5114 5115 5116
M09_C 18: 214 5100 5102 5104 5105 5106 5108 5109 5110 5112 5113 5114 5115 5116
credits 0:
m00_intro 0:
m00_startup 0:
m01_a 33: 2512 2513 2514 2515 2516 2517 20001 20002 50002
m01_b 33: 678 2000 2008 2020 2509 2514 2515 2535 5000
m02_a 15:
m02_b 14: 647 5100
m03_a 18: 162 5104 5105 5115 5116 90211
m03_b 16: 162 231 5100 5109
m03_c 20: 677
m06_a 32: 5111 5123 5124 5125 5131 5133 5135 5203 5503 8202
m11_a 32: 5100 5150 5200 5230 5310 5400 5410 5420 5425 5426 5427 5428 5429 5430 5431 5432 5433 5434 5435 5436 5437 5438 5439
m11_b 32: 5110 5130 5150 5200 5203 5204 5300 5310 5400 5410 5420 5425 5426 5427 5429 5432 5433 5434 5435 5436 5437 5438 5439
m11_c 32: 5110 5130 5150 5200 5203 5204 5230 5300 5310 5410 5425 5426 5427 5428 5429 5430 5431 5432 5433 5434 5435 5436 5437 5438 5439
m12_a 39: 5112 5114 5120 5130 5140 5160 5170 5180 5200 5220 5230 5240 5250 5425 5426 5427 5428 5429 5431 5432 5435 5436 5437 5438 5439
m12_b 39: 5100 5110 5120 5130 5140 5150 5170 5180 5200 5220 5230 5240 5250 5300 5310 5425 5426 5427 5428 5429 5433 5434 5435 5436 5437 5438 5439
m12_c 31: 5130 5160 5170 5180 5200 5210 5220 5230 5240 5250 5425 5426 5427 5428 5429 5430 5431 5432 5433 5434 5435 5436 5437 5438
m13_a 17: 5425 5426 5427 5428 5429 5430 5431 5433 5434 5435 5436 5437 5438 5439
m13_b 20: 5425 5426 5427 5428 5429 5430 5431 5433 5434 5435 5436 5437 5438 5439
m13_c 22: 5340 5425 5426 5427 5428 5429 5430 5431 5432 5433 5434 5435 5436 5437 5438 5439
m14_a 7: 150
m14_b 4:
m14_c 14: 100 103 150 200 925 995 4101 4203
m15_a 8:
m15_b 3: 339
m15_c 15: 499 504 668
multi_4_corners 0:
multi_The_tower 0:
multi_arena 0:
multi_boxofun 0:
multi_complex 0:
multi_delta_fab 0:
multi_grudgematch 0:
multi_houseofchan 0:
multi_junction 0:
multi_slayerton 0:
multi_streets 0:
multi_tunnels 0:
)";

}  // namespace

// Priority, follow-up lines after their pause, lines that come once, and 17005.
RE_TEST(voice_priority_chain_and_cut) {
    // 30 steps, "c" four times that.
    const auto seconds = [](const std::string& name) { return name == "c" ? 4.0f : 1.0f; };
    sz::ZVoiceOvers radio({line(1, 5, "a", 2, 1, false), line(2, 5, "b", 0, 0, false), line(3, 0, "c", 0, 0, false),
                           line(4, 5, "d", 0, 0, true)},
                          seconds);
    radio.receive(1);
    check(radio.voice().line == "a", "a speaks: " + radio.voice().line);
    radio.receive(3);
    check(radio.voice().line == "c", "a more important line cuts in: " + radio.voice().line);
    radio.receive(4);
    check(radio.voice().line == "c", "a less important one is dropped: " + radio.voice().line);
    // The line that was cut off still hands over after its pause (1 s), and the next one is less important than "c".
    run(radio, 40);
    check(radio.voice().line == "c", "b is dropped while c speaks: " + radio.voice().line);
    run(radio, 81);
    check(radio.voice().line.empty(), "c is over and b was not kept: " + radio.voice().line);
    radio.receive(1);
    check(radio.voice().line.empty(), "a line without repeat comes once: " + radio.voice().line);
    radio.receive(2);
    check(radio.voice().line == "b", "a dropped line is still there: " + radio.voice().line);
    radio.receive(sz::ZVoiceOvers::kSilence);
    check(radio.voice().line.empty(), "silence");
    run(radio, 2);
    radio.receive(4);
    check(radio.voice().line == "d", "d: " + radio.voice().line);
    run(radio, 31);
    radio.receive(4);
    check(radio.voice().line == "d", "a line that repeats speaks again: " + radio.voice().line);
}

RE_TEST(voice_chain_keeps_its_time) {
    const auto seconds = [](const std::string&) { return 1.0f; };
    sz::ZVoiceOvers radio({line(1, 0, "a", 2, 1, false), line(2, 0, "b", 0, 0, false)}, seconds);
    radio.receive(1);
    run(radio, 59);  // one second of line, one of pause
    check(radio.voice().line.empty(), "too early: " + radio.voice().line);
    run(radio, 1);
    check(radio.voice().line == "b", "the next line: " + radio.voice().line);
    // A loaded game hears the line from its start: it lasts that long again.
    run(radio, 20);
    radio.again();
    run(radio, 28);
    check(radio.voice().line == "b", "b was cut short");
    run(radio, 1);
    check(radio.voice().line.empty(), "b never ends");
}

// Every level: which of its lines can be triggered, all but those of kSilent.
RE_TEST_DATA(voice_lines_of_every_level) {
    std::vector<std::string> levels;
    for (const auto& file : std::filesystem::directory_iterator(game_dir + "/Missions"))
        if (file.path().extension() == ".zip") levels.push_back(file.path().stem().string());
    std::sort(levels.begin(), levels.end());
    std::string out = "\n";
    for (const std::string& level : levels) {
        sz::Scene scene(game_dir, level, "", sz::battle_moves);
        const sz::Battle battle(
            sz::battle_tables(game_dir), scene.moving(), [&](const std::string& model) { return scene.box(model); },
            [&](const std::string& name) { return scene.find(name); }, scene.placed(),
            [&](const std::string& name) { return scene.model(name); });
        const std::set<uint32_t> sends = battle.can_send();
        std::set<uint32_t> silent;
        size_t lines = 0;
        for (const sz::Instance& instance : scene.placed()) {
            if (instance.script != "zvoiceover") continue;
            ++lines;
            if (!sends.count(sz::word(instance, 0))) silent.insert(sz::word(instance, 0));
        }
        out += level + " " + std::to_string(lines) + ":";
        for (const uint32_t number : silent) out += " " + std::to_string(number);
        out += "\n";
    }
    check(out == kSilent, "the lines that nothing sends:" + out);
}
