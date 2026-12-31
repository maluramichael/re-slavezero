#include "scene/scene.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <map>
#include <set>
#include <stdexcept>
#include <utility>

#include "assets/zip.h"
#include "game/zfma.h"
#include "re/log.h"
#include "scene/flare.h"
#include "scene/relief.h"

namespace sz {
namespace {

constexpr float kNear = 2.0f;
constexpr int kPage = 512;  // side of the textures the light maps share, so that faces share them too
// A broken level can place a large model thousands of times: the game's levels stay below 30 000 faces, 100 000 corners
// and 16 pages.
constexpr size_t kMostFaces = 500000;
constexpr size_t kMostPoints = 2000000;
constexpr int kMostPages = 256;
// What has no light map: the level's base light of 0.1, shown twice as bright (docs/exploration.md).
constexpr uint8_t kUnlit = 51;
// The same light where it is not doubled: on figures and on what shows through.
constexpr uint32_t kBaseLight = 0x010101u * ((kUnlit + 1) / 2);
// For actors that nobody lights (enemies, or the mech before it first stands on a lit floor).
// ponytail: flat; the original lights each from the floor below it, as light() does for the mech.
constexpr uint8_t kActorLight = 170;

Vec3 minus(const Vec3& a, const Vec3& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

float dot(const Vec3& a, const Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

// A place in a texture as a file has it. The game's own reach 1.3 million, and unused corners of light maps hold
// anything; far beyond that, or no number, the rasterizer's whole numbers overflow.
float texel_place(float v) {
    return std::fabs(v) <= 2e6f ? v : 0;
}

// An archive whose entries are found by name, whatever the case.
class Archive {
public:
    explicit Archive(const std::string& path) : zip_(path) {
        for (const ZipEntry& entry : zip_.entries()) entries_.emplace(lower(entry.name), &entry);
    }
    bool read(const std::string& name, std::vector<uint8_t>& out) {
        const auto found = entries_.find(lower(name));
        if (found == entries_.end()) return false;
        out = zip_.read(*found->second);
        return true;
    }
    const std::map<std::string, const ZipEntry*>& entries() const { return entries_; }

private:
    ZipArchive zip_;
    std::map<std::string, const ZipEntry*> entries_;
};

bool ends_with(const std::string& text, const std::string& end) {
    return text.size() >= end.size() && text.compare(text.size() - end.size(), end.size(), end) == 0;
}

// Light maps are ARGB1555 without transparency. Writes one into `page` at (x, y), its edge repeated around it, so that
// filtering never reaches into the neighbour.
void put_light_map(Texture& page, int x, int y, const Region& region, const Shadow& shadow) {
    const auto wide = [](uint32_t five) { return five << 3 | five >> 2; };
    for (int row = 0; row < shadow.height + 2; ++row)
        for (int col = 0; col < shadow.width + 2; ++col) {
            const int from_x = std::min(std::max(col - 1, 0), shadow.width - 1);
            const int from_y = std::min(std::max(row - 1, 0), shadow.height - 1);
            const uint32_t v = region.texels[shadow.first + static_cast<size_t>(from_y) * shadow.width + from_x];
            page.pixels[static_cast<size_t>(y + row) * kPage + x + col] =
                0xFF000000u | wide(v >> 10 & 31) << 16 | wide(v >> 5 & 31) << 8 | wide(v & 31);
        }
}

}  // namespace

Camera camera_at(const Vec3& position, float yaw, float pitch, float roll) {
    constexpr float kRadians = 3.14159265f / 180.0f;
    const float cy = std::cos(yaw * kRadians), sy = std::sin(yaw * kRadians);
    const float cp = std::cos(pitch * kRadians), sp = std::sin(pitch * kRadians);
    const float cr = std::cos(roll * kRadians), sr = std::sin(roll * kRadians);
    const Vec3 forward = {cp * cy, cp * sy, sp};
    const Vec3 right = {sy, -cy, 0}, up = {-sp * cy, -sp * sy, cp};
    return {position,
            {right.x * cr + up.x * sr, right.y * cr + up.y * sr, up.z * sr},
            {up.x * cr - right.x * sr, up.y * cr - right.y * sr, up.z * cr},
            forward};
}

Camera camera_from(const Matrix& place) {
    const float* m = place.m;
    const Vec3 forward = {m[0], m[1], m[2]}, up = {m[8], m[9], m[10]};
    const Vec3 right = {forward.y * up.z - forward.z * up.y, forward.z * up.x - forward.x * up.z,
                        forward.x * up.y - forward.y * up.x};
    return {{m[12], m[13], m[14]}, right, up, forward};
}

// Turns regions and templates into faces in world coordinates.
struct Scene::Loader {
    Scene& scene;
    Archive textures, gallery;
    Templates templates;
    std::map<std::string, int> images;  // by texture name
    std::set<std::string> absent;
    bool (*moves)(const Instance&) = nullptr;
    int (*held)(const Instance&) = nullptr;
    int frame = -1;  // of the textures of the instance being added
    // Of the instance being added: its flags and, without a script, the animation it plays by itself.
    uint32_t flags = 0;
    std::string animation = {};
    bool posed = false;               // what is being added is posed later
    std::set<std::string> cast = {};  // objects a camera scene moves
    uint16_t here = 0, area = 0;      // the region being added, and what its faces get (see Face::area)
    int page = -1, next_x = 0, row_y = 0, row_height = 0;  // where the next light map goes
    int pages = 0;

    int image(const std::string& name) {
        const auto found = images.find(name);
        if (found != images.end()) return found->second;
        std::vector<uint8_t> data;
        const bool loaded = textures.read(name + ".tex", data);
        // The publisher's marks of the menu scene, which not every edition has (GitHub #1): clear, no placeholder.
        if (!loaded && (name == "i_logo_infogrames_small" || name == "i_legal")) {
            scene.images_.push_back({1, 1, {0}, kTexAlpha});
            return images[name] = static_cast<int>(scene.images_.size()) - 1;
        }
        if (!loaded && !textures.read("phoney64.tex", data)) throw std::runtime_error("missing texture: " + name);
        const int first = static_cast<int>(scene.images_.size());
        scene.images_.push_back(read_tex(data));
        const int frames = scene.images_.back().frames;
        for (int i = 1; i < frames; ++i) scene.images_.push_back(read_tex(data, i));  // the frames stand in a row
        images[name] = first;
        if (scene.images_[first].flags & kTexBump) add_relief(name, first);
        return first;
    }

    // The original's pictures for cards with environment bump mapping (d3d.dll 0x10007140, slavezero.exe 0x00438ba0):
    // the colour without painted light, the heights, and the light by the direction a corner faces. Only the player's
    // mech has them. Without all three the texture is drawn as ever.
    void add_relief(const std::string& name, int of) {
        std::vector<uint8_t> color, heights, shine;
        if (!textures.read(name + "_bump1.tex", color) || !textures.read(name + "_bump2.tex", heights) ||
            !textures.read("grad256.tex", shine))
            return;
        const int first = image(name + "_bump1");
        scene.reliefs_[of] = {first, image("grad256"), read_tex(heights)};
    }

    // The mission brings most templates, the rest lies in the gallery.
    const Model* find(const std::string& name) {
        auto found = templates.find(name);
        if (found == templates.end()) {
            std::vector<uint8_t> data;
            if (gallery.read(name + ".con", data)) read_templates(data, templates);
            found = templates.find(name);
        }
        return found == templates.end() ? nullptr : &found->second;
    }

    // Puts the light map into a page, row by row, and gives the corner of its first texel there.
    int place_light(const Region& region, const Shadow& shadow, int& x, int& y) {
        const int width = shadow.width + 2, height = shadow.height + 2;
        if (width > kPage || height > kPage) throw std::runtime_error("light map too large");
        if (next_x + width > kPage) {
            next_x = 0;
            row_y += row_height;
            row_height = 0;
        }
        if (page < 0 || row_y + height > kPage) {
            if (++pages > kMostPages) throw std::runtime_error("too many light maps");
            page = static_cast<int>(scene.images_.size());
            Texture empty;
            empty.width = empty.height = kPage;
            empty.pixels.resize(static_cast<size_t>(kPage) * kPage);
            scene.images_.push_back(std::move(empty));
            next_x = row_y = row_height = 0;
        }
        put_light_map(scene.images_[page], next_x, row_y, region, shadow);
        x = next_x + 1;
        y = row_y + 1;
        next_x += width;
        row_height = std::max(row_height, height);
        return page;
    }

    static void solid(const Model& model, const Matrix& place, std::vector<Vec3>& out) {
        for (const Polygon& polygon : model.polygons)
            for (uint32_t i = 2; i < polygon.count; ++i)
                for (const uint32_t corner : {0u, i - 1, i})
                    out.push_back(transform(model.vertices[model.corners[polygon.first + corner].vertex], place));
        for (const Model& child : model.children) solid(child, multiply(child.matrix, place), out);
    }

    void add(const Model& model, const Matrix& place, const Region& region, int& shadow, bool sky,
             uint8_t unlit = kUnlit) {
        // Those of actors come with pose().
        if (model.lamp.flags && !posed) scene.lights_.push_back({&model, place, animation});
        int strip = -1;  // of the faces of this part
        for (const Polygon& polygon : model.polygons) {
            const Shadow* light =
                shadow >= 0 && static_cast<size_t>(shadow) < region.shadows.size() ? &region.shadows[shadow] : nullptr;
            if (shadow >= 0) ++shadow;  // one light map per polygon, in the order of the polygons
            if (polygon.count < 3) continue;
            Face face;
            face.first = scene.points_.size();
            face.count = polygon.count;
            face.texture = image(polygon.texture);
            face.light = -1;
            face.two_sided = (polygon.flags & kPolygonTwoSided) != 0;
            face.sky = sky;
            face.hidden = false;
            face.strip = -1;
            face.frame = frame;
            face.glare = (model.flags & (kPartStrip | kPartGlare)) == kPartGlare;
            face.sprite = (model.flags & (kPartStrip | kPartGlare | kPartSprite)) == kPartSprite;
            if (model.flags & (kPartStrip | kPartGlare | kPartSprite)) {
                if (strip < 0) {
                    strip = static_cast<int>(scene.strips_.size());
                    scene.strips_.push_back(place);
                }
                face.strip = strip;
            }
            face.area = area;
            face.lx = face.ly = face.width = face.height = 0;
            const uint32_t texture = scene.images_[face.texture].flags;
            if (texture & (kTexAlpha | kTexAdditive)) face.surface.blend = Blend::Alpha;
            face.share = polygon.flags & kPolygonHalfAlpha ? 0.5f : 1.0f;
            face.surface.alpha = static_cast<uint8_t>(face.share * 255);
            if (face.surface.alpha < 255) face.surface.blend = Blend::Alpha;
            face.scroll = flags & (kInstanceScrollSlow | kInstanceScroll | kInstanceScrollFast);
            const auto track = model.tracks.find(animation);
            if (track != model.tracks.end() && !track->second.fades.empty()) face.flicker = &track->second;
            const bool opaque = face.surface.blend == Blend::Opaque;
            face.surface.depth = sky ? Depth::Off : opaque ? Depth::TestAndWrite : Depth::Test;
            const bool fullbright = (polygon.flags & kPolygonFullbright) != 0;
            const bool lit = light && opaque && !fullbright;
            face.shaded = !lit && !fullbright && !sky;
            if (face.shaded) face.surface.shade = 0x010101u * static_cast<uint32_t>(opaque ? unlit : (unlit + 1) / 2);
            int light_x = 0, light_y = 0;
            if (lit) {
                face.light = place_light(region, *light, light_x, light_y);
                face.lx = light_x;
                face.ly = light_y;
                face.width = light->width;
                face.height = light->height;
            }
            face.normal = rotate(polygon.normal, place);
            face.middle = {};
            for (uint32_t i = 0; i < polygon.count; ++i) {
                const Corner& corner = model.corners[polygon.first + i];
                Point point;
                point.at = transform(model.vertices[corner.vertex], place);
                point.normal = rotate(model.normals[corner.vertex], place);
                point.u = texel_place(corner.u);
                point.v = texel_place(1.0f - corner.v);  // .tex files hold the bottom row first
                if (lit) {
                    point.lu = texel_place(
                        (static_cast<float>(light_x) + light->u[i % 4] * static_cast<float>(light->width)) / kPage);
                    point.lv = texel_place(
                        (static_cast<float>(light_y) + light->v[i % 4] * static_cast<float>(light->height)) / kPage);
                } else {
                    point.lu = point.lv = 0;
                }
                face.middle.x += point.at.x / static_cast<float>(polygon.count);
                face.middle.y += point.at.y / static_cast<float>(polygon.count);
                face.middle.z += point.at.z / static_cast<float>(polygon.count);
                scene.points_.push_back(point);
            }
            if (scene.faces_.size() >= kMostFaces || scene.points_.size() >= kMostPoints)
                throw std::runtime_error("too many faces in the level");
            scene.faces_.push_back(face);
        }
        if (model.lamp.flags & (kLampGlow | kLampGhosts)) {
            if (scene.flare_image_ < 0) scene.flare_image_ = image("e_lensflare");
            scene.lamps_.push_back({model.lamp, place, false, area});
        }
        for (const Model& child : model.children) add(child, multiply(child.matrix, place), region, shadow, sky, unlit);
    }

    // The faces of a placed object as an actor of its own, which can be posed and hidden.
    int place(const Model& model, const Instance& instance, const Region& region, bool sky) {
        Actor actor{&model, scene.faces_.size(), 0};
        actor.first_lamp = scene.lamps_.size();
        int shadow = instance.shadow;
        posed = true;
        add(model, instance.matrix, region, shadow, sky);
        posed = false;
        actor.area = area;
        actor.count = scene.faces_.size() - actor.first;
        actor.lamps = scene.lamps_.size() - actor.first_lamp;
        scene.actors_.push_back(actor);
        return static_cast<int>(scene.actors_.size()) - 1;
    }

    // A building that can fall (script zbuilding) stands in its region up to three times: the object itself, unseen,
    // "<name>_static" with light maps, which shows while it stands, and "<name>_husk", its ruin.
    struct Twins {
        const Instance *stand = nullptr, *ruin = nullptr;
    };
    // As the script (zBuilding.dll 0x10002bc0): the static one is the object without a script that has the building's
    // number in the top byte of its flags, whatever its lower flags and its name; the ruin goes by the object's name.
    static Twins twins(const Region& region, const Instance& building) {
        Twins out;
        const std::string husk = building.object + "_husk";
        for (const Instance& other : region.instances) {
            if (other.name == husk)
                out.ruin = &other;
            else if (other.script.empty() && other.flags >> 24 == building.flags >> 24)
                out.stand = &other;
        }
        return out;
    }

    static bool passable(const Instance& instance, bool sky) {
        return sky || (instance.flags & kInstancePassable) != 0 ||
               ((instance.flags & kInstanceHidden) != 0 && (instance.flags & kInstanceEnemiesOnly) != 0);
    }

    // A building the game moves: its static twin stands for it, the ruin waits unseen.
    void add_building(const Instance& building, const Twins& of, const Region& region, bool sky) {
        Moving thing;
        const Model* model = find(of.stand->name);
        if (model) {
            // Whatever its flags: the towers of m09_c are marked as decoration, and are stood on.
            if (!sky) solid(*model, of.stand->matrix, thing.solid);
            thing.actor = place(*model, *of.stand, region, sky);
            thing.place = of.stand->matrix;
        }
        model = of.ruin ? find(of.ruin->name) : nullptr;
        if (model) {
            if (!passable(*of.ruin, sky)) solid(*model, of.ruin->matrix, thing.ruin);
            // Its light maps were made with the building standing over it and are black: it is drawn without them.
            Instance bare = *of.ruin;
            bare.shadow = -1;
            thing.ruin_actor = place(*model, bare, region, sky);
            scene.hide(thing.ruin_actor);
        }
        scene.moving_.push_back(building);
        thing.area = area;
        scene.moving_things_.push_back(std::move(thing));
    }

    static float number(const Instance& instance, size_t index) {
        const uint32_t bits = word(instance, index);
        float out;
        std::memcpy(&out, &bits, 4);
        return out;
    }

    // A weather object acts when its own number (word 0) comes. Word 1 turns the rain on (0) or off (1), anything else
    // leaves it; words 2 to 6 say how it falls. Word 13 does the same for the lightning; then come its pattern and, in
    // words 16 and 17, the least and most seconds between two flashes. Word 18 switches the sky. Words 7 to 12 ask for
    // fog (switch, colour, near, far), but the original hands them on to nothing and draws none: no fog here either.
    void add_weather(const Instance& instance) {
        Weather weather;
        weather.rains = word(instance, 1) <= 1;
        if (word(instance, 1) == 0) {
            // Within the limits of the original.
            weather.rain.drops = std::clamp(static_cast<int>(word(instance, 2)), 5, 500);
            weather.rain.more = std::clamp(static_cast<int>(word(instance, 3)), 1, 100);
            weather.rain.from = std::clamp(number(instance, 4), 10.0f, 200.0f);
            weather.rain.to = std::clamp(number(instance, 5), 201.0f, 2000.0f);
            weather.rain.fall = std::clamp(number(instance, 6), 10.0f, 60.0f);
            scene.raindrop_ = find("e_raindrop");
        }
        weather.storms = word(instance, 13) <= 1;
        if (word(instance, 13) == 0) {
            weather.lightning.least = number(instance, 16);
            weather.lightning.most = number(instance, 17);
            weather.lightning.pattern = static_cast<int>(std::min(word(instance, 14), 4u));
        }
        if (instance.properties.size() >= 76) weather.sky = word(instance, 18);
        scene.weather_.emplace(word(instance, 0), weather);
    }

    // Whether this animation takes a part of the model anywhere, resizes it or changes what a lamp of it sends out:
    // the passing cars of the menu, the lamps of its antenna, the burning trees of mission 7.
    static bool changes(const Model& model, const std::string& animation) {
        const auto found = model.tracks.find(animation);
        if (found != model.tracks.end()) {
            const Track& track = found->second;
            if (!track.moves.empty() || !track.turns.empty() || !track.scales.empty() || !track.fars.empty() ||
                !track.powers.empty() || !track.colours.empty())
                return true;
        }
        return std::any_of(model.children.begin(), model.children.end(),
                           [&](const Model& child) { return changes(child, animation); });
    }

    // The names of a zVisibility object: at byte 4 the region, from 36 ten to add to its list, from 356 ten to take
    // out of it, at 676 whether it works again and again.
    void add_visibility(const Instance& instance) {
        const std::vector<uint8_t>& values = instance.properties;
        constexpr size_t kName = 32, kNames = 10;
        const auto area_of = [&](size_t at) -> uint16_t {
            std::string text(values.begin() + static_cast<std::ptrdiff_t>(at),
                             values.begin() + static_cast<std::ptrdiff_t>(at + kName));
            text.resize(std::strlen(text.c_str()));
            const auto found = scene.area_ids_.find(lower(text));
            return found == scene.area_ids_.end() ? 0 : found->second;
        };
        Visibility out{area_of(4), {}, {}, values[676] == 0};
        for (size_t i = 0; i < kNames; ++i) {
            if (const uint16_t id = area_of(36 + i * kName)) out.add.push_back(id);
            if (const uint16_t id = area_of(356 + i * kName)) out.remove.push_back(id);
        }
        if (out.of) scene.visibility_.emplace(word(instance, 0), std::move(out));
    }

    void add(const Region& region, bool sky) {
        // What stands for a building is not placed by itself.
        std::map<const Instance*, Twins> buildings;
        std::set<const Instance*> taken;
        for (const Instance& instance : region.instances) {
            if (instance.script != "zbuilding") continue;
            const Twins of = twins(region, instance);
            if (!of.stand) continue;
            buildings[&instance] = of;
            if (of.ruin) taken.insert(of.ruin);
            if (moves && moves(instance)) taken.insert(of.stand);
        }
        for (const Instance& instance : region.instances) {
            if (instance.script == "zweather" && instance.properties.size() >= 72) add_weather(instance);
            if (instance.script == "zvisibility" && instance.properties.size() >= 680) add_visibility(instance);
            scene.instances_.push_back(instance);
            area = here;
            if (taken.count(&instance)) continue;
            const auto building = buildings.find(&instance);
            add_instance(instance, region, sky, building == buildings.end() ? nullptr : &building->second);
        }
    }

    // `building`: its twins, if it is a building.
    void add_instance(const Instance& instance, const Region& region, bool sky, const Twins* building) {
        // What a camera scene moves is an actor, at its own place until then.
        const bool played = moves && cast.count(lower(instance.object));
        // Some lamps have the script of things to be shot to pieces, but there is nothing of them to hit.
        const auto is_lamp = [&] {
            const Model* model = find(instance.name);
            return model && model->lamp.flags;
        };
        const bool moves_it = played || (moves && moves(instance) && !is_lamp());
        if (building) {
            if (moves_it) add_building(instance, *building, region, sky);
            return;  // in a still picture the static twin shows
        }
        const bool hidden = (instance.flags & kInstanceHidden) != 0;
        // What a script moves it also collides for, so flags that keep it out of the level's walls (0x4) do not
        // count: what a door or a blocker keeps shut, and what is there to be shot to pieces.
        // A lift is in the way or not as its values say; a hatch of zSDS has to be hit.
        const bool wall = instance.script == "zanimplayer" && (hidden || word(instance, 11) != 0);
        const bool shot_at = (instance.script == "zdestructible" || instance.script == "zsds") && !hidden;
        const bool gate = moves_it && (instance.script == "zdoor" || wall || shot_at);
        const bool through = !gate && passable(instance, sky);
        if (instance.name.empty() || (hidden && through)) return;
        const Model* model = find(instance.name);
        if (!model) {
            if (!hidden && absent.insert(instance.name).second) scene.missing_.push_back(instance.name);
            return;
        }
        const bool moving = moves_it && (!hidden || gate);
        frame = held ? held(instance) : -1;
        Moving thing;
        if (!through) solid(*model, instance.matrix, moving ? thing.solid : scene.solid_);
        if (!sky && !moving && (instance.flags & kInstanceWater)) solid(*model, instance.matrix, scene.water_);
        if (moving) {
            if (instance.script == "zdoor" || (instance.script == "zanimplayer" && !hidden) || played)
                thing.actor = place(*model, instance, region, sky);
            scene.moving_.push_back(instance);
            thing.area = area;
            scene.moving_things_.push_back(std::move(thing));
            return;
        }
        if (!hidden) add_still(*model, instance, region, sky);
    }

    void add_still(const Model& model, const Instance& instance, const Region& region, bool sky) {
        const bool played = moves && cast.count(lower(instance.object));
        // As the original: what has no script loops the first animation of its model (slavezero.exe 0x004037c0).
        // What a camera scene moves waits for its scene.
        const Model* alone = !played && instance.script.empty() && !(instance.flags & kInstanceDecoration)
                                 ? animated_part(model)
                                 : nullptr;
        if (alone && changes(model, alone->first_animation)) {
            flags = instance.flags;
            const int actor = place(model, instance, region, sky);
            scene.actors_[static_cast<size_t>(actor)].stretches = true;  // the flames of a tree grow and shrink
            scene.playing_.push_back({actor, instance.matrix});
            flags = 0;
            return;
        }
        int shadow = instance.shadow;
        flags = instance.flags;
        const Model* animated = instance.script.empty() ? animated_part(model) : nullptr;
        animation = animated ? animated->first_animation : std::string();
        add(model, instance.matrix, region, shadow, sky);
        flags = 0;
        animation.clear();
    }
};

Scene::Scene(const std::string& game, const std::string& mission, const std::string& region,
             bool (*moves)(const Instance&), int (*held)(const Instance&)) {
    Archive level(game + "/Missions/" + mission + ".zip");
    loader_.reset(new Loader{
        *this, Archive(game + "/Data/textures.zip"), Archive(game + "/Data/Gallery.zip"), {}, {}, {}, moves, held});
    Loader& loader = *loader_;
    std::vector<uint8_t> data;
    if (level.read("_uberchunk.con", data)) read_templates(data, loader.templates);
    std::vector<std::pair<Region, bool>> regions;
    std::vector<std::string> names;
    for (const auto& entry : level.entries()) {
        const std::string& name = entry.first;  // lower case
        if (!ends_with(name, ".reg")) continue;
        // The menu screens stand in regions of their own, far from the level.
        if (region.empty() ? name.find("menuincluderegion") != std::string::npos : name != lower(region) + ".reg")
            continue;
        level.read(name, data);
        regions.emplace_back(read_region(data), name == "r_00_sky.reg");
        // The skylines beside the level ("r_00dave_skystuff") are drawn like any region but are no wall, or a tower of
        // them shuts a street of m01_b.
        if (name.find("skystuff") != std::string::npos)
            for (Instance& instance : regions.back().first.instances) instance.flags |= kInstanceDecoration;
        names.push_back(name.substr(0, name.size() - 4));
    }
    if (region.empty() && level.read("blueprint.bp", data)) {
        blueprint_ = Blueprint(data);
        for (const std::string& name : names) area_ids_.emplace(name, static_cast<uint16_t>(area_ids_.size() + 1));
        area_names_ = names;
        sees_.resize(area_ids_.size());
        for (size_t i = 0; i < regions.size(); ++i)
            for (const std::string& seen : regions[i].first.sees) {
                const auto found = area_ids_.find(seen);
                if (found != area_ids_.end()) sees_[area_ids_[names[i]] - 1u].insert(found->second);
            }
    }
    // First the names of what the camera scenes move: the object may lie in another region than the scene.
    for (const auto& region_read : regions)
        for (const Instance& instance : region_read.first.instances) loader.cast.insert(fma_target(instance));
    loader.cast.erase("");
    for (size_t i = 0; i < regions.size(); ++i) {
        // The sky goes by its switch, not by the lists (slavezero.exe 0x0043b300).
        const auto found = area_ids_.find(names[i]);
        loader.here = found == area_ids_.end() || names[i] == "r_00_sky" ? 0 : found->second;
        loader.add(regions[i].first, regions[i].second);
    }
    loader.here = loader.area = 0;  // what is spawned from here on is drawn from everywhere
    if (regions.empty()) throw std::runtime_error("no region in " + mission + (region.empty() ? "" : ": " + region));
    if (raindrop_) load(*raindrop_);
    play(0);
}

Scene::~Scene() = default;

int Scene::spawn(const std::string& name, bool stretches) {
    const Model* model = loader_->find(lower(name));
    if (!model) throw std::runtime_error("no model: " + name);
    Actor actor{model, faces_.size(), 0};
    actor.first_lamp = lamps_.size();
    int shadow = -1;
    loader_->posed = true;
    loader_->add(*model, Matrix{}, Region{}, shadow, false, kActorLight);
    for (size_t i = actor.first; i < faces_.size(); ++i) faces_[i].figure = true;
    actor.count = faces_.size() - actor.first;
    actor.lamps = lamps_.size() - actor.first_lamp;
    actor.stretches = stretches;
    actors_.push_back(actor);
    const int id = static_cast<int>(actors_.size()) - 1;
    hide(id);
    return id;
}

void Scene::play(double seconds) {
    const auto ticks = static_cast<float>(seconds * 120 + 1);  // animations begin at tick 1 (slavezero.exe 0x4016e0)
    for (const Playing& it : playing_) {
        const Model& model = *actors_[static_cast<size_t>(it.actor)].model;
        const std::string& animation = animated_part(model)->first_animation;
        // The object's place stands for the template's own; the animation turns it there and moves it from it.
        const PartPose own = part_pose(model, animation, ticks, true);
        Matrix place = multiply(part_place(Model{}, {own.turn, {}}), it.place);
        place.m[12] += own.offset.x;
        place.m[13] += own.offset.y;
        place.m[14] += own.offset.z;
        pose(it.actor, place, animation, ticks, true);
    }
}

void Scene::pose(int actor, const Matrix& place, const std::string& animation, float time, bool loop, const Fade& from,
                 const Overlay& over) {
    Actor& self = actors_.at(static_cast<size_t>(actor));
    size_t face_at = self.first, lamp_at = self.first_lamp;
    self.lights.clear();
    // What is held goes with its carrier.
    if (!self.carried) {
        const Vec3 at = {place.m[12], place.m[13], place.m[14]};
        self.area = area_at(at, self.area);
        if (!self.area) self.area = home_of(self.model->name, at);
    }
    const auto unseen = [&](const Model& part) {
        return std::find(self.hidden.begin(), self.hidden.end(), part.name) != self.hidden.end();
    };
    // The same order as Loader::add: the faces of a part, its lamps, then its children.
    const std::function<void(const Model&, const Matrix&, bool, Covered)> walk =
        [&](const Model& model, const Matrix& world, bool flash, Covered over_it) {
            const auto held = self.held.find(model.name);
            if (held != self.held.end()) {
                actors_[static_cast<size_t>(held->second.thing)].area = self.area;
                pose(held->second.thing, world, held->second.animation, held->second.time, held->second.loop);
            }
            if (model.lamp.flags && !flash) self.lights.push_back(sz::lamp_at(model, world, animation, time, loop));
            for (const Polygon& polygon : model.polygons) {
                if (polygon.count < 3) continue;
                Face& face = faces_[face_at++];
                face.hidden = flash;
                face.area = self.area;
                if (face.strip >= 0) strips_[static_cast<size_t>(face.strip)] = world;
                if (face.lamp_lit) {
                    face.lamp_lit = false;
                    face.surface.shade = face.surface.blend == Blend::Opaque ? 0x010101u * kUnlit : kBaseLight;
                }
                if (self.carried && !flash && animation == "fire" && model.name.find("flash") != std::string::npos) {
                    face.shaded = false;  // it glows by itself
                    face.two_sided = true;
                    face.surface.shade = Surface{}.shade;
                    face.surface.blend = Blend::Alpha;
                }
                const auto track = model.tracks.find(animation);
                float ticks = time;
                if (track != model.tracks.end() && loop && track->second.length > 0)
                    ticks = std::fmod(ticks, track->second.length);
                face.opacity = track != model.tracks.end() ? track_opacity(track->second, ticks) : 1.0f;
                face.normal = rotate(polygon.normal, world);
                face.middle = {};
                for (uint32_t i = 0; i < polygon.count; ++i) {
                    const uint32_t vertex = model.corners[polygon.first + i].vertex;
                    const Vec3 at = transform(model.vertices[vertex], world);
                    points_[face.first + i].at = at;
                    points_[face.first + i].normal = rotate(model.normals[vertex], world);
                    face.middle.x += at.x / static_cast<float>(polygon.count);
                    face.middle.y += at.y / static_cast<float>(polygon.count);
                    face.middle.z += at.z / static_cast<float>(polygon.count);
                }
            }
            if (model.lamp.flags & (kLampGlow | kLampGhosts)) {
                lamps_[lamp_at].lamp = sz::lamp_at(model, world, animation, time, loop);
                lamps_[lamp_at].place = world;
                lamps_[lamp_at].area = self.area;
                lamps_[lamp_at++].hidden = flash;
            }
            for (const Model& child : model.children) {
                const Covered covered = overlaid(child, over, over_it);
                Matrix place = posed_place(child, animation, time, loop, from, over, covered);
                bool dark = self.carried && (child.name.find("flash") != std::string::npos ||
                                             child.name.find("muzzle") != std::string::npos);
                const bool flashes = covered.gun && over.shot;
                const auto shot = child.tracks.find(flashes ? over.animation : animation);
                if (dark && animation == "fire" && shot != child.tracks.end() && time < shot->second.length)
                    dark = false;
                // What is held grows and shrinks by the scale keys: the flash of a shot, the flames of the jets; so
                // does a shot in flight: its tracer draws out. An enemy's flash only while its shot plays.
                if (!dark && (self.carried || self.stretches || flashes) && shot != child.tracks.end() &&
                    !shot->second.scales.empty()) {
                    float ticks = flashes ? over.time : time;
                    if (loop && !flashes && shot->second.length > 0) ticks = std::fmod(ticks, shot->second.length);
                    const Vec3 size = track_scale(shot->second, ticks);
                    place = multiply({{size.x, 0, 0, 0, 0, size.y, 0, 0, 0, 0, size.z, 0, 0, 0, 0, 1}}, place);
                }
                walk(child, multiply(place, world), flash || dark || unseen(child), covered);
            }
        };
    walk(*self.model, place, unseen(*self.model), {});
}

void Scene::skin(int actor, int frame) {
    const Actor& self = actors_.at(static_cast<size_t>(actor));
    for (size_t i = self.first; i < self.first + self.count; ++i)
        if (faces_[i].surface.blend == Blend::Opaque) faces_[i].frame = frame;
}

void Scene::act(int actor, const FmaPose& played, const std::string& own, const Overlay& over) {
    Actor& self = actors_.at(static_cast<size_t>(actor));
    self.hidden = played.hidden;
    pose(actor, played.place, played.animation.empty() ? own : played.animation, played.time, played.loop, played.from,
         over);
    const auto level = static_cast<uint32_t>(std::lround(std::min(std::max(played.ambient, 0.0f), 1.0f) * 255));
    for (size_t i = self.first; i < self.first + self.count; ++i) {
        Face& face = faces_[i];
        face.frame = played.frame;
        if (played.ambient >= 0 && face.shaded)
            face.surface.shade = 0x010101u * (face.surface.blend == Blend::Opaque ? level : (level + 1) / 2);
    }
}

void Scene::shine(int actor, const FmaPose& played) {
    const Actor& self = actors_.at(static_cast<size_t>(actor));
    for (size_t i = self.first; i < self.first + self.count; ++i) {
        Face& face = faces_[i];
        if (!face.shaded) continue;
        face.lamp_lit = true;
        if (played.ambient < 0) face.surface.shade = kBaseLight;
    }
}

size_t Scene::shown(int actor) const {
    const Actor& a = actors_.at(static_cast<size_t>(actor));
    return static_cast<size_t>(std::count_if(faces_.begin() + static_cast<std::ptrdiff_t>(a.first),
                                             faces_.begin() + static_cast<std::ptrdiff_t>(a.first + a.count),
                                             [](const Face& face) { return !face.hidden; }));
}

// As the original: the floor's polygon is measured along x and y, not by its corners on the light map.
// ponytail: looks through all faces once a picture; the collision grid can take over if that ever shows.
bool Scene::floor_light(const Vec3& feet, uint32_t& color) const {
    const Face* found = nullptr;
    float best = -1e30f, low_x = 0, low_y = 0, high_x = 0, high_y = 0;
    for (const Face& face : faces_) {
        if (face.hidden || face.light < 0 || face.normal.z < 0.5f) continue;
        const Vec3& a = points_[face.first].at;
        const float z = a.z - (face.normal.x * (feet.x - a.x) + face.normal.y * (feet.y - a.y)) / face.normal.z;
        if (z > feet.z + 16 || z <= best) continue;
        bool left = false, right = false;
        for (size_t i = 0; i < face.count; ++i) {
            const Vec3 &from = points_[face.first + i].at, &to = points_[face.first + (i + 1) % face.count].at;
            const float side = (to.x - from.x) * (feet.y - from.y) - (to.y - from.y) * (feet.x - from.x);
            left |= side > 0;
            right |= side < 0;
        }
        if (left && right) continue;
        found = &face;
        best = z;
    }
    if (!found) return false;
    low_x = high_x = points_[found->first].at.x;
    low_y = high_y = points_[found->first].at.y;
    for (size_t i = 1; i < found->count; ++i) {
        const Vec3& at = points_[found->first + i].at;
        low_x = std::min(low_x, at.x);
        high_x = std::max(high_x, at.x);
        low_y = std::min(low_y, at.y);
        high_y = std::max(high_y, at.y);
    }
    const auto texel = [](float share, int size) {
        return std::max(0, std::min(static_cast<int>(std::lround(share * static_cast<float>(size))), size - 1));
    };
    const int u = texel((feet.x - low_x) / std::max(high_x - low_x, 1.0f), found->width);
    const int v = texel((feet.y - low_y) / std::max(high_y - low_y, 1.0f), found->height);
    const Texture& page = images_[static_cast<size_t>(found->light)];
    color = page.pixels[static_cast<size_t>(found->ly + found->height - 1 - v) * kPage + found->lx + u] & 0xFFFFFF;
    return true;
}

void Scene::light(int actor, uint32_t floor, bool camera, float add) {
    uint32_t shade = 0;
    // The base light of 0.1 on top. Unlike the level's surfaces, the figure is not shown twice as bright: measured on
    // the original's pictures (docs/exploration.md).
    const int over = kUnlit / 2 + static_cast<int>(std::lround(add * 255));
    for (const int shift : {16, 8, 0}) {
        const int channel = static_cast<int>(floor >> shift & 255) + over;
        shade |= static_cast<uint32_t>(std::min(std::max(channel, 0), 255)) << shift;
    }
    tint(actor, shade, camera);
}

void Scene::tint(int actor, uint32_t color, bool camera) {
    const Actor& a = actors_.at(static_cast<size_t>(actor));
    for (size_t i = a.first; i < a.first + a.count; ++i)
        if (faces_[i].shaded) {
            faces_[i].surface.shade = color;
            faces_[i].camera_lit = camera;
        }
    for (const auto& held : a.held) tint(held.second.thing, color, camera);
}

void Scene::hold(int actor, const std::string& part, int thing, const std::string& animation, float time, bool loop) {
    Actor& a = actors_.at(static_cast<size_t>(actor));
    const auto before = a.held.find(part);
    if (before != a.held.end() && before->second.thing != thing) hide(before->second.thing);
    if (thing < 0) {
        a.held.erase(part);
        return;
    }
    a.held[part] = {thing, animation, time, loop};
    actors_.at(static_cast<size_t>(thing)).carried = true;
}

void Scene::hide(int actor) {
    Actor& a = actors_.at(static_cast<size_t>(actor));
    a.lights.clear();
    for (size_t i = a.first; i < a.first + a.count; ++i) faces_[i].hidden = true;
    for (size_t i = a.first_lamp; i < a.first_lamp + a.lamps; ++i) lamps_[i].hidden = true;
}

// The same number for the same place in every picture: 0 to 1.
static float chance(const Vec3& at, uint32_t salt) {
    uint32_t mixed = salt;
    for (const float c : {at.x, at.y, at.z}) mixed = (mixed ^ static_cast<uint32_t>(std::lround(c * 4))) * 16777619u;
    mixed ^= mixed >> 13;
    mixed *= 2246822519u;
    return static_cast<float>(mixed >> 16) / 65535.0f;
}

// As the script zBuilding: the building above its footing falls in six columns along x and two along y, the far end
// first. Every corner drops at its own rate to its own place near the floor, some shaking on the way, and drifts a
// little outwards; once all lie, the heap fades for 300 ticks.
void Scene::fell(size_t object, float ticks) {
    const Moving& thing = moving_things_.at(object);
    if (moving_.at(object).script != "zbuilding" || thing.actor < 0) return;
    if (thing.ruin_actor >= 0) {
        const Actor& ruin = actors_[static_cast<size_t>(thing.ruin_actor)];
        for (size_t i = ruin.first; i < ruin.first + ruin.count; ++i) faces_[i].hidden = false;
    }
    pose(thing.actor, thing.place, "", 0, false);
    const Actor& self = actors_[static_cast<size_t>(thing.actor)];
    Vec3 low = {1e9f, 1e9f, 1e9f}, high = {-1e9f, -1e9f, -1e9f};
    for (size_t i = self.first; i < self.first + self.count; ++i)
        for (size_t k = faces_[i].first; k < faces_[i].first + faces_[i].count; ++k) {
            const Vec3& v = points_[k].at;
            low = {std::min(low.x, v.x), std::min(low.y, v.y), std::min(low.z, v.z)};
            high = {std::max(high.x, v.x), std::max(high.y, v.y), std::max(high.z, v.z)};
        }
    const float height = high.z - low.z, wide = high.x - low.x + 2, deep = high.y - low.y + 2;
    const float footing = low.z + height / 100;
    float landed = 0;  // ticks until the last corner lies
    for (size_t i = self.first; i < self.first + self.count; ++i) {
        Face& face = faces_[i];
        face.middle = {};
        for (size_t k = face.first; k < face.first + face.count; ++k) {
            Vec3& v = points_[k].at;
            if (v.z > footing) {
                const int column = std::min(static_cast<int>((v.x - low.x + 1) * 6 / wide), 5);
                const int row = v.y - low.y + 1 < deep / 2 ? 0 : 1;
                const float delay = 12 * chance({static_cast<float>(column), static_cast<float>(row), 0}, 1) -
                                    (static_cast<float>(column + 1) * 13.333f - 80);
                const float gravity = 0.001f + 0.0071f * chance(v, 2);
                const float floor = footing + height / 10 * chance(v, 3);
                const float lands = std::sqrt(2 * std::max(v.z - floor, 0.0f) / gravity);
                landed = std::max(landed, delay + lands);
                const float fallen = std::min(std::max(ticks - delay, 0.0f), lands);
                const float aside = (column == 0 ? -1.0f : column == 5 ? 1.0f : 0.0f) * wide / 6;
                const float back = (row ? 0.5f : -0.5f) * deep;
                // Every fourth corner shakes, more and more.
                float sway = chance(v, 4) < 0.25f ? std::min(0.03f * fallen, 5.2f) : 0.0f;
                if (static_cast<int>(ticks / 4) % 2) sway = -sway;
                const float x = aside * (0.0004f + 0.0009f * chance(v, 5)) * fallen + sway;
                const float y = back * (0.0004f + 0.0009f * chance(v, 6)) * fallen + sway;
                const float z = std::max(std::min(floor, v.z), v.z - gravity * fallen * fallen / 2);
                v = {v.x + x, v.y + y, z};
            }
            face.middle.x += v.x / static_cast<float>(face.count);
            face.middle.y += v.y / static_cast<float>(face.count);
            face.middle.z += v.z / static_cast<float>(face.count);
        }
    }
    const float opacity = 1 - std::max(ticks - landed, 0.0f) / 300;
    if (opacity <= 0) return hide(thing.actor);
    for (size_t i = self.first; i < self.first + self.count; ++i) faces_[i].opacity = opacity;
}

void Scene::load(const Model& model) {
    if (loaded_.count(&model)) return;
    Actor actor{&model, faces_.size(), 0};
    actor.first_lamp = lamps_.size();
    int shadow = -1;
    loader_->posed = true;
    loader_->add(model, Matrix{}, Region{}, shadow, false, kActorLight);
    actor.count = faces_.size() - actor.first;
    actor.lamps = lamps_.size() - actor.first_lamp;
    actors_.push_back(actor);
    loaded_[&model] = actors_.size() - 1;
    hide(static_cast<int>(actors_.size()) - 1);
}

void Scene::puffs(const std::vector<Puff>& list) {
    faces_.resize(level_faces_);
    points_.resize(level_points_);
    strips_.resize(level_strips_);
    for (const Puff& puff : list) {
        const auto found = loaded_.find(puff.model);
        if (found == loaded_.end()) {  // an effect nobody loaded must not end the game
            if (unloaded_.insert(puff.model).second) re::log_line("effect not loaded: %s", puff.model->name.c_str());
            continue;
        }
        const Actor& self = actors_[found->second];
        // The rain falls about the camera; everything else is filed where it is, like any thing that moves.
        const uint16_t area =
            puff.model == raindrop_ ? 0 : area_at({puff.place.m[12], puff.place.m[13], puff.place.m[14]}, 0);
        for (size_t i = self.first; i < self.first + self.count; ++i) {
            Face face = faces_[i];
            const size_t first = face.first;
            face.first = points_.size();
            face.middle = {};
            for (size_t k = first; k < first + face.count; ++k) {
                Point point = points_[k];
                point.at = transform(point.at, puff.place);
                face.middle.x += point.at.x / static_cast<float>(face.count);
                face.middle.y += point.at.y / static_cast<float>(face.count);
                face.middle.z += point.at.z / static_cast<float>(face.count);
                points_.push_back(point);
            }
            face.hidden = false;
            face.area = area;
            if (face.sprite) face.strip = -1;  // whoever makes the puff turns it
            if (face.strip >= 0) {             // it turns where the puff is, not where its template stands
                const Matrix at = multiply(strips_[static_cast<size_t>(face.strip)], puff.place);
                face.strip = static_cast<int>(strips_.size());
                strips_.push_back(at);
            }
            face.two_sided = true;
            face.shaded = false;  // no lightning on it
            face.surface.shade = 0x010101u * puff.light;
            face.surface.blend = Blend::Alpha;
            face.surface.depth = Depth::Test;
            face.opacity = puff.opacity;
            face.flicker = nullptr;
            face.frame = puff.frame;
            faces_.push_back(face);
        }
    }
}

void Scene::flares(const Camera& camera, const std::function<bool(const Vec3&, const Vec3&)>& clear) {
    shining_.clear();
    for (size_t i = 0; i < lamps_.size(); ++i) {
        const Placed& it = lamps_[i];
        const float strength = it.hidden ? 0 : flare_strength(it.lamp, it.place, camera);
        if (strength > 0 && clear(camera.position, {it.place.m[12], it.place.m[13], it.place.m[14]}))
            shining_.push_back({i, strength});
    }
}

const Model* Scene::model(const std::string& name) {
    return loader_->find(lower(name));
}

Box Scene::box(const std::string& name) {
    const Model* model = loader_->find(lower(name));
    Box out;
    bool any = false;
    const std::function<void(const Model&, const Matrix&)> walk = [&](const Model& part, const Matrix& place) {
        for (const Vec3& vertex : part.vertices) {
            const Vec3 at = transform(vertex, place);
            if (!any) out = {at, at};
            any = true;
            out.low = {std::min(out.low.x, at.x), std::min(out.low.y, at.y), std::min(out.low.z, at.z)};
            out.high = {std::max(out.high.x, at.x), std::max(out.high.y, at.y), std::max(out.high.z, at.z)};
        }
        for (const Model& child : part.children) walk(child, multiply(child.matrix, place));
    };
    if (model) walk(*model, Matrix{});
    return out;
}

std::vector<Ball> Scene::balls(const std::string& name) {
    const Model* model = loader_->find(lower(name));
    std::vector<Ball> out;
    const std::function<void(const Model&, const Matrix&)> walk = [&](const Model& part, const Matrix& place) {
        for (const Ball& ball : part.balls) out.push_back({transform(ball.at, place), ball.radius});
        for (const Model& child : part.children) walk(child, multiply(child.matrix, place));
    };
    if (model) walk(*model, Matrix{});
    return out;
}

namespace {

// The last flash that began up to `seconds` after the storm was switched on: its number from 1, 0 if there is none,
// and in `began` when.
uint32_t last_flash(const Lightning& lightning, double seconds, double& began) {
    if (lightning.least <= 0 || lightning.most < lightning.least) return 0;
    // The pauses are random in the original; here the same every run, so that pictures can be repeated.
    // ponytail: walks all flashes since the start, a few thousand after an hour.
    uint32_t i = 0;
    for (double start = 0; start <= seconds; ++i) {
        began = start;
        const uint32_t dice = ((i + 1) * 2654435761u) >> 16;
        start += lightning.least + (lightning.most - lightning.least) * (static_cast<double>(dice) / 65535);
    }
    return i;
}

}  // namespace

bool flash_at(const Lightning& lightning, double seconds, Vec3& colour) {
    // The five sequences of the original, a frame a character: 1 white, 0 pale blue, a space the look without a flash,
    // which follows every colour. A frame is taken as 1/30 s. The original steps to the next colour of its table
    // before it reads it (rainTimeSlice 0x43d340), so a sequence ends with the first colour of the next one.
    static constexpr const char* kPatterns[] = {"1 0", "0 1", "1 1 1 0", "0 0 0 0", "1 0 1 1"};
    const char* pattern = kPatterns[std::min(std::max(lightning.pattern, 0), 4)];
    const double frames = static_cast<double>(std::strlen(pattern));
    double began = 0;
    if (!last_flash(lightning, seconds, began)) return false;
    const double frame = (seconds - began) * 30;
    if (frame >= frames || pattern[static_cast<int>(frame)] == ' ') return false;
    colour = pattern[static_cast<int>(frame)] == '1' ? Vec3{1, 1, 1} : Vec3{0.7f, 0.7f, 1};
    return true;
}

const char* Scene::thunder(double seconds) {
    // The four of zWeather (SlaveZero.dat names the first two, the script has the same names for all).
    static constexpr const char* kThunder[] = {"e_thunder_ambient_01", "e_thunder_ambient_02", "e_thunder_ambient_03",
                                               "e_thunder_ambient_04"};
    double began = 0;
    const uint32_t flash = last_flash(lightning_, seconds - storm_since_, began);
    if (!flash || flash == thundered_) return nullptr;
    thundered_ = flash;
    // Flashes that went by while the game stood stay silent.
    if (seconds - storm_since_ - began > 0.5) return nullptr;
    uint32_t dice = flash * 0x85EBCA6Bu;  // mixed twice, or the four come in a fixed round
    dice = (dice ^ (dice >> 13)) * 0xC2B2AE35u;
    return kThunder[dice >> 30];
}

bool Scene::sees(const std::string& from, const std::string& region) const {
    const auto at = area_ids_.find(from), other = area_ids_.find(region);
    if (at == area_ids_.end() || other == area_ids_.end()) return false;
    return at == other || sees_[at->second - 1u].count(other->second) != 0;
}

uint16_t Scene::area_at(const Vec3& at, uint16_t was) const {
    if (area_ids_.empty() || (was && blueprint_.inside(area_names_[was - 1u], at))) return was;
    const auto found = area_ids_.find(blueprint_.region_at(at));
    return found == area_ids_.end() ? was : found->second;
}

uint16_t Scene::home_of(const std::string& name, const Vec3& at) const {
    uint16_t area = 0;
    float nearest = 0;
    for (size_t i = 0; i < moving_.size(); ++i) {
        const float x = moving_[i].matrix.m[12] - at.x, y = moving_[i].matrix.m[13] - at.y,
                    z = moving_[i].matrix.m[14] - at.z, far_off = x * x + y * y + z * z;
        if (moving_[i].name != name || (area && far_off >= nearest)) continue;
        area = moving_things_[i].area;
        nearest = far_off;
    }
    return area;
}

void Scene::hear(uint32_t number, double seconds) {
    const auto lists = visibility_.equal_range(number);
    for (auto it = lists.first; it != lists.second; ++it) {
        Visibility& change = it->second;
        if (change.spent) continue;
        std::set<uint16_t>& list = sees_[change.of - 1u];
        list.insert(change.add.begin(), change.add.end());
        for (const uint16_t id : change.remove) list.erase(id);
        change.spent = change.once;
    }
    const auto found = weather_.equal_range(number);
    // The last one placed first, so that the first one placed has the last word: 4300 of m03_c switches the sky on and
    // off at once, and footage of the original shows it on.
    for (auto it = found.second; it != found.first;) {
        const Weather& weather = (--it)->second;
        if (weather.rains) {
            if (weather.rain.drops > 0)
                rain_.start(weather.rain);
            else
                rain_.stop();
        }
        if (weather.sky <= 1) sky_ = weather.sky == 0;
        if (!weather.storms) continue;
        // ponytail: the last one heard wins; in the original an earlier storm would go on flashing beside it.
        lightning_ = weather.lightning;
        storm_since_ = seconds;
        thundered_ = 0;
    }
}

void Scene::weather_noises(double seconds, std::vector<Noise>& out) {
    if (const char* clap = thunder(seconds)) out.push_back({clap, {}, true});
    // "Rain Sound" of zWeather in SlaveZero.dat, the same name in the script.
    if (rain_.on()) out.push_back({"e_rain_ambient_01", {}, true, kRainLoop});
}

void Scene::upload(Renderer& renderer) {
    if (!level_faces_) {  // a second call may find puffs behind them
        level_faces_ = faces_.size();
        level_points_ = points_.size();
        level_strips_ = strips_.size();
    }
    renderer.drop_textures();
    handles_.clear();
    std::vector<uint32_t> chain;
    for (const Texture& image : images_) {
        chain = image.pixels;
        chain.insert(chain.end(), image.smaller.begin(), image.smaller.end());
        handles_.push_back(renderer.add_texture(image.width, image.height, chain.data(), image.levels));
    }
    for (auto& [image, relief] : reliefs_) {
        const std::vector<int8_t> slopes = slopes_of(relief.heights);
        relief.slopes =
            renderer.add_slopes(relief.heights.width, relief.heights.height, slopes.data(), relief.heights.levels);
    }
}

namespace {

// In a flash the level has no light of its own: its light maps are gone, each face has the flash colour times a share
// after how far it looks `up`, floors 0.7 and walls 0.2, in the 5 bits a channel of a light map. What looks down
// further than -0.2 stays as it is (slavezero.exe 0x426c40, measured on the pictures of m14_a).
uint32_t flash_light_of(const Vec3& flash, float up) {
    const float share = std::min(up + 0.2f, 0.7f) * 31.99f;
    const auto wide = [&](float channel) {
        const uint32_t five = std::min(static_cast<uint32_t>(channel * share), 31u);
        return five << 3 | five >> 2;
    };
    return wide(flash.x) << 16 | wide(flash.y) << 8 | wide(flash.z);
}

// A corner of a polygon seen from the camera: position along right, up and forward, and the textures. All of it
// changes evenly along an edge.
struct ViewCorner {
    float x, y, z, u, v, lu, lv, lamp;
    float red, green, blue;  // of the corner in a flash of lightning
};

// Animations of a broken file can put a corner anywhere or nowhere; the game's levels reach 40 000 units.
bool far_off(const std::vector<ViewCorner>& polygon) {
    for (const ViewCorner& c : polygon)
        if (!(std::fabs(c.x) <= 1e7f && std::fabs(c.y) <= 1e7f && std::fabs(c.z) <= 1e7f)) return true;
    return false;
}

// What a corner adds to the texture: white from the camera light, and with `coloured` its own light at `half` strength.
uint32_t light_of(const ViewCorner& c, bool coloured, float half) {
    const auto white = static_cast<uint32_t>(std::lround(std::min(c.lamp, 1.0f) * 255));
    if (!coloured) return white * 0x010101u;
    const auto channel = [&](float light) {
        return static_cast<uint32_t>(std::lround(std::min(std::min(light, 1.0f) * half + c.lamp, 1.0f) * 255));
    };
    return channel(c.red) << 16 | channel(c.green) << 8 | channel(c.blue);
}

// How far a face with this normal looks up; a two-sided one by the side that is seen.
float looks_up(const Vec3& normal, bool two_sided, bool from_below) {
    const float tilt = std::abs(normal.z);
    return !two_sided ? normal.z : from_below ? -tilt : tilt;
}

// In a flash the base light of a corner of a figure is the flash, at least half; what looks up gets three times that
// instead.
Vec3 flash_on(const Vec3& flash, const Vec3& normal, bool two_sided, bool from_below) {
    const float up = from_below ? 0 : two_sided ? std::abs(normal.z) : normal.z;
    return up > 0 ? Vec3{flash.x * up * 3, flash.y * up * 3, flash.z * up * 3}
                  : Vec3{std::max(flash.x, 0.5f), std::max(flash.y, 0.5f), std::max(flash.z, 0.5f)};
}

}  // namespace

// The opacity of a face now, 255: as it was built.
int Scene::opacity_of(const Face& face, double seconds) {
    float value = face.opacity;
    if (face.flicker) {
        const float length = face.flicker->length;
        value = track_opacity(*face.flicker, length > 0 ? static_cast<float>(std::fmod(seconds * 120, length)) : 0.0f);
    }
    return value < 1 ? static_cast<int>(value * face.share * 255.0f) : 255;
}

bool Scene::glows(const Face& face) const {
    return face.sprite && face.strip >= 0 && (images_[face.texture].flags & kTexAdditive);
}

// What shines now, only gathered while something is lit by it.
std::vector<Lamp> Scene::lamps_now(double seconds) const {
    std::vector<Lamp> lamps;
    if (!std::any_of(faces_.begin(), faces_.end(), [](const Face& face) { return face.lamp_lit && !face.hidden; }))
        return lamps;
    for (const Fixed& fixed : lights_)
        lamps.push_back(lamp_at(*fixed.part, fixed.place, fixed.animation, static_cast<float>(seconds * 120), true));
    for (const Actor& actor : actors_) lamps.insert(lamps.end(), actor.lights.begin(), actor.lights.end());
    lamps.erase(std::remove_if(lamps.begin(), lamps.end(),
                               [](const Lamp& lamp) {
                                   return (lamp.flags & kLampNotOnVertices) != 0 ||
                                          (lamp.flags & (kLampPoint | kLampSpot)) == 0 || lamp.reach <= 0;
                               }),
                lamps.end());
    return lamps;
}

Vec3 Scene::lamps_on(const std::vector<Lamp>& lamps, const Point& p, bool two_sided) {
    Vec3 lit = {};
    for (const Lamp& lamp : lamps) {
        const Vec3 more = lamp_light(lamp, p.at, p.normal, two_sided);
        lit = {lit.x + more.x, lit.y + more.y, lit.z + more.z};
    }
    return lit;
}

// A strip, a glare or a sprite stands where its part would, turned to the camera.
void Scene::turn_to_camera(const Face& face, const Camera& camera, Frame& was, Frame& now) const {
    was = frame_of(strips_[static_cast<size_t>(face.strip)]);
    if (face.sprite) {
        // Its z goes down the screen, as on the original's flames.
        const Vec3 &f = camera.forward, &u = camera.up;
        now = {was.at,
               {-f.x, -f.y, -f.z},
               {u.y * f.z - u.z * f.y, u.z * f.x - u.x * f.z, u.x * f.y - u.y * f.x},
               {-u.x, -u.y, -u.z}};
    } else {
        now = face.glare ? glare_frame(was, camera.position) : strip_frame(was, camera.position);
    }
}

// The face's surface at opacity `alpha` and the clock's `tick`, with its relief when `bumps`.
Surface Scene::surface_of(const Face& face, int alpha, uint64_t tick, bool bumps) const {
    Surface surface = face.surface;
    const int frames = images_[face.texture].frames;
    const int frame = face.frame < 0 ? static_cast<int>(tick % frames) : face.frame % frames;
    surface.texture = handles_[face.texture + frame];
    surface.light = face.light < 0 ? -1 : handles_[face.light];
    if (alpha < 255) {
        surface.alpha = static_cast<uint8_t>(alpha);
        // Seen through it is drawn like any surface that shows through: half as bright without a light map.
        if (surface.blend == Blend::Opaque && face.shaded)
            surface.shade = 0x010101u * (((surface.shade & 0xFF) + 1) / 2);
        surface.blend = Blend::Alpha;
        if (surface.depth == Depth::TestAndWrite) surface.depth = Depth::Test;
    }
    const auto relief = bumps ? reliefs_.find(face.texture) : reliefs_.end();
    if (relief != reliefs_.end() && relief->second.slopes >= 0 && surface.light < 0) {
        surface.texture = handles_[relief->second.color];
        // What shows through keeps its ordinary light, as in the original (d3d.dll 0x10003a90 is for the rest).
        if (surface.blend == Blend::Opaque) {
            surface.slopes = relief->second.slopes;
            surface.shine = handles_[relief->second.shine];
        }
    }
    return surface;
}

// The regions drawn from where the camera is. Where it is in no region the original keeps the last one.
std::vector<char> Scene::shown_areas(const Camera& camera) const {
    const auto in = area_ids_.find(blueprint_.region_at(camera.position));
    if (in != area_ids_.end()) eye_area_ = in->second;
    std::vector<char> shown(area_ids_.size() + 1, eye_area_ == 0);
    shown[0] = 1;
    if (eye_area_) {
        shown[eye_area_] = 1;
        for (const uint16_t id : sees_[eye_area_ - 1u]) shown[id] = 1;
    }
    return shown;
}

void Scene::draw(Renderer& renderer, const Camera& camera, int width, int height, double seconds) const {
    // ponytail: every animated texture runs at the original's starting speed; its scripts can change that.
    const auto tick = static_cast<uint64_t>(seconds * 15);
    const auto ticks = static_cast<uint64_t>(seconds * 120);  // of the game's clock
    // Half the width of the picture's 4:3 part: a wider one shows more to the sides.
    const auto focal = static_cast<float>(std::min(width, height * 4 / 3)) / 2;
    const float middle_x = static_cast<float>(width) / 2, middle_y = static_cast<float>(height) / 2;
    Vec3 flash = {};
    const bool lightning = lightning_.most > 0 && flash_at(lightning_, seconds - storm_since_, flash);
    std::vector<ViewCorner> polygon, clipped;
    std::vector<Vertex> vertices;

    // Keeps the part of the polygon where `inside` is not negative.
    const auto clip = [&](const auto& inside) {
        clipped.clear();
        for (size_t i = 0; i < polygon.size(); ++i) {
            const ViewCorner &a = polygon[i], &b = polygon[(i + 1) % polygon.size()];
            const float da = inside(a), db = inside(b);
            if (da >= 0) clipped.push_back(a);
            if ((da >= 0) == (db >= 0)) continue;
            const float t = da / (da - db);
            const auto mix = [t](float from, float to) { return from + (to - from) * t; };
            clipped.push_back({mix(a.x, b.x), mix(a.y, b.y), mix(a.z, b.z), mix(a.u, b.u), mix(a.v, b.v),
                               mix(a.lu, b.lu), mix(a.lv, b.lv), mix(a.lamp, b.lamp), mix(a.red, b.red),
                               mix(a.green, b.green), mix(a.blue, b.blue)});
        }
        polygon.swap(clipped);
    };

    const std::vector<Lamp> lamps = lamps_now(seconds);

    const auto paint = [&](const Face& face) {
        const int alpha = opacity_of(face, seconds);
        if (face.hidden || alpha == 0) return;
        // A strip, a glare or a sprite stands where its part would, turned to the camera.
        Frame was, now;
        if (face.strip >= 0) turn_to_camera(face, camera, was, now);
        const auto turned = [&](const Vec3& offset) { return face.strip < 0 ? offset : reframe(offset, was, now); };
        const auto seen = [&](const Point& p) {
            if (face.strip < 0) return p.at;
            const Vec3 moved = turned(minus(p.at, was.at));
            return Vec3{now.at.x + moved.x, now.at.y + moved.y, now.at.z + moved.z};
        };
        const Vec3 normal = turned(face.normal);
        if (!face.two_sided && dot(normal, minus(camera.position, seen(points_[face.first]))) <= 0) return;
        polygon.clear();
        const bool flashed = lightning && face.figure && face.shaded;
        // A face seen from both sides is only lit while the seen side looks up.
        const bool from_below =
            face.two_sided && (normal.z < 0) == (dot(normal, minus(camera.position, seen(points_[face.first]))) > 0);
        // A face of the level that looks down further than -0.2 is not struck by a flash.
        uint32_t flash_light = 0;
        bool struck = false;
        if (lightning && !face.figure && (face.shaded || face.light >= 0)) {
            const float up = looks_up(normal, face.two_sided, from_below);
            struck = up >= -0.2f;
            if (struck) flash_light = flash_light_of(flash, up);
        }
        const bool bumped = renderer.bump_mapping() && face.light < 0 && reliefs_.count(face.texture);
        for (size_t i = face.first; i < face.first + face.count; ++i) {
            Point p = points_[i];
            if (face.strip >= 0) {
                p.at = seen(p);
                p.normal = turned(p.normal);
            }
            const Vec3 to = minus(p.at, camera.position);
            if (bumped) shine_at(p.normal, camera.right, camera.up, p.lu, p.lv);
            // The original adds max(0, -x) of the normal in view space to each vertex of the player's figure.
            const float beside = face.camera_lit ? std::max(0.0f, -dot(p.normal, camera.right)) : 0.0f;
            const Vec3 lit = flashed         ? flash_on(flash, p.normal, face.two_sided, from_below)
                             : face.lamp_lit ? lamps_on(lamps, p, face.two_sided)
                                             : Vec3{};
            polygon.push_back({dot(to, camera.right), dot(to, camera.up), dot(to, camera.forward), p.u, p.v, p.lu, p.lv,
                               beside, lit.x, lit.y, lit.z});
        }
        if (far_off(polygon)) return;
        // The near plane and the four sides of the view, one pixel wider than the picture.
        clip([](const ViewCorner& c) { return c.z - kNear; });
        clip([&](const ViewCorner& c) { return c.x * focal + c.z * (middle_x + 1); });
        clip([&](const ViewCorner& c) { return c.z * (middle_x + 1) - c.x * focal; });
        clip([&](const ViewCorner& c) { return c.y * focal + c.z * (middle_y + 1); });
        clip([&](const ViewCorner& c) { return c.z * (middle_y + 1) - c.y * focal; });
        if (polygon.size() < 3) return;
        vertices.clear();
        const float scroll = scroll_offset(face.scroll, ticks);
        // Coloured light shows half as strong on what shows through.
        const float half = alpha < 255 || face.surface.blend != Blend::Opaque ? 0.5f : 1.0f;
        for (const ViewCorner& c : polygon) {
            const float depth = kNear / c.z;
            // The original samples at whole pixel coordinates: its picture lies half a pixel further right and down.
            vertices.push_back({middle_x + 0.5f + c.x / c.z * focal, middle_y + 0.5f - c.y / c.z * focal, depth, c.u,
                                c.v - scroll, c.lu, c.lv, light_of(c, flashed || face.lamp_lit, half)});
        }
        Surface surface = surface_of(face, alpha, tick, renderer.bump_mapping());
        if (flashed || struck) surface.shade = 0;  // the corners carry all of the light
        if (struck) {
            surface.light = -1;
            for (Vertex& v : vertices) v.add = flash_light;
        }
        renderer.polygon(vertices.data(), static_cast<int>(vertices.size()), surface);
    };

    const std::vector<char> shown = shown_areas(camera);

    // Sky first without depth, then what is solid, then what shows through, the furthest first.
    // Turned sprites with texture flag 0x4 come last: the original's flames lie over the branches of their own tree,
    // which by distance alone would cover them.
    // ponytail: in which order the original draws see-through faces is not known.
    std::vector<std::pair<float, const Face*>> seen_through, glowing;
    for (const Face& face : faces_)
        if (face.sky && sky_ && shown[face.area]) paint(face);
    for (const Face& face : faces_) {
        if (face.sky || !shown[face.area]) continue;
        if (face.surface.blend == Blend::Opaque && opacity_of(face, seconds) == 255)
            paint(face);
        else
            (glows(face) ? glowing : seen_through)
                .emplace_back(dot(minus(face.middle, camera.position), camera.forward), &face);
    }
    for (auto* list : {&seen_through, &glowing}) {
        std::stable_sort(list->begin(), list->end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        for (const auto& entry : *list) paint(*entry.second);
    }
    draw_flares(renderer, camera, shown, width, height);
}

void Scene::draw_flares(Renderer& renderer, const Camera& camera, const std::vector<char>& shown, int width,
                        int height) const {
    const auto focal = static_cast<float>(std::min(width, height * 4 / 3)) / 2;
    const float middle_x = static_cast<float>(width) / 2, middle_y = static_cast<float>(height) / 2;
    // The flares lie in the lens, over everything. Their places and sizes are shares of the 4:3 picture, so that they
    // stay round in a wider one. Their squares are as high as wide, hanging from the place a square of `size` of the
    // picture's height would begin at: the original's blit stretches the height by 4/3 (d3d.dll hwAPI_BlitPoly).
    const float wide = focal * 2, high = static_cast<float>(height), edge = middle_x - focal;
    for (const Shining& it : shining_) {
        const Placed& lamp = lamps_[it.lamp];
        if (!shown[lamp.area]) continue;
        const Vec3 to = minus({lamp.place.m[12], lamp.place.m[13], lamp.place.m[14]}, camera.position);
        const float ahead = std::max(dot(to, camera.forward), kNear);
        const float x = (middle_x + dot(to, camera.right) / ahead * focal - edge) / wide,
                    y = (middle_y - dot(to, camera.up) / ahead * focal) / high;
        for (const Ghost& ghost : flare_ghosts(lamp.lamp, it.strength, x, y)) {
            const float left = edge + (ghost.x - ghost.size / 2) * wide + 0.5f,
                        top = (ghost.y - ghost.size / 2) * high + 0.5f;
            const float right = left + ghost.size * wide, bottom = top + ghost.size * wide;
            const Vertex corners[] = {{left, top, 1, 0, 0, 0, 0},
                                      {right, top, 1, 1, 0, 0, 0},
                                      {right, bottom, 1, 1, 1, 0, 0},
                                      {left, bottom, 1, 0, 1, 0, 0}};
            Surface surface;
            surface.texture = handles_[static_cast<size_t>(flare_image_ + ghost.frame)];
            const auto channel = [](float share) { return static_cast<uint32_t>(std::lround(share * 255)); };
            surface.shade = channel(ghost.color.x) << 16 | channel(ghost.color.y) << 8 | channel(ghost.color.z);
            surface.alpha = static_cast<uint8_t>(ghost.opacity * 255);
            surface.blend = Blend::Alpha;
            surface.depth = Depth::Off;
            renderer.polygon(corners, 4, surface);
        }
    }
}

const Instance* Scene::find(const std::string& name) const {
    for (const Instance& instance : instances_)
        if (instance.name == name) return &instance;
    return nullptr;
}

Vec3 Scene::middle() const {
    Vec3 sum;
    size_t count = 0;
    for (const Face& face : faces_) {
        if (face.sky || face.hidden) continue;
        sum = {sum.x + face.middle.x, sum.y + face.middle.y, sum.z + face.middle.z};
        ++count;
    }
    const float share = count ? 1.0f / static_cast<float>(count) : 0;
    return {sum.x * share, sum.y * share, sum.z * share};
}

}  // namespace sz
