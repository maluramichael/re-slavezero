// The script zFMA: the camera scenes of a level. A director starts with the level or on its number and plays its
// animation once; the events of it switch cameras, send numbers and end the scene. Cameras fly as their animations say;
// actors put their objects ("playerctrl1": the player) where theirs say and name what those play. One scene at a time,
// and it can be skipped. Read from the original's zFMA.dll (docs/exploration.md, "Kameraszenen").
#pragma once
#include <functional>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "assets/level.h"

namespace sz {

// Words of its object: the scene, the sort, the number of a camera, from here the name of an actor's object, the
// number that starts a director and whether it starts with the level.
constexpr size_t kFmaScene = 0, kFmaSort = 1, kFmaCamera = 2, kFmaName = 3, kFmaStarts = 11, kFmaStartup = 12;
constexpr uint32_t kFmaActor = 0, kFmaLens = 1, kFmaDirector = 2;
constexpr char kFmaPlayer[] = "playerctrl1";

// The object an actor moves, lower case; empty: not an actor.
inline std::string fma_target(const Instance& instance) {
    if (instance.script != "zfma" || word(instance, kFmaSort) != kFmaActor) return {};
    std::string name;
    for (size_t i = kFmaName * 4; i < instance.properties.size() && instance.properties[i]; ++i)
        name += static_cast<char>(instance.properties[i]);
    return lower(name);
}

// What an actor of the running scene does with its object.
struct FmaPose {
    std::string target;
    Matrix place;
    std::string animation;  // empty: the object's own
    float time = 0;         // ticks into it
    bool loop = true;
    Fade from;  // the animation before, while it blends over
    // What else the events did to the object by now: parts "hide_<part>" took away, "#hold <n>" the frame its
    // textures stay at (-1: they run with the clock) and "ambient_<level>" its own base light, 0 to 1 (-1: none).
    std::vector<std::string> hidden;
    int frame = -1;
    float ambient = -1;
    // What zPlayer does for them: whether it holds a trigger, and the point it shoots at instead of straight ahead.
    bool fires = false, rockets = false, aims = false;
    Vec3 aim;
    // Of a zRocket that a scene flies: whether it smokes, and whether its "collision" comes in this step.
    bool smokes = false, collides = false;
};

class ZFma {
public:
    ZFma() = default;
    // `placed` is every object of the level, `model` gives a template by name, nullptr: none. The templates have to
    // outlive this.
    ZFma(const std::vector<Instance>& placed, const std::function<const Model*(const std::string&)>& model);
    // A number of the level: a director that waits for it starts, unless a scene runs.
    void receive(uint32_t number);
    // Four ticks of the scene; the numbers its director sends are added to `sent`.
    void step(std::vector<uint32_t>& sent);
    // Ends the scene at once, with the numbers its short version sends.
    void skip(std::vector<uint32_t>& sent);
    // Once after a scene whose actor leaves the player where it took them (word 13): where that is.
    bool take_left(Matrix& out) {
        if (!left_) return false;
        out = left_at_;
        left_ = false;
        return true;
    }
    // Where a scene that is over left the object `target` for good (word 13 of its actor), nullptr: none did.
    const Matrix* stayed(const std::string& target) const {
        const auto found = stayed_.find(target);
        return found == stayed_.end() ? nullptr : &found->second;
    }
    bool running() const { return running_ >= 0; }
    // World matrix of the camera that is switched to, row 0 ahead and row 2 up; false: none.
    bool camera(Matrix& out) const;
    // Seconds the running scene has scrolled its text, the prologue of the intro (prologue.txt) or the end credits
    // (credits.txt); below 0: it has none.
    float scrolled() const;
    bool credits() const;  // which of the two
    std::vector<FmaPose> actors() const;
    // The events for the player since the last call, in their order, also those of a skipped scene's short version.
    std::vector<std::string> take_orders() { return std::exchange(orders_, {}); }
    // Of the last step(): the shake the director asks for (0 ticks: none) and the explosions the actors set off.
    float shake() const { return shake_; }
    float shake_ticks() const { return shake_ticks_; }
    const std::vector<std::pair<std::string, Vec3>>& blasts() const { return blasts_; }
    // Every number a director of the level can send.
    void can_send(std::set<uint32_t>& out) const;
    // Whether the scene that `starts` calls up sends `number`.
    bool leads(uint32_t starts, uint32_t number) const;
    // Every explosion an actor of the level can set off.
    std::vector<std::string> blast_models() const;

private:
    struct Part {  // a camera or an actor
        uint32_t scene = 0, number = 0;
        std::string target, name;  // name: its own, "aim_at_<name>" of another actor means it
        const Model* model = nullptr;
        Matrix place;
        const Track* cut = nullptr;  // as of a director
        bool stays = false;          // its object keeps the place the scene ends it at
    };
    struct Director {
        uint32_t scene = 0, starts = 0;
        bool startup = false, done = false;
        bool prologue = false, credits = false;       // the text it brings up
        const Track *play = nullptr, *cut = nullptr;  // cut: the short one for skipping, nullptr: none
    };

    void start(size_t director);
    void end();
    Matrix world(const Part& part) const { return world(part, time_); }
    Matrix world(const Part& part, float time) const;

    std::vector<Director> directors_;
    std::vector<Part> cameras_, actors_;
    std::vector<std::pair<std::string, Vec3>> blasts_;
    std::vector<std::string> orders_;
    int running_ = -1;  // in directors_
    Matrix left_at_;
    std::map<std::string, Matrix> stayed_;  // by target
    bool left_ = false;
    uint32_t camera_ = 0;
    float time_ = 0, shake_ = 0, shake_ticks_ = 0;
};

}  // namespace sz
