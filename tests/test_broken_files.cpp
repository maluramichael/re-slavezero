// Broken game files must end in an answer or in an exception with a message, never in a crash, a read out of bounds or
// a giant allocation. The cases change bytes at random places, always the same ones (seeded). They find most with the
// sanitizers (job "sanitizers" in .github/workflows/platforms.yml). SLAVEZERO_TEST_BROKEN_ROUNDS sets how often each
// file is changed.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <memory>
#include <new>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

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
#include "gfx/canvas.h"
#include "made_up.h"
#include "platform.h"
#include "re/test.h"
#include "scene/relief.h"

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

}  // namespace

RE_TEST(broken_files_made_up) {
    for (const Kind& kind : kinds()) {
        kind.read(kind.good);  // the good one reads
        hurt(kind.name, kind.good, rounds(3000), kind.read);
        check(true, std::string("damaged ") + kind.name);
    }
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
