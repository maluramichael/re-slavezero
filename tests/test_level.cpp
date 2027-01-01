// The level files, every mission of the game, and m01_a seen from where the camera of the original stood.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <iterator>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "assets/level.h"
#include "assets/menu_data.h"
#include "assets/zip.h"
#include "audio/audio.h"
#include "game/battle.h"
#include "game/collision.h"
#include "game/messages.h"
#include "made_up.h"
#include "platform.h"
#include "platform/bmp.h"
#include "platform/window.h"
#include "re/test.h"
#include "scene/flare.h"
#include "scene/scene.h"

using re::test::check;

namespace {

using made_up::Bytes, made_up::add32, made_up::add_float, made_up::add_name, made_up::add_record;
using made_up::one_region, made_up::one_template;

template <class F>
bool throws(F&& f) {
    try {
        f();
    } catch (const std::runtime_error&) {
        return true;
    }
    return false;
}

std::vector<std::string> missions(const std::string& game) {
    std::vector<std::string> out;
    for (const std::string& file : zips_in(game + "/Missions")) out.push_back(file.substr(0, file.size() - 4));
    return out;
}

bool ends_with(const std::string& text, const std::string& end) {
    return text.size() >= end.size() && sz::lower(text.substr(text.size() - end.size())) == end;
}

// The pictures tools/oracle.py took of the original: 32 bit BMP, 640x480, rows from the top.
sz::Image read_bmp(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    const std::vector<char> data{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    sz::Image out;
    if (data.size() != 54 + size_t{640} * 480 * 4) return out;
    out.width = 640;
    out.height = 480;
    out.pixels.resize(size_t{640} * 480);
    std::memcpy(out.pixels.data(), data.data() + 54, out.pixels.size() * 4);
    for (uint32_t& pixel : out.pixels) pixel &= 0xFFFFFF;
    return out;
}

// The camera the oracle logged with a picture: matrix with the columns right, up, forward (y up), position z up.
bool logged_camera(const std::string& run, const std::string& name, sz::Camera& out) {
    std::ifstream in(run + "/game.log");
    for (std::string line; std::getline(in, line);) {
        const size_t at = line.find("camera " + name + " ");
        if (at == std::string::npos) continue;
        std::istringstream values(line.substr(at + 8 + name.size()));
        std::string word;
        float c[16] = {};
        sz::Vec3 p;
        values >> p.x >> p.y >> p.z >> word;
        for (float& v : c) values >> v;
        if (!values) return false;
        out = {p, {c[0], c[8], c[4]}, {c[1], c[9], c[5]}, {c[2], c[10], c[6]}};
        return true;
    }
    return false;
}

struct Area {
    int left, top, right, bottom;
};

// Share of the pixels outside `left_out` where both pictures have nearly the same colour, in percent.
double same(const sz::Image& a, const sz::Image& b, const std::vector<Area>& left_out) {
    size_t all = 0, near_enough = 0;
    for (int y = 0; y < a.height; ++y)
        for (int x = 0; x < a.width; ++x) {
            bool skip = false;
            for (const Area& area : left_out)
                skip |= x >= area.left && x < area.right && y >= area.top && y < area.bottom;
            if (skip) continue;
            const uint32_t p = a.pixels[static_cast<size_t>(y) * a.width + x];
            const uint32_t q = b.pixels[static_cast<size_t>(y) * b.width + x];
            bool close = true;
            for (int shift = 0; shift <= 16; shift += 8)
                close &= std::abs(static_cast<int>(p >> shift & 255) - static_cast<int>(q >> shift & 255)) <= 16;
            ++all;
            near_enough += close;
        }
    return all ? 100.0 * static_cast<double>(near_enough) / static_cast<double>(all) : 0;
}

}  // namespace

RE_TEST(level_opacity_and_scroll) {
    sz::Track track;
    check(sz::track_opacity(track, 5) == 1, "opaque without keys");
    track.fades = {{0, 0, 0, 0.25f}, {120, 0, 0, 0.75f}};
    check(sz::track_opacity(track, 0) == 0.25f && sz::track_opacity(track, 200) == 0.75f, "the ends hold");
    check(sz::track_opacity(track, 60) == 0.5f, "flat tangents meet in the middle");
    track.fades[0].out = 1;
    check(sz::track_opacity(track, 60) == 0.625f, "the tangent bends the curve");
    check(sz::scroll_offset(0x408, 1536) == 0.5f && sz::scroll_offset(0x11, 64) == 0.25f &&
              sz::scroll_offset(0x20, 80) == 0.25f && sz::scroll_offset(0x485, 80) == 0,
          "three speeds, chosen by the flags");
}

RE_TEST(level_readers) {
    sz::Templates templates;
    Bytes con = one_template();
    const Bytes second = one_template();
    con.insert(con.end(), second.begin(), second.end());
    sz::read_templates(con, templates);
    check(templates.size() == 1 && templates.count("wall") == 1, "templates by name, the first one stays");
    const sz::Model& wall = templates["wall"];
    check(wall.vertices.size() == 3 && wall.corners.size() == 3 && wall.polygons.size() == 1, "one triangle");
    check(wall.polygons.size() == 1 && wall.polygons[0].texture == "brick" && wall.polygons[0].count == 3 &&
              wall.polygons[0].flags == (sz::kPolygonTwoSided | sz::kPolygonFullbright) && wall.corners[2].v == 2 &&
              wall.vertices[2].x == 2,
          "polygon, texture, corners");
    con.pop_back();
    check(throws([&] { sz::read_templates(con, templates); }), ".con cut off");

    Bytes reg = one_region();
    const sz::Region region = sz::read_region(reg);
    check(region.instances.size() == 1 && region.instances[0].name == "wall" && region.instances[0].shadow == 0 &&
              region.instances[0].flags == sz::kInstanceHidden && region.instances[0].matrix.m[12] == 5,
          "placed object");
    check(region.shadows.size() == 1 && region.shadows[0].width == 4 && region.shadows[0].height == 2 &&
              region.shadows[0].u[1] == 0.25f && region.shadows[0].v[3] == 0.875f && region.texels.size() == 8,
          "light map");
    const sz::Vec3 moved = sz::transform({1, 2, 3}, region.instances[0].matrix);
    check(moved.x == 6 && moved.y == 2 && moved.z == 3, "position in the last row");
    reg.pop_back();
    check(throws([&] { sz::read_region(reg); }), ".reg cut off");
}

RE_TEST_DATA(level_all_regions_and_textures_load) {
    size_t regions = 0;
    const std::vector<std::string> all = missions(game_dir);
    for (const std::string& mission : all) {
        sz::ZipArchive zip(game_dir + "/Missions/" + mission + ".zip");
        sz::Templates templates;
        for (const sz::ZipEntry& entry : zip.entries()) try {
                if (ends_with(entry.name, ".reg")) {
                    sz::read_region(zip.read(entry));
                    ++regions;
                } else if (ends_with(entry.name, ".con")) {
                    sz::read_templates(zip.read(entry), templates);
                }
            } catch (const std::runtime_error& error) {
                check(false, mission + "/" + entry.name + ": " + error.what());
            }
    }
    check(all.size() == 51 && regions > 500, std::to_string(all.size()) + " missions, " + std::to_string(regions));
    sz::ZipArchive textures(game_dir + "/Data/textures.zip");
    for (const sz::ZipEntry& entry : textures.entries()) try {
            if (ends_with(entry.name, ".tex")) sz::read_tex(textures.read(entry));
        } catch (const std::runtime_error& error) {
            check(false, entry.name + ": " + error.what());
        }
}

// Draws nothing, keeps what it is told to draw.
struct Recorder : sz::Renderer {
    std::vector<int> alphas;
    int brightest = 0;  // green of the light added to any corner
    int most_levels = 0;
    std::vector<sz::Vertex> corners;

    const char* name() const override { return "recorder"; }
    bool begin_frame(uint32_t) override { return true; }
    void draw(const sz::Triangle*, size_t) override {}
    int add_texture(int, int, const uint32_t*, int levels) override {
        most_levels = std::max(most_levels, levels);
        return textures_++;
    }
    void drop_textures() override { textures_ = 0; }
    void polygon(const sz::Vertex* vertices, int count, const sz::Surface& surface) override {
        alphas.push_back(surface.blend == sz::Blend::Opaque ? 255 : surface.alpha);
        corners.insert(corners.end(), vertices, vertices + count);
        for (int i = 0; i < count; ++i) brightest = std::max(brightest, static_cast<int>(vertices[i].add >> 8 & 255));
    }
    void picture(const sz::Image&) override {}
    void end_frame(sz::Image*) override {}

private:
    int textures_ = 0;
};

// What the menu scene draws `seconds` after the start.
Recorder menu_at(const sz::Scene& scene, Recorder recorder, double seconds) {
    const sz::Instance* eye = scene.find("menu_start_1");
    check(eye != nullptr, "a camera for the menu");
    if (eye) scene.draw(recorder, sz::camera_from(eye->matrix), 640, 480, seconds);
    return recorder;
}

// The numbers that come when a player stands at the object `name`, as the level's triggers send them.
std::vector<uint32_t> numbers_at(sz::Scene& scene, const std::string& name) {
    sz::Messages messages(scene.placed(), [&](const std::string& model) { return scene.model(model); });
    const sz::Instance* at = nullptr;
    for (const sz::Instance& instance : scene.placed())
        if (instance.object == name) at = &instance;
    check(at != nullptr, "no object " + name);
    if (!at) return {};
    const sz::Vec3 feet = {at->matrix.m[12], at->matrix.m[13], at->matrix.m[14]};
    return messages.step(&feet);
}

// A thunderstorm lights the level. A trigger switches it on: in m14_a the one the player starts in, in
// M07_B and m15_c one further on. The first mission has none.
RE_TEST_DATA(level_m14_a_lightning_lights_the_walls) {
    check(!sz::Scene(game_dir, "m01_a").lightning(), "a thunderstorm in m01_a");
    sz::Scene scene(game_dir, "m14_a");
    check(!scene.lightning(), "a thunderstorm before anything has happened");
    for (const uint32_t number : numbers_at(scene, "player_start_1")) scene.hear(number, 10);
    const sz::Lightning* storm = scene.lightning();
    if (!storm) return check(false, "no thunderstorm at the start of m14_a");
    sz::Vec3 colour;
    double second = 1.0 / 30 * 5;
    while (second < 60 && !sz::flash_at(*storm, second, colour)) second += 0.01;
    check(second >= storm->least && second < 60, "second flash after " + std::to_string(second) + " s");
    Recorder empty;
    scene.upload(empty);
    const sz::Vec3 middle = scene.middle();
    const auto brightest = [&](double seconds) {
        Recorder recorder = empty;
        for (int quarter = 0; quarter < 4; ++quarter)
            scene.draw(recorder, sz::camera_at(middle, 90.0f * static_cast<float>(quarter), -30), 640, 480, seconds);
        return recorder.brightest;
    };
    const int before = brightest(9.999), during = brightest(10);
    check(before == 0 && during >= 178,
          "brightest corner " + std::to_string(before) + " without, " + std::to_string(during) + " in the flash");
}

// In m15_c the player starts inside the trigger of the boss fight, so only M07_B stays dark after the first step.
RE_TEST_DATA(level_triggers_switch_the_lightning_on) {
    const struct {
        const char *mission, *trigger;
        bool at_start;
    } cases[] = {{"M07_B", "h_weather_b2", false}, {"m15_c", "h_trigger_boss_start", true}};
    for (const auto& at : cases) {
        const std::string mission = at.mission;
        sz::Scene scene(game_dir, mission);
        check(!scene.lightning(), mission + ": a thunderstorm before anything has happened");
        if (!at.at_start) {
            for (const uint32_t number : numbers_at(scene, "player_start_1")) scene.hear(number, 0);
            check(!scene.lightning(), mission + ": a thunderstorm at the start");
        }
        for (const uint32_t number : numbers_at(scene, at.trigger)) scene.hear(number, 5);
        check(scene.lightning() != nullptr, mission + ": the trigger switched no thunderstorm on");
    }
}

// One of four thunders with each flash, at once when the storm comes on. One that was missed (the game stood) is
// not made up for.
RE_TEST_DATA(level_m14_a_thunder_with_each_flash) {
    sz::Scene quiet(game_dir, "m01_a");
    check(!quiet.thunder(10), "thunder in m01_a");
    sz::Scene scene(game_dir, "m14_a");
    for (const uint32_t number : numbers_at(scene, "player_start_1")) scene.hear(number, 10);
    const sz::Lightning* storm = scene.lightning();
    if (!storm) return check(false, "no thunderstorm at the start of m14_a");
    sz::Audio audio(game_dir);
    std::set<std::string> heard;
    double bright = -1;  // the last bright picture: a flash has several, a pause is a second at least
    int flashes = 0, thunders = 0;
    for (int step = 0; step < 30 * 3600; ++step) {
        const double seconds = step / 30.0;
        sz::Vec3 colour;
        const bool flash = sz::flash_at(*storm, seconds + 0.001, colour);
        const char* thunder = scene.thunder(10 + seconds + 0.001);
        const bool begins = flash && (bright < 0 || seconds - bright > 0.5);
        if (begins) ++flashes;
        if (thunder) ++thunders;
        if ((thunder != nullptr) != begins)
            return check(false, "flash and thunder apart after " + std::to_string(seconds) + " s");
        if (thunder && heard.insert(thunder).second) check(audio.sound(thunder) != nullptr, thunder);
        if (flash) bright = seconds;
    }
    check(flashes > 10 && thunders == flashes, std::to_string(flashes) + " flashes in an hour");
    check(heard.size() == 4, std::to_string(heard.size()) + " different thunders");
    check(!scene.thunder(10 + 2 * 3600.0 + 1.5), "thunder for a flash long gone");
}

// The drops fall where the camera looks, wherever it turns, and run out when the rain stops.
RE_TEST(level_rain_falls_where_the_camera_looks) {
    sz::RainSetting setting;
    setting.drops = 100;
    setting.more = 10;
    setting.from = 10;
    setting.to = 400;
    setting.fall = 35;
    sz::Rain rain;
    const sz::Model model;
    const auto seen = [&](const sz::Camera& camera) {
        std::vector<sz::Puff> drops;
        rain.puffs(model, 1, drops);
        size_t out = 0;
        for (const sz::Puff& drop : drops) {
            const float* m = drop.place.m;
            const sz::Vec3 to = {m[12] - camera.position.x, m[13] - camera.position.y, m[14] - camera.position.z};
            const auto along = [&](const sz::Vec3& axis) { return to.x * axis.x + to.y * axis.y + to.z * axis.z; };
            const float ahead = along(camera.forward);
            if (ahead > 0 && std::abs(along(camera.right)) <= ahead * 1.21f) ++out;
        }
        return out;
    };
    rain.step(sz::camera_at({}, 0, 0));
    check(rain.drops() == 0, "drops before it rains");
    rain.start(setting);
    const sz::Camera ahead = sz::camera_at({1000, 2000, 300}, 30, 0), behind = sz::camera_at({1000, 2000, 300}, 210, 0);
    for (int i = 0; i < 9; ++i) rain.step(ahead);
    check(rain.drops() == 90, std::to_string(rain.drops()) + " drops after 9 steps");
    for (int i = 0; i < 300; ++i) {
        rain.step(ahead);
        if (rain.drops() > 100) return check(false, "too many drops");
    }
    check(seen(ahead) >= 80, std::to_string(seen(ahead)) + " drops in view");
    std::vector<sz::Puff> before, after;
    rain.puffs(model, 0, before);
    rain.puffs(model, 1, after);
    const float fallen = before.at(0).place.m[14] - after.at(0).place.m[14];
    check(fallen >= 28 && fallen <= 42, "a drop falls " + std::to_string(fallen) + " in a step");
    rain.step(behind);
    check(seen(behind) >= 80, std::to_string(seen(behind)) + " drops in view after turning round");
    rain.stop();
    check(!rain.on(), "still raining");
    for (int i = 0; i < 100; ++i) rain.step(behind);
    check(rain.drops() == 0, std::to_string(rain.drops()) + " drops long after the rain");
}

// The start of m03_a and m14_a switches the rain on, number 161 of m03_a off again. The first mission has none.
RE_TEST_DATA(level_weather_objects_switch_the_rain) {
    sz::Scene dry(game_dir, "m01_a");
    for (const uint32_t number : numbers_at(dry, "player_start_1")) dry.hear(number, 0);
    check(!dry.rain().on(), "rain in m01_a");
    for (const char* mission : {"m03_a", "m14_a"}) {
        sz::Scene scene(game_dir, mission);
        check(!scene.rain().on(), std::string(mission) + ": rain before anything has happened");
        for (const uint32_t number : numbers_at(scene, "player_start_1")) scene.hear(number, 0);
        check(scene.rain().on(), std::string(mission) + ": no rain at the start");
        Recorder empty;
        scene.upload(empty);
        const sz::Camera camera = sz::camera_at(scene.middle(), 0, 0);
        const size_t faces = scene.faces();
        for (int i = 0; i < 60; ++i) scene.rainfall(camera);
        std::vector<sz::Puff> drops;
        scene.raindrops(1, drops);
        // Seen from the front: its triangle has a width across the view.
        const sz::Model& drop = scene.model("e_raindrop")->children.empty() ? *scene.model("e_raindrop")
                                                                            : scene.model("e_raindrop")->children[0];
        float left = 0, right = 0;
        for (const sz::Vec3& corner : drop.vertices) {
            const float* m = drops.at(0).place.m;
            const float x = corner.x * m[0] + corner.y * m[4], y = corner.x * m[1] + corner.y * m[5];
            const float across = x * camera.right.x + y * camera.right.y;
            left = std::min(left, across);
            right = std::max(right, across);
        }
        check(right - left > 0.5f, std::string(mission) + ": a drop " + std::to_string(right - left) + " wide");
        scene.puffs(drops);
        check(drops.size() >= 10 && scene.faces() == faces + drops.size(),
              std::string(mission) + ": " + std::to_string(drops.size()) + " drops drawn");
    }
    sz::Scene scene(game_dir, "m03_a");
    scene.hear(4100, 0);
    scene.hear(5900, 0);  // leaves the rain as it is
    check(scene.rain().on(), "rain stopped by an object that leaves it");
    scene.hear(161, 0);
    check(!scene.rain().on(), "rain after it was switched off");
}

// A mission starts without its sky; word 18 of a weather object switches it on (0), off (1) or leaves it. 4300 of m03_c
// reaches one that switches it on and one that switches it off: it shows.
RE_TEST_DATA(level_weather_objects_switch_the_sky) {
    sz::Scene scene(game_dir, "m01_a");
    check(scene.sky(), "no sky in a level that is only looked at");
    Recorder empty;
    scene.upload(empty);
    const auto drawn = [&] {
        Recorder recorder = empty;
        for (int quarter = 0; quarter < 4; ++quarter)
            scene.draw(recorder, sz::camera_at(scene.middle(), 90.0f * static_cast<float>(quarter), 30), 640, 480);
        return recorder.alphas.size();
    };
    const size_t with = drawn();
    scene.sky(false);
    const size_t without = drawn();
    check(without < with, std::to_string(without) + " polygons without the sky, " + std::to_string(with) + " with it");
    for (const uint32_t number : numbers_at(scene, "player_start_1")) scene.hear(number, 0);
    check(scene.sky() && drawn() == with, "no sky at the start of m01_a");

    sz::Scene train(game_dir, "M07_C");
    train.sky(false);
    train.hear(4110, 0);
    check(train.sky(), "no sky after 4110 of M07_C");
    train.hear(5107, 0);
    check(!train.sky(), "still a sky after 5107 of M07_C");

    sz::Scene lab(game_dir, "m03_c");
    lab.sky(false);
    lab.hear(4267, 0);
    check(!lab.sky(), "a sky from an object that leaves it");
    lab.hear(4300, 0);
    check(lab.sky(), "no sky after 4300 of m03_c");
    lab.hear(4267, 0);
    check(lab.sky(), "the sky gone by an object that leaves it");
}

// The textures bring their smaller levels along: windows seen at a flat angle stop flickering.
RE_TEST_DATA(level_textures_have_smaller_levels) {
    sz::Scene scene(game_dir, "m01_a");
    Recorder recorder;
    scene.upload(recorder);
    check(recorder.most_levels >= 7, "most levels of a texture " + std::to_string(recorder.most_levels));
}

// Neon signs flicker: opacity keys of their models (record 110).
RE_TEST_DATA(level_m01_a_signs_flicker) {
    sz::Scene scene(game_dir, "m01_a");
    Recorder empty;
    scene.upload(empty);
    const sz::Instance* sign = scene.find("sign_klieg_live");
    if (!sign) return check(false, "no sign in m01_a");
    const auto alphas = [&](double seconds) {  // of everything seen around the sign, from both sides
        Recorder recorder = empty;
        const float x = sign->matrix.m[12], y = sign->matrix.m[13], z = sign->matrix.m[14];
        scene.draw(recorder, sz::camera_at({x - 100, y, z}, 0, 0), 640, 480, seconds);
        scene.draw(recorder, sz::camera_at({x + 100, y, z}, 180, 0), 640, 480, seconds);
        std::sort(recorder.alphas.begin(), recorder.alphas.end());
        return recorder.alphas;
    };
    const std::vector<int> start = alphas(0), later = alphas(1);
    check(!start.empty() && start != later, "the opacity stands still");
    check(alphas(600) != alphas(601), "the flicker does not start over");
}

// Object flag 0x8: the texture wanders down once in 1024 ticks of 1/120 s.
RE_TEST_DATA(level_menu_water_wanders) {
    sz::Scene scene(game_dir, "m00_startup", "r_startup_menu");
    Recorder empty;
    scene.upload(empty);
    const std::vector<sz::Vertex> start = menu_at(scene, empty, 0).corners,
                                  later = menu_at(scene, empty, 512.0 / 120).corners;
    size_t wandered = 0;
    for (const sz::Vertex& a : start)
        for (const sz::Vertex& b : later)
            if (a.x == b.x && a.y == b.y && a.u == b.u && std::abs(a.v - b.v - 0.5f) < 0.001f) {
                ++wandered;
                break;
            }
    check(wandered > 0, "no texture wanders");
}

// The mech is lit by the light map under it (message 0x40a of the original).
RE_TEST_DATA(level_floor_light_at_the_start_of_m01_a) {
    const sz::Scene scene(game_dir, "m01_a");
    uint32_t floor = 0;
    check(scene.floor_light({1247, -2896, 238}, floor), "a lit floor under the start");
    check(floor == 0x312110, "its colour " + std::to_string(floor));
    check(!scene.floor_light({1247, -2896, -5000}, floor), "none below everything");
}

// A lamp's flare in the lens by the numbers of the original: how strong it is and where its ghosts lie.
RE_TEST(level_lens_flare_of_a_lamp) {
    sz::Lamp lamp;
    lamp.flags = sz::kLampSpot | sz::kLampGlow | sz::kLampGhosts;
    lamp.reach = 400;
    lamp.power = 1;
    lamp.outer = 1;
    lamp.colour = {0.5f, 1, 0.5f};
    const sz::Camera camera = sz::camera_at({0, 0, 0}, 0, 0);
    // Its z axis points along x, away from the camera: that is the side the original sees it from.
    sz::Matrix place;
    const float axes[] = {0, 1, 0, 0, 0, 0, 1, 0, 1, 0, 0, 0, 100, 0, 0, 1};
    std::copy(std::begin(axes), std::end(axes), place.m);
    const auto strength = [&] { return sz::flare_strength(lamp, place, camera); };
    check(std::abs(strength() - 0.75f) < 1e-6f, "a quarter of the range away");
    place.m[12] = 401;
    check(strength() == 0, "out of range");
    place.m[12] = -100;
    check(strength() == 0, "behind the camera");
    place.m[12] = 100;
    place.m[13] = 106;
    check(strength() > 0, "just outside the view, its ball still touches it");
    place.m[13] = 108;
    check(strength() == 0, "outside the view");
    place.m[13] = 0;
    place.m[8] = -1;
    check(strength() == 0, "a spot that shines the other way");
    lamp.flags &= ~sz::kLampSpot;
    check(strength() > 0, "any other lamp shines all around");
    place.m[8] = 1;

    std::vector<sz::Ghost> ghosts = sz::flare_ghosts(lamp, 0.5f, 0.1f, 0.3f);
    if (ghosts.size() != 10) return check(false, "a glow and nine ghosts");
    check(ghosts[0].frame == 0 && ghosts[0].x == 0.1f && ghosts[0].y == 0.3f && ghosts[0].opacity == 0.5f,
          "the glow is where the lamp is");
    check(ghosts[1].frame == 2 && std::abs(ghosts[1].x - 0.2f) < 1e-6f && std::abs(ghosts[1].y - 0.35f) < 1e-6f &&
              std::abs(ghosts[1].opacity - 0.2f) < 1e-6f && ghosts[1].size == 0.15f,
          "the first ring a quarter of the way to the middle");
    check(ghosts[1].color.y == 0.9f && ghosts[4].color.y == 1, "coloured by the lamp, up to white");
    check(std::abs(ghosts[9].x - 1.2f) < 1e-6f && std::abs(ghosts[9].y - 0.85f) < 1e-6f, "the last one far beyond it");
    lamp.flags = sz::kLampGlow;
    check(sz::flare_ghosts(lamp, 1, 0, 0).size() == 1, "a glow alone");
    lamp.flags = 0x102;
    check(strength() == 0 && sz::flare_ghosts(lamp, 1, 0, 0).empty(), "most lamps have no flare");
}

// The six lamps over the street behind the gate of m01_b glow yellow, as long as no wall stands in between.
RE_TEST_DATA(level_m01_b_street_lamps_glow) {
    sz::Scene scene(game_dir, "m01_b");
    Recorder recorder;
    scene.upload(recorder);
    const sz::Camera camera = sz::camera_at({-464, 1500, 470}, -90, 0);
    const auto drawn = [&] {
        Recorder now = recorder;
        scene.draw(now, camera, 640, 480);
        return now.alphas.size();
    };
    const size_t dark = drawn();
    scene.flares(camera, [](const sz::Vec3&, const sz::Vec3&) { return true; });
    check(scene.flaring() == 6, "lamps that glow: " + std::to_string(scene.flaring()));
    check(drawn() == dark + 6, "each is one more thing to draw");
    scene.flares(camera, [](const sz::Vec3&, const sz::Vec3&) { return false; });
    check(scene.flaring() == 0 && drawn() == dark, "none behind a wall");

    // Two lamps at a generator have the script zdestructible. The autopilot would shoot at them for good.
    const sz::Scene played(game_dir, "m01_b", "", sz::battle_moves);
    bool known = false, target = false;
    for (const sz::Instance& instance : played.placed()) known |= instance.name == "l_generator_02_flash";
    for (const sz::Instance& instance : played.moving()) target |= instance.name == "l_generator_02_flash";
    check(known && !target, "a lamp is no target");
}

// How the original lights a point: by the angle, falling off from near to far and at the rim of a cone.
RE_TEST(level_lamp_light) {
    sz::Model part;
    part.lamp.flags = sz::kLampPoint;
    part.lamp.full = 10;
    part.lamp.reach = 30;
    part.lamp.power = 2;
    part.lamp.colour = {1, 0.5f, 0};
    part.tracks["blink"].length = 10;
    part.tracks["blink"].fars = {{0, 0, 0, 30}, {10, 0, 0, 50}};
    sz::Matrix place;
    place.m[14] = 20;
    const auto red = [](const sz::Lamp& lamp, const sz::Vec3& at, bool two_sided = false) {
        return sz::lamp_light(lamp, at, {0, 0, 1}, two_sided).x;
    };
    const auto near_to = [](float a, float b) { return std::abs(a - b) < 0.001f; };
    sz::Lamp lamp = sz::lamp_at(part, place, "", 0, true);
    check(near_to(red(lamp, {0, 0, 12}), 2) && near_to(red(lamp, {0, 0, 0}), 1), "full up to near, half way half");
    check(near_to(sz::lamp_light(lamp, {0, 0, 0}, {0, 0, 1}, false).y, 0.5f), "in its colour");
    check(red(lamp, {0, 0, -11}) == 0, "nothing past far");
    check(red(lamp, {0, 0, 30}) == 0 && red(lamp, {0, 0, 30}, true) > 0, "from behind only what has two sides");
    lamp = sz::lamp_at(part, place, "blink", 10, false);
    check(near_to(lamp.reach, 50), "its keys change it");
    lamp = sz::lamp_at(part, place, "", 0, true);
    lamp.flags = sz::kLampSpot;
    lamp.inner = 0.2f;
    lamp.outer = 0.6f;
    lamp.ahead = {0, 0, 1};
    check(near_to(red(lamp, {0, 0, 0}), 1), "inside the cone");
    check(red(lamp, {20, 0, 0}) == 0, "outside of it nothing");
}

RE_TEST_DATA(level_every_mission_builds) {
    for (const std::string& mission : missions(game_dir)) try {
            const sz::Scene scene(game_dir, mission);
            std::printf("  %s: %zu faces, %zu names without a model\n", mission.c_str(), scene.faces(),
                        scene.missing().size());
            check(scene.faces() > 0, mission + ": nothing to draw");
        } catch (const std::runtime_error& error) {
            check(false, mission + ": " + error.what());
        }
}

// The player's mech alone, far below the level and on a floor without light: how many of its pixels are brighter
// than `bright`, with or without a weapon in the hand. `picture` gets the frame.
size_t mech_pixels(const std::string& game, const char* gun, int bright, sz::Image& picture, float recoil = 0,
                   const char* jets = nullptr) {
    sz::Window window(L"test", 640, 480);
    window.pump();
    const auto renderer = sz::make_soft_renderer(window.handle());
    sz::Scene scene(game, "m01_a");
    const int mech = scene.spawn("a_slave0_live");
    const int weapon = scene.spawn("w_avenger_gun");
    const int flames = scene.spawn("a_slave0_jets");
    scene.upload(*renderer);
    const sz::Vec3 feet = {1247, -2896, -100000};
    const sz::Camera camera = sz::camera_at({feet.x - 90, feet.y, feet.z + 45}, 0, 0);
    const auto frame = [&] {
        sz::Image image;
        if (renderer->begin_frame(0)) {
            scene.draw(*renderer, camera, 640, 480);
            renderer->end_frame(&image);
        }
        return image;
    };
    const sz::Image empty = frame();
    sz::Matrix place;
    place.m[12] = feet.x;
    place.m[13] = feet.y;
    place.m[14] = feet.z;
    if (gun) scene.hold(mech, "a_slave0_live_point_weap_master", weapon);
    if (jets) scene.hold(mech, "a_slave0_live_point_jets_master", flames, jets, 17);
    const sz::Overlay over{"slave0_fireweap_type1_fire1", "a_slave0_live_body_torso", 18, recoil};
    scene.pose(mech, place, "", 0, true, {}, over);
    scene.light(mech, 0);
    picture = frame();
    size_t count = 0;
    for (size_t i = 0; i < picture.pixels.size() && i < empty.pixels.size(); ++i)
        count += picture.pixels[i] != empty.pixels[i] && static_cast<int>(picture.pixels[i] >> 8 & 255) > bright;
    return count;
}

// The original adds a white light from the left of the camera: the armour plates stay bright on a black floor.
RE_TEST_DATA(level_mech_plates_shine) {
    sz::Image picture;
    const size_t bright = mech_pixels(game_dir, nullptr, 120, picture);
    check(bright > 500, "bright pixels of the mech " + std::to_string(bright));
}

RE_TEST_DATA(level_mech_holds_its_weapon) {
    sz::Image empty_handed, armed;
    mech_pixels(game_dir, nullptr, 0, empty_handed);
    mech_pixels(game_dir, "w_avenger_gun", 0, armed);
    size_t changed = 0;
    for (size_t i = 0; i < armed.pixels.size() && i < empty_handed.pixels.size(); ++i)
        changed += armed.pixels[i] != empty_handed.pixels[i];
    check(changed > 200 && changed < 20000, "the gun is on the picture, pixels " + std::to_string(changed));
}

RE_TEST_DATA(level_mech_arm_recoils_over_the_walk) {
    sz::Image still, fired;
    mech_pixels(game_dir, "w_avenger_gun", 0, still);
    mech_pixels(game_dir, "w_avenger_gun", 0, fired, 1);
    size_t changed = 0;
    for (size_t i = 0; i < fired.pixels.size() && i < still.pixels.size(); ++i)
        changed += fired.pixels[i] != still.pixels[i];
    check(changed > 100, "the firing animation moves the arm, pixels " + std::to_string(changed));
}

// The flames on its back, in the middle of a strafe: bright pixels below the jets.
RE_TEST_DATA(level_mech_jets_burn) {
    sz::Image off, on;
    mech_pixels(game_dir, nullptr, 150, off, 0, "slave0_hide");
    const size_t lit = mech_pixels(game_dir, nullptr, 150, on, 0, "slave0_strafe_right_apex");
    size_t changed = 0;
    for (size_t i = 0; i < on.pixels.size() && i < off.pixels.size(); ++i) changed += on.pixels[i] != off.pixels[i];
    check(lit > 0 && changed > 500, "the flames are on the picture, pixels " + std::to_string(changed));
}

RE_TEST_DATA(level_frame_times) {
    const bool benchmark = std::getenv("SLAVEZERO_BENCHMARK") != nullptr;
    sz::Window window(L"test", 640, 480);
    window.pump();
    sz::DrawCounts counts;
    std::string error;
    auto renderer = sz::make_d3d9_renderer(window.handle(), error);
    if (!renderer) {
        if (benchmark) return check(false, error);
        renderer = sz::make_soft_renderer(window.handle());
    }
    std::printf("  renderer: %s\n", renderer->name());
    if (benchmark) renderer->count_draws(&counts);
    using Clock = std::chrono::steady_clock;
    const auto ms_since = [](Clock::time_point begin) {
        return std::chrono::duration<double, std::milli>(Clock::now() - begin).count();
    };
    struct View {
        const char* mission;
        int yaw;
        double draw_ms;
    };
    enum class Capture { Skip, Compare };
    std::vector<View> views;
    const auto measure = [&](const sz::Scene& scene, const char* mission, int yaw, int frames, Capture capture_mode) {
        const sz::Instance* start = scene.find("player_start_1");
        if (!start) throw std::runtime_error(std::string(mission) + ": no start");
        const sz::Vec3 eye = {start->matrix.m[12], start->matrix.m[13], start->matrix.m[14] + 60};
        const sz::Camera camera = sz::camera_at(eye, static_cast<float>(yaw), 0);
        std::vector<double> frame_ms, draw_ms;
        for (int i = benchmark ? -10 : 0; i < frames; ++i) {
            window.pump();
            counts = {};
            const auto begin = Clock::now();
            if (!renderer->begin_frame(0)) throw std::runtime_error("no frame");
            const auto drawing = Clock::now();
            scene.draw(*renderer, camera, 640, 480);
            const double draw = ms_since(drawing);
            renderer->end_frame();
            const double frame = ms_since(begin);
            if (i < 0) continue;
            frame_ms.push_back(frame);
            draw_ms.push_back(draw);
        }
        std::sort(frame_ms.begin(), frame_ms.end());
        std::sort(draw_ms.begin(), draw_ms.end());
        const auto median = [](const std::vector<double>& values) {
            return (values[(values.size() - 1) / 2] + values[values.size() / 2]) / 2;
        };
        const size_t p99 = (99 * frame_ms.size() + 99) / 100 - 1;
        std::printf("  %s yaw %3d, %d frames: frame %.2f / %.2f ms, draw %.2f / %.2f ms, %zu calls, %zu vertices\n",
                    mission, yaw, frames, median(frame_ms), frame_ms[p99], median(draw_ms), draw_ms[p99], counts.calls,
                    counts.vertices);
        if (capture_mode == Capture::Compare) {
            const auto capture = [&] {
                sz::Image image;
                if (!renderer->begin_frame(0)) throw std::runtime_error("no frame for capture");
                scene.draw(*renderer, camera, 640, 480);
                renderer->end_frame(&image);
                return image;
            };
            check(counts.calls > 0 && counts.vertices >= 3 * counts.calls, "Direct3D draw counts");
            const auto image = capture();
            renderer->count_draws(nullptr);
            const auto plain = capture();
            renderer->count_draws(&counts);
            check(image.width == plain.width && image.height == plain.height && image.pixels == plain.pixels,
                  "draw counters preserve the picture");
            const std::string path = std::string("perf-") + mission + "-" + std::to_string(yaw) + ".bmp";
            check(!image.pixels.empty() &&
                      sz::write_bmp({path.begin(), path.end()}, image.width, image.height, image.pixels.data()),
                  "save " + path);
        }
        return median(draw_ms);
    };
    for (const char* mission : {"m01_a", "m15_a", "M07_C"}) {
        sz::Scene scene(game_dir, mission);
        scene.upload(*renderer);
        for (int yaw = 0; yaw < 360; yaw += 45)
            views.push_back({mission, yaw, measure(scene, mission, yaw, benchmark ? 10 : 5, Capture::Skip)});
    }
    if (!benchmark) return;
    const auto extremes = std::minmax_element(views.begin(), views.end(),
                                              [](const View& a, const View& b) { return a.draw_ms < b.draw_ms; });
    for (const auto view : {extremes.first, extremes.second}) {
        sz::Scene scene(game_dir, view->mission);
        scene.upload(*renderer);
        measure(scene, view->mission, view->yaw, 200, Capture::Compare);
    }
}

// The camera stands where the original had it. Left out: what only the running game shows (mech, display, the
// explosion) and the animated neon sign.
RE_TEST_CASE_(level_m01_a_like_original, true, SLAVEZERO_ORACLE) {
    const std::string run = std::string(SLAVEZERO_ORACLE) + "/m01_a-1";
    sz::Window window(L"test", 640, 480);
    window.pump();
    const auto renderer = sz::make_soft_renderer(window.handle());
    sz::Scene scene(game_dir, "m01_a");
    scene.upload(*renderer);
    const std::vector<Area> hud = {{0, 330, 140, 480}, {520, 405, 640, 480}, {200, 180, 440, 480}};
    for (const char* name : {"start", "walked"}) {
        const sz::Image original = read_bmp(run + "/" + name + ".bmp");
        sz::Camera camera;
        check(!original.pixels.empty() && logged_camera(run, name, camera),
              std::string(name) + ": picture and camera of the original (tools/oracle.py m01_a)");
        if (original.pixels.empty()) return;
        std::vector<Area> left_out = hud;
        if (std::string(name) == "walked") left_out.push_back({0, 140, 200, 420});
        const auto picture = [&](const sz::Camera& from) {
            sz::Image image;
            if (renderer->begin_frame(0)) {
                scene.draw(*renderer, from, 640, 480);
                renderer->end_frame(&image);
            }
            return image;
        };
        const sz::Image engine = picture(camera);
        if (engine.width != 640) return check(false, "no picture");
        sz::Camera moved = camera;
        moved.position.x += 20;
        const double right = same(engine, original, left_out), wrong = same(picture(moved), original, left_out);
        std::printf("  m01_a %s: %.1f %% like the original, %.1f %% from 20 units aside\n", name, right, wrong);
        check(right >= 98.5 && right > wrong + 10, std::string(name) + ": " + std::to_string(right));
    }
}

// From a place in a gap between two regions of m01_a the original draws neither the next street nor the tower in it,
// its list does not name them; a step further on, in the region of that street, both are there.
RE_TEST_CASE_(level_draws_only_the_regions_the_original_draws, true, SLAVEZERO_ORACLE) {
    const std::string run = std::string(SLAVEZERO_ORACLE) + "/m01_a_sight-1";
    sz::Window window(L"test", 640, 480);
    window.pump();
    const auto renderer = sz::make_soft_renderer(window.handle());
    sz::Scene scene(game_dir, "m01_a");
    scene.upload(*renderer);
    const std::vector<Area> hud = {{0, 355, 140, 480}, {520, 405, 640, 480}, {310, 230, 332, 250}};
    for (const char* name : {"behind_the_gap", "past_the_gap"}) {
        const sz::Image original = read_bmp(run + "/" + name + ".bmp");
        sz::Camera camera;
        check(!original.pixels.empty() && logged_camera(run, name, camera),
              std::string(name) + ": picture and camera of the original (tools/oracle.py m01_a_sight)");
        if (original.pixels.empty()) return;
        sz::Image engine;
        if (renderer->begin_frame(0)) {
            scene.draw(*renderer, camera, 640, 480);
            renderer->end_frame(&engine);
        }
        if (engine.width != 640) return check(false, "no picture");
        // Left out: the foot soldier of the running game and the animated neon sign.
        std::vector<Area> left_out = hud;
        left_out.push_back({90, 290, 140, 355});
        left_out.push_back({550, 20, 620, 195});
        const double share = same(engine, original, left_out);
        std::printf("  m01_a %s: %.1f %% like the original\n", name, share);
        check(share >= 98, std::string(name) + ": " + std::to_string(share));
    }
}

// A skyline beside the level is a region like any other: in a street of m01_b that lists it, its blue tower stands
// before buildings that are further away.
RE_TEST_CASE_(level_draws_the_skyline_like_a_region, true, SLAVEZERO_ORACLE) {
    const std::string run = std::string(SLAVEZERO_ORACLE) + "/m01_b_sight-1";
    sz::Window window(L"test", 640, 480);
    window.pump();
    const auto renderer = sz::make_soft_renderer(window.handle());
    sz::Scene scene(game_dir, "m01_b");
    scene.upload(*renderer);
    const sz::Image original = read_bmp(run + "/skyline.bmp");
    sz::Camera camera;
    check(!original.pixels.empty() && logged_camera(run, "skyline", camera),
          "picture and camera of the original (tools/oracle.py m01_b_sight)");
    if (original.pixels.empty()) return;
    sz::Image engine;
    if (renderer->begin_frame(0)) {
        scene.draw(*renderer, camera, 640, 480);
        renderer->end_frame(&engine);
    }
    if (engine.width != 640) return check(false, "no picture");
    // Left out: the display, and the lamp at the right whose glow only the running game draws here.
    const std::vector<Area> left_out = {
        {0, 355, 140, 480}, {520, 405, 640, 480}, {310, 230, 332, 250}, {410, 90, 465, 165}};
    const double share = same(engine, original, left_out);
    std::printf("  m01_b skyline: %.1f %% like the original\n", share);
    check(share >= 98, std::to_string(share));
}

// From over the water the original draws the camera's region alone: none of the cars and figures in the streets ahead,
// whose regions that one does not list. The engine shows them at their places as the game does.
RE_TEST_CASE_(level_draws_no_figure_outside_the_drawn_regions, true, SLAVEZERO_ORACLE) {
    const std::string run = std::string(SLAVEZERO_ORACLE) + "/m01_a_sight-1";
    sz::Window window(L"test", 640, 480);
    window.pump();
    const auto renderer = sz::make_soft_renderer(window.handle());
    sz::Scene scene(game_dir, "m01_a", "", sz::battle_moves);
    std::vector<std::pair<int, sz::Matrix>> figures;
    for (size_t i = 0; i < scene.moving().size(); ++i) {
        const sz::Instance& it = scene.moving()[i];
        const bool hidden = (it.flags & sz::kInstanceHidden) != 0;
        if (!hidden && scene.actor_of(i) < 0 && scene.model(it.name))
            figures.emplace_back(scene.spawn(it.name), it.matrix);
    }
    scene.upload(*renderer);
    for (const auto& figure : figures) scene.pose(figure.first, figure.second, "", 0, true);
    const sz::Image original = read_bmp(run + "/over_the_water.bmp");
    sz::Camera camera;
    check(!original.pixels.empty() && logged_camera(run, "over_the_water", camera),
          "picture and camera of the original (tools/oracle.py m01_a_sight)");
    if (original.pixels.empty()) return;
    sz::Image engine;
    if (renderer->begin_frame(0)) {
        scene.draw(*renderer, camera, 640, 480);
        renderer->end_frame(&engine);
    }
    if (engine.width != 640) return check(false, "no picture");
    // Left out: the display and the neon sign, which flickers by itself.
    const std::vector<Area> left_out = {
        {0, 355, 140, 480}, {520, 405, 640, 480}, {310, 230, 332, 250}, {450, 185, 515, 222}};
    const double share = same(engine, original, left_out);
    std::printf("  m01_a over_the_water: %.2f %% like the original\n", share);
    check(share >= 99.5, std::to_string(share));
}

// A thing that moves is drawn with the region it is in, and keeps the region of its file where it is in none.
RE_TEST_DATA(level_moving_things_are_drawn_with_their_region) {
    sz::Scene scene(game_dir, "m01_a", "", sz::battle_moves);
    const int car = scene.spawn("v_car_a_live"), fish = scene.spawn("a_piranha_live");
    Recorder recorder;
    scene.upload(recorder);
    // Over the water at the start, looking north: its region lists neither the streets ahead nor theirs.
    const sz::Camera camera{{900, -2766, 241}, {1, 0, 0}, {0, 0, 1}, {0, 1, 0}};
    const auto drawn = [&] {
        Recorder now = recorder;
        scene.draw(now, camera, 640, 480);
        return now.alphas.size();
    };
    const auto put = [&](int actor, float x, float y, float z) {
        sz::Matrix place;
        place.m[12] = x, place.m[13] = y, place.m[14] = z;
        scene.pose(actor, place, "", 0, true);
    };
    const size_t empty = drawn();
    put(car, 936, -2148, 176);
    check(drawn() == empty, "a car in a street that is not listed");
    put(car, 900, -2752, 232);
    check(drawn() > empty, "the same car beside the camera");
    scene.hide(car);
    // Under all the boxes of the level, and never in one: where the level has its piranhas.
    put(fish, 900, -2650, -633);
    check(drawn() == empty, "a piranha keeps the region of its file, not listed here");
}

// The lists of regions that are drawn together, as the level has them and as a zVisibility object changes them.
RE_TEST_DATA(level_region_lists_say_what_is_drawn) {
    const sz::Scene titan(game_dir, "m01_b");
    check(titan.sees("r_13a_minibossarena", "r_14a"), "the arena sees its own street");
    check(!titan.sees("r_13a_minibossarena", "r_00dave_skystuff"), "but not the skyline beside it");
    sz::Scene scene(game_dir, "m03_a");
    check(scene.sees("r_regionn02", "r_regionn01"), "listed at the start");
    scene.hear(779, 0);
    check(!scene.sees("r_regionn02", "r_regionn01"), "taken out on its number");
}

// The cars of the main menu have no script and pass by their animations, their lamps flaring into the lens; the five
// lamps of the antenna flare one after the other as their reach swells. Counted at pictures of the original: at frame
// 210 only one lamp of the antenna, at 90 also a passing car, and the same again one loop of 27 s later.
RE_TEST_DATA(level_menu_cars_pass_with_their_flares) {
    sz::Scene scene(game_dir, "m00_startup", "r_startup_menu");
    const sz::Instance* eye = scene.find("menu_start_1");
    if (!eye) return check(false, "no camera for the menu");
    const sz::Camera camera = sz::camera_from(eye->matrix);
    const sz::World world(scene.solid());
    const auto flaring = [&](int frame) {
        scene.play((frame - 2) / 30.0);  // the original builds the level two of its frames in
        scene.flares(camera, [&](const sz::Vec3& from, const sz::Vec3& lamp) { return world.ray(from, lamp) >= 1; });
        return scene.flaring();
    };
    check(flaring(210) == 1, "antenna alone: " + std::to_string(scene.flaring()));
    check(flaring(90) == 3, "with a car: " + std::to_string(scene.flaring()));
    check(flaring(900) == 3, "a loop later: " + std::to_string(scene.flaring()));
}

// A part flagged as a strip (the beams of the hovercars, tracers, flashes) turns round its own x axis until its z axis
// looks at the camera, and keeps its scale (slavezero.exe TurnStripToCamera 0x428d50).
RE_TEST(level_strip_turns_to_the_camera) {
    sz::Matrix part;  // a strip lying flat, 2 wide, 10 long, at (5, 0, 0)
    part.m[0] = 10;
    part.m[5] = 2;
    part.m[10] = 1;
    part.m[12] = 5;
    const sz::Frame was = sz::frame_of(part);
    check(was.x.x == 1 && was.y.y == 1 && was.z.z == 1 && was.at.x == 5, "frame: unit axes and place");
    const sz::Frame turned = sz::strip_frame(was, {5, 3, 3});  // 45 degrees up and to the side, along x does not count
    const float side = std::sqrt(0.5f);
    check(turned.x.x == 1 && std::abs(turned.z.y - side) < 1e-6f && std::abs(turned.z.z - side) < 1e-6f,
          "z looks at the camera across x");
    check(std::abs(turned.y.y - side) < 1e-6f && std::abs(turned.y.z + side) < 1e-6f, "y follows (z x x)");
    // The far edge of the strip, one unit to the side of its middle, lies where the turned y axis puts it.
    const sz::Vec3 edge = sz::reframe({3, 1, 0}, was, turned);
    check(std::abs(edge.x - 3) < 1e-6f && std::abs(edge.y - turned.y.y) < 1e-6f, "points turn with it");
    // Straight at it, along x, there is nothing to turn to.
    const sz::Frame same = sz::strip_frame(was, {50, 0, 0});
    check(same.z.z == 1 && same.y.y == 1, "on the axis it stays");
}

// A part flagged as a glare turns round its own z axis until its x axis, the face of a flat sprite, looks at the
// camera (slavezero.exe 0x00428f20).
RE_TEST(level_glare_turns_to_the_camera) {
    sz::Matrix part;  // a disc with its face at +x, at (5, 0, 0)
    part.m[12] = 5;
    const sz::Frame was = sz::frame_of(part);
    const sz::Frame turned =
        sz::glare_frame(was, {8, 3, 7});  // 45 degrees to the side and up, the height does not count
    const float side = std::sqrt(0.5f);
    check(turned.z.z == 1 && std::abs(turned.x.x - side) < 1e-6f && std::abs(turned.x.y - side) < 1e-6f,
          "x looks at the camera across z");
    check(std::abs(turned.y.x + side) < 1e-6f && std::abs(turned.y.y - side) < 1e-6f, "y follows (z x x)");
    const sz::Frame above = sz::glare_frame(was, {5, 0.5f, 50});
    check(above.x.x == 1 && above.y.y == 1, "within one unit of its axis it looks along the world's x");
}

// The glows and posts of the street lamps of the first mission are glares: seen along the street they stand edge on
// without the turn (mean colour error of these four lamps 7.1) and are all there with it (0.27).
RE_TEST_CASE_(level_m01_a_lamps_like_original, true, SLAVEZERO_ORACLE) {
    const std::string run = std::string(SLAVEZERO_ORACLE) + "/m01_a-1";
    const sz::Image original = read_bmp(run + "/start.bmp");
    sz::Camera camera;
    if (original.pixels.empty() || !logged_camera(run, "start", camera))
        return check(false, "picture of the original (tools/oracle.py m01_a)");
    sz::Window window(L"test", 640, 480);
    window.pump();
    const auto renderer = sz::make_soft_renderer(window.handle());
    sz::Scene scene(game_dir, "m01_a");
    scene.upload(*renderer);
    sz::Image engine;
    if (renderer->begin_frame(0)) {
        scene.draw(*renderer, camera, 640, 480, 0);
        renderer->end_frame(&engine);
    }
    if (engine.width != 640) return check(false, "no picture");
    constexpr int kLamps[][4] = {
        {152, 303, 170, 347}, {482, 303, 500, 347}, {212, 281, 228, 309}, {423, 281, 439, 309}};
    double error = 0;
    int pixels = 0;
    for (const auto& [left, top, right, bottom] : kLamps)
        for (int y = top; y < bottom; ++y)
            for (int x = left; x < right; ++x, ++pixels) {
                const uint32_t p = engine.pixels[static_cast<size_t>(y) * 640 + x];
                const uint32_t q = original.pixels[static_cast<size_t>(y) * 640 + x];
                for (int shift = 0; shift <= 16; shift += 8)
                    error += std::abs(static_cast<int>(p >> shift & 255) - static_cast<int>(q >> shift & 255));
            }
    error /= 3.0 * pixels;
    std::printf("  street lamps: mean colour error %.3f\n", error);
    check(error < 1, "lamps: " + std::to_string(error));
}

// A strip or glare among the parts of an effect turns where the effect is, not about the place of its template (the
// origin of the world, which carried it far out of the picture).
RE_TEST_DATA(level_turned_puffs_stay_where_they_are) {
    sz::Scene scene(game_dir, "m01_a");
    const sz::Model* beam = nullptr;
    const std::function<void(const sz::Model&)> find = [&](const sz::Model& part) {
        if (part.name == "beam" && (part.flags & sz::kPartStrip)) beam = &part;
        for (const sz::Model& child : part.children) find(child);
    };
    if (const sz::Model* whole = scene.model("a_boss1_beam")) find(*whole);
    if (!beam) return check(false, "no strip in a_boss1_beam");
    scene.load(*beam);
    Recorder empty;
    scene.upload(empty);
    const sz::Vec3 eye = {1247, -2975, 298};
    const sz::Camera camera = sz::camera_at(eye, 90, 0);
    sz::Puff puff;
    puff.model = beam;
    puff.place.m[12] = eye.x;
    puff.place.m[13] = eye.y + 200;
    puff.place.m[14] = eye.z;
    const auto drawn = [&] {
        Recorder recorder = empty;
        scene.draw(recorder, camera, 640, 480, 0);
        return recorder.alphas.size();
    };
    const size_t without = drawn();
    scene.puffs({puff});
    check(drawn() > without, "the beam is not in the picture");
}

// The hovercars of the menu carry their headlight beams as strips; their body does not turn.
RE_TEST_DATA(level_menu_beams_are_strips) {
    sz::ZipArchive zip(game_dir + "/Missions/m00_startup.zip");
    sz::Templates templates;
    for (const sz::ZipEntry& entry : zip.entries())
        if (ends_with(entry.name, ".con")) sz::read_templates(zip.read(entry), templates);
    const sz::Model& car = templates["v_hovercar_a_live"];
    check((car.flags & sz::kPartStrip) == 0, "the body is no strip");
    size_t beams = 0;
    for (const sz::Model& part : car.children)
        if (!part.polygons.empty() && part.polygons[0].texture == "a_spotlight_beam") {
            ++beams;
            check((part.flags & sz::kPartStrip) != 0, part.name + " is a strip");
        }
    check(beams == 2, "two beams: " + std::to_string(beams));
}

// A hovercar passes at frame 90 of the original with its two beams side by side: turned to the camera they overlap
// into one broad beam, flat on the ground they leave a gap and look like two thin strips.
RE_TEST_CASE_(level_menu_beams_like_original, true, SLAVEZERO_ORACLE) {
    const sz::Image original = read_bmp(std::string(SLAVEZERO_ORACLE) + "/menu_cars-1/t90.bmp");
    check(!original.pixels.empty(), "picture of the original (tools/oracle.py menu_cars)");
    if (original.pixels.empty()) return;
    sz::Window window(L"test", 640, 480);
    window.pump();
    const auto renderer = sz::make_soft_renderer(window.handle());
    sz::Scene scene(game_dir, "m00_startup", "r_startup_menu");
    scene.upload(*renderer);
    const sz::Instance* eye = scene.find("menu_start_1");
    if (!eye) return check(false, "no camera for the menu");
    scene.play((90 - 2) / 30.0);  // the original builds the level two of its frames in
    sz::Image engine;
    if (renderer->begin_frame(0)) {
        scene.draw(*renderer, sz::camera_from(eye->matrix), 640, 480, (90 - 2) / 30.0);
        renderer->end_frame(&engine);
    }
    if (engine.width != 640) return check(false, "no picture");
    // Right of the menu text, where the beams are.
    double error = 0;
    for (int y = 245; y < 325; ++y)
        for (int x = 380; x < 520; ++x) {
            const uint32_t p = engine.pixels[static_cast<size_t>(y) * 640 + x];
            const uint32_t q = original.pixels[static_cast<size_t>(y) * 640 + x];
            for (int shift = 0; shift <= 16; shift += 8)
                error += std::abs(static_cast<int>(p >> shift & 255) - static_cast<int>(q >> shift & 255));
        }
    error /= 3.0 * 80 * 140;
    std::printf("  menu beams: mean colour error %.3f\n", error);
    check(error < 5, "beams: " + std::to_string(error));  // 3.6 turned, 7.4 flat on the ground
}

// The row of dead trees in mission 7 has no script: each loops its animation "death", in which the canopy goes, the
// trunk burns and a stump is left. At the original's frames 910 and 1000 the fire is high, at 975 it is out.
RE_TEST_CASE_(level_m07_a_trees_burn_like_original, true, SLAVEZERO_ORACLE) {
    const std::string run = std::string(SLAVEZERO_ORACLE) + "/tree_m07_a-1";
    sz::Window window(L"test", 640, 480);
    window.pump();
    const auto renderer = sz::make_soft_renderer(window.handle());
    sz::Scene scene(game_dir, "M07_A", "", sz::battle_moves);
    scene.upload(*renderer);
    // Yellow as flames are; the lit windows behind are blue and green.
    const auto burns = [](uint32_t p) { return (p >> 16 & 255) > 150 && (p >> 8 & 255) > 120 && (p & 255) < 160; };
    for (const auto& [name, frame] :
         {std::pair{"tree", 910}, std::pair{"tree_out", 975}, std::pair{"tree_again", 1000}}) {
        const sz::Image original = read_bmp(run + "/" + name + ".bmp");
        sz::Camera camera;
        if (original.pixels.empty() || !logged_camera(run, name, camera))
            return check(false, std::string(name) + ": picture of the original (tools/oracle.py tree_m07_a)");
        scene.play((frame - 2) / 30.0);  // the original builds the level two of its frames in
        sz::Image engine;
        if (renderer->begin_frame(0)) {
            scene.draw(*renderer, camera, 640, 480, (frame - 2) / 30.0);
            renderer->end_frame(&engine);
        }
        if (engine.width != 640) return check(false, "no picture");
        size_t theirs = 0, ours = 0, both = 0;
        // Above the HUD of the last picture.
        for (size_t i = 0; i < size_t{640} * 320; ++i) {
            theirs += burns(original.pixels[i]);
            ours += burns(engine.pixels[i]);
            both += burns(original.pixels[i]) && burns(engine.pixels[i]);
        }
        std::printf("  m07_a %s: %zu pixels burn, %zu in the original, %zu in both\n", name, ours, theirs, both);
        // A handful is windows.
        check(theirs < 10 ? ours < 10 : both * 10 > theirs * 8 && ours * 10 < theirs * 12,
              std::string(name) + ": fire as in the original");
    }
}

// The tank behind the main menu: layers of water in front of a mech, seen through them as the original shows them.
RE_TEST_CASE_(level_menu_tank_like_original, true, SLAVEZERO_ORACLE) {
    const sz::Image original = read_bmp(std::string(SLAVEZERO_ORACLE) + "/menu-1/menu.bmp");
    check(!original.pixels.empty(), "picture of the original (tools/oracle.py menu)");
    if (original.pixels.empty()) return;
    sz::Window window(L"test", 640, 480);
    window.pump();
    const auto renderer = sz::make_soft_renderer(window.handle());
    sz::Scene scene(game_dir, "m00_startup", "r_startup_menu");
    scene.upload(*renderer);
    const sz::Instance* eye = scene.find("menu_start_1");
    if (!eye) return check(false, "no camera for the menu");
    const auto picture = [&](double seconds, const sz::Camera& camera) {
        sz::Image image;
        if (renderer->begin_frame(0)) {
            scene.draw(*renderer, camera, 640, 480, seconds);
            renderer->end_frame(&image);
        }
        return image;
    };
    const sz::Image engine = picture(0, sz::camera_from(eye->matrix));
    if (engine.width != 640) return check(false, "no picture");
    // Far below lies water, 30 frames long: it looks different half a second later and the same after the last frame.
    const sz::Instance* water = scene.find("s_waterfloor");
    if (!water) return check(false, "no water below the menu");
    const sz::Camera down = sz::camera_at({water->matrix.m[12], water->matrix.m[13], water->matrix.m[14] + 20}, 0, -89);
    const sz::Image start = picture(0, down);
    check(picture(0.5, down).pixels != start.pixels, "animated water stands still");  // dark: a few steps of colour
    check(picture(2, down).pixels == start.pixels, "animation does not start over");
    const std::vector<Area> beside_the_tank = {{0, 0, 445, 480}, {445, 360, 640, 480}};
    const double share = same(engine, original, beside_the_tank);
    std::printf("  menu tank: %.1f %% like the original\n", share);
    check(share >= 95, "tank: " + std::to_string(share));
    // The dark water passes that share at any opacity, its mean colour error does not: at the time of the picture it
    // is about 1.1 with the opacity keys of the decoration and about 4 without them.
    const sz::Image then = picture((300 - 2) / 30.0, sz::camera_from(eye->matrix));
    if (then.width != 640) return check(false, "no picture");
    double error = 0;
    for (int y = 0; y < 360; ++y)
        for (int x = 445; x < 640; ++x) {
            const uint32_t p = then.pixels[static_cast<size_t>(y) * 640 + x];
            const uint32_t q = original.pixels[static_cast<size_t>(y) * 640 + x];
            for (int shift = 0; shift <= 16; shift += 8)
                error += std::abs(static_cast<int>(p >> shift & 255) - static_cast<int>(q >> shift & 255));
        }
    error /= 3.0 * 360 * (640 - 445);
    std::printf("  menu tank: mean colour error %.3f\n", error);
    check(error < 2, "tank colour: " + std::to_string(error));
}

// From high above M07_C the sky fills the picture or, after number 5107, nothing does. The camera up there is in no
// region, so the one of the start holds, which is drawn first.
RE_TEST_CASE_(level_m07_c_sky_like_original, true, SLAVEZERO_ORACLE) {
    const std::string run = std::string(SLAVEZERO_ORACLE) + "/weather_m07_c-1";
    sz::Window window(L"test", 640, 480);
    window.pump();
    const auto renderer = sz::make_soft_renderer(window.handle());
    sz::Scene scene(game_dir, "M07_C");
    scene.upload(*renderer);
    const std::vector<Area> hud = {{0, 0, 180, 40}, {0, 355, 140, 480}, {520, 405, 640, 480}, {310, 230, 332, 250}};
    for (const char* name : {"start", "high_on", "high_off", "up_on", "up_off"}) {
        const sz::Image original = read_bmp(run + "/" + name + ".bmp");
        sz::Camera camera;
        check(!original.pixels.empty() && logged_camera(run, name, camera),
              std::string(name) + ": picture and camera of the original (tools/oracle.py weather_m07_c)");
        if (original.pixels.empty()) return;
        const auto picture = [&](bool sky) {
            sz::Image image;
            scene.sky(sky);
            if (renderer->begin_frame(0)) {
                scene.draw(*renderer, camera, 640, 480);
                renderer->end_frame(&image);
            }
            return image;
        };
        const bool on = std::string(name).find("_off") == std::string::npos;
        const sz::Image engine = picture(on);
        std::vector<Area> left_out = hud;
        // The running mech and an enemy of it; the searchlight cones of zSpotlight, which the engine does not draw.
        if (std::string(name) == "start") left_out.insert(left_out.end(), {{100, 340, 500, 480}, {400, 245, 460, 295}});
        if (std::string(name).rfind("up_", 0) == 0) left_out.push_back({150, 0, 450, 480});
        if (engine.width != 640) return check(false, "no picture");
        const double right = same(engine, original, left_out), wrong = same(picture(!on), original, left_out);
        std::printf("  M07_C %s: %.1f %% like the original, %.1f %% with the sky the other way\n", name, right, wrong);
        check(right >= 98.5 && right >= wrong, std::string(name) + ": " + std::to_string(right));
    }
}

// The drops at the start of m14_a, the 20 of the start and after number 4106 (200, 4 new a step): as many in the air as
// the original has (its free slots are in the log of the run), in the same colour. Where they are is chance.
RE_TEST_CASE_(level_m14_a_rain_like_original, true, SLAVEZERO_ORACLE) {
    const std::string run = std::string(SLAVEZERO_ORACLE) + "/weather_m14_a-1";
    constexpr int kWidth = 640, kHeight = 480, kPictures = 30;
    const std::vector<Area> left_out = {{180, 200, 460, 480}, {0, 350, 140, 480}, {500, 350, 640, 480}};
    const auto sum = [](uint32_t p) { return static_cast<int>((p >> 16 & 255) + (p >> 8 & 255) + (p & 255)); };
    // Bluish pixels over `base` outside the mech and the HUD (shots and flashes of the guns are not); `brightest` takes
    // the lightest of them.
    const auto rain_of = [&](const sz::Image& image, const std::vector<uint32_t>& base, uint32_t& brightest) {
        size_t out = 0;
        for (int y = 0; y < kHeight; ++y)
            for (int x = 0; x < kWidth; ++x) {
                const size_t at = static_cast<size_t>(y) * kWidth + x;
                const uint32_t p = image.pixels[at];
                if (sum(p) - sum(base[at]) <= 24 || (p & 255) < (p >> 16 & 255) + 20) continue;
                if (std::any_of(left_out.begin(), left_out.end(), [&](const Area& area) {
                        return x >= area.left && x < area.right && y >= area.top && y < area.bottom;
                    }))
                    continue;
                ++out;
                if (sum(image.pixels[at]) > sum(brightest)) brightest = image.pixels[at] & 0xFFFFFF;
            }
        return out;
    };
    // Every second frame from 560 on the run writes how many of the 500 slots of the original are free.
    std::vector<int> in_the_air;
    std::ifstream log(run + "/game.log");
    for (std::string line; std::getline(log, line);) {
        const size_t at = line.find("peek 457678 ");
        if (at != std::string::npos && line.find("frame") == std::string::npos)
            in_the_air.push_back(500 - std::atoi(line.c_str() + at + 12));
    }
    sz::Camera camera;
    check(logged_camera(run, "few0", camera) && in_the_air.size() >= 135,
          "the pictures and the log of the original (tools/oracle.py weather_m14_a)");
    if (in_the_air.size() < 135) return;
    sz::Window window(L"test", kWidth, kHeight);
    window.pump();
    const auto renderer = sz::make_soft_renderer(window.handle());
    sz::Scene scene(game_dir, "m14_a");
    scene.upload(*renderer);
    const auto picture = [&](bool rain) {
        std::vector<sz::Puff> drops;
        if (rain) scene.raindrops(1, drops);
        scene.puffs(drops);
        sz::Image image;
        if (renderer->begin_frame(0)) {
            scene.draw(*renderer, camera, kWidth, kHeight, 0.5);
            renderer->end_frame(&image);
        }
        return image;
    };
    struct Setting {
        const char* prefix;
        uint32_t number;
        int steps;   // from the number to the first picture, as in the scenario
        size_t log;  // the first of the 15 numbers of the log in that time
    };
    for (const Setting& setting : {Setting{"few", 4100, 600, 20}, Setting{"many", 4106, 70, 120}}) {
        // The original: the median of its pictures is the one without drops.
        std::vector<sz::Image> originals;
        originals.reserve(kPictures);
        for (int i = 0; i < kPictures; ++i)
            originals.push_back(read_bmp(run + "/" + setting.prefix + std::to_string(i) + ".bmp"));
        for (const sz::Image& image : originals)
            if (image.width != kWidth) return check(false, std::string("pictures missing: ") + setting.prefix);
        std::vector<uint32_t> median(kWidth * kHeight);
        for (size_t at = 0; at < median.size(); ++at) {
            std::vector<uint32_t> values(originals.size());
            std::transform(originals.begin(), originals.end(), values.begin(),
                           [&](const sz::Image& image) { return image.pixels[at]; });
            std::nth_element(values.begin(), values.begin() + kPictures / 2, values.end(),
                             [&](uint32_t a, uint32_t b) { return sum(a) < sum(b); });
            median[at] = values[kPictures / 2];
        }
        uint32_t theirs = 0, ours = 0;
        size_t their_pixels = 0, our_pixels = 0;
        for (const sz::Image& image : originals) their_pixels += rain_of(image, median, theirs);
        // The engine.
        scene.hear(setting.number, 0);
        for (int i = 0; i < setting.steps; ++i) scene.rainfall(camera);
        const sz::Image dry = picture(false);
        if (dry.width != kWidth) return check(false, "no picture");
        size_t our_drops = 0, their_drops = 0;
        for (int i = 0; i < kPictures; ++i) {
            scene.rainfall(camera);
            our_drops += scene.rain().drops();
            our_pixels += rain_of(picture(true), dry.pixels, ours);
        }
        for (int i = 0; i < 15; ++i) their_drops += static_cast<size_t>(in_the_air[setting.log + i]);
        const double drops = static_cast<double>(our_drops) / kPictures,
                     original = static_cast<double>(their_drops) / 15;
        std::printf(
            "  m14_a %s: %.1f drops in the air, the original %.1f; %zu pixels of them a picture, the original %zu; "
            "brightest %06X, the original %06X\n",
            setting.prefix, drops, original, our_pixels / kPictures, their_pixels / kPictures, ours, theirs);
        check(drops > original * 0.85 && drops < original * 1.15,
              std::string(setting.prefix) + ": " + std::to_string(drops) + " drops");
        check(std::abs(sum(ours) - sum(theirs)) <= 36,
              std::string(setting.prefix) + ": brightness " + std::to_string(sum(ours)));
    }
}

// A flash is colour every second frame, the last one the first colour of the next sequence in the original's table.
RE_TEST(level_lightning_colour_per_frame) {
    const char* expected[] = {"1 0", "0 1", "1 1 1 0", "0 0 0 0", "1 0 1 1"};
    for (int pattern = 0; pattern < 5; ++pattern) {
        std::string seen;
        for (int frame = 0; frame < 9; ++frame) {
            sz::Vec3 colour;
            const bool on = sz::flash_at({5, 5, pattern}, (frame + 0.5) / 30, colour);
            seen += !on ? ' ' : colour.x == 1 ? '1' : '0';
        }
        seen.erase(seen.find_last_not_of(' ') + 1);
        check(seen == expected[pattern], "pattern " + std::to_string(pattern) + ": " + seen);
    }
}

// The storm of m14_a, started anew: the picture after it is the normal one, then white, normal, pale blue.
RE_TEST_CASE_(level_m14_a_lightning_like_original, true, SLAVEZERO_ORACLE) {
    const std::string run = std::string(SLAVEZERO_ORACLE) + "/weather_m14_a-1";
    sz::Camera camera;
    check(logged_camera(run, "flash1", camera), "the pictures of the original (tools/oracle.py weather_m14_a)");
    sz::Window window(L"test", 640, 480);
    window.pump();
    const auto renderer = sz::make_soft_renderer(window.handle());
    sz::Scene scene(game_dir, "m14_a");
    scene.upload(*renderer);
    scene.hear(4100, 0);
    // The running mech with the shots at it, and the HUD.
    const std::vector<Area> left_out = {{180, 200, 460, 480}, {0, 350, 140, 480}, {500, 350, 640, 480}};
    const auto picture = [&](int frame) {
        sz::Image image;
        if (renderer->begin_frame(0)) {
            scene.draw(*renderer, camera, 640, 480, (frame + 0.5) / 30);
            renderer->end_frame(&image);
        }
        return image;
    };
    for (int frame = 0; frame < 3; ++frame) {
        const sz::Image original = read_bmp(run + "/flash" + std::to_string(frame + 1) + ".bmp");
        const sz::Image engine = picture(frame);
        if (original.width != 640 || engine.width != 640) return check(false, "picture missing");
        const double right = same(engine, original, left_out),
                     wrong = same(picture(frame == 1 ? 0 : 1), original, left_out);
        std::printf("  m14_a flash frame %d: %.1f %% like the original, %.1f %% with another frame\n", frame, right,
                    wrong);
        // The frame between is the normal look: the arches are the lit "_static" models of their buildings.
        check(right >= 98 && right > wrong, "frame " + std::to_string(frame) + ": " + std::to_string(right));
    }
}

// A shot plays its model's first animation, as every object of the original does: "tolength" draws the tracer of the
// piranha's shot out to three times its length, its head stays. The flat tracer seen from above, far over the level.
RE_TEST_DATA(level_a_tracer_stretches_to_three_times_its_length) {
    sz::Scene scene(game_dir, "m01_a");
    const sz::Model* model = scene.model("w_ironroar_bullet");
    if (!model) return check(false, "no w_ironroar_bullet");
    const int shot = scene.spawn("w_ironroar_bullet", true);
    Recorder empty;
    scene.upload(empty);
    sz::Matrix place;
    place.m[0] = place.m[5] = place.m[10] = place.m[15] = 1;
    place.m[14] = 100000;
    const auto width = [&](float ticks) {
        scene.pose(shot, place, model->first_animation, ticks, true);
        Recorder recorder = empty;
        scene.draw(recorder, sz::camera_at({-60, 0, 100300}, 90, -90), 640, 480);
        float low = 1e9f, high = -1e9f;
        for (const sz::Vertex& corner : recorder.corners) {
            low = std::min(low, corner.x);
            high = std::max(high, corner.x);
        }
        return high - low;
    };
    const float at_start = width(0), stretched = width(12);
    check(at_start > 0 && stretched > at_start * 2.3f && stretched < at_start * 3,
          "width " + std::to_string(at_start) + " then " + std::to_string(stretched));
}
