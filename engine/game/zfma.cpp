#include "game/zfma.h"

#include <algorithm>
#include <cstdlib>

#include "game/messages.h"

namespace sz {
namespace {

constexpr float kTicks = 4;           // a step
constexpr float kBlend = 20;          // ticks an actor's animation takes to blend over, unless it says "t<ticks>"
constexpr float kTicksASecond = 120;  // of the level's animations
// The director of the prologue brings up its text (trigger_17500, wHud.dll) and then runs at twice the speed.
// ponytail: measured, not read: in three recordings of the original its 16794 ticks are over after about 70 s, the city
// after it runs at the usual speed; where the original doubles it is not found (docs/exploration.md, "Vorspann").
constexpr char kPrologue[] = "trigger_17500";
constexpr char kCredits[] = "trigger_17502";  // the director of the level "credits"
constexpr char kExplosion[] = "explosion_";
constexpr char kSkip[] = "skip_fma_anim";

bool starts_with(const std::string& text, const char* with) {
    return text.rfind(with, 0) == 0;
}

// The number of "name_1.5_2" at `index` after the name, `otherwise` if there is none.
float field(const std::string& text, int index, float otherwise) {
    size_t at = text.find('_');
    while (index-- > 0 && at != std::string::npos) at = text.find('_', at + 1);
    return at == std::string::npos ? otherwise : static_cast<float>(std::atof(text.c_str() + at + 1));
}

}  // namespace

ZFma::ZFma(const std::vector<Instance>& placed, const std::function<const Model*(const std::string&)>& model) {
    for (const Instance& instance : placed) {
        if (instance.script != "zfma") continue;
        const Model* found = model(instance.name);
        const Model* part = found ? animated_part(*found) : nullptr;
        if (!part) continue;
        const uint32_t scene = word(instance, kFmaScene), sort = word(instance, kFmaSort);
        if (sort == kFmaDirector) {
            Director director{scene, word(instance, kFmaStarts), word(instance, kFmaStartup) != 0};
            for (const auto& track : part->tracks) {
                if (track.first == kSkip)
                    director.cut = &track.second;
                else
                    director.play = &track.second;
            }
            if (!director.play) continue;
            for (const Event& event : director.play->events) {
                director.prologue |= event.name == kPrologue;
                director.credits |= event.name == kCredits;
            }
            directors_.push_back(director);
            continue;
        }
        const auto cut = part->tracks.find(kSkip);
        const Part made = {scene,
                           word(instance, kFmaCamera),
                           fma_target(instance),
                           lower(instance.object),
                           part,
                           instance.matrix,
                           cut == part->tracks.end() ? nullptr : &cut->second,
                           word(instance, 13) != 0};
        if (sort == kFmaLens)
            cameras_.push_back(made);
        else if (!made.target.empty())
            actors_.push_back(made);
    }
}

void ZFma::start(size_t director) {
    running_ = static_cast<int>(director);
    directors_[director].done = true;
    camera_ = 0;
    time_ = 0;
}

void ZFma::receive(uint32_t number) {
    for (size_t i = 0; i < directors_.size() && !running(); ++i)
        if (!directors_[i].done && !directors_[i].startup && directors_[i].starts == number) start(i);
}

void ZFma::step(std::vector<uint32_t>& sent) {
    shake_ = shake_ticks_ = 0;
    blasts_.clear();
    for (size_t i = 0; i < directors_.size() && !running(); ++i)
        if (!directors_[i].done && directors_[i].startup) start(i);
    if (!running()) return;
    const Director& director = directors_[static_cast<size_t>(running_)];
    const float ticks = director.prologue ? 2 * kTicks : kTicks;
    std::vector<std::string> events;
    for (const Part& actor : actors_) {
        if (actor.scene != director.scene) continue;
        events.clear();
        events_between(actor.model->tracks.at(actor.model->first_animation), time_, time_ + ticks, events);
        if (actor.target == kFmaPlayer) orders_.insert(orders_.end(), events.begin(), events.end());
        for (const std::string& event : events) {
            if (!starts_with(event, kExplosion)) continue;
            const Matrix at = world(actor);
            blasts_.emplace_back(lower(event.substr(sizeof(kExplosion) - 1)), Vec3{at.m[12], at.m[13], at.m[14]});
        }
    }
    events.clear();
    events_between(*director.play, time_, time_ + ticks, events);
    time_ += ticks;
    bool over = time_ > director.play->length;
    for (const std::string& event : events) {
        if (const uint32_t number = event_number(event)) sent.push_back(number);
        if (starts_with(event, "camera ")) camera_ = static_cast<uint32_t>(std::atoi(event.c_str() + 7));
        if (starts_with(event, "screenshake_")) {  // screenshake_<strength>_<seconds>_<kind>
            shake_ = field(event, 0, 2);
            shake_ticks_ = field(event, 1, 0.5f) * kTicksASecond;
        }
        over |= event == "fma_end";
    }
    if (over) end();
}

// Most objects are back at their own place after a scene; an actor may leave the player where it brought them.
void ZFma::end() {
    const Director& director = directors_[static_cast<size_t>(running_)];
    time_ = director.play->length;
    for (const Part& actor : actors_) {
        if (actor.scene != director.scene || !actor.stays) continue;
        // Where its own animation ends, a tick short of it, not where the director's does (zFMA.dll 0x10001460).
        const auto own = actor.model->tracks.find(actor.model->first_animation);
        const float end_of = own != actor.model->tracks.end() ? own->second.length - 1 : time_;
        stayed_[actor.target] = world(actor, end_of);
        if (actor.target != kFmaPlayer) continue;
        left_at_ = stayed_[actor.target];
        left_ = true;
    }
    running_ = -1;
}

void ZFma::skip(std::vector<uint32_t>& sent) {
    if (!running()) return;
    const Director& director = directors_[static_cast<size_t>(running_)];
    std::vector<std::string> events;
    // Without a short version, what was still to come.
    events_between(director.cut ? *director.cut : *director.play, director.cut ? 0 : time_, 1e9f, events);
    for (const std::string& event : events)
        if (const uint32_t number = event_number(event)) sent.push_back(number);
    for (const Part& actor : actors_)
        if (actor.scene == director.scene && actor.target == kFmaPlayer && actor.cut)
            events_between(*actor.cut, 0, 1e9f, orders_);
    end();
}

// As the original: the object takes the place of the zFMA object, moved as its animation says.
Matrix ZFma::world(const Part& part, float time) const {
    Matrix local = part_place(*part.model, part.model->first_animation, time, false);
    for (int i = 12; i < 15; ++i) local.m[i] -= part.model->matrix.m[i];  // where the template was modelled
    return multiply(local, part.place);
}

bool ZFma::camera(Matrix& out) const {
    if (!running()) return false;
    const uint32_t scene = directors_[static_cast<size_t>(running_)].scene;
    for (const Part& camera : cameras_) {
        if (camera.scene != scene || camera.number != camera_) continue;
        out = world(camera);
        return true;
    }
    return false;
}

float ZFma::scrolled() const {
    if (!running()) return -1;
    const Director& director = directors_[static_cast<size_t>(running_)];
    if (director.prologue) return time_ / (2 * kTicksASecond);
    return director.credits ? time_ / kTicksASecond : -1;
}

bool ZFma::credits() const {
    return running() && directors_[static_cast<size_t>(running_)].credits;
}

std::vector<FmaPose> ZFma::actors() const {
    std::vector<FmaPose> out;
    if (!running()) return out;
    const uint32_t scene = directors_[static_cast<size_t>(running_)].scene;
    for (const Part& actor : actors_) {
        if (actor.scene != scene) continue;
        FmaPose pose;
        pose.target = actor.target;
        pose.place = world(actor);
        pose.time = time_;
        // "@name" loops and "!name" plays once, from the time of the event on; "f<ticks>" starts that far into it,
        // "t<ticks>" is how long it blends over.
        float since = 0, blend = 0, ahead = 0;
        for (const Event& event : actor.model->tracks.at(actor.model->first_animation).events) {
            if (event.time > time_ || event.name.empty()) continue;
            // "ambient_" and "#hold" zFMA hands on to the object, where zGeneric acts on them; the parts it hides
            // itself.
            if (starts_with(event.name, "hide_")) pose.hidden.push_back(event.name.substr(5));
            if (starts_with(event.name, "unhide_"))
                pose.hidden.erase(std::remove(pose.hidden.begin(), pose.hidden.end(), event.name.substr(7)),
                                  pose.hidden.end());
            if (starts_with(event.name, "ambient_"))
                pose.ambient = static_cast<float>(std::atof(event.name.c_str() + 8));
            // "#hold 2" and "#hold_2" alike, as zGeneric reads past the sign in between; "#play" lets them run again.
            if (starts_with(event.name, "#hold") && event.name.size() > 6)
                pose.frame = std::atoi(event.name.c_str() + 6);
            if (starts_with(event.name, "#play")) pose.frame = -1;
            if (starts_with(event.name, "hand_fire_")) pose.fires = event.name == "hand_fire_on";
            if (starts_with(event.name, "rocket_fire_")) pose.rockets = event.name == "rocket_fire_on";
            if (starts_with(event.name, "smoke_")) pose.smokes = event.name == "smoke_begin";
            if (event.name == "collision") pose.collides = event.time > time_ - 4;
            if (event.name == "aim_off") pose.aims = false;
            if (starts_with(event.name, "aim_at_")) {
                const std::string name = lower(event.name.substr(7));
                for (const Part& at : actors_) {
                    if (at.scene != scene || at.name != name) continue;
                    const Matrix place = world(at);
                    pose.aims = true;
                    pose.aim = {place.m[12], place.m[13], place.m[14]};
                }
            }
            if (event.name[0] != '@' && event.name[0] != '!') continue;
            if (!pose.animation.empty()) pose.from = {pose.animation, time_ - since + ahead, pose.loop, 1};
            const size_t end = event.name.find(' ');
            pose.animation = lower(event.name.substr(1, end == std::string::npos ? end : end - 1));
            pose.loop = event.name[0] == '@';
            since = event.time;
            const size_t at = event.name.find(" t");
            blend = at == std::string::npos ? kBlend : static_cast<float>(std::atof(event.name.c_str() + at + 2));
            const size_t from = event.name.find(" f");
            ahead = from == std::string::npos ? 0 : static_cast<float>(std::atof(event.name.c_str() + from + 2));
            pose.time = time_ - since + ahead;
        }
        if (!pose.from.animation.empty() && blend > 0) pose.from.weight = std::min((time_ - since) / blend, 1.0f);
        out.push_back(pose);
    }
    return out;
}

void ZFma::can_send(std::set<uint32_t>& out) const {
    for (const Director& director : directors_)
        for (const Track* track : {director.play, director.cut})
            if (track)
                for (const Event& event : track->events) out.insert(event_number(event.name));
}

bool ZFma::leads(uint32_t starts, uint32_t number) const {
    for (const Director& director : directors_)
        if (director.starts == starts && director.play)
            for (const Event& event : director.play->events)
                if (event_number(event.name) == number) return true;
    return false;
}

std::vector<std::string> ZFma::blast_models() const {
    std::vector<std::string> out;
    for (const Part& actor : actors_)
        for (const Event& event : actor.model->tracks.at(actor.model->first_animation).events)
            if (starts_with(event.name, kExplosion)) out.push_back(lower(event.name.substr(sizeof(kExplosion) - 1)));
    return out;
}

}  // namespace sz
