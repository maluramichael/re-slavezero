// The game's level files: templates (.con) and placed regions (.reg), docs/exploration.md. World coordinates are
// z up. All readers throw std::runtime_error on data they do not understand.
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace sz {

struct Vec3 {
    float x = 0, y = 0, z = 0;
};

// 4x4, row by row, the position in the last row: a point is a row vector multiplied from the left.
struct Matrix {
    float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
};

struct Corner {
    float u = 0, v = 0;
    uint32_t vertex = 0;
};

constexpr uint8_t kPolygonTwoSided = 0x4, kPolygonHalfAlpha = 0x8, kPolygonFullbright = 0x10;

// Convex, corners [first, first + count) of the model.
struct Polygon {
    Vec3 normal;
    uint8_t flags = 0;
    uint32_t first = 0, count = 0;
    std::string texture;  // lower case, without ".tex"
};

struct Quat {
    float x = 0, y = 0, z = 0, w = 1;
};

// Keys of one part in one animation. Times are ticks of the game (1/120 s); the turn and the offset come on top of the
// part's place in its parent. Between two keys the game follows curves: squad with `control` for the turns, a Hermite
// spline with the tangents `in` and `out` for the offsets.
struct TurnKey {
    float time = 0;
    Quat turn, control;
};
struct MoveKey {
    float time = 0;
    Vec3 offset, in, out;
};
// A name at a moment of an animation; the scripts act on it.
struct Event {
    float time = 0;    // ticks
    std::string name;  // lower case
};
// The opacity of a part, 0 to 1: how neon signs flicker. A Hermite spline with the tangents `in` and `out`.
struct FadeKey {
    float time = 0, in = 0, out = 0, value = 1;
};
struct Track {
    float length = 0;  // of the animation, in ticks
    std::vector<FadeKey> fades;
    std::vector<TurnKey> turns;
    std::vector<MoveKey> moves;
    std::vector<MoveKey> scales;  // only particles and flares use them here
    std::vector<Event> events;
    // Of a lamp: its colour, its strength and the two ends of its reach.
    std::vector<MoveKey> colours;
    std::vector<FadeKey> powers, nears, fars;
};

// A lamp (record 121). It shines on what the camera scenes move, everything else has its light in the light maps. With
// the flag for the glow (the light itself) or the ghosts (what the lens makes of it) it flares (scene/flare.h).
constexpr uint32_t kLampPoint = 0x2, kLampSpot = 0x4, kLampGlow = 0x40, kLampGhosts = 0x80, kLampNotOnVertices = 0x100;
struct Lamp {
    uint32_t flags = 0;                    // 0: none
    float full = 0, reach = 0, power = 0;  // full light up to `full`, none from `reach` on
    Vec3 colour;                           // 0 to 1
    float inner = 0, outer = 0;            // half angles of a spot's cone, radians
    Vec3 at, ahead;                        // in the world; ahead: where a spot looks away from
};

// A ball of a model that stops the player, as vehicles have them.
struct Ball {
    Vec3 at;
    float radius = 0;
};

struct Model {
    std::string name;
    Matrix matrix;                        // of a child: its place in the parent; of a whole template: not used
    uint32_t flags = 0;                   // of the part (record 103), kPartStrip
    std::vector<Vec3> vertices, normals;  // normals by vertex
    std::vector<Corner> corners;
    std::vector<Polygon> polygons;
    std::vector<Ball> balls;
    Lamp lamp;  // of a part that is one, not placed yet
    std::vector<Model> children;
    std::map<std::string, Track> tracks;  // by animation name, lower case
    std::string first_animation;          // the one the file names first, the one an object without script plays
};

// By name in lower case.
using Templates = std::map<std::string, Model>;

constexpr uint32_t kInstanceHidden = 0x40;
constexpr uint32_t kInstanceDecoration = 0x80;  // nothing bumps into it
// The textures of the object wander, each at its own speed (scroll_offset).
constexpr uint32_t kInstanceScrollSlow = 0x8, kInstanceScroll = 0x10, kInstanceScrollFast = 0x20;
constexpr uint32_t kInstanceWater = 0x400;
// No walls and floors for the player: what moves (0x4), decoration and water.
constexpr uint32_t kInstancePassable = 0x4 | kInstanceDecoration | kInstanceWater;
// Hidden with this: stops only enemies, as their block boxes and ramps.
constexpr uint32_t kInstanceEnemiesOnly = 0x10000;

struct Instance {
    std::string name;  // of the template, lower case; empty: nothing to draw
    uint32_t flags = 0;
    Matrix matrix;
    int shadow = -1;  // index of the light map of its first polygon, -1: none
    // Of objects the level's scripts run: the script (zpiranha), the object's own name and its values as the file holds
    // them, the fields of the script's object in order.
    std::string script, object;
    std::vector<uint8_t> properties;
};

// Word `index` of an object's values, 0: it has none there.
uint32_t word(const Instance& instance, size_t index);
// The same word as a float.
float real(const Instance& instance, size_t index);

// The first part of a model that has animations, itself included; nullptr: none.
const Model* animated_part(const Model& model);
// Adds the names of the events from `from` to before `to`, both ticks into the animation.
void events_between(const Track& track, float from, float to, std::vector<std::string>& out);

// Light map of one polygon: width x height texels and the place of each of its corners on it.
struct Shadow {
    float u[4] = {}, v[4] = {};
    int width = 0, height = 0;
    size_t first = 0;  // in Region::texels
};

struct Region {
    std::vector<Instance> instances;
    std::vector<Shadow> shadows;
    std::vector<uint16_t> texels;   // ARGB1555
    std::vector<std::string> sees;  // the regions drawn with this one while the camera is in it, lower case
};

// The mission's blueprint.bp: the boxes that say which region a point is in (slavezero.exe 0x0043b660, 0x0043b3e0).
class Blueprint {
public:
    Blueprint() = default;  // no region anywhere
    explicit Blueprint(const std::vector<uint8_t>& bp);
    // The name of the region (lower case), empty: the point is in none.
    std::string region_at(const Vec3& point) const;
    // Whether the point is in the boxes of the region of this name.
    bool inside(const std::string& region, const Vec3& point) const;

private:
    struct Node {
        int child, sibling, shapes, first, region;  // -1: none
    };
    struct Shape {
        uint32_t axis;
        float low, high;
    };
    bool holds(const Node& node, const Vec3& point) const;
    std::vector<Node> nodes_;
    std::vector<Shape> shapes_;
    std::vector<std::string> regions_;
};

std::string lower(std::string text);
Matrix multiply(const Matrix& first, const Matrix& then);
Vec3 transform(const Vec3& point, const Matrix& matrix);
Vec3 rotate(const Vec3& direction, const Matrix& matrix);

// A part with this flag turns round its own x axis so that its z axis looks at the camera, as it moves: the beams of
// the hovercars, tracers, flashes (slavezero.exe TurnStripToCamera 0x428d50, called for the object flag 0x100000).
constexpr uint32_t kPartStrip = 0x2000;
// A part with this flag turns round its own z axis so that its x axis looks at the camera: the glows of street lamps,
// flares and sparks of explosions, muzzle cores (slavezero.exe 0x00428f20, called by 0x00431fc0 without kPartStrip).
constexpr uint32_t kPartGlare = 0x4000;
// A part that takes the camera's rotation as it is drawn, keeping its place and size: flames, flares, lamps and other
// flat sprites with their face at +x (slavezero.exe 0x00431fc0, only without kPartStrip and kPartGlare).
constexpr uint32_t kPartSprite = 0x100;
// The unit axes of a part in the world and where it stands.
struct Frame {
    Vec3 at, x, y, z;
};
Frame frame_of(const Matrix& world);
// The same part turned to look at `camera`: x stays, z is the part of the way to the camera that is across x, y
// follows.
Frame strip_frame(const Frame& frame, const Vec3& camera);
// The same for a glare: z stays, x is the part of the way to the camera that is across z (the world's x within one
// unit of that axis, as the original), y follows.
Frame glare_frame(const Frame& frame, const Vec3& camera);
// A vector (or a point relative to `from.at`) of the frame `from`, as it lies in the frame `to`.
Vec3 reframe(const Vec3& offset, const Frame& from, const Frame& to);

// What an animation does to one part.
struct PartPose {
    Quat turn;
    Vec3 offset;
};
// `time` ticks into the animation; beyond the end it starts over (`loop`) or stays.
PartPose part_pose(const Model& part, const std::string& animation, float time, bool loop);
// The place of the part in its parent.
Matrix part_place(const Model& part, const PartPose& pose, float tilt = 0, float side = 0);
Matrix part_place(const Model& part, const std::string& animation, float time, bool loop);

// The pose a change of animation comes from, and how much of the new one shows already, 1: all of it.
struct Fade {
    std::string animation;
    float time = 0;
    bool loop = true;
    float weight = 1;
};
// An animation laid over the part named `from` and everything below it (the upper body firing a gun while the legs
// walk), `weight` of it showing, 0: none. The part named `except` and everything below it keep their own movement.
struct Overlay {
    std::string animation, from;
    float time = 0, weight = 0;
    std::string except;
    // The parts named `chest` and `head` tip by `tilt` degrees about their own joints, positive up, on top of whatever
    // animation shows: the mech follows the view. As zPlayer.dll turns the matrices its torso and skull sit on.
    float tilt = 0;
    std::string chest, head;  // head empty: it stays as it is
    float side = 0;           // and the chest turns by this to the left: at what a camera scene has it aim at
    float glance = 0;         // the head by this: where the mouse is heading
    // Over all that, from `swap_from` down: one gun goes to the back and the other comes into the hand. `swap_fade`:
    // the pose this one comes from when the change starts anew in the middle of one.
    std::string swap;
    float swap_time = 0, swap_weight = 0;
    std::string swap_from;
    // An enemy's shot: the animation runs once over `from`, and what it covers takes its scale keys, the flash.
    bool shot = false;
    Fade swap_fade;
};
// What of an overlay reaches a part.
struct Covered {
    bool gun = false, swap = false;
};
PartPose blend(const PartPose& from, const PartPose& to, float weight);
// What of the overlay reaches `part`, `above` for its parent.
Covered overlaid(const Model& part, const Overlay& over, Covered above);
// The place of `part` in its parent with the animation, the fade it comes from, the overlay (where it `covered` the
// part) and the tilt.
Matrix posed_place(const Model& part, const std::string& animation, float time, bool loop, const Fade& from,
                   const Overlay& over, Covered covered);
// Where the part named `name` below `root` stands when the model is posed like that at `place`; false: no such part.
bool part_world(const Model& root, const Matrix& place, const std::string& name, const std::string& animation,
                float time, bool loop, const Fade& from, const Overlay& over, Matrix& out);

// The opacity `time` ticks into the animation of the track; 1 without keys. Never below 0.
float track_opacity(const Track& track, float time);

// The size `time` ticks into the animation of the track, by axis; 1 without keys.
Vec3 track_scale(const Track& track, float time);

// The lamp of this part at `world`, as its animation has it at `time`.
Lamp lamp_at(const Model& part, const Matrix& world, const std::string& animation, float time, bool loop);
// What it adds to the light at a point with this normal, 0: it does not reach it.
Vec3 lamp_light(const Lamp& lamp, const Vec3& at, const Vec3& normal, bool two_sided);

// How far the textures of an object with these flags have wandered `ticks` after the start: 0 to below 1, to be added
// to the v of the file.
float scroll_offset(uint32_t flags, uint64_t ticks);

// Adds all templates of a .con file (one or many, one after another); the first of a name stays.
void read_templates(const std::vector<uint8_t>& con, Templates& out);
Region read_region(const std::vector<uint8_t>& reg);

}  // namespace sz
