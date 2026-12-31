#include "assets/level.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <functional>
#include <stdexcept>
#include <utility>

#include "assets/bytes.h"

namespace sz {
namespace {

// Both files are made of records: u32 type, u32 size, payload.
struct Record {
    uint32_t type = 0;
    const uint8_t* data = nullptr;
    size_t size = 0;
};

std::vector<Record> records(const uint8_t* data, size_t size) {
    std::vector<Record> out;
    for (size_t at = 0; at < size;) {
        if (size - at < 8 || u32(data + at + 4) > size - at - 8) throw std::runtime_error("broken level record");
        out.push_back({u32(data + at), data + at + 8, u32(data + at + 4)});
        at += 8 + out.back().size;
    }
    return out;
}

float f32(const uint8_t* at) {
    float value;
    std::memcpy(&value, at, sizeof(value));
    return value;
}

Vec3 vec3(const uint8_t* at) {
    return {f32(at), f32(at + 4), f32(at + 8)};
}

Matrix matrix(const uint8_t* at) {
    Matrix out;
    std::memcpy(out.m, at, sizeof(out.m));
    return out;
}

// A name in a field of `size` bytes, ended by the first zero.
std::string name(const uint8_t* at, size_t size) {
    return lower(std::string(reinterpret_cast<const char*>(at), std::find(at, at + size, 0) - at));
}

constexpr uint32_t kStatic = 100, kAnimated = 101;
constexpr size_t kName = 32, kMatrix = 64, kPolygonSize = 40, kVertexSize = 24, kCornerSize = 12;
constexpr size_t kBallSize = 20, kLampSize = 140;
constexpr size_t kMove = 40, kFade = 16;  // keys

// `count` keys from `first` on of a record; without keys `first` holds anything.
void check_keys(const Record& record, size_t size, size_t count, size_t first, const std::string& part) {
    if (count && (first > record.size / size || count > record.size / size - first))
        throw std::runtime_error("broken animation: " + part);
}

std::vector<MoveKey> move_keys(const Record& record, size_t count, size_t first, const std::string& part) {
    check_keys(record, kMove, count, first, part);
    std::vector<MoveKey> out;
    for (size_t k = 0; k < count; ++k) {
        const uint8_t* key = record.data + (first + k) * kMove;
        out.push_back({f32(key), vec3(key + 28), vec3(key + 4), vec3(key + 16)});
    }
    return out;
}

std::vector<FadeKey> fade_keys(const Record& record, size_t count, size_t first, const std::string& part) {
    check_keys(record, kFade, count, first, part);
    std::vector<FadeKey> out;
    for (size_t k = 0; k < count; ++k) {
        const uint8_t* key = record.data + (first + k) * kFade;
        out.push_back({f32(key), f32(key + 4), f32(key + 8), f32(key + 12)});
    }
    return out;
}

// The keys that change a lamp: colour, strength, near and far.
struct LampKeys {
    Record colours, powers, nears, fars;
};

// Record 104 names the animations of a part and says which keys of 105 (turns), 106 (moves) and 107 (scales) and
// which events of 108 belong to each, and those of 109 (colour), 111 (strength), 114 (near) and 115 (far) of a lamp.
void read_tracks(const Record& table, const Record& turns, const Record& moves, const Record& scales,
                 const Record& events, const Record& fades, const LampKeys& lamp, Model& out) {
    constexpr size_t kEntry = 128, kTurn = 36, kEvent = 68;
    // Every animation may name all keys of its part: thousands of them would copy them thousands of times. In the game
    // no key is named twice.
    const size_t most_keys =
        4 * (turns.size / kTurn + moves.size / kMove + scales.size / kMove + events.size / kEvent +
             (fades.size + lamp.powers.size + lamp.nears.size + lamp.fars.size) / kFade + lamp.colours.size / kMove);
    size_t keys = 0;
    for (size_t i = 0; i + kEntry <= table.size; i += kEntry) {
        const uint8_t* at = table.data + i;
        Track track;
        track.length = f32(at + 36);
        const size_t move_count = u32(at + 40), move_first = u32(at + 44);
        const size_t turn_count = u32(at + 48), turn_first = u32(at + 52);
        if (move_first > moves.size / kMove || move_count > moves.size / kMove - move_first ||
            turn_first > turns.size / kTurn || turn_count > turns.size / kTurn - turn_first)
            throw std::runtime_error("broken animation: " + out.name);
        for (size_t k = turn_first; k < turn_first + turn_count; ++k) {
            const uint8_t* key = turns.data + k * kTurn;
            const auto quat = [key](size_t at) {
                return Quat{f32(key + at), f32(key + at + 4), f32(key + at + 8), f32(key + at + 12)};
            };
            track.turns.push_back({f32(key), quat(4), quat(20)});
        }
        for (size_t k = move_first; k < move_first + move_count; ++k) {
            const uint8_t* key = moves.data + k * kMove;
            track.moves.push_back({f32(key), vec3(key + 28), vec3(key + 4), vec3(key + 16)});
        }
        track.scales = move_keys(scales, u32(at + 56), u32(at + 60), out.name);
        const size_t event_count = u32(at + 80), event_first = u32(at + 84);
        if (event_first > events.size / kEvent || event_count > events.size / kEvent - event_first)
            throw std::runtime_error("broken animation: " + out.name);
        for (size_t k = event_first; k < event_first + event_count; ++k) {
            const uint8_t* event = events.data + k * kEvent;
            track.events.push_back({f32(event), name(event + 4, kEvent - 4)});
        }
        track.fades = fade_keys(fades, u32(at + 72), u32(at + 76), out.name);
        if (out.lamp.flags) {
            track.colours = move_keys(lamp.colours, u32(at + 64), u32(at + 68), out.name);
            track.powers = fade_keys(lamp.powers, u32(at + 88), u32(at + 92), out.name);
            track.nears = fade_keys(lamp.nears, u32(at + 112), u32(at + 116), out.name);
            track.fars = fade_keys(lamp.fars, u32(at + 120), u32(at + 124), out.name);
        }
        keys += track.turns.size() + track.moves.size() + track.scales.size() + track.events.size() +
                track.fades.size() + track.colours.size() + track.powers.size() + track.nears.size() +
                track.fars.size();
        if (keys > most_keys) throw std::runtime_error("broken animation: " + out.name);
        if (i == 0) out.first_animation = name(at, kName);
        out.tracks.emplace(name(at, kName), std::move(track));
    }
}

// The parts of the real models lie at most 18 deep; the walks over a model recurse.
constexpr int kMostNesting = 64;

Model model(const uint8_t* data, size_t size, int depth = 0) {
    if (depth > kMostNesting) throw std::runtime_error("models nested too deep");
    Model out;
    const uint8_t* textures = nullptr;
    size_t textures_size = 0;
    Record table, turns, moves, scales, events, fades;
    LampKeys lamp;
    for (const Record& record : records(data, size)) {
        const uint8_t* at = record.data;
        if (record.type == kStatic || record.type == kAnimated) {
            out.children.push_back(model(at, record.size, depth + 1));
        } else if (record.type == 102) {
            out.name = name(at, std::min(record.size, kName));
        } else if (record.type == 103 && record.size >= kMatrix) {
            out.matrix = matrix(at);
            if (record.size >= kMatrix + 4) out.flags = u32(at + kMatrix);
        } else if (record.type == 104) {
            table = record;
        } else if (record.type == 105) {
            turns = record;
        } else if (record.type == 106) {
            moves = record;
        } else if (record.type == 107) {
            scales = record;
        } else if (record.type == 108) {
            events = record;
        } else if (record.type == 110) {
            fades = record;
        } else if (record.type == 109) {
            lamp.colours = record;
        } else if (record.type == 111) {
            lamp.powers = record;
        } else if (record.type == 114) {
            lamp.nears = record;
        } else if (record.type == 115) {
            lamp.fars = record;
        } else if (record.type == 121 && record.size >= kLampSize) {
            out.name = name(at, kName);  // a lamp has no record 102
            out.lamp.flags = u32(at + 32);
            out.lamp.full = f32(at + 36);
            out.lamp.reach = f32(at + 40);
            out.lamp.power = f32(at + 52);
            out.lamp.colour = vec3(at + 56);
            out.lamp.inner = f32(at + 68);
            out.lamp.outer = f32(at + 72);
        } else if (record.type == 116) {
            for (size_t i = 0; i + kBallSize <= record.size; i += kBallSize)
                if (u32(at + i + 16) & 1) out.balls.push_back({vec3(at + i), f32(at + i + 12)});
        } else if (record.type == 117) {
            for (size_t i = 0; i + kPolygonSize <= record.size; i += kPolygonSize) {
                Polygon polygon;
                polygon.normal = vec3(at + i);
                polygon.flags = at[i + 16];
                polygon.count = at[i + 17];
                polygon.first = u32(at + i + 20);
                out.polygons.push_back(polygon);
            }
        } else if (record.type == 118) {
            for (size_t i = 0; i + kVertexSize <= record.size; i += kVertexSize) {
                out.vertices.push_back(vec3(at + i));
                out.normals.push_back(vec3(at + i + 12));
            }
        } else if (record.type == 119) {
            for (size_t i = 0; i + kCornerSize <= record.size; i += kCornerSize)
                out.corners.push_back({f32(at + i), f32(at + i + 4), u32(at + i + 8)});
        } else if (record.type == 120) {
            textures = at;
            textures_size = record.size;
        }
    }
    for (const Corner& corner : out.corners)
        if (corner.vertex >= out.vertices.size()) throw std::runtime_error("model corner without vertex: " + out.name);
    for (size_t i = 0; i < out.polygons.size(); ++i) {
        Polygon& polygon = out.polygons[i];
        if (polygon.first > out.corners.size() || polygon.count > out.corners.size() - polygon.first)
            throw std::runtime_error("model polygon without corners: " + out.name);
        if ((i + 1) * kName <= textures_size) polygon.texture = name(textures + i * kName, kName);
        if (polygon.texture.empty()) polygon.texture = "phoney64";  // as the original
    }
    read_tracks(table, turns, moves, scales, events, fades, lamp, out);
    return out;
}

}  // namespace

std::string lower(std::string text) {
    for (char& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return text;
}

uint32_t word(const Instance& instance, size_t index) {
    const bool there = (index + 1) * 4 <= instance.properties.size();
    return there ? u32(instance.properties.data() + index * 4) : 0;
}

float real(const Instance& instance, size_t index) {
    const uint32_t bits = word(instance, index);
    float value = 0;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

const Model* animated_part(const Model& model) {
    if (!model.tracks.empty()) return &model;
    for (const Model& child : model.children)
        if (const Model* found = animated_part(child)) return found;
    return nullptr;
}

static float curve(const std::vector<FadeKey>& keys, float time, float otherwise) {
    if (keys.empty()) return otherwise;
    size_t next = 0;
    while (next < keys.size() && keys[next].time < time) ++next;
    if (next == 0) return std::max(keys.front().value, 0.0f);
    if (next == keys.size()) return std::max(keys.back().value, 0.0f);
    const FadeKey &a = keys[next - 1], &b = keys[next];
    const float t = b.time > a.time ? (time - a.time) / (b.time - a.time) : 1.0f, t2 = t * t, t3 = t2 * t;
    const float value =
        (2 * t3 - 3 * t2 + 1) * a.value + (3 * t2 - 2 * t3) * b.value + (t3 - 2 * t2 + t) * a.out + (t3 - t2) * b.in;
    return std::max(value, 0.0f);
}

float track_opacity(const Track& track, float time) {
    return curve(track.fades, time, 1);
}

float scroll_offset(uint32_t flags, uint64_t ticks) {
    const uint64_t period = flags & kInstanceScrollSlow   ? 1024
                            : flags & kInstanceScroll     ? 256
                            : flags & kInstanceScrollFast ? 64
                                                          : 0;
    return period ? static_cast<float>(ticks % period) / static_cast<float>(period) : 0.0f;
}

void events_between(const Track& track, float from, float to, std::vector<std::string>& out) {
    for (const Event& event : track.events)
        if (event.time >= from && event.time < to) out.push_back(event.name);
}

Matrix multiply(const Matrix& first, const Matrix& then) {
    Matrix out;
    for (int row = 0; row < 4; ++row)
        for (int col = 0; col < 4; ++col) {
            float sum = 0;
            for (int i = 0; i < 4; ++i) sum += first.m[row * 4 + i] * then.m[i * 4 + col];
            out.m[row * 4 + col] = sum;
        }
    return out;
}

Vec3 rotate(const Vec3& d, const Matrix& matrix) {
    const float* m = matrix.m;
    return {d.x * m[0] + d.y * m[4] + d.z * m[8], d.x * m[1] + d.y * m[5] + d.z * m[9],
            d.x * m[2] + d.y * m[6] + d.z * m[10]};
}

Vec3 transform(const Vec3& point, const Matrix& matrix) {
    const Vec3 turned = rotate(point, matrix);
    return {turned.x + matrix.m[12], turned.y + matrix.m[13], turned.z + matrix.m[14]};
}

// ponytail: straight between the keys; the files also hold the control points of the original's curves.
namespace {

Quat slerp(const Quat& a, const Quat& b, float t) {
    float cosine = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
    const float sign = cosine < 0 ? -1.0f : 1.0f;  // the short way round
    cosine *= sign;
    float from = 1 - t, to = t;
    if (cosine < 0.9995f) {
        const float angle = std::acos(cosine), sine = std::sin(angle);
        from = std::sin(from * angle) / sine;
        to = std::sin(to * angle) / sine;
    }
    to *= sign;
    Quat q = {from * a.x + to * b.x, from * a.y + to * b.y, from * a.z + to * b.z, from * a.w + to * b.w};
    const float length = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (length <= 0) return {};
    return {q.x / length, q.y / length, q.z / length, q.w / length};
}

// The keys around `time` and how far between them it lies.
template <class Keys>
std::pair<std::pair<size_t, size_t>, float> around(const Keys& keys, float time) {
    size_t next = 0;
    while (next < keys.size() && keys[next].time < time) ++next;
    const size_t last = std::min(next, keys.size() - 1), before = next ? next - 1 : 0;
    const float span = keys[last].time - keys[before].time;
    const float part_of = span > 0 ? std::min(std::max((time - keys[before].time) / span, 0.0f), 1.0f) : 1.0f;
    return {{before, last}, part_of};
}

// The value of move or scale keys at `time`.
Vec3 spline(const std::vector<MoveKey>& keys, float time) {
    const auto at = around(keys, time);
    const MoveKey &a = keys[at.first.first], &b = keys[at.first.second];
    const float t = at.second, t2 = t * t, t3 = t2 * t;
    const float from = 2 * t3 - 3 * t2 + 1, to = 3 * t2 - 2 * t3, leave = t3 - 2 * t2 + t, arrive = t3 - t2;
    const auto along = [&](float p0, float p1, float m0, float m1) {
        return from * p0 + to * p1 + leave * m0 + arrive * m1;
    };
    return {along(a.offset.x, b.offset.x, a.out.x, b.in.x), along(a.offset.y, b.offset.y, a.out.y, b.in.y),
            along(a.offset.z, b.offset.z, a.out.z, b.in.z)};
}

}  // namespace

PartPose part_pose(const Model& part, const std::string& animation, float time, bool loop) {
    PartPose pose;
    const auto found = part.tracks.find(animation);
    if (found == part.tracks.end()) return pose;
    const Track& track = found->second;
    if (loop && track.length > 0) time = std::fmod(time, track.length);
    if (!track.turns.empty()) {
        const auto at = around(track.turns, time);
        const TurnKey &a = track.turns[at.first.first], &b = track.turns[at.first.second];
        const float t = at.second;
        pose.turn = slerp(slerp(a.turn, b.turn, t), slerp(a.control, b.control, t), 2 * t * (1 - t));
    }
    if (!track.moves.empty()) pose.offset = spline(track.moves, time);
    return pose;
}

Vec3 track_scale(const Track& track, float time) {
    return track.scales.empty() ? Vec3{1, 1, 1} : spline(track.scales, time);
}

Lamp lamp_at(const Model& part, const Matrix& world, const std::string& animation, float time, bool loop) {
    Lamp out = part.lamp;
    out.at = {world.m[12], world.m[13], world.m[14]};
    out.ahead = {world.m[8], world.m[9], world.m[10]};
    const auto found = part.tracks.find(animation);
    if (found == part.tracks.end()) return out;
    const Track& track = found->second;
    if (loop && track.length > 0) time = std::fmod(time, track.length);
    if (!track.colours.empty()) out.colour = spline(track.colours, time);
    out.power = curve(track.powers, time, out.power);
    out.full = curve(track.nears, time, out.full);
    out.reach = curve(track.fars, time, out.reach);
    return out;
}

// As the original (0x424560): by the angle to the lamp, falling off from near to far and at the rim of a spot's cone.
Vec3 lamp_light(const Lamp& lamp, const Vec3& at, const Vec3& normal, bool two_sided) {
    const Vec3 to = {lamp.at.x - at.x, lamp.at.y - at.y, lamp.at.z - at.z};
    const float square = to.x * to.x + to.y * to.y + to.z * to.z;
    if (square > lamp.reach * lamp.reach || square <= 0) return {};
    const float distance = std::sqrt(square);
    float share = (to.x * normal.x + to.y * normal.y + to.z * normal.z) / distance;
    if (two_sided) share = std::fabs(share);
    if (share <= 0) return {};
    if (lamp.flags & kLampSpot) {
        const float along = (to.x * lamp.ahead.x + to.y * lamp.ahead.y + to.z * lamp.ahead.z) / distance;
        const float angle = std::acos(std::min(std::max(along, -1.0f), 1.0f));
        if (along <= 0 || angle >= lamp.outer) return {};
        if (angle > lamp.inner) share *= (lamp.outer - angle) / (lamp.outer - lamp.inner);
    }
    if (distance > lamp.full) share *= (lamp.reach - distance) / (lamp.reach - lamp.full);
    share *= lamp.power;
    return {lamp.colour.x * share, lamp.colour.y * share, lamp.colour.z * share};
}

PartPose blend(const PartPose& from, const PartPose& to, float weight) {
    return {
        slerp(from.turn, to.turn, weight),
        {from.offset.x + (to.offset.x - from.offset.x) * weight, from.offset.y + (to.offset.y - from.offset.y) * weight,
         from.offset.z + (to.offset.z - from.offset.z) * weight}};
}

Frame frame_of(const Matrix& world) {
    const auto row = [&](int at) {
        const float* m = world.m + at * 4;
        const float length = std::sqrt(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]);
        return length > 0 ? Vec3{m[0] / length, m[1] / length, m[2] / length} : Vec3{};
    };
    return {{world.m[12], world.m[13], world.m[14]}, row(0), row(1), row(2)};
}

Frame strip_frame(const Frame& frame, const Vec3& camera) {
    const Vec3 to = {camera.x - frame.at.x, camera.y - frame.at.y, camera.z - frame.at.z};
    const float along = to.x * frame.x.x + to.y * frame.x.y + to.z * frame.x.z;
    Vec3 z = {to.x - frame.x.x * along, to.y - frame.x.y * along, to.z - frame.x.z * along};
    const float length = std::sqrt(z.x * z.x + z.y * z.y + z.z * z.z);
    if (length * length < 1e-6f) return frame;  // on the axis: nowhere to turn to
    z = {z.x / length, z.y / length, z.z / length};
    const Vec3& x = frame.x;
    return {frame.at, x, {z.y * x.z - z.z * x.y, z.z * x.x - z.x * x.z, z.x * x.y - z.y * x.x}, z};
}

Frame glare_frame(const Frame& frame, const Vec3& camera) {
    const Vec3 to = {camera.x - frame.at.x, camera.y - frame.at.y, camera.z - frame.at.z};
    const Vec3& z = frame.z;
    const float along = to.x * z.x + to.y * z.y + to.z * z.z;
    Vec3 x = {to.x - z.x * along, to.y - z.y * along, to.z - z.z * along};
    const float length = std::sqrt(x.x * x.x + x.y * x.y + x.z * x.z);
    x = length < 1 ? Vec3{1, 0, 0} : Vec3{x.x / length, x.y / length, x.z / length};
    Vec3 y = {z.y * x.z - z.z * x.y, z.z * x.x - z.x * x.z, z.x * x.y - z.y * x.x};
    const float side = std::sqrt(y.x * y.x + y.y * y.y + y.z * y.z);
    if (side > 0) y = {y.x / side, y.y / side, y.z / side};
    return {frame.at, x, y, z};
}

Vec3 reframe(const Vec3& offset, const Frame& from, const Frame& to) {
    const auto dot = [](const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; };
    const float a = dot(offset, from.x), b = dot(offset, from.y), c = dot(offset, from.z);
    return {to.x.x * a + to.y.x * b + to.z.x * c, to.x.y * a + to.y.y * b + to.z.y * c,
            to.x.z * a + to.y.z * b + to.z.z * c};
}

Matrix part_place(const Model& part, const PartPose& pose, float tilt, float side) {
    const float x = pose.turn.x, y = pose.turn.y, z = pose.turn.z, w = pose.turn.w;
    Matrix turn;
    turn.m[0] = 1 - 2 * (y * y + z * z);
    turn.m[1] = 2 * (x * y + z * w);
    turn.m[2] = 2 * (x * z - y * w);
    turn.m[4] = 2 * (x * y - z * w);
    turn.m[5] = 1 - 2 * (x * x + z * z);
    turn.m[6] = 2 * (y * z + x * w);
    turn.m[8] = 2 * (x * z + y * w);
    turn.m[9] = 2 * (y * z - x * w);
    turn.m[10] = 1 - 2 * (x * x + y * y);
    if (tilt != 0) {
        const float a = std::cos(tilt * 0.01745329252f), b = std::sin(tilt * 0.01745329252f);
        turn = multiply(turn, {{a, 0, b, 0, 0, 1, 0, 0, -b, 0, a, 0, 0, 0, 0, 1}});
    }
    if (side != 0) {
        const float a = std::cos(side * 0.01745329252f), b = std::sin(side * 0.01745329252f);
        turn = multiply(turn, {{a, b, 0, 0, -b, a, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}});
    }
    Matrix out = multiply(turn, part.matrix);
    out.m[12] += pose.offset.x;
    out.m[13] += pose.offset.y;
    out.m[14] += pose.offset.z;
    return out;
}

Covered overlaid(const Model& part, const Overlay& over, Covered above) {
    bool starts = over.weight > 0 && part.name == over.from;
    if (starts && over.shot) {  // done once: the part goes back to what the whole plays
        const auto track = part.tracks.find(over.animation);
        starts = track != part.tracks.end() && over.time < track->second.length;
    }
    return {(above.gun || starts) && part.name != over.except,
            above.swap || (over.swap_weight > 0 && part.name == over.swap_from)};
}

Matrix posed_place(const Model& part, const std::string& animation, float time, bool loop, const Fade& from,
                   const Overlay& over, Covered covered) {
    PartPose pose = part_pose(part, animation, time, loop);
    if (from.weight < 1) pose = blend(part_pose(part, from.animation, from.time, from.loop), pose, from.weight);
    if (covered.gun && over.weight > 0) {
        // The original crossfades into a new animation over 20 ticks (it passes 20 to PlayAnim), here out of the aim
        // the recoil starts from: that damps the kick as on its pictures.
        const PartPose top =
            blend(part_pose(part, over.animation, 1, false), part_pose(part, over.animation, over.time, false),
                  std::min(over.time / 20.0f, 1.0f));
        pose = blend(pose, top, over.weight);
    }
    if (covered.swap && over.swap_weight > 0) {
        PartPose top = part_pose(part, over.swap, over.swap_time, false);
        const Fade& was = over.swap_fade;
        if (was.weight < 1) top = blend(part_pose(part, was.animation, was.time, was.loop), top, was.weight);
        pose = blend(pose, top, over.swap_weight);
    }
    if (part.name.empty()) return part_place(part, pose);
    if (part.name == over.chest) return part_place(part, pose, over.tilt, over.side);
    if (part.name == over.head) return part_place(part, pose, over.tilt, over.glance);
    return part_place(part, pose);
}

bool part_world(const Model& root, const Matrix& place, const std::string& name, const std::string& animation,
                float time, bool loop, const Fade& from, const Overlay& over, Matrix& out) {
    const std::function<bool(const Model&, const Matrix&, Covered)> walk = [&](const Model& model, const Matrix& world,
                                                                               Covered above) {
        if (model.name == name) {
            out = world;
            return true;
        }
        for (const Model& child : model.children) {
            const Covered covered = overlaid(child, over, above);
            if (walk(child, multiply(posed_place(child, animation, time, loop, from, over, covered), world), covered))
                return true;
        }
        return false;
    };
    return walk(root, place, {});
}

Matrix part_place(const Model& part, const std::string& animation, float time, bool loop) {
    return part_place(part, part_pose(part, animation, time, loop));
}

void read_templates(const std::vector<uint8_t>& con, Templates& out) {
    // Blocks "CHCH", u32 size of the block, then one template record.
    for (size_t at = 0; at < con.size();) {
        if (con.size() - at < 16 || std::memcmp(&con[at], "CHCH", 4) != 0) throw std::runtime_error("not a .con file");
        const size_t size = u32(&con[at + 4]);
        if (size < 16 || size > con.size() - at) throw std::runtime_error("broken .con block");
        const std::vector<Record> top = records(&con[at + 8], size - 8);
        if (top.size() != 1 || (top[0].type != kStatic && top[0].type != kAnimated))
            throw std::runtime_error("unknown .con block");
        Model read = model(top[0].data, top[0].size);
        const std::string key = read.name;
        out.emplace(key, std::move(read));
        at += size;
    }
}

Region read_region(const std::vector<uint8_t>& reg) {
    constexpr size_t kInstanceSize = 132, kConrefSize = 32, kShadowSize = 52;
    if (reg.size() < 8 || std::memcmp(reg.data(), "CHCH", 4) != 0 || u32(&reg[4]) != reg.size())
        throw std::runtime_error("not a .reg file");
    Region out;
    Record statics, dynamics, conrefs, headers, texels, scripts, objects, values, sees;
    for (const Record& record : records(reg.data() + 8, reg.size() - 8)) {
        if (record.type == 200) statics = record;
        if (record.type == 201) dynamics = record;
        if (record.type == 202) conrefs = record;
        if (record.type == 203) scripts = record;
        if (record.type == 204) objects = record;
        if (record.type == 205) sees = record;
        if (record.type == 209) headers = record;
        if (record.type == 210) texels = record;
        if (record.type == 212) values = record;
    }
    // Where each object's values begin; they end where the next ones begin.
    std::vector<uint32_t> starts = {static_cast<uint32_t>(values.size)};
    for (size_t i = 0; i + kInstanceSize <= dynamics.size; i += kInstanceSize)
        starts.push_back(u32(dynamics.data + i + 120));
    std::sort(starts.begin(), starts.end());
    for (size_t i = 0; i + kName <= sees.size; i += kName) out.sees.push_back(lower(name(sees.data + i, kName)));
    for (size_t i = 0; i + 2 <= texels.size; i += 2) out.texels.push_back(u16(texels.data + i));
    for (size_t i = 0; i + kShadowSize <= headers.size; i += kShadowSize) {
        const uint8_t* at = headers.data + i;
        Shadow shadow;
        shadow.first = u32(at);
        for (int k = 0; k < 4; ++k) {
            shadow.u[k] = f32(at + 4 + k * 8);
            shadow.v[k] = f32(at + 8 + k * 8);
        }
        shadow.width = 1 << (at[44] >> 4);
        shadow.height = 1 << (at[44] & 15);
        if (shadow.first > out.texels.size() ||
            static_cast<size_t>(shadow.width) * shadow.height > out.texels.size() - shadow.first)
            throw std::runtime_error("broken .reg light map");
        out.shadows.push_back(shadow);
    }
    // Likewise every object may name the whole value block. In the game their values do not overlap.
    size_t copied = 0;
    for (const Record* list : {&statics, &dynamics}) {
        for (size_t i = 0; i + kInstanceSize <= list->size; i += kInstanceSize) {
            const uint8_t* at = list->data + i;
            Instance instance;
            instance.flags = u32(at + 12);
            instance.name = name(at + 16, kName);
            instance.matrix = matrix(at + 48);
            const uint32_t conref = u32(at + 124);
            if (list == &statics && conref < conrefs.size / kConrefSize) {
                const uint32_t shadow = u32(conrefs.data + conref * kConrefSize + 16);
                if (shadow < out.shadows.size()) instance.shadow = static_cast<int>(shadow);
            }
            if (list == &dynamics) {
                const size_t script = u16(at + 112), object = u16(at + 114);
                if (script < scripts.size / kName) instance.script = name(scripts.data + script * kName, kName);
                if (object < objects.size / kName) instance.object = name(objects.data + object * kName, kName);
                const uint32_t from = u32(at + 120);
                if (from < values.size) {
                    const uint32_t to = *std::upper_bound(starts.begin(), starts.end(), from);
                    if (to <= values.size) instance.properties.assign(values.data + from, values.data + to);
                    copied += instance.properties.size();
                    if (copied > 4 * values.size) throw std::runtime_error("broken .reg values");
                }
            }
            out.instances.push_back(std::move(instance));
        }
    }
    return out;
}

Blueprint::Blueprint(const std::vector<uint8_t>& bp) {
    constexpr size_t kNode = 24, kShape = 12, kLeaf = 36;
    if (bp.size() < 8 || std::memcmp(bp.data(), "CHCH", 4) != 0 || u32(&bp[4]) != bp.size())
        throw std::runtime_error("not a blueprint");
    for (const Record& record : records(bp.data() + 8, bp.size() - 8)) {
        const uint8_t* at = record.data;
        const auto number = [&](size_t offset) { return static_cast<int>(u32(at + offset)); };
        if (record.type == 300)
            for (size_t i = 0; i + kNode <= record.size; i += kNode, at += kNode)
                nodes_.push_back({number(4), number(8), number(12), number(16), number(20)});
        if (record.type == 301)
            for (size_t i = 0; i + kShape <= record.size; i += kShape, at += kShape)
                shapes_.push_back({u32(at), f32(at + 4), f32(at + 8)});
        if (record.type == 302)
            for (size_t i = 0; i + kLeaf <= record.size; i += kLeaf, at += kLeaf)
                regions_.push_back(lower(name(at, kName)));
    }
}

bool Blueprint::holds(const Node& node, const Vec3& point) const {
    // A box: its x, y and z one after another. Else so many ranges, each along one of nine directions.
    constexpr int kBox = 999999;
    constexpr float kHalfRoot = 0.70710678f;
    const float x = point.x, y = point.y, z = point.z;
    const float along[] = {x,
                           y,
                           z,
                           (x - y) * kHalfRoot,
                           (y + x) * kHalfRoot,
                           (y - z) * kHalfRoot,
                           (z + y) * kHalfRoot,
                           (x - z) * kHalfRoot,
                           (z + x) * kHalfRoot};
    const int count = node.shapes == kBox ? 3 : node.shapes;
    for (int i = 0; i < count; ++i) {
        const size_t at = static_cast<size_t>(node.first) + static_cast<size_t>(i);
        if (at >= shapes_.size()) return false;
        const Shape& shape = shapes_[at];
        const uint32_t axis = node.shapes == kBox ? static_cast<uint32_t>(i) : shape.axis;
        if (axis < 9 && (along[axis] < shape.low || along[axis] >= shape.high)) return false;
    }
    return true;
}

bool Blueprint::inside(const std::string& region, const Vec3& point) const {
    for (const Node& node : nodes_)
        if (node.region >= 0 && static_cast<size_t>(node.region) < regions_.size() &&
            regions_[static_cast<size_t>(node.region)] == region && holds(node, point))
            return true;
    return false;
}

std::string Blueprint::region_at(const Vec3& point) const {
    if (nodes_.empty()) return {};
    const Node* node = &nodes_[0];
    // Down the tree: the first child that holds the point; none of them does: nowhere.
    for (size_t depth = 0; node->child >= 0 && depth < nodes_.size(); ++depth) {
        int next = node->child;
        for (size_t seen = 0; next >= 0 && seen < nodes_.size(); ++seen) {
            const Node& child = nodes_.at(static_cast<size_t>(next));
            if (holds(child, point)) break;
            next = child.sibling;
        }
        if (next < 0) return {};
        node = &nodes_.at(static_cast<size_t>(next));
    }
    return node->region >= 0 && static_cast<size_t>(node->region) < regions_.size()
               ? regions_[static_cast<size_t>(node->region)]
               : std::string();
}

}  // namespace sz
