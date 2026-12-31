// A mission as one still 3D picture: all regions, placed templates, textures and light maps, seen by a free camera.
#pragma once
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "assets/level.h"
#include "assets/menu_data.h"
#include "audio/noise.h"
#include "gfx/renderer.h"
#include "scene/rain.h"

namespace sz {

struct FmaPose;  // game/zfma.h

// Unit vectors in the world (z up). The original opens the view 90 degrees wide on its 4:3 picture: the focal length
// is half the width of that; a wider picture shows more to the sides.
struct Camera {
    Vec3 position, right, up, forward;
};

// Degrees. yaw 0 looks along +x, positive to the left; pitch positive up; roll positive tips the right side up.
Camera camera_at(const Vec3& position, float yaw, float pitch, float roll = 0);
// From the place of a camera object of the game (row 0 forward, row 2 up).
Camera camera_from(const Matrix& place);

// The corners of a model around its origin.
struct Box {
    Vec3 low, high;
};

// The lightning of a thunderstorm, the only light the original adds while a mission runs.
struct Lightning {
    float least = 0, most = 0;  // seconds from one flash to the next; 0: no storm
    int pattern = 0;            // which of five sequences of white and pale blue
};
// The colour of the flash `seconds` after the storm was switched on, false: none just then. The first comes at once.
bool flash_at(const Lightning& lightning, double seconds, Vec3& colour);

// Something drawn for one picture: a particle of an explosion or one of its flashes.
struct Puff {
    const Model* model = nullptr;  // handed to Scene::load() before upload()
    Matrix place;
    float opacity = 1;
    int frame = 0;        // of its textures
    uint8_t light = 255;  // 255: it glows by itself
};

class Scene {
public:
    // `mission` without ".zip"; `region` without ".reg" draws only that one. What `moves` names is left out of the
    // still picture and listed in moving(). What has no script and whose animation moves, turns or resizes it or
    // changes its lamps becomes an actor of play(); its walls stay where it was placed. Throws std::runtime_error.
    Scene(const std::string& game, const std::string& mission, const std::string& region = "",
          bool (*moves)(const Instance&) = nullptr, int (*held)(const Instance&) = nullptr);
    Scene(const Scene&) = delete;
    Scene& operator=(const Scene&) = delete;
    ~Scene();

    // A thing of this template that the game moves, hidden until the first pose(). Before upload(). The id for pose().
    // `stretches`: its parts grow and shrink by the scale keys of the animation, as what is held does: a shot.
    int spawn(const std::string& model, bool stretches = false);
    // Puts it into the world, `time` ticks (1/120 s) into one of its animations.
    void pose(int actor, const Matrix& place, const std::string& animation, float time, bool loop,
              const Fade& from = {}, const Overlay& over = {});
    void hide(int actor);
    // From the next pose() of the actor on, these parts and all below them are not drawn, in place of those before.
    void without(int actor, std::vector<std::string> parts) {
        actors_.at(static_cast<size_t>(actor)).hidden = std::move(parts);
    }
    // What is solid on the actor shows this picture of its textures for good, as police or military; what glows on it
    // keeps running.
    void skin(int actor, int frame);
    // pose() as an actor of a camera scene says, `own` for one that names no animation: without the parts it hides,
    // with its textures and its light.
    void act(int actor, const FmaPose& played, const std::string& own, const Overlay& over = {});
    // How many faces of the actor the next draw() looks at.
    size_t shown(int actor) const;
    // From the next pose() of the actor on, `thing` sits at the named part and takes the actor's light: the weapon
    // in the hand, the jets on the back. What was held at that part before is hidden, thing -1: nothing. It shows
    // `time` ticks into its `animation`; the muzzle flashes of a weapon only in "fire".
    void hold(int actor, const std::string& part, int thing, const std::string& animation = "", float time = 0,
              bool loop = false);
    // Size of a template; empty box: no such template.
    Box box(const std::string& model);
    // Its balls that stop the player, in its own coordinates.
    std::vector<Ball> balls(const std::string& model);
    const std::vector<Instance>& moving() const { return moving_; }
    // Every placed object, hidden ones included.
    const std::vector<Instance>& placed() const { return instances_; }
    // The template of this name, nullptr: none. It lives as long as the scene.
    const Model* model(const std::string& name);
    // The walls of moving()[object], as solid(); of a door, a blocker or a destructible they are there whatever its
    // flags say, of a building those of its "_static" twin.
    const std::vector<Vec3>& solid_of(size_t object) const { return moving_things_[object].solid; }
    // A door or a building of moving() keeps its light maps and stands in the picture from the start: its actor for
    // pose(), -1: neither.
    int actor_of(size_t object) const { return moving_things_[object].actor; }
    // The walls of the ruin a building of moving() leaves behind.
    const std::vector<Vec3>& ruin_of(size_t object) const { return moving_things_[object].ruin; }
    // Shows that ruin, and over it the building `ticks` into its fall: it breaks up, sinks and fades away; nothing for
    // anything else.
    void fell(size_t object, float ticks);

    // Makes a template ready for puffs(). Before upload().
    void load(const Model& model);
    // What the next draw() shows besides the level and its actors, in place of the last ones.
    void puffs(const std::vector<Puff>& list);

    // Those objects as their animations have them `seconds` after the level was built; they start over at their end,
    // as the original plays them.
    void play(double seconds);

    // The next draw() shows the flares of the lamps this camera sees; `clear` says whether no wall stands between two
    // points. Without a call there are none.
    void flares(const Camera& camera, const std::function<bool(const Vec3&, const Vec3&)>& clear);
    // How many lamps that were.
    size_t flaring() const { return shining_.size(); }

    // Whether draw() shows the second region while the camera is in the first (names without ".reg", lower case).
    bool sees(const std::string& from, const std::string& region) const;

    // Gives the textures to the renderer; once, before draw() with the same renderer.
    void upload(Renderer& renderer);
    // `seconds` since the start picks the frame of animated textures.
    void draw(Renderer& renderer, const Camera& camera, int width, int height, double seconds = 0) const;

    // The colour of the light map on the floor under `feet`, 0x00RRGGBB, as the original looks it up to light who
    // stands there; false: no lit floor below.
    bool floor_light(const Vec3& feet, uint32_t& color) const;
    // Lights an actor with the colour of its floor, over the level's base light and `add` (0 to 1), and, unless
    // `camera` is false, with the white light left of the camera.
    void light(int actor, uint32_t floor, bool camera = true, float add = 0);
    // The same with this ambient colour as it is, for who does not ask for its floor's.
    void tint(int actor, uint32_t color, bool camera);
    // Lights an actor with the lamps of the level until its next pose(), over the base light or what act() gave it.
    void shine(int actor, const FmaPose& played);
    // The first placed object of this name, nullptr: none.
    const Instance* find(const std::string& name) const;
    size_t faces() const { return faces_.size(); }
    // A number of the level, at `seconds` on the clock of draw(): the weather object that waits for it switches the
    // thunderstorm, the rain or the sky on or off.
    void hear(uint32_t number, double seconds);
    // The sound of the thunder, if a flash has begun since the last call. nullptr: none.
    const char* thunder(double seconds);
    // nullptr: no thunderstorm now.
    const Lightning* lightning() const { return lightning_.most > 0 ? &lightning_ : nullptr; }
    // Adds what the weather sounds like in this step: thunder() and, while it rains, the rain.
    void weather_noises(double seconds, std::vector<Noise>& out);
    const Rain& rain() const { return rain_; }
    // Whether the sky is drawn. A scene that is only looked at has it; a mission starts without, as in the original,
    // until a weather object switches it on.
    bool sky() const { return sky_; }
    void sky(bool shows) { sky_ = shows; }
    // The picture is that many times as wide as 4:3: the rain falls over all of it.
    void widen(float times) { rain_.widen(times); }
    // The drops fall for a step (1/30 s) through what the camera sees.
    void rainfall(const Camera& camera) { rain_.step(camera); }
    // The drops for puffs(), `share` of the way through the step.
    void raindrops(float share, std::vector<Puff>& out) const {
        if (raindrop_) rain_.puffs(*raindrop_, share, out);
    }
    // Names of placed templates that no file holds; their objects are missing in the picture.
    const std::vector<std::string>& missing() const { return missing_; }
    // Walls and floors, three corners per triangle, hidden ones included, what moves left out.
    const std::vector<Vec3>& solid() const { return solid_; }
    // The surfaces of the water in the same way: they stop shots and nobody else.
    const std::vector<Vec3>& water() const { return water_; }
    // Middle of everything that does not move.
    Vec3 middle() const;

private:
    struct Point {
        Vec3 at;
        float u, v, lu, lv;
        Vec3 normal = {};  // of the model's vertex, for the camera light
    };
    struct Face {
        size_t first, count;  // in points_
        Vec3 normal, middle;
        int texture, light;  // index in images_, -1: no light map
        Surface surface;
        bool two_sided, sky, hidden;
        int strip = -1;                  // in strips_: turns to the camera as it is drawn (kPartStrip, kPartGlare,
                                         // kPartSprite)
        bool sprite = false;             // of those: kPartSprite
        bool glare = false;              // of those: kPartGlare
        uint16_t area = 0;               // the region it stands in, 0: drawn from everywhere
        bool shaded;                     // without light map and not full bright
        bool figure = false;             // of spawn(): lit by its corners in a flash, the level is not
        bool camera_lit = false;         // the player's figure: a white light that stays left of the camera
        bool lamp_lit = false;           // by the lamps of the level: what a camera scene moves
        uint32_t scroll = 0;             // instance flags that make the texture wander
        const Track* flicker = nullptr;  // opacity that loops by itself
        float opacity = 1;               // as the last pose() left it
        int frame = -1;                  // of its texture, -1: it runs with the clock
        float share = 1;                 // of the opacity that the polygon leaves: it can take half
        int lx, ly, width, height;       // of the light map in its page
    };
    struct Loader;
    struct Held {
        int thing;              // actor
        std::string animation;  // of it
        float time;
        bool loop;
    };
    struct Actor {
        const Model* model;
        size_t first, count;                    // in faces_
        std::map<std::string, Held> held = {};  // by the part that carries it
        bool carried = false;                   // is held: no muzzle flashes
        bool stretches = false;                 // takes the scale keys without being held
        std::vector<std::string> hidden = {};   // parts that are not drawn, with all below them
        size_t first_lamp = 0, lamps = 0;       // in lamps_, those that flare
        std::vector<Lamp> lights = {};          // that shine in it, as the last pose() left them
        uint16_t area = 0;                      // as Face::area, follows where pose() puts it
    };

    std::vector<Instance> instances_, moving_;
    struct Playing {
        int actor;
        Matrix place;  // of the object
    };
    std::vector<Playing> playing_;
    struct Moving {
        std::vector<Vec3> solid, ruin;
        int actor = -1, ruin_actor = -1;
        Matrix place;       // of a building
        uint16_t area = 0;  // the region whose file places it, as Face::area
    };
    std::vector<Moving> moving_things_;  // by moving_
    std::vector<Point> points_;
    std::vector<Face> faces_;
    std::vector<Matrix> strips_;  // where the parts stand that turn to the camera, as the last pose() left them
    std::vector<Texture> images_;
    std::vector<int> handles_;  // of images_, in the renderer
    // What bump mapping draws in place of a texture, by its index in images_ (see scene/relief.h).
    struct Relief {
        int color, shine;  // in images_
        Texture heights;
        int slopes = -1;  // in the renderer, -1: it cannot do it
    };
    std::map<int, Relief> reliefs_;
    std::vector<std::string> missing_;
    std::vector<Vec3> solid_, water_;
    std::vector<Actor> actors_;
    struct Placed {
        Lamp lamp;
        Matrix place;
        bool hidden = false;
        uint16_t area = 0;  // as Face::area
    };
    std::vector<Placed> lamps_;  // that flare
    // What the original draws: the region of the camera and those this one's list names (slavezero.exe 0x00431140).
    // Regions count from 1, by their names in area_ids_; only a whole level has them.
    Blueprint blueprint_;
    std::map<std::string, uint16_t> area_ids_;
    std::vector<std::set<uint16_t>> sees_;  // by region - 1
    std::vector<std::string> area_names_;   // by region - 1
    // The region of a thing at `at` that was in `was`. The original looks each thing up again every step: it keeps its
    // region while the point is inside it, and also where the point is in none (slavezero.exe 0x0041ce00).
    uint16_t area_at(const Vec3& at, uint16_t was) const;
    // For what has been in no region yet (piranhas under the water): the original has it in the region whose file
    // places it. Here that of the nearest object of this template, 0: the level places none.
    uint16_t home_of(const std::string& name, const Vec3& at) const;
    mutable uint16_t eye_area_ = 0;  // the last region the camera was in, 0: none yet, all is drawn
    std::vector<char> shown_areas(const Camera& camera) const;
    static int opacity_of(const Face& face, double seconds);
    bool glows(const Face& face) const;  // a turned sprite with texture flag 0x4
    std::vector<Lamp> lamps_now(double seconds) const;
    static Vec3 lamps_on(const std::vector<Lamp>& lamps, const Point& p, bool two_sided);
    void turn_to_camera(const Face& face, const Camera& camera, Frame& was, Frame& now) const;
    Surface surface_of(const Face& face, int alpha, uint64_t tick, bool bumps) const;
    void draw_flares(Renderer& renderer, const Camera& camera, const std::vector<char>& shown, int width,
                     int height) const;
    // A zVisibility object: on its number the list of one region changes (zVisibility.dll 0x100015c0).
    struct Visibility {
        uint16_t of;
        std::vector<uint16_t> add, remove;
        bool once, spent = false;
    };
    std::multimap<uint32_t, Visibility> visibility_;  // by number
    struct Shining {
        size_t lamp;  // in lamps_
        float strength;
    };
    std::vector<Shining> shining_;
    int flare_image_ = -1;  // first frame of e_lensflare in images_
    struct Fixed {          // a lamp that stands in the level
        const Model* part;
        Matrix place;
        std::string animation;
    };
    std::vector<Fixed> lights_;
    std::map<const Model*, size_t> loaded_;                         // of load(): the actor that holds its faces
    std::set<const Model*> unloaded_;                               // puffs that were left out, each named once
    size_t level_faces_ = 0, level_points_ = 0, level_strips_ = 0;  // without the puffs
    // What a weather object makes of the storm, the rain and the sky when its number comes.
    struct Weather {
        bool storms = false, rains = false;  // false: leaves it as it is
        Lightning lightning;
        RainSetting rain;  // no drops: it stops
        uint32_t sky = 2;  // 0: on, 1: off, else as it is
    };
    std::multimap<uint32_t, Weather> weather_;  // by number, several may wait for the same one
    Rain rain_;
    bool sky_ = true;
    const Model* raindrop_ = nullptr;  // only where it may rain
    Lightning lightning_;
    double storm_since_ = 0;          // seconds on the clock of draw()
    uint32_t thundered_ = 0;          // the last flash that had its thunder
    std::unique_ptr<Loader> loader_;  // holds the templates of the actors
};

}  // namespace sz
