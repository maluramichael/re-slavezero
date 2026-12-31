// The fighting of a mission: the player's weapons and melee, the enemies, their shots, damage and pickups. Stands for
// the scripts zavenger, zshrieker, zironroar, zplasma200, zstonedog, zbullet, zpickup, zpiranha, zsentinel1, ztank,
// zapc, zcommando, zfirefly, zhyena, ztitan, zturret, zraider, zshiva, zembryo, zplasma400, zboss3, zdarktarget,
// zexplosion and zdestructible, and drives zdoor, zbuilding, zanimplayer, zlevel, wgamescript, zwalker, ztraffic,
// zhover, zsds and zcruiser; values from SlaveZero.dat and the level, behaviour simplified (docs/exploration.md). Who
// waits for a number of the level (game/messages.h) acts when it comes.
#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "assets/level.h"
#include "assets/menu_data.h"
#include "audio/noise.h"
#include "game/collision.h"
#include "game/messages.h"
#include "game/settings.h"
#include "game/wgamescript.h"
#include "game/zanimplayer.h"
#include "game/zboss1.h"
#include "game/zboss2.h"
#include "game/zboss3.h"
#include "game/zboss4.h"
#include "game/zboss5.h"
#include "game/zconvoy.h"
#include "game/zcruiser.h"
#include "game/zdestructible.h"
#include "game/zdoor.h"
#include "game/zembryo.h"
#include "game/zexplosion.h"
#include "game/zhyena.h"
#include "game/zjammer.h"
#include "game/zlevel.h"
#include "game/zpath.h"
#include "game/zplayer.h"
#include "game/zraider.h"
#include "game/zsds.h"
#include "game/zshiva.h"
#include "game/ztank.h"
#include "game/ztitan.h"
#include "game/ztrain.h"
#include "game/zwarninglights.h"
#include "scene/scene.h"

namespace sz {

// What a rocket of the shoulder launchers bursts into (zRocket).
inline constexpr const char* kRocketBlast = "e_explosion_core";
inline constexpr const char* kCarBlast = "e_explosion_car";  // zTraffic: a car that is hit blows up

// The level's objects this module runs: the scene leaves them out of the still picture.
bool battle_moves(const Instance& instance);

// The picture of its textures the script of this object holds, a livery, -1: they run with the clock.
int held_frame(const Instance& instance);

// The values of that difficulty and szDestructible.dat of the installation in one: what Battle reads.
Dat battle_tables(const std::string& game, Difficulty difficulty = Difficulty::Medium);

enum Ammo { kSlug, kEnergy, kMissile, kAmmoKinds };

// What the player carries. One ballistic and one energy weapon in the hand, the rockets on the shoulder.
// Every model Arms::gun(), stowed() and launcher() can name: what draws the player loads them all.
constexpr const char* kPlayerGuns[] = {"w_avenger_gun",   "w_ironroar_gun",    "w_cyclone_gun",    "w_siegecannon_gun",
                                       "w_plasma200_gun", "w_plasmaburst_gun", "w_plasmarail_gun", "w_plasma400_gun",
                                       "w_dmat_gun",      "w_shrieker_gun",    "w_stonedog_gun",   "w_valhalla_gun",
                                       "w_zulu_gun"};

struct Arms {
    float health = 100;
    int ammo[kAmmoKinds] = {100, 20, 20};
    int ammo_max[kAmmoKinds] = {};
    bool iron_roar = false;       // in place of the Avenger
    bool cyclone = false;         // the CR-80 in place of both
    bool siege = false;           // the SGS-3A siege cannon in place of all three
    bool zulu = false;            // its guided rockets (MEMS) in place of the others
    bool stone_dog = false;       // its missiles in place of the Shrieker's
    bool valhalla = false;        // the splitting missile of zValhalla, in place of both
    bool plasma = false;          // has an energy gun
    bool burst = false;           // that one is the PS(7) in place of the Plasma 200
    bool rail = false;            // that one is the XGR-90 Hellspike in place of both
    bool beam = false;            // that one is the PS-400 in place of both
    bool dmat = false;            // the Dark Matter rifle in place of every energy gun
    bool energy_in_hand = false;  // without an energy gun: the hand is empty, the other gun on the back
    bool shoulder = true;         // carries a rocket launcher; in the intro it was not given one
    bool slug_gun = true;         // has the Avenger or the Iron Roar; a camera scene can take them away
    bool empty_handed() const { return !*gun(); }
    const char* ballistic() const {
        return !slug_gun   ? ""
               : siege     ? "w_siegecannon_gun"
               : cyclone   ? "w_cyclone_gun"
               : iron_roar ? "w_ironroar_gun"
                           : "w_avenger_gun";
    }
    // The model of the weapon in the hand and of the one on the back; empty: none.
    const char* energy() const {
        return !plasma ? ""
               : dmat  ? "w_dmat_gun"
               : beam  ? "w_plasma400_gun"
               : rail  ? "w_plasmarail_gun"
               : burst ? "w_plasmaburst_gun"
                       : "w_plasma200_gun";
    }
    const char* gun() const { return !energy_in_hand ? ballistic() : energy(); }
    const char* stowed() const { return energy_in_hand ? ballistic() : energy(); }
    // What a shot of an energy gun takes: the PS(7) lets go of seven bolts, the Hellspike's ray takes four and the
    // Dark Matter rifle ten with each step of its charge (zDmatRifle "Ammo Used").
    int energy_round() const { return dmat ? 10 : rail ? 4 : burst ? 7 : 1; }
    // A shell of the siege cannon takes ten slugs (zSiegeCannon "AmmoUsed").
    int round() const { return energy_in_hand ? energy_round() : siege ? 10 : 1; }
    // The model of the rocket launcher on the left shoulder.
    const char* launcher() const {
        return zulu ? "w_zulu_gun" : valhalla ? "w_valhalla_gun" : stone_dog ? "w_stonedog_gun" : "w_shrieker_gun";
    }
    // The launcher's section in SlaveZero.dat.
    const char* missiles() const {
        return zulu ? "zZulu" : valhalla ? "zValhalla" : stone_dog ? "zStoneDog" : "zShrieker";
    }
};

struct Enemy {
    std::string model, name, script;
    std::vector<std::string> hides;  // parts of its model that are not drawn (the guns a zSlave1 does not hold)
    Vec3 position, velocity;         // the feet; velocity per step
    float yaw = 0, health = 0, radius = 16, height = 40;
    float pitch = 0, roll = 0;  // a shot gunship tumbles
    int dead = -1;              // steps since it died, -1: alive
    bool awake = false;
    uint32_t waits = 0;     // for this number of the level, 0: not
    bool coming = false;    // on its path
    bool away = false;      // not in the level: a hyena before its number or flown off, a commando still in its APC
    float full = 1;         // the health it starts with
    HealthMeter meter;      // the bar of a boss
    bool shielded = false;  // nothing hurts it: the titan in its shell
    bool friendly = false;  // freight: nothing to shoot at
    bool carried = false;   // a ghost spider on its wolf spider or clinging to the mech: nothing hits it
    int skin = -1;          // the picture of its textures the script holds, -1: they run with the clock
    float aim_at = 0;       // where to shoot it over its feet, 0: at its middle
    float armour = 0;       // what hits wear down before the health
    std::optional<Matrix> stance;  // of a black widow on a wall or a ceiling: how she is turned
    // The direction of her back, up for everyone else.
    Vec3 up() const { return stance ? Vec3{stance->m[8], stance->m[9], stance->m[10]} : Vec3{0, 0, 1}; }
    // Where it stands and how it is turned.
    Matrix place() const;
    bool there() const { return dead < 0 && !away; }
    // A shot gunship still in the air: a second hit blows it up.
    bool tumbles() const { return script == "zhyena" && dead > 0 && !away; }
    // This far over its feet, the way its back points.
    Vec3 above(float distance) const {
        const Vec3 way = up();
        return {position.x + way.x * distance, position.y + way.y * distance, position.z + way.z * distance};
    }
    Vec3 middle() const { return above(height / 2); }
    Vec3 mark() const { return aim_at > 0 ? Vec3{position.x, position.y, position.z + aim_at} : middle(); }
};

struct Pickup {
    std::string model;
    Vec3 position;
    float yaw = 0;
    bool taken = false;
    bool girder = false;   // thrown out by a falling building, lies there and is nobody's to take yet
    bool held = false;     // still in the crate or the enemy that gives it up when it is destroyed
    bool falls = false;    // given up: drops to the floor
    bool outside = false;  // nothing of the level above it: on a building, not shut inside
};

// The ambient light a script gives its object when the original asks for it (message 0x40a), and whether its setup
// switches on the white light left of the camera (object flag 0x2000000).
struct FigureLight {
    uint32_t fixed = 0;  // 0x00RRGGBB whatever it stands on; 0: the light of the floor under it
    float add = 0;       // on top of the floor's, 0 to 1
    bool camera = false;
};

// What zPickup answers to message 0x40a instead of a floor's light: a grey that sweeps between 0.1 and 1 and back,
// `per_tick` a tick (the original counts 120 ticks to a second, a step is 4), and that it answers before it moves on,
// so the first answer is 0. A weapon of the second kind (zShrieker, zStoneDog, zValhalla) sweeps five times as fast.
struct Glow {
    float value = 0, shown = 0;
    int rate = 0, step = 0;
    bool started = false;
    // The answer at `now` steps into the battle; asking again within a step gives the same.
    float answer(int now, float per_tick) {
        if (started && now == step) return shown;
        shown = value;
        value += started ? static_cast<float>((now - step) * 4 * rate) * per_tick : 0.0f;
        if (value <= 0.1f) value = 0.1f, rate = 1;
        if (value >= 1.0f) value = 1.0f, rate = -1;
        step = now;
        started = true;
        return shown;
    }
};
// How fast the glow of a pickup of this model sweeps, a tick.
float glow_rate(const std::string& model);

// Something to draw: one for each enemy, then one for each pickup, then one for each mover, then one wreck for each car
// and hovercar
// among the movers, then one turret for each zblackwidow enemy, in their order.
struct Visual {
    Vec3 position;
    float yaw = 0;
    std::string animation;
    float time = 0;  // ticks
    bool loop = true, shown = true;
    float pitch = 0, roll = 0;
    std::optional<Matrix> place;  // instead of position and angles: on a wall
    Overlay over = {};            // the animation of a shot, over the gun that fired it
};

// What a hovercar leaves behind: its "_dead" model, thrown about.
struct Piece {
    Vec3 position, velocity;  // per step
    float yaw = 0, pitch = 0, roll = 0;
    float spin = 0;
    int left = 0;  // steps until it is gone
};

// What goes its way without fighting: a walker (zWalker), a car (zTraffic) or a hovercar (zHover).
struct Mover {
    std::string model;
    bool walker = false, hover = false;
    Vec3 position;
    float yaw = 0, pitch = 0, roll = 0;
    float driven = 0;                // ticks
    int horn = 0;                    // which of a car's two
    bool honked = false;             // whoever made it hoot is still in its way
    size_t number = 0, of_path = 1;  // of the cars of one path
    int dead = -1;                   // steps since it was hit, -1: whole
    // The body a shot has to meet, from its model; lift: its middle above the feet.
    float radius = 14, height = 44, lift = 20;
    // A hovercar: which way along its path, how it moved and tumbles after a hit (degrees a step about yaw, pitch and
    // roll), steps until it burns again, and until it is back, 0: it is there.
    bool backward = false;
    Vec3 velocity, spin;
    int flash = 0, away = 0;
    Piece piece;  // of its last end

    Vec3 middle() const { return {position.x, position.y, position.z + lift}; }
    // The model a destroyed car or hovercar leaves (v_car_a_live: v_car_a_dead), empty for a walker.
    std::string wreck() const;
    // Which of its three falls a car takes: endover, nosestub, roll.
    const char* fall() const;
};

// A thing that stands in the way until it is shot to pieces or its number comes: zDestructible, zBuilding and, without
// ever being shot, the blockers of zAnimPlayer.
struct Prop {
    size_t moving = 0;   // index in Scene::moving()
    Matrix place;        // where to draw it
    bool moves = false;  // the Nemesis: its walls only stop shots
    Vec3 low, high;      // around its walls
    float health = 1;
    int part = -1;  // in the World
    bool gone = false;
    bool shootable = true, building = false;
    uint32_t sends = 0, falls_to = 0;  // the number it sends when it goes and the one that takes it away, 0: none
    std::vector<Vec3> ruin;            // walls of what it leaves behind
    float full = 1;                    // the health it starts with
    HealthMeter meter;
    uint32_t ambient = 0;  // of a destructible: what it answers to message 0x40a, 0x00RRGGBB
    uint32_t group = 0;    // who besieges it goes for it, a base's bar adds it up (zHealthMeter), 0: none
    int wait = 0;          // steps its walls stay after its end: a blocker plays "up"
    int fallen = 0;        // steps since it is gone
    // A building or a destructible: where it stands, its sound and explosion; a building also the girder it may throw
    // out (index in Battle::pickups(), -1: none).
    Vec3 at;
    std::string sound, explosion;
    std::string hum{};  // a machine's, as long as it stands
    float blast_radius = 0, blast_damage = 0;
    int blast_step = 0;        // of a destructible: steps after its end until it hurts who stands around it, 0: never
    bool takes_splash = true;  // explosions near it hurt it too
    int girder = -1;
    int item = -1;  // of a destructible: what it gives up (index in Battle::pickups())

    Vec3 middle() const { return {(low.x + high.x) / 2, (low.y + high.y) / 2, (low.z + high.z) / 2}; }
    // How far a point is from the box around its walls, 0: inside.
    float distance(const Vec3& point) const;
    // Whether a point lies on it, or within `margin`.
    bool holds(const Vec3& point, float margin) const {
        return point.x > low.x - margin && point.x < high.x + margin && point.y > low.y - margin &&
               point.y < high.y + margin && point.z > low.z - margin && point.z < high.z + margin;
    }
};

// The bar of a base (zHealthMeter): the health left in the buildings of its group.
struct Base {
    uint32_t group = 0;
    HealthMeter meter;
    float full = 1;
};

// A door of the level: Scene::actor_of(moving) draws it.
struct Door {
    size_t moving = 0;  // index in Scene::moving()
    ZDoor door;
    std::vector<Vec3> walls;
    int part = -1;  // in the World, -1: open
    bool opening = false, moved = false;
    bool aperture = false;     // zDoor word 4: an iris, else a jaw gate
    bool moves = false;        // part of the Nemesis: no walls
    Vec3 low = {}, high = {};  // around its walls

    Vec3 middle() const { return {(low.x + high.x) / 2, (low.y + high.y) / 2, (low.z + high.z) / 2}; }
    // Whether a point lies in its doorway, or within `margin`.
    bool holds(const Vec3& point, float margin) const {
        return point.x > low.x - margin && point.x < high.x + margin && point.y > low.y - margin &&
               point.y < high.y + margin && point.z > low.z - margin && point.z < high.z + margin;
    }
};

// How a shot speeds up. Rockets, as zRocket.dll (0x100019c0) and zGuidedRocket.dll (0x10001880): with the square of the
// time, slowly at first; plasma, as zPlasmaBullet.dll (0x10001880): evenly. Speeds in units a step.
struct Climb {
    float from = 0, to = 0, ticks = 0;  // no ticks: the speed stays as it is
    bool even = false;
    float at(int steps) const;
};

// The path of the titan's streaks (zTitanCluster.dll 0x10001e30): straight to the target at a fixed speed, raised by
// half a sine. `length` is 0 for any other shot.
struct Arc {
    Vec3 from, way;  // `way` in units a tick
    float length = 0, height = 0;
    float share(int steps) const;  // of the way done
    Vec3 at(int steps) const;
};

struct Shot {
    std::string model;
    Vec3 position, velocity;  // per step
    float speed = 0, gravity = 0;
    float damage = 0, splash = 0, splash_radius = 0;
    int age = 0;
    float split = 0;  // how far a Valhalla missile still flies before it splits; 0: it does not
    bool mine = false, gone = false;
    bool played = false;        // in a camera scene, and gone with it
    const char* as = nullptr;   // what it does where it ends is not what its model says (the titan's weapons)
    Vec3 tail = {};             // up to where its smoke trail lies
    int serial = 0, pitch = 0;  // of the noise it makes in flight
    Climb climb = {};
    Arc arc = {};
    // Of a homing rocket (zGuidedRocket): how far it turns a step, in degrees, and for how many steps more than that
    // it takes before it gives up; how long it lives. No life: it flies straight.
    struct Seek {
        float yaw = 0, pitch = 0;
        int limit = 0, missed = 0, life = 0;
        int enemy = -1;  // a rocket of the player: the enemy it turns after
    } seek = {};
};

// A zAnimPlayer that is seen: a lift, or an effect. Scene::actor_of(moving) draws it.
struct Lift {
    size_t moving = 0;  // index in Scene::moving()
    ZAnimPlayer play;
    std::vector<Vec3> walls;
    int part = -1;            // in the World, -1: not in the way
    std::string loop, outro;  // its sounds while it moves and as it stops
    bool under_way = false;   // it has moved the player or itself since it started
};

// A hatch of zSDS. Its health and end are those of the Prop.
struct Hatch {
    size_t prop = 0, moving = 0;  // index in Battle::props() and Scene::moving()
    ZSds script;
    const Model* model = nullptr;
    Matrix place;
    float time = -1;  // ticks into "sds_open", -1: shut
    bool stopped = false;
    int out = -1;  // the enemy on its way out, index in Battle::enemies()
};

// The Nemesis of m03_b and what flies with it: the ship is a zDestructible, its doors are zDoors, its turrets are
// zTurrets, all moved by zCruiser.
struct Cruiser {
    ZCruiser script;
    size_t prop = 0;  // the ship, index in Battle::props()
    std::vector<size_t> doors;
    struct Mount {
        size_t enemy;
        std::string part;  // of the ship, where it sits
    };
    std::vector<Mount> turrets;
    // The jammers it lets out for a number each, as a hatch copies its enemy.
    struct Bay {
        uint32_t number = 0, wake = 0;
        std::vector<size_t> slots;
        size_t brood = 0;  // index in Battle::cruiser_broods_
    };
    std::vector<Bay> bays;
    const Model* body = nullptr;  // of the ship
    Matrix parked;                // where the level holds it
    Vec3 least, most;             // around its hull, in its own coordinates
};

// Argilus of m03_c: the mind is zBoss1's, what is to be seen beside the body is here.
struct Boss {
    Argilus mind;
    size_t enemy = 0, moving = 0;  // index in Battle::enemies() and Scene::moving()
    const Model* body = nullptr;
    Lag turn;
    float yaw_wanted = 0, cooldown = 0;  // degrees, and ticks until the beam burns again
    Vec3 emitter, end;                   // of the beam while it burns
    bool beam = false;
};

// Sangonar of m06_a: the mind is zBoss2's, what is to be seen beside the body is here.
struct Boss2 {
    Sangonar mind;
    size_t enemy = 0, moving = 0;  // index in Battle::enemies() and Scene::moving()
    const Model* body = nullptr;
    Lag turn;
    float pitch = 0, cooldown = 0;  // degrees of the beam, and ticks until it burns again
    Vec3 muzzle, end;               // of the beam while it burns
    bool beam = false;
    // The acid that rises: indices in Battle::lifts(), and how far the face of each lies over its place.
    std::vector<std::pair<size_t, float>> pools = {};
    float acid = -1e9f;  // how high it stands where it flies
};

// Revenant Prime of m09_c: the mind is zBoss3's, its three bodies are enemies.
struct Boss3 {
    Revenant mind;
    std::array<size_t, Revenant::kBodies> enemy = {};  // indices in Battle::enemies()
};

// Maloar of m13_c: the mind is zBoss4's, what is to be seen beside the body is here.
struct Boss4 {
    Maloar mind;
    size_t enemy = 0, moving = 0;       // index in Battle::enemies() and Scene::moving()
    std::vector<size_t> recluses = {};  // the enemies that wait to come out of its gun
    bool placed = false, beam = false;
    float cooldown = 0;  // ticks until the beam hurts again
    Vec3 muzzle, end;    // of the beam while it burns
};

// The SovKhan of m15_c: the mind is zBoss5's, what is to be seen beside the body is here.
struct Boss5 {
    SovKhan mind;
    size_t enemy = 0, moving = 0;  // index in Battle::enemies() and Scene::moving()
    bool beam = false;
    int rockets = 0;     // fired so far, four launchers in turn
    float cooldown = 0;  // ticks until the beam hurts again
    Vec3 muzzle, end;    // of the beam while it burns
};

// A zDarkTarget: it blows up when its number comes, as the storm of Revenant Prime brings a tower down.
struct DarkTarget {
    uint32_t number = 0;
    Vec3 at;
    std::string explosion, sound;
    float radius = 0, damage = 0;
};

// Where the middle of the picture points: at an enemy (its index) or at the level.
struct Aim {
    Vec3 point;
    int enemy = -1;
};

class Battle {
public:
    // `moving` is Scene::moving(), `box` gives the size of a template, `find` is Scene::find(). `placed` is
    // Scene::placed() and `model` Scene::model(): without them the level has no triggers and no paths. `seconds` gives
    // the length of a line of speech (sound_seconds()): without it every line is over at once.
    Battle(const Dat& dat, const std::vector<Instance>& moving, const std::function<Box(const std::string&)>& box,
           const std::function<const Instance*(const std::string&)>& find, const std::vector<Instance>& placed = {},
           const std::function<const Model*(const std::string&)>& model = {},
           const std::function<float(const std::string&)>& seconds = {});

    // Puts the walls of props and doors into the world; before the first step(). `solid` is Scene::solid_of(), `balls`
    // is Scene::balls(), without it no vehicle is in the way, `ruin` is Scene::ruin_of(), `water` Scene::water().
    void enter(World& world, const std::function<std::vector<Vec3>(size_t)>& solid,
               const std::function<std::vector<Ball>(const std::string&)>& balls = {},
               const std::function<std::vector<Vec3>(size_t)>& ruin = {}, const std::vector<Vec3>& water = {});

    // One step of a thirtieth of a second, after the player's own. While dead() the player takes no keys; after three
    // seconds fire ends the mission as lost.
    void step(World& world, Player& player, const Keys& keys);

    // Where a shot of the gun in hand starts, at the end of its barrel as the mech holds it now, or a rocket, at the
    // mouth of the launcher on its left shoulder. Without the models (tests) a point beside the body.
    Vec3 shot_origin(const World& world, const Player& player, bool rocket) const;

    Aim aim(const World& world, const Player& player) const;
    const Arms& arms() const { return arms_; }
    const std::vector<Enemy>& enemies() const { return enemies_; }
    const std::vector<Pickup>& pickups() const { return pickups_; }
    const std::vector<Mover>& movers() const { return movers_; }
    const std::vector<Shot>& shots() const { return shots_; }
    const std::vector<Blast>& blasts() const { return blasts_; }
    const std::vector<Streak>& streaks() const { return streaks_; }
    // Scorch marks on the walls, the oldest first; drawn like blasts that do not age.
    const std::vector<Blast>& marks() const { return marks_; }
    const std::vector<Blast>& fires() const { return fires_; }
    // Ticks since the gun in hand fired, while its muzzle flash shows; -1: it does not.
    float muzzle() const;
    const std::vector<ZTrigger>& triggers() const { return messages_.triggers(); }
    const std::vector<Prop>& props() const { return props_; }
    const std::vector<Base>& bases() const { return bases_; }
    // What is left of a base, 0 to 1.
    float share(const Base& base) const;
    const std::vector<Door>& doors() const { return doors_; }
    const std::vector<Lift>& lifts() const { return lifts_; }
    const std::vector<Boat>& boats() const { return convoy_.boats; }
    const std::vector<Train>& trains() const { return trains_; }
    const std::vector<ZWarningLights>& warning_lights() const { return warning_lights_; }
    // Whether the player stands on a lift that is about to move them or does: stay on.
    bool carried() const { return carried_; }
    const std::vector<Hatch>& hatches() const { return hatches_; }
    // Argilus, if the level has one: empty or one.
    const std::vector<Boss>& bosses() const { return bosses_; }
    // Sangonar likewise.
    const std::vector<Boss2>& bosses2() const { return bosses2_; }
    const std::vector<Boss4>& bosses4() const { return bosses4_; }
    const std::vector<Boss5>& bosses5() const { return bosses5_; }
    // Revenant Prime likewise.
    const std::vector<Boss3>& bosses3() const { return bosses3_; }
    const std::vector<DarkTarget>& dark_targets() const { return dark_targets_; }
    // The ship as a thing to shoot at, from when its health shows until it is gone; else nullptr.
    const Prop* ship() const;
    // How far along from -> to its hull lies, 0 to 1; 1: not in the way. `normal` of the face met.
    float hull(const Vec3& from, const Vec3& to, Vec3* normal = nullptr) const;
    // The number of the mission that follows as zLevel names it, loaded or not; empty: none.
    const std::string& level_after() const { return level_.next; }
    // Counts up whenever walls of the level go or come.
    size_t changes() const { return changes_; }
    std::vector<Visual> visuals() const;
    // How the script of this name (lower case) lights its object; an unknown one by its floor alone.
    FigureLight figure_light(const std::string& script) const;
    int steps() const { return steps_; }  // since the battle began
    size_t alive() const;
    bool dead() const { return dead_ >= 0; }
    // The camera scene of the level. While one runs, the fighting stands still, the player takes no keys and fire
    // skips it.
    const ZFma& fma() const { return messages_.fma(); }
    bool takes_keys() const { return !dead() && !fma().running(); }
    // The upper body of the mech in a camera scene that poses it like this: it turns to what it aims at.
    static Overlay played_overlay(const Player& player, const FmaPose& body);
    // The camera of the picture, with the mech's feet at `at`: the scene's while one runs, else the player's.
    Camera view(const World& world, const Player& player, const Vec3& at, float share = 1) const;
    Outcome outcome() const { return outcome_; }
    // The mission that follows, once zLevel has been told to load it; empty before.
    const std::string& next_level() const { return next_level_; }
    // What the player carried out of the mission before.
    void carry(const Arms& arms) { arms_ = arms; }
    // Where the chances of the fight start: another number, another fight. Saves replay the usual one.
    void seed(uint32_t start) { random_ = start; }
    // For the autopilot (autopilot_runs.h): a boss with less than his health.
    void weaken_bosses(float health) {
        for (Boss2& boss : bosses2_) boss.mind.health = health;
        for (Boss3& boss : bosses3_) boss.mind.health = health;
        for (Boss4& boss : bosses4_) boss.mind.weaken(health);
        for (Boss5& boss : bosses5_) boss.mind.weaken(health);
    }
    // What was to be heard in the last step, and every number of the level that has come so far, oldest first.
    const std::vector<Noise>& noises() const { return noises_; }
    const std::vector<uint32_t>& numbers() const { return numbers_; }
    // A number of the level, as if a script had sent it.
    void send(uint32_t number) { messages_.send(number); }
    // What is being said, and after loading: the line of now from its start.
    const Voice& voice() const { return messages_.voices().voice(); }
    void rehear() { messages_.voices().again(); }
    // Every number this section can ever send.
    std::set<uint32_t> can_send() const;
    // For the autopilot: whether `number` calls up the scene at whose end the level is over.
    bool way_out(uint32_t number) const { return fma().leads(number, level_.ends); }
    // The key in strings.dat of what the player just picked up, for three seconds; empty otherwise.
    const std::string& message() const { return message_; }
    // Shows a text of strings.dat the same way.
    void say(const char* key);
    // Whether this pickup would be taken: health and ammunition only when needed.
    bool wanted(const Pickup& pickup) const;

    // Every template a shot can have.
    static const std::vector<std::string>& shot_models();
    // Every explosion, hit effect and mark that can show up, without those the level's objects name.
    static std::vector<std::string> effect_models();

private:
    struct Gun {
        float damage = 0, speed = 0, gravity = 0, splash = 0, splash_radius = 0;
        float delay = 1;  // seconds
        Climb climb = {};
        // Speeds in units a tick, as in the file.
        void bullet(float a_tick);
        void rocket(float start, float top, float ticks);
        void plasma(float start, float top, float ticks);
        float steps_to(float distance) const;  // how long a shot takes
    };
    // A ghost spider (zGhostSpider.dll): what it does, and its times in ticks.
    struct Ghost {
        enum class Does { Ride, Scatter, Wait, Run, Jump, Cling, Dodge };
        Does does = Does::Wait;
        float rest_min = 0, rest_max = 0, attach = 0, scatter = 0;  // of its section; scatter in units a step
        float fuse = 0;                                             // then it jumps, wherever the player is
        float rest = 0;                                             // it does not jump before that
        float left = 0;                                             // of its scattering, or of its hold on the mech
        float flown = 0;                                            // of its jump
        Vec3 from;                                                  // where it took off
        int slot = 0;                                               // which of the mech's three points it holds
    };
    // zBloodKnight besides what it shares with the ghost spider.
    struct Parasite {
        bool loose = false;  // it leaves its path once it has seen the player
        float dodge = 0;     // ticks until it may step aside again
    };
    // zSlave1: its two guns by their number (1 Iron Roar, 2 Plasma 200, 3 Plasma Burst, 4 Plasma Rail, 0: none), its
    // rockets (1 Shrieker, 2 Stone Dog) and when they next leave.
    struct ZSlave {
        int guns[2] = {0, 0}, rockets = 0;
        float ranges[7] = {};  // by gun number, then 5 the Shrieker and 6 the Stone Dog
        bool second = false;   // the zSlave2 sort, with parts and animations of its own
        int swap = 0, left = 4, wait = 0;
        uint32_t doom = 0;  // the number that kills it
        bool doomed = false;
    };
    // zUmberKnight and its shield.
    struct ZKnight {
        enum class Does { Stand, Plant, Aim, Fire, Back };
        Does does = Does::Stand;
        bool planted = false, behind = false, fired = false;
        float front = 0, turn = 1.5f * 4;  // of the shield, degrees; how far the body turns a step
        float chase = 0;                   // it runs up to this near before it plants it, 0: it stays
        Vec3 shield;
    };
    // How a kind of enemy behaves; times in seconds, speeds in units a step.
    struct Mind {
        Gun gun;
        ZSlave slave;
        ZKnight knight;
        const char* bang = "Fire Sound";             // the key of its gun's sound
        const char* run = "a_arbiter_slideforward";  // the animation while it dashes
        Gun other;                                   // the rockets of zShiva
        bool hauled = false;                         // a titan under its manta: it does nothing
        float dash = 0, dash_from = 0;               // zArbiter: its speed from this far off, units a step
        const char* shot = "";
        float delay_min = 1, delay_max = 2, burst_delay_min = 0, burst_delay_max = 0;
        int burst_min = 1, burst_max = 1;
        int volley = 1;  // shots at once
        float death_radius = 0, death_damage = 0, punch_damage = 0, punch_range = 0;
        float sight = 400, keep_far = 300, keep_near = 80, speed = 2;  // distances it keeps
        float range = 0, spread = 0, rise = 0;  // of its fire: how far (0: as it sees) and how wide
        bool flies = false, corpse = false;
        const char *idle = "", *forward = "", *backward = "", *fire = "", *death = "";
        int wait = 0, burst = 0, punch_wait = 0;
        float time = 0;
        float since_shot = 1e9f;  // ticks
        std::string animation;
        bool loop = true;
        std::vector<Ball> balls;  // of a vehicle, in its own coordinates
        ZPath path;
        float walked = 0;   // ticks on the path
        bool held = false;  // by the hatch it comes out of
        std::string next;   // the path that follows this one, empty: none
        // An APC: ticks since it was told to deploy (below 0: it is not), how long its doors take, who is still inside.
        float unloading = -1, opens = 0, closes = 0;
        std::vector<size_t> inside;
        const char* act = nullptr;  // an animation that goes before the ones for moving and firing
        Ghost ghost;
        Parasite parasite;
        int holds = -1;           // of a wolf spider: the ghost it unloads, in enemies_
        uint32_t last_words = 0;  // the number it sends when it dies, 0: none
        uint32_t besieges = 0;    // the group it goes for instead of the player, 0: none
        std::string quarry;       // the object it goes after instead of the player, empty: the player
        int prey = -1;            // that object, in trains_
        ZHyena hyena;
        ZJammer jammer;
        // A black widow: how she takes her path (0: to its end, 1: off it once she has seen the player, 2: to its end,
        // 3: to and fro on it, towards the player, for good), and the ticks she has seen, stood still, wandered and
        // still waits before she reacts again.
        int climbs = -1;  // -1: not one
        float seen = 0, still = 0, wander = 0, lag = 0;
        int way = 0;        // of her wandering
        int drop = -1;      // of a wolf spider: the pickup it leaves, in pickups_
        float falling = 0;  // a titan in the air: units a step
        Vec3 spin;          // of a shot gunship: degrees a step about pitch (x), roll (y) and yaw (z)
        ZTitan titan;
        ZTank tank;
        ZRaider raider;
        ZShiva shiva;
        ZEmbryo embryo;
        float debounce = 0;  // ticks until the beam of zShiva hurts again
        // A zTurret: the number that lets it up and down, how long it still moves (ticks), how far it fires (0: any).
        uint32_t toggles = 0;
        bool up = false;
        float turning = 0;
        Vec3 muzzle, aimed;        // where the titan's rail gun will shoot from and which way
        const char* section = "";  // of SlaveZero.dat, for its sounds
        const Model* body = nullptr;
        std::string heard;  // the animation whose events were last looked at, and how far
        float heard_at = 0;
    };

    // The name of a sound in the tables, empty: none.
    std::string named(const char* section, const std::string& key) const;
    void noise(std::string name, const Vec3& at, bool own = false, int loop = 0);
    void noise(Noise heard);
    // Every explosion that a blast sets off sounds by itself, each at its own pitch (zExplosion).
    void blast_noise(const std::string& sound, const std::string& blast, const Vec3& at);
    // The sound of a vehicle's explosion, drawn by the "Explosion Type" of its section; empty: it names none.
    std::string random_explosion(const char* section);
    std::string explosion_sound(const Mind& mind);
    // The draws for sounds have their own numbers and leave those of the fighting as they were.
    int chance(int low, int high);
    // Hz a script adds to the rate of a sound, between two values of its section; without them none.
    int pitched(const char* section, const std::string& low, const std::string& high);
    void punch_lands(const Player& player);
    void stomp_lands(const Player& player);
    void step_noises(const Player& player, const Vec3& feet, const std::string& animation, float time, bool loops);
    void door_noises(Door& door, size_t index);
    void honk(const World& world, Mover& mover, const Player& player);
    void visor(const World& world, const Player& player);
    void lasting_noises();
    void move_noises(const Player& player);
    void enemy_noises();
    void place_balls(World& world) const;
    void arm(const World& world, Player& player, const Keys& keys);
    // At the back the guns change places; `at`: where the new one sounds.
    void change_guns(Player& player, const Vec3& at);
    // What the events of a camera scene do to the player's weapons. That stays after the scene, unless it took them
    // away: then they come back.
    void play_orders(Player& player);
    void give(const std::string& gun);
    void restore();
    void play_arms(const World& world, Player& player);
    void begin_arms(Player& player);
    void end_arms(Player& player);
    // The end of the barrel for a mech that stands and moves as `body` says.
    Vec3 barrel(const World& world, const FmaPose& body, const Overlay& over, bool rocket) const;
    const char* in_hand() const;  // its section in the tables
    bool raise(Player& player);
    // The arm's animations have a type by the gun's level (zPlayer.dll 0x1000de90): 1, 2 or 3.
    bool heavy() const {
        return arms_.energy_in_hand ? arms_.rail || arms_.beam || arms_.dmat : arms_.cyclone || arms_.siege;
    }
    bool two_handed() const { return heavy() || (arms_.energy_in_hand ? arms_.burst : arms_.iron_roar); }
    const char* gun_pose() const;
    const Gun& rocket_gun() const;  // of the launcher on the shoulder
    void hum(bool firing, const Vec3& at);
    void fire_hand(Player& player, const Vec3& hand, const Vec3& to);
    void fire_rocket(const Vec3& shoulder, const Vec3& to);
    void stomp(Player& player);
    void click_dry(const Keys& keys, bool short_of, const Vec3& feet);
    void split_missiles();
    void punch(Player& player, const Vec3& feet);
    void charge(bool held, Ammo kind);
    void let_fly(const World& world, Player& player, bool fire, bool rocket);
    void think(const World& world, const Player& player, size_t index);
    // What an enemy goes for and whether it sees it (see look_out()).
    struct Sight {
        Vec3 eye, target;
        float distance = 0;
        bool sees = false;
        const Prop* wall = nullptr;   // the building of the group it besieges
        const Train* prey = nullptr;  // the train it is after
    };
    static void animate(Mind& mind, const char* wanted);
    bool boss_thinks(const World& world, const Player& player, size_t index);
    void go_down(const World& world, size_t index);
    bool script_thinks(const World& world, const Player& player, size_t index);
    void drift(const World& world, const Player& player, size_t index);
    Sight look_out(const World& world, const Player& player, size_t index) const;
    void go_along(const World& world, const Player& player, size_t index, bool sees);
    void close_in(const World& world, const Player& player, size_t index, const Sight& sight, float wanted);
    void move_enemy(const World& world, const Player& player, size_t index, const Vec3& move);
    void open_fire(const World& world, const Player& player, size_t index, const Sight& sight, float wanted);
    void reload(size_t index, const Vec3& eye);
    // The standing building of a group nearest to here; nullptr: none is left.
    const Prop* besieged(uint32_t group, const Vec3& from) const;
    void walk(const World& world, const Player& player, size_t index);
    // A black widow on her path, and what brings her down off a wall once she left it.
    void cling(const Player& player, size_t index, bool sees);
    void come_down(const World& world, size_t index);
    void jammer(const World& world, const Player& player, size_t index, bool sees, float wanted);
    // Falls a step onto the floor below; true: it has landed (or there is nothing below).
    bool settle(const World& world, size_t index);
    bool in_the_way(const Player& player, size_t index, const Vec3& to) const;
    void unload(const World& world, size_t index);
    void fly(const World& world, const Player& player, size_t index);
    void titan(const World& world, const Player& player, size_t index);
    void raid(const World& world, const Player& player, size_t index);
    void giant(const World& world, const Player& player, size_t index);
    void drive(const World& world, const Player& player, size_t index);
    void destroy(Mover& mover);
    void hover(const World& world, const Player& player, size_t index);
    static void throw_piece(const World& world, Piece& piece);
    void burst(Mover& mover);
    bool drop(const World& world, size_t index);
    void trample(const Player& player);
    void shift(World& world, Player& player);
    void fall(World& world, Player& player, Prop& prop);
    void hurt_around(const Prop& prop, const Player& player);
    void explode(const std::string& model, const Vec3& at, float floor, const Vec3& normal = {});
    // A shot ends at `end`: on a wall with this normal, or on whom it hit.
    void strike(const Shot& shot, const Vec3& end, Vec3 normal, bool wall, bool fixed);
    void blow_up(const Enemy& enemy);
    void hear(Player& player);
    void receive(Player& player, uint32_t number);
    void receive_meters(uint32_t number);
    void receive_cruisers(uint32_t number);
    void wake(uint32_t number);
    void find_outside_pickups(const World& world);
    void age_effects();
    void act_scene(const Player& player);
    void fly_rocket(const FmaPose& pose, const Vec3& at);
    void sink_boats();
    void feel_hurt(Player& player, float health);
    void step_meters();
    void fly_shots(const World& world, const Player& player, bool played);
    struct Course;
    void speed_up(Shot& shot);
    void guide(Shot& shot, const Vec3& body);
    Course course_of(const World& world, const Shot& shot, const Vec3& body) const;
    bool hits_vehicle(const Shot& shot, Course& course);
    void land(const Player& player, Shot& shot, const Course& course, const Vec3& body);
    void impact_noise(const Shot& shot, const Vec3& end, bool sinks);
    void splash(const Player& player, const Shot& shot, int hit, const Vec3& end, const Vec3& body);
    void smoke(Shot& shot);
    Matrix part_of(size_t index, const char* name, float height) const;  // its place in the world
    Vec3 emitter(size_t index, const char* name, float height) const;
    void rail(const World& world, const Player& player, const Vec3& from, const Vec3& way, float damage,
              const char* model);
    // A pickup for what the exe's DispenseItem (slavezero.exe 0x004092e0) makes of this number, held until its
    // carrier is destroyed: its index in pickups_; -1: nothing this engine has.
    int carried_item(uint32_t number);
    void give_up(int pickup, const Vec3& at);
    void collect(const Player& player);
    // zValhallaMissile: the missile comes apart into six (at its distance, or on the trigger again).
    void split(Shot& shot, std::vector<Shot>& pieces);
    void sail(const Player& player);
    void rail_traffic(const Player& player);
    void haul(Train& train, std::vector<uint32_t>& out);
    // The train whose balls the way from `from` to `to` meets first, -1: none; `first` as for boat_met.
    int train_met(const Vec3& from, const Vec3& to, float& first, bool only_hunted = false) const;
    // The boat a shot from -> to meets before `first` (share of the way, moved up to where it does); -1: none.
    int boat_met(const Vec3& from, const Vec3& to, float& first) const;
    void hurt_boats(const Vec3& at, float damage, float radius, int not_this = -1);
    void open_hatches();

    // The steps of the constructor (battle_setup.cpp), in the order it takes them.
    using FindInstance = std::function<const Instance*(const std::string&)>;
    using FindModel = std::function<const Model*(const std::string&)>;
    using SizeOf = std::function<Box(const std::string&)>;
    void find_muzzles(const FindModel& model);
    void read_level(const std::vector<Instance>& placed);
    void light_fires(const std::vector<Instance>& placed, const std::vector<Instance>& moving);
    void read_guns(const Dat& dat, const std::vector<Instance>& moving);
    void read_player(const Dat& dat);
    void place_moving(const Dat& dat, const std::vector<Instance>& moving, const SizeOf& box, const FindInstance& find,
                      const FindModel& model);
    void place_lift(const Instance& instance, size_t index, const FindModel& model);
    void place_vehicle(const Dat& dat, const Instance& instance, size_t index, const FindInstance& find,
                       const FindModel& model);
    void place_hatch(const Instance& instance, size_t index, const FindModel& model);
    void place_prop(const Dat& dat, const Instance& instance, size_t index, const FindModel& model, int& buildings);
    void place_mover(const Instance& instance, const SizeOf& box, const FindInstance& find, const FindModel& model);
    void place_enemy(const Dat& dat, const Instance& instance, const SizeOf& box, const FindInstance& find,
                     const FindModel& model);
    void place_ghost_spiders(const Dat& dat, const Instance& instance, const SizeOf& box, const FindModel& model);
    void read_base_meters(const std::vector<Instance>& placed);
    void hide_broods();
    void add_argilus(const Dat& dat, const std::vector<Instance>& moving);
    void add_sangonar(const Dat& dat, const std::vector<Instance>& moving, const FindInstance& find);
    void add_maloar(const Dat& dat, const std::vector<Instance>& moving, const FindInstance& find);
    void add_sovkhan(const Dat& dat, const std::vector<Instance>& moving);
    void add_revenant(const Dat& dat, const std::vector<Instance>& moving, const FindInstance& find);
    void spread_movers();
    void hide_freight(size_t placed_enemies);
    void fill_apcs(const Dat& dat, size_t placed_enemies, const SizeOf& box, const FindInstance& find,
                   const FindModel& model);
    void board(const Dat& dat, const std::vector<Instance>& moving, const FindInstance& find);

    // What each enemy's script reads into it and its mind (battle_minds.cpp): the words of the instance that hold the
    // number it waits for and the one it sends when it dies, 0: none.
    struct Words {
        size_t wakes = 0, dies = 0;
    };
    Words read_mind(const Dat& dat, const Instance& instance, const FindModel& model, Enemy& enemy, Mind& mind);
    Words read_piranha(const Dat& dat, const Instance& instance, Enemy& enemy, Mind& mind);
    Words read_sentinel(const Dat& dat, const Instance& instance, Enemy& enemy, Mind& mind);
    Words read_jammer(const Dat& dat, const Instance& instance, const FindModel& model, Enemy& enemy, Mind& mind);
    Words read_black_widow(const Dat& dat, const Instance& instance, Enemy& enemy, Mind& mind);
    Words read_tank(const Dat& dat, const Instance& instance, Enemy& enemy, Mind& mind);
    Words read_apc(const Dat& dat, const Instance& instance, Enemy& enemy, Mind& mind);
    Words read_arbiter(const Dat& dat, const Instance& instance, Enemy& enemy, Mind& mind);
    Words read_titan(const Dat& dat, const Instance& instance, const FindModel& model, Enemy& enemy, Mind& mind);
    Words read_raider(const Dat& dat, const Instance& instance, const FindModel& model, Enemy& enemy, Mind& mind);
    Words read_slave(const Dat& dat, const Instance& instance, Enemy& enemy, Mind& mind);
    Words read_blood_knight(const Dat& dat, const Instance& instance, Enemy& enemy, Mind& mind);
    Words read_umber_knight(const Dat& dat, const Instance& instance, Enemy& enemy, Mind& mind);
    Words read_shiva(const Dat& dat, const Instance& instance, const FindModel& model, Enemy& enemy, Mind& mind);
    Words read_embryo(const Instance& instance, Enemy& enemy, Mind& mind);
    Words read_flak(const Dat& dat, const Instance& instance, Enemy& enemy, Mind& mind);
    Words read_plasma_turret(const Dat& dat, const Instance& instance, Enemy& enemy, Mind& mind);
    Words read_hyena(const Dat& dat, const Instance& instance, Enemy& enemy, Mind& mind);
    Words read_firefly(const Dat& dat, const Instance& instance, Enemy& enemy, Mind& mind);
    Words read_wolf_spider(const Dat& dat, const Instance& instance, Enemy& enemy, Mind& mind);
    void steer();
    void argilus(const World& world, const Player& player, Boss& boss);
    void sangonar(const World& world, const Player& player, Boss2& boss);
    void maloar(const World& world, const Player& player, Boss4& boss);
    void sovkhan(const World& world, const Player& player, Boss5& boss);
    // Puts the bodies of Revenant Prime where its mind has them and does what it asks for.
    void revenant(const Player& player, Boss3& boss);
    void boss_sounds(const std::vector<const char*>& keys, const Vec3& at);
    void turret(const World& world, const Player& player, size_t index);
    // The wolf spider lets out ghost spiders (Mind::inside); they run at the player, jump and cling to the mech.
    void litter(const Player& player, size_t index);
    void release(size_t slot, const Vec3& at);
    void equip(size_t index);
    void arsenal(size_t index, const Vec3& target, bool sees, float distance);
    void knight(const World& world, const Player& player, size_t index);
    void let_out(Train& ship);
    void hurt_ships(const Vec3& at, const Shot& shot);
    void crawl(const World& world, const Player& player, size_t index);
    // The ghost in the wolf spider's hold rides its path part, until it is let go.
    void carry(size_t mother);
    void let_go(size_t mother);
    // How far a ghost's jump has taken it, this many ticks into it.
    Vec3 leapt(size_t index, float ticks) const;
    void cling_on(const Player& player, size_t index);
    void parasite(const World& world, const Player& player, size_t index);
    static void show_ghost(Mind& mind, const char* animation, bool loops = true);
    void weld(const Player& player, size_t index);
    void leap(const World& world, const Player& player, size_t index, const Vec3& before);
    int free_point() const;
    void ride(World& world, Player& player);
    // `height` of the hit over the feet, for who is armoured in parts; below 0: unknown, on the body.
    void damage(size_t enemy, float amount, const Player& player, float height = -1);
    bool hit_boss(size_t index, float amount, float height);
    void die(size_t index, const Player& player);
    void fall_apart(size_t index);
    void scatter_ghosts(size_t index);
    void shoot(const std::string& model, const Vec3& from, const Vec3& to, const Gun& gun, bool mine);
    float between(float low, float high);

    std::vector<Enemy> enemies_;
    std::vector<Mind> minds_;               // of enemies_
    std::map<std::string, ZPath> chained_;  // the paths others lead on to, by name
    bool pickups_seen_ = false;             // for Pickup::outside
    std::vector<Pickup> pickups_;
    std::vector<Mover> movers_;
    std::vector<ZPath> routes_;  // of movers_
    std::vector<Prop> props_;
    std::vector<Base> bases_;
    // The rockets placed in the level (zRocket): a camera scene flies them. Where each last left smoke.
    std::map<std::string, Vec3> rockets_;
    std::vector<Door> doors_;
    std::vector<Lift> lifts_;
    std::vector<Train> trains_;
    Convoy convoy_;
    std::vector<ZWarningLights> warning_lights_;
    // zMessage: on its number it shows a text of strings.dat, once unless it repeats.
    struct Text {
        std::string key;
        uint32_t number = 0;
        bool repeats = false, shown = false;
    };
    std::vector<Text> texts_;
    bool carried_ = false;
    std::vector<Hatch> hatches_;
    // What a hatch copies, and the places in enemies_ for its copies.
    struct Brood {
        Enemy enemy;
        Mind mind;
        std::vector<size_t> slots;
    };
    std::vector<Brood> broods_;  // by hatches_
    std::vector<Cruiser> cruisers_;
    std::vector<Boss> bosses_;
    std::vector<Boss2> bosses2_;
    std::vector<Boss4> bosses4_;
    std::vector<Boss5> bosses5_;
    std::vector<Boss3> bosses3_;
    std::vector<DarkTarget> dark_targets_;
    std::vector<Brood> cruiser_broods_;  // by the bays
    World hull_{{}};                     // the ship's walls in its own coordinates, only shots meet them
    size_t changes_ = 0;
    std::vector<Shot> shots_;
    static constexpr int kFireWarm = 60;  // steps after which a placed effect burns in full
    std::vector<Blast> blasts_, marks_, fires_;
    World water_{{}};  // only shots meet it
    std::vector<Streak> streaks_;
    int fired_ = -100;  // step of the last shot of the gun in hand
    Messages messages_;
    Arms arms_, own_;                               // own_: what it had when a camera scene took its weapons
    bool played_ = false;                           // a camera scene has the guns
    bool removed_ = false;                          // and took the player's away
    std::vector<std::pair<size_t, float>> struck_;  // enemies a splitting missile hurts, once the shots have flown
    Gun avenger_, iron_roar_, cyclone_, siege_, zulu_, plasma_, burst_, rail_gun_, beam_gun_, dmat_, shrieker_,
        stone_dog_, valhalla_, pieces_;
    const Gun& held_gun() const {
        if (arms_.energy_in_hand)
            return arms_.dmat    ? dmat_
                   : arms_.beam  ? beam_gun_
                   : arms_.rail  ? rail_gun_
                   : arms_.burst ? burst_
                                 : plasma_;
        return arms_.siege ? siege_ : arms_.cyclone ? cyclone_ : arms_.iron_roar ? iron_roar_ : avenger_;
    }
    // The seven bolts of the PS(7): one along the aim, six in a cone around it.
    void burst(const Vec3& hand, const Vec3& to);
    float punch_damage_ = 0, punch_range_ = 0, stomp_damage_ = 0, stomp_radius_ = 0;
    int ammo_pickup_[kAmmoKinds] = {};
    int hand_wait_ = 0, rocket_wait_ = 0, stomp_wait_ = 0, recoils_ = 0;
    int charge_ = 0, charge_steps_ = 0;  // the Dark Matter rifle: what it has taken, and for how many steps
    int dead_ = -1, steps_ = 0, message_steps_ = 0;
    ZLevel level_;
    Outcome outcome_ = Outcome::Playing;
    std::string next_level_, message_;
    bool switch_held_ = false;
    uint32_t random_ = 1;
    Dat dat_;  // for the names of the sounds
    std::vector<Noise> noises_;
    std::vector<uint32_t> numbers_;
    const Model* mech_ = nullptr;       // the player's template
    std::map<std::string, Vec3> tips_;  // the end of each gun's barrel in its own space, by Arms::gun()
    Vec3 mouths_[4];     // the emitter of each launcher in its own space: Shrieker, Stone Dog, Valhalla, Zulu
    std::string heard_;  // its animation whose events were last looked at, and how far
    float heard_at_ = 0;
    Player::State state_ = Player::State::Idle;
    bool firing_ = false, fire_held_ = false, rocket_held_ = false;
    int punched_ = 0, ouch_wait_ = 0;
    int punching_ = -1;  // the enemy the fist was thrown at, until the animation says it is there
    bool stomping_ = false;
    int aimed_ = -1, aimed_for_ = 0;                // the enemy in the reticule, for how many steps
    int serials_ = 0, impacts_ = 0, splashes_ = 0;  // shots with a serial, bullets ended on land, in water
    uint32_t chance_ = 1;
    std::vector<std::pair<int, Noise>> later_;  // and the steps still to wait
    std::function<const Model*(const std::string&)> find_model_;
};

}  // namespace sz
