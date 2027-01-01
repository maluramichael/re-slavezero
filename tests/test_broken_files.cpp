// Broken game files must end in an answer or in an exception with a message, never in a crash, a read out of bounds or
// a giant allocation. The cases change bytes at random places, always the same ones (seeded). They find most with the
// sanitizers (job "sanitizers" in .github/workflows/platforms.yml). SLAVEZERO_TEST_BROKEN_ROUNDS sets how often each
// file is changed.
#include <re/ci_path.h>
#include <algorithm>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <new>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

#include "../app/stage.h"
#include "assets/bytes.h"
#include "assets/chunks.h"
#include "assets/level.h"
#include "assets/menu_data.h"
#include "assets/sound.h"
#include "assets/zip.h"
#include "audio/mixer.h"
#include "game/collision.h"
#include "game/controls.h"
#include "game/savegame.h"
#include "game/settings.h"
#include "game/zplayer.h"
#include "gfx/canvas.h"
#include "gfx/renderer.h"
#include "made_up.h"
#include "platform.h"
#include "re/test.h"
#include "scene/relief.h"
#include "scene/scene.h"

using made_up::Bytes;
using re::test::check;

namespace {

int rounds(int normal) {
    const char* text = std::getenv("SLAVEZERO_TEST_BROKEN_ROUNDS");
    return text ? std::atoi(text) : normal;
}

// Thousands of rounds: only a failure is worth a line.
void require(bool ok, const std::string& what) {
    if (!ok) check(false, what);
}

// Running out of memory is not an answer: then a size from the file was believed.
void expect_answer(const std::string& what, const std::function<void()>& read) {
    try {
        read();
    } catch (const std::bad_alloc&) {
        check(false, what + ": a size from the file was allocated unchecked");
    } catch (const std::length_error&) {
        check(false, what + ": a size from the file was allocated unchecked");
    } catch (const std::exception& error) {
        require(*error.what() != 0, what + ": an exception without a message");
    }
}

// Overwrites 1, 2 or 4 bytes with a value that is likely to hurt: limits, small numbers, neighbours of the old, floats
// that are no number or far too large.
void change_value(Bytes& bytes, size_t at, std::mt19937& random) {
    static constexpr uint32_t kNasty[] = {0,          1,          2,          0x7f,       0xff,
                                          0x7fff,     0xffff,     0x10000,    0x7fffffff, 0x80000000,
                                          0xffffffff, 0x7fc00000, 0x7f800000, 0x7f7fffff, 0x4f000000};
    static constexpr size_t kWidths[] = {1, 2, 4};
    const size_t width = std::min(kWidths[random() % std::size(kWidths)], bytes.size() - at);
    uint32_t value = 0;
    for (size_t i = 0; i < width; ++i) value |= uint32_t{bytes[at + i]} << (8 * i);
    switch (random() % 3) {
        case 0:
            value = kNasty[random() % std::size(kNasty)];
            break;
        case 1:
            value = static_cast<uint32_t>(random());
            break;
        default:
            value += static_cast<uint32_t>(random() % 9) - 4u;
            break;
    }
    for (size_t i = 0; i < width; ++i) bytes[at + i] = static_cast<uint8_t>(value >> (8 * i));
}

// Where the fields of a record file start: its records, down into those of models. Counts and offsets lie there, the
// rest of a level is mostly points.
void record_starts(const Bytes& file, size_t from, size_t to, int depth, std::vector<size_t>& out) {
    for (size_t at = from; at + 8 <= to && at + 8 <= file.size();) {
        const uint32_t type = sz::u32(&file[at]);
        const size_t size = sz::u32(&file[at + 4]);
        if (size > to - at - 8) return;
        out.push_back(at);
        if ((type == 100 || type == 101) && depth < 8) record_starts(file, at + 8, at + 8 + size, depth + 1, out);
        at += 8 + size;
    }
}

std::vector<size_t> starts_of(const Bytes& file) {
    std::vector<size_t> out = {0};
    if (file.size() >= 8 && std::equal(file.begin(), file.begin() + 4, "CHCH"))
        record_starts(file, 8, file.size(), 0, out);
    return out;
}

// One to four changes, half of them shortly behind a start of `starts`; now and then the file is cut off.
Bytes damaged(const Bytes& good, const std::vector<size_t>& starts, std::mt19937& random) {
    Bytes bytes = good;
    for (auto n = random() % 4 + 1; n > 0 && !bytes.empty(); --n) {
        size_t at = random() % bytes.size();
        if (random() % 2) at = std::min(starts[random() % starts.size()] + random() % 160, bytes.size() - 1);
        change_value(bytes, at, random);
    }
    if (random() % 8 == 0 && !bytes.empty()) bytes.resize(random() % bytes.size());
    return bytes;
}

void hurt(const std::string& what, const Bytes& good, int count, const std::function<void(const Bytes&)>& read) {
    const std::vector<size_t> starts = starts_of(good);
    std::mt19937 random(0x5A11);
    for (int round = 0; round < count; ++round) {
        const Bytes bytes = damaged(good, starts, random);
        expect_answer(what + " round " + std::to_string(round), [&] { read(bytes); });
    }
}

std::string temp_file(const std::string& name, const Bytes& content) {
    const std::string path = temp_dir() + name;
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(content.data()), static_cast<std::streamsize>(content.size()));
    return path;
}

// What the game does with a model: pose it at any time of its animations and stand on its faces.
void use_model(const sz::Model& model, const sz::Matrix& place, std::vector<sz::Vec3>& solid) {
    for (const auto& [name, track] : model.tracks) {
        for (const float time : {0.0f, track.length / 2, track.length, track.length * 2.5f}) {
            sz::part_place(model, name, time, true);
            sz::part_place(model, name, time, false);
            sz::track_opacity(track, time);
            sz::track_scale(track, time);
            sz::lamp_at(model, place, name, time, true);
        }
        std::vector<std::string> events;
        sz::events_between(track, 0, track.length, events);
    }
    for (const sz::Polygon& polygon : model.polygons)
        for (uint32_t i = 2; i < polygon.count; ++i)
            for (const uint32_t corner : {0u, i - 1, i})
                solid.push_back(sz::transform(model.vertices[model.corners[polygon.first + corner].vertex], place));
    for (const sz::Model& child : model.children) use_model(child, sz::multiply(child.matrix, place), solid);
}

void stand_on(const std::vector<sz::Vec3>& solid) {
    if (solid.empty()) return;
    const sz::World world(solid);
    float height = 0;
    world.floor(solid[0].x, solid[0].y, solid[0].z + 100, 50, height);
    world.ray(solid[0], {solid[0].x + 300, solid[0].y + 300, solid[0].z});
}

void use_templates(const Bytes& con) {
    sz::Templates templates;
    sz::read_templates(con, templates);
    for (const auto& [name, model] : templates) {
        std::vector<sz::Vec3> solid;
        use_model(model, sz::Matrix{}, solid);
        stand_on(solid);
    }
}

void use_region(const Bytes& reg) {
    const sz::Region region = sz::read_region(reg);
    for (const sz::Instance& instance : region.instances)
        for (size_t i = 0; i < 24; ++i) sz::word(instance, i);
}

void use_blueprint(const Bytes& bp) {
    const sz::Blueprint blueprint(bp);
    for (const float x : {-4000.0f, 0.0f, 250.0f, 90000.0f})
        for (const float y : {-4000.0f, 0.0f, 250.0f}) {
            const std::string region = blueprint.region_at({x, y, 100});
            blueprint.inside(region, {x, y, 100});
        }
}

void use_tex(const Bytes& tex) {
    const sz::Texture first = sz::read_tex(tex);
    sz::slopes_of(first);  // a relief walks all levels
    for (int frame = 1; frame < first.frames; ++frame) sz::read_tex(tex, frame);
}

void use_sound(const Bytes& file) {
    const auto sound = std::make_shared<const sz::Sound>(sz::read_sound(file));
    require(sound->samples.size() % static_cast<size_t>(sound->channels) == 0, "a sound ends between two channels");
    // Level loading takes the length of a line without decoding it.
    require(sz::sound_seconds_of(file) == static_cast<double>(sound->frames()) / sound->rate,
            "the length without decoding is the decoded one");
    sz::Mixer mixer;
    mixer.play(sound, 1, 0, true, nullptr, 4000);
    std::vector<int16_t> out(2 * 256);
    mixer.mix(out.data(), 256);
}

void use_font(const Bytes& table) {
    const sz::Font font = sz::read_font(table);
    sz::Texture glyphs;
    glyphs.width = glyphs.height = 4;
    glyphs.pixels.assign(16, 0xFFFFFFFF);
    sz::Image picture;
    picture.width = 64;
    picture.height = 32;
    picture.pixels.assign(size_t{64} * 32, 0);
    std::string text;
    for (int c = 32; c < 256; c += 7) text += static_cast<char>(c);
    sz::draw_text(picture, glyphs, font, text, 2, 16, 0.5f, 0.5f, 0xFFFFFF, 1);
}

// A saved game that loads holds only what a game can hold.
void use_save(const Bytes& file) {
    sz::Save save;
    if (!save.read(temp_file("broken.sav", file))) return;
    const sz::Arms& arms = save.carried();
    require(arms.health >= 0 && arms.health <= 1e6f, "a saved game with impossible health");
    for (int i = 0; i < sz::kAmmoKinds; ++i)
        require(arms.ammo[i] >= 0 && arms.ammo[i] <= 1000000 && arms.ammo_max[i] >= 0 && arms.ammo_max[i] <= 1000000,
                "a saved game with impossible ammunition");
}

void use_settings(const Bytes& file) {
    const std::string text(file.begin(), file.end());
    const sz::Settings settings = sz::Settings::read(text);
    for (const float value : {settings.music_volume, settings.sfx_volume, settings.mouse_speed, settings.gamma})
        require(std::isfinite(value), "a setting that is no number");
    sz::Settings::read(settings.text());
    const sz::Controls controls(text, true);
    controls.keys({});
    sz::with_values(text, sz::ini_values(settings.text()));
}

void use_zip(const Bytes& zip) {
    sz::ZipArchive archive(temp_file("broken.zip", zip));
    for (const sz::ZipEntry& entry : archive.entries()) {
        expect_answer("a zip entry", [&] { archive.read(entry); });
        expect_answer("a zip entry by name", [&] { archive.read(entry.name); });
    }
}

Bytes bytes_of(const std::string& text) {
    return {text.begin(), text.end()};
}

// Small good files of every kind the game reads.
struct Kind {
    const char* name;
    Bytes good;
    void (*read)(const Bytes&);
};

Bytes small_tex() {
    Bytes out;
    for (const uint32_t v : {4u, 4u, 2u, 0x88u}) made_up::add32(out, v);  // 1555 with smaller levels
    out.resize(out.size() + 2 * 2 * (16 + 4 + 1), 0x5A);
    return out;
}

Bytes small_dat() {
    Bytes out(28, 0);
    out[8] = 16;
    const auto text = [&](uint32_t kind, const std::string& first, const std::string& second) {
        made_up::add32(out, kind);
        made_up::add32(out, static_cast<uint32_t>(first.size() + 1));
        made_up::add32(out, second.empty() ? 0 : static_cast<uint32_t>(second.size() + 1));
        out.insert(out.end(), first.c_str(), first.c_str() + first.size() + 1);
        if (!second.empty()) out.insert(out.end(), second.c_str(), second.c_str() + second.size() + 1);
    };
    text(1, "wHud", "");
    text(2, "Health X", "12");
    return out;
}

Bytes small_sound(bool wav) {
    Bytes out;
    const auto add16 = [&](uint32_t v) {
        out.insert(out.end(), {static_cast<uint8_t>(v), static_cast<uint8_t>(v >> 8)});
    };
    const auto tag = [&](const char* name) { out.insert(out.end(), name, name + 4); };
    if (wav) {
        tag("RIFF");
        made_up::add32(out, 44);
        tag("WAVE");
        tag("fmt ");
        made_up::add32(out, 16);
        add16(1);
        add16(2);
        made_up::add32(out, 22050);
        made_up::add32(out, 88200);
        add16(4);
        add16(16);
        tag("data");
        made_up::add32(out, 8);
        out.resize(out.size() + 8, 0x11);
    } else {
        tag("WAV2");
        made_up::add32(out, 0xC0000001);
        made_up::add32(out, 2000);
        add16(2);
        add16(16);
        made_up::add32(out, 22050);
        out.resize(28);
        out.resize(28 + 600, 0x37);
    }
    return out;
}

Bytes small_blueprint() {
    Bytes nodes, shapes, leaf, body;
    for (const uint32_t v : {0u, 1u, ~0u, 0u, 0u, ~0u}) made_up::add32(nodes, v);
    for (const uint32_t v : {0u, ~0u, ~0u, 999999u, 0u, 0u}) made_up::add32(nodes, v);
    for (int i = 0; i < 3; ++i) {
        made_up::add32(shapes, static_cast<uint32_t>(i));
        made_up::add_float(shapes, -500);
        made_up::add_float(shapes, 500);
    }
    made_up::add_name(leaf, "r_01");
    leaf.resize(36);
    made_up::add_record(body, 300, nodes);
    made_up::add_record(body, 301, shapes);
    made_up::add_record(body, 302, leaf);
    return made_up::records_file(body);
}

Bytes small_save() {
    return bytes_of("slavezero-save 1\nm01_a 0\n100 100 200 20 40 20 40 0 0 0 0\n1 2 3 100\n2\n1 90 0\n0 91 1\n");
}

std::vector<Kind> kinds() {
    return {
        {"template", made_up::one_template(), use_templates},
        {"region", made_up::one_region(), use_region},
        {"blueprint", small_blueprint(), use_blueprint},
        {"chunks", made_up::one_region(), [](const Bytes& b) { sz::read_chunks(b); }},
        {"texture", small_tex(), use_tex},
        {"table", small_dat(), [](const Bytes& b) { sz::read_dat(b); }},
        {"font", bytes_of("16\n6\nA 0 0 8\nB 8 0 8\n"), use_font},
        {"wav", small_sound(true), use_sound},
        {"wv2", small_sound(false), use_sound},
        {"saved game", small_save(), use_save},
        {"settings",
         bytes_of("[Video]\r\nGamma=1.2\r\nResolution=480\r\n[Controls]\r\nMouse Sensitivity=1\r\nFIRE1_1=A\r\n"),
         use_settings},
        {"zip", Bytes(std::begin(made_up::kZip), std::end(made_up::kZip)), use_zip},
    };
}

// An archive as the game reads it, its entries stored unpacked.
Bytes zip_of(const std::vector<std::pair<std::string, Bytes>>& entries) {
    const auto crc = [](const Bytes& data) {
        uint32_t c = ~0u;
        for (const uint8_t byte : data) {
            c ^= byte;
            for (int k = 0; k < 8; ++k) c = c >> 1 ^ (0xEDB88320u & (~(c & 1) + 1));
        }
        return ~c;
    };
    Bytes out, directory;
    const auto add16 = [](Bytes& to, size_t v) {
        to.push_back(static_cast<uint8_t>(v));
        to.push_back(static_cast<uint8_t>(v >> 8));
    };
    const auto add32 = [](Bytes& to, size_t v) { made_up::add32(to, static_cast<uint32_t>(v)); };
    for (const auto& [name, data] : entries) {
        const size_t at = out.size();
        const uint32_t sum = data.empty() ? 0 : crc(data);
        add32(out, 0x04034b50);
        for (const int v : {20, 0, 0, 0, 0}) add16(out, static_cast<size_t>(v));
        for (const size_t v : {static_cast<size_t>(sum), data.size(), data.size()}) add32(out, v);
        add16(out, name.size());
        add16(out, 0);
        out.insert(out.end(), name.begin(), name.end());
        out.insert(out.end(), data.begin(), data.end());
        add32(directory, 0x02014b50);
        for (const int v : {20, 20, 0, 0, 0, 0}) add16(directory, static_cast<size_t>(v));
        for (const size_t v : {static_cast<size_t>(sum), data.size(), data.size()}) add32(directory, v);
        add16(directory, name.size());
        for (int i = 0; i < 4; ++i) add16(directory, 0);
        add32(directory, 0);
        add32(directory, at);
        directory.insert(directory.end(), name.begin(), name.end());
    }
    const size_t directory_at = out.size();
    out.insert(out.end(), directory.begin(), directory.end());
    add32(out, 0x06054b50);
    for (const size_t v : {size_t{0}, size_t{0}, entries.size(), entries.size()}) add16(out, v);
    add32(out, directory.size());
    add32(out, directory_at);
    add16(out, 0);
    return out;
}

std::vector<std::pair<std::string, Bytes>> entries_of(const std::string& path) {
    sz::ZipArchive archive(path);
    std::vector<std::pair<std::string, Bytes>> out;
    for (const sz::ZipEntry& entry : archive.entries()) out.emplace_back(entry.name, archive.read(entry));
    return out;
}

bool ends_in(const std::string& name, const std::string& ending) {
    const std::string lower = sz::lower(name);
    return lower.size() >= ending.size() && lower.compare(lower.size() - ending.size(), ending.size(), ending) == 0;
}

// A number where the game expects one: the words of an object are counts, indices, floats and names.
uint32_t nasty_word(std::mt19937& random) {
    static constexpr uint32_t kWords[] = {0,          1,          2,          3,          0xff,       0x7fff,
                                          0x10000,    0x100000,   0x7fffffff, 0x80000000, 0xffffffff, 0x7fc00000,
                                          0x7f800000, 0xff800000, 0x7f7fffff, 0x4f000000, 0x3f800000, 0x447a0000};
    return random() % 4 ? kWords[random() % std::size(kWords)] : static_cast<uint32_t>(random());
}

// Overwrites some of the values of the objects of a region (record 212), where the scripts read their words.
void damage_values(Bytes& reg, std::mt19937& random) {
    for (size_t at = 8; at + 8 <= reg.size();) {
        const uint32_t type = sz::u32(&reg[at]);
        const size_t size = sz::u32(&reg[at + 4]);
        if (size > reg.size() - at - 8) return;
        if (type == 212 && size >= 4)
            for (auto n = random() % 12 + 1; n > 0; --n) {
                const size_t word = at + 8 + random() % (size / 4) * 4;
                const uint32_t v = nasty_word(random);
                for (size_t i = 0; i < 4; ++i) reg[word + i] = static_cast<uint8_t>(v >> (8 * i));
            }
        at += 8 + size;
    }
}

// A table with some of its values replaced by numbers nobody would write there.
Bytes damage_table(const Bytes& dat, std::mt19937& random) {
    static constexpr const char* kValues[] = {"",    "-1",         "0",   "1e39", "-1e39",      "999999999", "nan",
                                              "inf", "2147483647", "abc", "1e9",  "-999999999", "0.00001"};
    Bytes out(dat.begin(), dat.begin() + std::min<size_t>(dat.size(), 28));
    size_t at = out.size();
    while (at + 12 <= dat.size()) {
        const uint32_t kind = sz::u32(&dat[at]);
        const size_t first = sz::u32(&dat[at + 4]), second = sz::u32(&dat[at + 8]);
        if (first > dat.size() - at - 12 || second > dat.size() - at - 12 - first) break;
        const Bytes name(dat.begin() + static_cast<std::ptrdiff_t>(at + 12),
                         dat.begin() + static_cast<std::ptrdiff_t>(at + 12 + first));
        Bytes value(dat.begin() + static_cast<std::ptrdiff_t>(at + 12 + first),
                    dat.begin() + static_cast<std::ptrdiff_t>(at + 12 + first + second));
        if (kind == 2 && second && random() % 16 == 0) {
            const std::string nasty = kValues[random() % std::size(kValues)];
            value.assign(nasty.begin(), nasty.end());
            value.push_back(0);
        }
        made_up::add32(out, kind);
        made_up::add32(out, static_cast<uint32_t>(name.size()));
        made_up::add32(out, static_cast<uint32_t>(value.size()));
        out.insert(out.end(), name.begin(), name.end());
        out.insert(out.end(), value.begin(), value.end());
        at += 12 + first + second;
    }
    out.insert(out.end(), dat.begin() + static_cast<std::ptrdiff_t>(at), dat.end());
    return out;
}

// A level as the program plays it: scene, fight and picture, the player walking, turning and shooting.
void play_level(const std::string& game, const std::string& level) {
    sz::Scene scene(game, level, "", sz::battle_moves, sz::held_frame);
    Stage stage(scene, game);
    sz::World world(scene.solid());
    stage.battle.enter(
        world, [&](size_t object) { return scene.solid_of(object); },
        [&](const std::string& model) { return scene.balls(model); },
        [&](size_t object) { return scene.ruin_of(object); }, scene.water());
    const sz::Instance* start = scene.find("player_start_1");
    sz::Player player(start ? start->matrix : sz::Matrix{});
    const sz::Window window(L"broken", 200, 120);
    const auto renderer = sz::make_soft_renderer(window.handle());
    scene.upload(*renderer);
    for (int i = 0; i < 160; ++i) {
        sz::Keys keys;
        keys.fire = i % 40 == 1;  // past the opening scene, and shots
        keys.forward = i > 20 && i < 120;
        keys.turn_left = i > 60 && i < 80;
        keys.jump = i == 100;
        keys.stomp = i == 130;
        stage.battle.step(world, player, keys);
        stage.pose(player, player.position(), 1);
        scene.hear(static_cast<uint32_t>(i), i / 30.0);
        if (i % 40 != 39) continue;
        const sz::Camera camera =
            sz::camera_at({player.position().x, player.position().y, player.position().z + 90}, player.yaw(), -10);
        stage.flash(camera, 0.5f);
        scene.flares(camera, [&](const sz::Vec3& from, const sz::Vec3& to) { return world.ray(from, to) >= 1; });
        renderer->begin_frame(0);
        scene.draw(*renderer, camera, 160, 120, i / 30.0);
        sz::Image picture;
        renderer->end_frame(&picture);
    }
}

}  // namespace

RE_TEST(broken_files_made_up) {
    for (const Kind& kind : kinds()) {
        kind.read(kind.good);  // the good one reads
        hurt(kind.name, kind.good, rounds(3000), kind.read);
        check(true, std::string("damaged ") + kind.name);
    }
}

// A line of speech the mixer cannot play, its data damaged behind the header, ends at once: as long as its header says,
// it would hold the radio in silence.
RE_TEST(broken_files_speech_line) {
    const std::string game = temp_dir() + "slavezero-broken-speech";
    make_folder(game);
    make_folder(game + "/Data");
    const std::string path = game + "/Data/vo.zip";
    const Bytes line = small_sound(false);
    Bytes zip = zip_of({{"vo_line.wv2", line}});
    const auto write = [&] {
        std::ofstream(path, std::ios::binary | std::ios::trunc)
            .write(reinterpret_cast<const char*>(zip.data()), static_cast<std::streamsize>(zip.size()));
    };
    write();
    const float whole = sz::sound_seconds(game)("vo_line");
    check(whole > 0 && whole == static_cast<float>(sz::sound_seconds_of(line)), "the whole line");
    zip[30 + 11 + 100] ^= 0x40;  // behind the local header and the name, in the ADPCM data
    write();
    check(sz::sound_seconds(game)("vo_line") == 0, "a line that fails its CRC check is 0 s long");
    for (const std::string& made : {path, game + "/Data", game}) std::filesystem::remove(made);
}

RE_TEST(broken_files_of_noise) {
    std::mt19937 random(0xBAD);
    for (const Kind& kind : kinds())
        for (int round = 0; round < rounds(500); ++round) {
            // The first bytes of the good file, so that the noise gets past the check of the kind.
            Bytes bytes(kind.good.begin(), kind.good.begin() + static_cast<std::ptrdiff_t>(
                                                                   std::min<size_t>(random() % 9, kind.good.size())));
            for (auto n = random() % 300; n > 0; --n) bytes.push_back(static_cast<uint8_t>(random()));
            expect_answer(std::string("noise as ") + kind.name + " round " + std::to_string(round),
                          [&] { kind.read(bytes); });
        }
    check(true, "noise for every kind");
}

// Found by the cases above and pinned here, so that no seed is needed to find them again.
RE_TEST(broken_files_found) {
    const auto refused = [](const std::string& what, const std::function<void()>& read) {
        bool threw = false;
        try {
            read();
        } catch (const std::runtime_error&) {
            threw = true;
        }
        check(threw, what);
    };

    // Models in models, deeper than any stack: 16 bytes a level.
    Bytes nested;
    for (int i = 0; i < 100000; ++i) {
        Bytes head;
        made_up::add32(head, 100);
        made_up::add32(head, static_cast<uint32_t>(nested.size()));
        nested.insert(nested.begin(), head.begin(), head.end());
    }
    sz::Templates templates;
    refused("endlessly nested models", [&] { sz::read_templates(made_up::template_block(nested), templates); });

    // A vertex far out or nowhere would fill the grid of the world with cells.
    const float nowhere = std::nanf("");
    for (const float x : {1e30f, 1e6f, nowhere})
        refused("a face of " + std::to_string(x), [x] { sz::World({{0, 0, 0}, {x, 0, 0}, {0, 1e6f, 0}}); });
    const sz::World floor({{0, 0, 0}, {0, 100, 0}, {100, 0, 0}});
    float height = 0;
    check(!floor.floor(nowhere, 1e30f, 0, 10, height), "no floor nowhere");

    refused("a glyph outside every texture", [] { sz::read_font(bytes_of("16\n6\nA 2147483647 0 8\n")); });

    for (const bool wav : {true, false}) {
        Bytes fast = small_sound(wav);
        fast[wav ? 27 : 19] = 0x7F;  // the rate: the mixer adds to it
        refused("a sound faster than any file", [&] { sz::read_sound(fast); });
    }
    Bytes silent = small_sound(true);
    silent[40] = 0;  // no samples: nothing to copy
    check(sz::read_sound(silent).samples.empty(), "a sound without samples");
    Bytes halved = small_sound(true);
    halved[40] = 6;  // a left sample without its right one
    check(sz::read_sound(halved).samples.size() == 2, "a sound ends between two channels");

    // 192 frames of the largest picture are a little less than 4 GB: the sum of a 32 bit build started over.
    Bytes many;
    for (const uint32_t v : {2048u, 2048u, 256u, 0x208u}) made_up::add32(many, v);
    many.resize(16 + size_t{2048} * 2048 * 4);
    refused("a frame far behind the end of the picture", [&] { sz::read_tex(many, 192); });

    // "dir/b.txt" claims 200 MB for its 16 packed bytes.
    Bytes swollen(std::begin(made_up::kZip), std::end(made_up::kZip));
    const size_t second = 0x84 + 46 + 5 + 24;  // the directory, its first entry, the size of the second
    swollen[second + 3] = 0x0C;
    std::string said;
    try {
        sz::ZipArchive archive(temp_file("broken.zip", swollen));
        archive.read("dir/b.txt");
    } catch (const std::runtime_error& error) {
        said = error.what();
    }
    check(said.find("oversized") != std::string::npos, "a size no deflate stream reaches: " + said);

    sz::Save save;
    check(save.read(temp_file("broken.sav", small_save())), "the made-up saved game loads");
    for (const std::string arms :
         {"1e30 100 200 20 40 20 40", "100 2147483647 200 20 40 20 40", "100 100 -1 20 40 20 40"})
        check(!save.read(
                  temp_file("broken.sav", bytes_of("slavezero-save 1\nm01_a 0\n" + arms + " 0 0 0 0\n1 2 3 100\n0\n"))),
              "a saved game with " + arms);

    // Numbers of the tables: what is no number counts as 0, the others stay where a time in ticks can hold them.
    check(sz::text_number("1e39") == 1e6f && sz::text_number("-inf") == 0 && sz::text_number("nan") == 0 &&
              sz::text_number("9120") == 9120 && sz::trigger_number(-1) == 0,
          "numbers of a table");

    // Ten objects that each name the whole value block, ten animations that each name all turns: quadratic memory.
    Bytes objects(10 * 132, 0), body;
    made_up::add_record(body, 201, objects);
    made_up::add_record(body, 212, Bytes(400, 0));
    refused("objects that copy the values over and over", [&] { sz::read_region(made_up::records_file(body)); });
    Bytes name, table, model;
    made_up::add_name(name, "Wall");
    for (int i = 0; i < 10; ++i) {
        Bytes entry(128, 0);
        entry[48] = 4;  // turn keys
        table.insert(table.end(), entry.begin(), entry.end());
    }
    made_up::add_record(model, 102, name);
    made_up::add_record(model, 104, table);
    made_up::add_record(model, 105, Bytes(4 * 36, 0));
    refused("animations that copy the keys over and over",
            [&] { sz::read_templates(made_up::template_block(model), templates); });

    const std::string no_number = "Gamma=nan\r\nMusic Volume=nan\r\nMouse Sensitivity=nan\r\n";
    use_settings(bytes_of(no_number));
    check(sz::Settings::read(no_number).gamma == sz::Settings().gamma, "a gamma that is no number");
}

RE_TEST_DATA(broken_files_of_the_game) {
    const std::string data = game_dir + "/Data/";
    // Every `step`-th entry of an archive with this ending, read as it is and then damaged.
    const auto each = [&](const std::string& archive_path, const std::string& ending, size_t step, int count,
                          void (*read)(const Bytes&)) {
        sz::ZipArchive archive(archive_path);
        size_t found = 0;
        for (const sz::ZipEntry& entry : archive.entries()) {
            const std::string name = sz::lower(entry.name);
            if (name.size() < ending.size() || name.compare(name.size() - ending.size(), ending.size(), ending) != 0)
                continue;
            const Bytes good = archive.read(entry);
            const std::string what = archive_path + ": " + entry.name;
            try {
                read(good);  // nothing of the game is refused
            } catch (const std::exception& error) {
                check(false, what + ": " + error.what());
                continue;
            }
            if (found++ % step == 0) hurt(what, good, rounds(count), read);
        }
    };

    for (const std::string& mission : zips_in(game_dir + "/Missions")) {
        const std::string path = game_dir + "/Missions/" + mission;
        each(path, ".con", 40, 20, use_templates);
        each(path, ".reg", 40, 20, use_region);
        each(path, ".bp", 5, 50, use_blueprint);
    }
    each(data + "Gallery.zip", ".con", 25, 20, use_templates);
    each(data + "textures.zip", ".tex", 40, 30, use_tex);
    each(data + "dat.zip", ".dat", 1, 200, [](const Bytes& b) { sz::read_dat(b); });
    for (const char* sounds : {"audio.zip", "vo.zip"}) {
        each(data + sounds, ".wav", 100, 30, use_sound);
        each(data + sounds, ".wv2", 100, 30, use_sound);
    }
    const Bytes font = sz::read_file(data + "i_font_menu.txt");
    use_font(font);
    hurt("i_font_menu.txt", font, rounds(1000), use_font);
    const Bytes options = sz::read_file(game_dir + "/szOptions.ini");
    hurt("szOptions.ini", options, rounds(1000), use_settings);
    const Bytes tables = sz::read_file(data + "dat.zip");
    hurt("dat.zip", tables, rounds(200), use_zip);
    check(true, "damaged files of the game");
}

// A level and its scripts on damaged data: one mission archive or the tables of dat.zip, the rest as the game has it.
RE_TEST_DATA(broken_files_level) {
    const std::string root = temp_dir() + "broken-game";
    const std::string data = root + "/Data/", missions = root + "/Missions/";
    make_folder(root);
    make_folder(data);
    make_folder(missions);
    for (const char* file :
         {"textures.zip", "Gallery.zip", "dat.zip", "audio.zip", "vo.zip", "i_font_menu.txt", "i_font_mono.txt"})
        link_file(re::ci_path(game_dir + "/Data/" + file), data + file);

    // Levels with much of the scripts in them: the first, weather, a boss with scenes, the last.
    for (const std::string level : {"m01_a", "m03_c", "m08_c", "m15_c"}) {
        const std::string path = missions + level + ".zip";
        const auto good = entries_of(game_dir + "/Missions/" + level + ".zip");
        link_file(re::ci_path(game_dir + "/Missions/" + level + ".zip"), path);
        play_level(root, level);
        std::mt19937 random(0x1E7E1);
        for (int round = 0; round < rounds(8); ++round) {
            std::vector<std::pair<std::string, Bytes>> broken = good;
            for (auto n = random() % 3 + 1; n > 0; --n) {
                auto& [name, bytes] = broken[random() % broken.size()];
                if (ends_in(name, ".reg") && random() % 2)
                    damage_values(bytes, random);
                else if (ends_in(name, ".reg") || ends_in(name, ".con") || ends_in(name, ".bp"))
                    bytes = damaged(bytes, starts_of(bytes), random);
            }
            const Bytes zip = zip_of(broken);
            std::remove(path.c_str());  // a link to the game's own file: never write through it
            std::ofstream(path, std::ios::binary)
                .write(reinterpret_cast<const char*>(zip.data()), static_cast<std::streamsize>(zip.size()));
            expect_answer(level + " damaged, round " + std::to_string(round), [&] { play_level(root, level); });
        }
        std::remove(path.c_str());
    }

    const std::string level = "m01_a", path = missions + level + ".zip";
    link_file(re::ci_path(game_dir + "/Missions/" + level + ".zip"), path);
    const auto good = entries_of(game_dir + "/Data/dat.zip");
    std::mt19937 random(0x7AB1E);
    for (int round = 0; round < rounds(32); ++round) {
        std::vector<std::pair<std::string, Bytes>> broken = good;
        for (auto& [name, bytes] : broken)
            if (ends_in(name, ".dat")) bytes = damage_table(bytes, random);
        const Bytes zip = zip_of(broken);
        std::remove((data + "dat.zip").c_str());
        std::ofstream(data + "dat.zip", std::ios::binary)
            .write(reinterpret_cast<const char*>(zip.data()), static_cast<std::streamsize>(zip.size()));
        expect_answer("damaged tables, round " + std::to_string(round), [&] { play_level(root, level); });
    }
    std::remove((data + "dat.zip").c_str());
    check(true, "levels on damaged data");
}
