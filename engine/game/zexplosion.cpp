#include "game/zexplosion.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "assets/menu_data.h"
#include "assets/zip.h"

namespace sz {
namespace {

constexpr float kRadians = 0.017453292f;
constexpr int kMost = 600;    // particles of one emitter
constexpr float kStill = 30;  // ticks a template without animation shows (assumed)

// The same numbers for the same particle in every picture: 0 to 1.
struct Dice {
    uint32_t state;
    float next() {
        state = state * 1664525u + 1013904223u;
        uint32_t mixed = state ^ state >> 15;
        mixed *= 2246822519u;
        return static_cast<float>(mixed >> 16) / 65535.0f;
    }
    float between(float low, float high) { return low + (high - low) * next(); }
};

uint32_t hashed(uint32_t seed, const std::string& text) {
    for (const char c : text) seed = (seed ^ static_cast<uint8_t>(c)) * 16777619u;
    return seed;
}

Vec3 normal(const Vec3& v) {
    const float length = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    return length > 0 ? Vec3{v.x / length, v.y / length, v.z / length} : Vec3{1, 0, 0};
}

// Axes x, y and z of a model laid on these directions at `at`, y and z stretched.
Matrix laid(const Vec3& x, const Vec3& y, const Vec3& z, const Vec3& size, const Vec3& at) {
    return {{x.x * size.x, x.y * size.x, x.z * size.x, 0, y.x * size.y, y.y * size.y, y.z * size.y, 0, z.x * size.z,
             z.y * size.z, z.z * size.z, 0, at.x, at.y, at.z, 1}};
}

bool placed_on(const Vec3& normal) {
    return normal.x != 0 || normal.y != 0 || normal.z != 0;
}

// The axes of what lies on a surface: x out of it.
Matrix surface(const Vec3& normal) {
    const Vec3 x = sz::normal(normal);
    const Vec3 y = sz::normal(std::fabs(x.z) < 0.9f ? Vec3{-x.y, x.x, 0} : Vec3{0, -x.z, x.y});
    return laid(x, y, {x.y * y.z - x.z * y.y, x.z * y.x - x.x * y.z, x.x * y.y - x.y * y.x}, {1, 1, 1}, {});
}

// Scorch marks, floor flashes, shock rings and what water throws up (rings and crowns, modelled with x out of it) stay
// as they lie; the rest turns to the viewer.
bool lies(const Model& part) {
    for (const char* word : {"patch", "floor", "ground", "ring_plane", "splash", "spray", "spread"})
        if (part.name.find(word) != std::string::npos) return true;
    return false;
}

// A flat thing of a model (in its y-z plane) turned to the viewer.
Matrix facing(const Camera& camera, const Vec3& size, const Vec3& at) {
    const Vec3 back = {-camera.forward.x, -camera.forward.y, -camera.forward.z};
    return laid(back, camera.right, camera.up, size, at);
}

const Track* track_of(const Model& model, const std::string& animation) {
    const auto found = model.tracks.find(animation);
    return found == model.tracks.end() ? nullptr : &found->second;
}

}  // namespace

// One template of a blast while it is walked.
struct ZExplosion::Scope {
    const std::string& animation;
    Vec3 at;      // where the template lies
    float start;  // ticks after the blast that it went off
    uint32_t seed;
    const Blast& blast;
    const Camera& camera;
    const Find& find;
    std::vector<Puff>& out;

    // Where the last part of `chain` lies `ticks` into the template's animation.
    Matrix place(const std::vector<const Model*>& chain, float ticks) const {
        Matrix world = part_place(*chain.front(), animation, ticks, false);
        world.m[12] = world.m[13] = world.m[14] = 0;
        if (placed_on(blast.normal)) world = multiply(world, surface(blast.normal));
        world.m[12] = at.x;
        world.m[13] = at.y;
        world.m[14] = at.z;
        for (size_t i = 1; i < chain.size(); ++i)
            world = multiply(part_place(*chain[i], animation, ticks, false), world);
        return world;
    }
};

std::vector<float> explosion_times(const std::string& blast,
                                   const std::function<const Model*(const std::string&)>& find) {
    std::vector<float> out = {0};
    const std::function<void(const Model&, const std::string&, float, int)> collect =
        [&](const Model& part, const std::string& animation, float start, int depth) {
            if (const Track* track = track_of(part, animation))
                for (const Event& event : track->events) {
                    if (event.name.rfind("explosion_", 0) != 0 || depth >= 3) continue;
                    out.push_back(start + event.time);
                    if (const Model* other = find(event.name.substr(10)))
                        collect(*other, other->first_animation, start + event.time, depth + 1);
                }
            for (const Model& child : part.children) collect(child, animation, start, depth);
        };
    if (const Model* model = find(blast)) collect(*model, model->first_animation, 0, 0);
    return out;
}

ZExplosion::ZExplosion(const std::string& game) {
    ZipArchive tables(game + "/Data/dat.zip");
    for (const auto& section : read_dat(tables.read("Emitters.dat"))) {
        const auto text = [&](const char* key) {
            const auto found = section.second.find(key);
            return found == section.second.end() ? std::string() : lower(found->second);
        };
        const auto number = [&](const char* key, float otherwise) {
            const std::string value = text(key);
            return value.empty() ? otherwise : static_cast<float>(std::atof(value.c_str()));
        };
        const std::string state = text("EmitState");
        if (state != "wait" && state != "start") continue;  // "off" never pours
        Emitter e;
        e.object = text("Object");
        e.waits = state == "wait";
        e.cone = text("EmitShape") == "cone";
        e.kite = number("ParticleKite", 1) != 0;
        e.align = number("ParticleAlignToVel", 0) != 0;
        e.interval = std::max(number("EmitTime", 120), 0.5f);
        e.interval_part = std::min(number("EmitTimeVariance", 0), 0.5f);
        e.width = number("EmitWidth", 0);
        e.height = number("EmitHeight", 0);
        e.depth = number("EmitDepth", 0);
        e.speed = number("EmitVelocity", 3);
        e.speed_part = std::min(number("EmitVelocityVariance", 0), 0.99f);
        e.yaw_min = number("EmitYawMin", 0) * kRadians;
        e.yaw_max = number("EmitYawMax", 0) * kRadians;
        e.cone_height = number("EmitConeHeight", 0);
        e.cone_min = number("EmitConeRadiusMin", 0);
        e.cone_max = number("EmitConeRadiusMax", 0);
        e.emitter_life = number("EmitterLife", -1) * 120;
        e.life = number("ParticleLife", 0.1f) * 120;
        e.fade = std::max(number("ParticleFadeOut", -1), 0.0f) * 120;
        e.gravity = number("ParticleGravity", 0);
        const float fps = number("ParticleTextureFPS", -1),
                    anim = number("ParticleAnimFPS", number("Particleanimfps", -1));
        if (fps > 0) e.texture_fps = fps;
        if (anim > 0) e.anim_speed = anim;  // read as a speed of the animation (assumed)
        emitters_[lower(section.first)] = e;
    }
}

void ZExplosion::walk(const Scope& scope, const Model& part, std::vector<const Model*>& chain, int depth) const {
    chain.push_back(&part);
    const float ticks = static_cast<float>(scope.blast.steps * 4) - scope.start;
    const Track* track = track_of(part, scope.animation);

    // A flash: a flat part that grows and fades with the animation. A template that is itself one and has none (a
    // scorch mark, the sparks of the tank's rail) is just there.
    if (!part.polygons.empty() && (track ? ticks < track->length : chain.size() == 1 && ticks < kStill)) {
        const float opacity = track ? track_opacity(*track, ticks) : 1;
        // The key at tick 0 is the part at rest, full size; it starts to grow at tick 1.
        const Vec3 size = track ? track_scale(*track, std::max(ticks, 1.0f)) : Vec3{1, 1, 1};
        const Matrix world = scope.place(chain, ticks);
        Matrix place = facing(scope.camera, size, {world.m[12], world.m[13], world.m[14]});
        if (lies(part)) {
            const float* m = world.m;
            const Vec3 x = {m[0], m[1], m[2]}, y = {m[4], m[5], m[6]}, z = {m[8], m[9], m[10]},
                       at = {m[12], m[13], m[14]};
            // A floor flash on a wall: it is modelled flat in x and y, so those two go into the surface.
            const bool turn = placed_on(scope.blast.normal) && std::fabs(part.polygons.front().normal.z) > 0.9f;
            place = turn ? laid(y, z, x, size, at) : laid(x, y, z, size, at);
        }
        if (opacity > 0) scope.out.push_back({&part, place, opacity, 0});
    }

    float starts = -1, stops = 1e9f;
    for (size_t i = 0; track && i < track->events.size(); ++i) {
        const Event& event = track->events[i];
        if (event.name == "emit_start") starts = event.time;
        if (event.name == "emit_stop") stops = event.time;
        if (event.name.rfind("explosion_", 0) != 0 || ticks < event.time || depth >= 3) continue;
        // e_explosion_large and the like are sizes of zExplosion, not parts of these templates.
        const Model* other = scope.find(event.name.substr(10));
        if (!other) continue;
        const Matrix world = scope.place(chain, event.time);
        const Scope inner{other->first_animation,
                          {world.m[12], world.m[13], world.m[14]},
                          scope.start + event.time,
                          hashed(scope.seed, part.name),
                          scope.blast,
                          scope.camera,
                          scope.find,
                          scope.out};
        std::vector<const Model*> below;
        walk(inner, *other, below, depth + 1);
    }

    const auto found = emitters_.find(part.name);
    const Model* particle = found == emitters_.end() ? nullptr : scope.find(found->second.object);
    if (particle) {
        const Emitter& e = found->second;
        float born = e.waits ? starts : 0;
        if (e.emitter_life >= 0) stops = std::min(stops, born + e.emitter_life);
        const uint32_t seed = hashed(scope.seed, part.name);
        const Track* grows = track_of(*particle, particle->first_animation);
        for (int i = 0; born >= 0 && born <= std::min(stops, ticks) && i < kMost; ++i) {
            Dice dice{seed + static_cast<uint32_t>(i) * 2654435761u};
            const float now = born, age = ticks - born;
            born += std::max(e.interval * (1 + e.interval_part * dice.between(-1, 1)), 0.5f);
            if (age >= e.life + e.fade) continue;

            const Matrix world = scope.place(chain, now);
            const Vec3 from = transform(
                {e.depth * dice.between(-1, 1), e.width * dice.between(-1, 1), e.height * dice.between(-1, 1)}, world);
            Vec3 way;
            if (e.cone) {
                const float radius = dice.between(e.cone_min, e.cone_max), roll = dice.between(0, 360 * kRadians);
                way = {e.cone_height, radius * std::cos(roll), radius * std::sin(roll)};
            } else {
                const float yaw = dice.between(e.yaw_min, e.yaw_max) * (dice.next() < 0.5f ? -1.0f : 1.0f);
                way = {std::cos(yaw), std::sin(yaw), 0};
            }
            way = normal(rotate(normal(way), world));
            // Units a tick; gravity takes 0.06 of its value off that every tick.
            const float speed = e.speed * (1 + e.speed_part * dice.between(-1, 1)) / 6;
            const Vec3 at = {from.x + way.x * speed * age, from.y + way.y * speed * age,
                             std::max(scope.blast.floor, from.z + way.z * speed * age - 0.03f * e.gravity * age * age)};

            // From tick 1 on, as above.
            const Vec3 size = grows ? track_scale(*grows, std::max(std::min(age * e.anim_speed, grows->length), 1.0f))
                                    : Vec3{1, 1, 1};
            Puff puff;
            puff.model = particle;
            if (e.align) {
                const Vec3 x = normal({way.x * speed, way.y * speed, way.z * speed - 0.06f * e.gravity * age});
                const Vec3 y = normal({-x.y, x.x, 0});
                puff.place =
                    laid(x, y, {x.y * y.z - x.z * y.y, x.z * y.x - x.x * y.z, x.x * y.y - x.y * y.x}, size, at);
            } else if (e.kite) {
                puff.place = facing(scope.camera, size, at);
            } else {
                Matrix turned = part_place(*particle, particle->first_animation, age, true);
                turned.m[12] = at.x;
                turned.m[13] = at.y;
                turned.m[14] = at.z;
                puff.place = turned;
            }
            puff.opacity = age < e.life ? 1 : 1 - (age - e.life) / e.fade;
            puff.frame = static_cast<int>(age / 120 * e.texture_fps);
            scope.out.push_back(puff);
        }
    }

    for (const Model& child : part.children) walk(scope, child, chain, depth);
    chain.pop_back();
}

void ZExplosion::puffs(const Blast& blast, const Camera& camera, const Find& find, std::vector<Puff>& out) const {
    const Model* model = find(blast.model);
    if (!model) return;
    const Scope scope{model->first_animation, blast.at, 0, blast.seed, blast, camera, find, out};
    std::vector<const Model*> chain;
    walk(scope, *model, chain, 0);
}

void ZExplosion::puffs(const Streak& streak, const Camera& camera, const Find& find, std::vector<Puff>& out) const {
    const Model* model = find(streak.model);
    const Vec3 along = {streak.to.x - streak.from.x, streak.to.y - streak.from.y, streak.to.z - streak.from.z};
    const float length = std::sqrt(along.x * along.x + along.y * along.y + along.z * along.z);
    if (!model || length <= 0 || streak.opacity() <= 0) return;
    const Vec3 x = normal(along);
    Vec3 y = normal({-x.y, x.x, 0}), z = {x.y * y.z - x.z * y.y, x.z * y.x - x.x * y.z, x.x * y.y - x.y * y.x};
    if (streak.turns) {
        const Vec3 eye = {camera.position.x - streak.from.x, camera.position.y - streak.from.y,
                          camera.position.z - streak.from.z};
        const float share = eye.x * x.x + eye.y * x.y + eye.z * x.z;
        z = normal({eye.x - x.x * share, eye.y - x.y * share, eye.z - x.z * share});
        y = {z.y * x.z - z.z * x.y, z.z * x.x - z.x * x.z, z.x * x.y - z.y * x.x};
    }
    // As the original (zTank.dll 0x10003a00, zTitan.dll 0x10004240): the template's animation stands at as many ticks
    // as the beam is long, which stretches the strip and carries the glare at its far end along.
    const std::string& animation = model->first_animation;
    const std::function<void(const Model&, const Matrix&, float)> draw = [&](const Model& part, const Matrix& place,
                                                                             float plain) {
        if (!part.polygons.empty()) {
            const Track* track = track_of(part, animation);
            const Vec3 size = track && !track->scales.empty() ? track_scale(*track, length) : Vec3{plain, 1, 1};
            out.push_back(
                {&part, multiply(laid({1, 0, 0}, {0, 1, 0}, {0, 0, 1}, size, {}), place), streak.opacity(), 0});
        }
        for (const Model& child : part.children)
            draw(child, multiply(part_place(child, animation, length, false), place), 1);
    };
    draw(*model, laid(x, y, z, {1, 1, 1}, streak.from), length);
}

std::vector<const Model*> ZExplosion::parts(const std::string& blast, const Find& find) const {
    std::vector<const Model*> out;
    const std::function<void(const Model&, const std::string&, int)> collect =
        [&](const Model& part, const std::string& animation, int depth) {
            if (!part.polygons.empty()) out.push_back(&part);
            const auto emitter = emitters_.find(part.name);
            if (emitter != emitters_.end())
                if (const Model* particle = find(emitter->second.object)) out.push_back(particle);
            if (const Track* track = track_of(part, animation))
                for (const Event& event : track->events)
                    if (event.name.rfind("explosion_", 0) == 0 && depth < 3)
                        if (const Model* other = find(event.name.substr(10)))
                            collect(*other, other->first_animation, depth + 1);
            for (const Model& child : part.children) collect(child, animation, depth);
        };
    if (const Model* model = find(blast)) collect(*model, model->first_animation, 0);
    return out;
}

}  // namespace sz
