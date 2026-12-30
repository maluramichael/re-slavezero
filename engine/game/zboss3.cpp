// zBoss3.dll: the numbers and messages at 0x10001430, a step at 0x10002890, the spots at 0x10001a90, the hits at
// 0x10001db0, the events of its animations at 0x100021d0, the values at 0x10003ac0.
#include "game/zboss3.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <stdexcept>

#include "game/zbuilding.h"
#include "game/zplayer.h"

namespace sz {
namespace {

constexpr float kTicks = 4;  // a step
constexpr float kRadians = 3.14159265f / 180;
constexpr float kFlight = 4;  // units a step to the way out
constexpr float kArrived = 5;
constexpr float kTurn = 4;  // degrees a step

enum Anim { kIdle, kPopup, kPopupTurned, kRise, kMergeAnim, kFall, kPopupPath, kRisePath, kMergePath, kFallPath };
constexpr const char* kAnims[3][10] = {
    {"a_alpha_idle", "a_alpha_fireweap_popup", "a_alpha_fireweap_popup2", "a_alpha_rise", "a_alpha_merge",
     "a_alpha_fall", "a_alpha_fireweap_popup_path", "a_alpha_rise_path", "a_alpha_merge_path", "a_alpha_fall_path"},
    {"a_beta_idle", "a_beta_fireweap_popup", "a_beta_fireweap_popup2", "a_beta_rise", "a_beta_merge", "a_beta_fall",
     "a_beta_fireweap_popup_path", "a_beta_rise_path", "a_beta_merge_path", "a_beta_fall_path"},
    // Delta only ever hovers: none of the states that play another one is its own.
    {"a_delta_idle", "a_delta_idle", "a_delta_idle", "a_delta_idle", "a_delta_idle", "a_delta_idle", "a_delta_idle",
     "a_delta_idle", "a_delta_idle", "a_delta_idle"}};
constexpr const char* kRails[] = {"a_alpha_path", "a_beta_path"};

float length_of(const Model* model, const char* animation) {
    if (!model) return 0;
    const auto track = model->tracks.find(animation);
    return track == model->tracks.end() ? 0 : track->second.length;
}

}  // namespace

Revenant::Revenant(const Dat& dat, const std::array<const Instance*, kBodies>& bodies, const Find& find,
                   const Models& model) {
    const auto text = [&](const std::string& key, const char* without) {
        const auto section = dat.find("zBoss3");
        if (section != dat.end()) {
            const auto value = section->second.find(key);
            if (value != section->second.end()) return lower(value->second);
        }
        return std::string(without);
    };
    const auto read = [&](const std::string& key, float without) {
        const std::string value = text(key, "");
        return value.empty() ? without : static_cast<float>(std::atof(value.c_str()));
    };
    const auto spot = [&](const std::string& name) {
        const Instance* found = find(name);
        if (!found) throw std::runtime_error("zBoss3 misses " + name);
        return found->matrix;
    };
    const auto route = [&](const std::string& name) {
        const Instance* path = name.empty() ? nullptr : find(name);
        const Model* shape = path ? model(path->name) : nullptr;
        return shape ? ZPath(*path, *shape) : ZPath{};
    };
    health = read("Phase2 Health", 20);
    phase_health_ = read("Phase1 Health", 10);  // Easy has none
    merge_multiplier_ = read("Merge Damage Multiplyer", 0.5f);
    shot_damage = read("Plasma Shot Damage", 10);
    shot_speed = read("Plasma Shot Speed", 5);
    scatter_across = read("Plasma Horizontal Inaccuracy", 7);
    scatter_up = read("Plasma Vertical Inaccuracy", 5);
    patch = text("Plasma Patch", "w_plasma200_patch");
    bar_on = static_cast<uint32_t>(read("Delta Health Meter Start Trigger", 0));
    bar_off = static_cast<uint32_t>(read("Delta Health Meter End Trigger", 0));
    bar_width = read("Delta Health Meter Screen Percentage", 50) / 100;
    storm_time_ = read("Dark Matter Storm Time Max", 5) * 120;
    storm_delay_ = read("Dark Matter Storm Delay Max", 2) * 120;
    final_time_ = read("Final Dark Matter Storm Time", 15) * 120;
    final_delay_ = read("Final Dark Matter Storm Delay", 6) * 120;
    death_sends_ = static_cast<uint32_t>(read("Death Trigger Sent", 0));
    merged_sends_ = static_cast<uint32_t>(read("Merged Trigger Sent", 0));
    unmerged_sends_ = static_cast<uint32_t>(read("Unmerged Trigger Sent", 0));
    for (int i = 0; i < kRoofs; ++i) {
        const std::string one = std::to_string(i + 1);
        storm_sends_[i] = static_cast<uint32_t>(read("Dark Matter Storm " + one + " Trigger Sent", 0));
        on_roof_[i] =
            static_cast<uint32_t>(read("Building " + one + " Trigger Received", 9301.0f + static_cast<float>(i)));
        const Matrix tower = spot(text("Target " + one + " Name", ("h_bossb_0" + one + "_live").c_str()));
        towers_[i] = {tower.m[12], tower.m[13], tower.m[14]};
        thresholds_[kRoofs - i] = read("Attack Target " + one + " Health", 0);
        for (int k = 0; k < kRoofs; ++k) {
            const char group = static_cast<char>('a' + i);
            const std::string number = std::to_string(k + 1);
            const std::string without = "h_bb" + one + "_0" + number;
            spots_[i][k] = spot(text(std::string("sp group") + group + " pt" + number, without.c_str()));
        }
    }
    for (int i = 0; i < kBodies; ++i) {
        Body& body = bodies_[i];
        const Instance& instance = *bodies[i];
        body.model = model(instance.name);
        body.place = body.start = instance.matrix;
        if (i == kDelta) {
            body.state = State::StormAway;
            body.hidden = true;
            body.multiplier = merge_multiplier_;
            body.animation = "a_delta_idle";
            continue;
        }
        body.rail = body.model ? part_named(*body.model, kRails[i]) : nullptr;
        body.animation = kAnims[i][kIdle];
        body.first = phase_health_;
        body.wakes = word(instance, 1);
        body.goes = word(instance, 26);
        body.second = word(instance, 27);
        body.intro = route(ZBuilding::text(instance, 2));
        body.leave = route(ZBuilding::text(instance, 18));
        const Matrix out = spot(ZBuilding::text(instance, 10));
        body.out = {out.m[12], out.m[13], out.m[14]};
        const char* name = i == kAlpha ? "Alpha" : "Beta";
        body.emitter = spot(text(std::string(name) + " Merge Point", i == kAlpha ? "alpha_emitter" : "beta_emitter"));
        body.apart = route(text(std::string(name) + " Phase2 Unmerge Path",
                                i == kAlpha ? "h_path_bossa_unmerge" : "h_path_bossb_unmerge"));
    }
}

Vec3 Revenant::position(int body) const {
    const Matrix& m = bodies_[body].place;
    return {m.m[12], m.m[13], m.m[14]};
}

float Revenant::yaw(int body) const {
    const Matrix& m = bodies_[body].place;
    return std::atan2(m.m[1], m.m[0]) / kRadians;
}

bool Revenant::storming() const {
    const State state = bodies_[kDelta].state;
    return !dead() && (state == State::Aim || state == State::Antic || state == State::Storm);
}

Revenant::Deed Revenant::take() {
    Deed out;
    std::swap(out, deed_);
    return out;
}

void Revenant::can_send(std::set<uint32_t>& out) const {
    out.insert({death_sends_, merged_sends_, unmerged_sends_});
    out.insert(std::begin(storm_sends_), std::end(storm_sends_));
    for (const Body& body : bodies_) out.insert(body.goes);
}

void Revenant::play(Body& body, const char* animation, bool loops) {
    body.animation = animation;
    body.loops = loops;
    body.time = 0;
}

void Revenant::fly(Body& body, const ZPath& path, State state) {
    body.path = path;
    body.walked = 0;
    body.state = state;
}

void Revenant::fly_own(Body& body, const char* track, State state) {
    fly(body, body.rail ? ZPath(body.place, *body.rail, track) : ZPath{}, state);
}

bool Revenant::walk(Body& body) {
    if (!body.path) return true;
    body.walked += kTicks;
    const float at = std::min(body.walked, body.path.length());
    const Vec3 to = body.path.at(at);
    // Apart they keep Delta's heading (PathUseRotation 0).
    if (body.state != State::Unmerge) body.place = body.path.turned(at);
    body.place.m[12] = to.x, body.place.m[13] = to.y, body.place.m[14] = to.z;
    return body.walked >= body.path.length();
}

void Revenant::receive(uint32_t number, const Chance& chance) {
    for (int i = 0; i < kRoofs; ++i)
        if (number == on_roof_[i]) roof_ = i;
    for (int i = 0; i < kDelta && !dead(); ++i) {
        Body& body = bodies_[i];
        if (body.state == State::Waits && number == body.wakes) fly(body, body.intro, State::Intro);
        if (body.state != State::Gone || number != body.second) continue;
        if (i == kAlpha)
            popup(i, chance);
        else
            body.state = State::Hidden;
    }
}

void Revenant::popup(int index, const Chance& chance) {
    Body& body = bodies_[index];
    body.hidden = false;
    if (body.merging) {
        body.place = body.emitter;
        play(body, kAnims[index][kRise], false);
        fly_own(body, kAnims[index][kRisePath], State::Popup);
        return;
    }
    const bool turned = chance(0, 1) <= 0.5f;
    int spot = last_spot_;
    for (int tries = 0; tries < 8 && spot == last_spot_; ++tries)
        spot = std::min(static_cast<int>(chance(0, kRoofs)), kRoofs - 1);
    last_spot_ = (spot + (turned ? 1 : kRoofs - 1)) % kRoofs;
    body.place = spots_[roof_][spot];
    if (turned) body.place = multiply(standing({}, 90), body.place);
    play(body, kAnims[index][turned ? kPopupTurned : kPopup], false);
    fly_own(body, kAnims[index][kPopupPath], State::Popup);
}

void Revenant::pass(int from, const Chance& chance) {
    if (enough()) popup(from == kAlpha ? kBeta : kAlpha, chance);
}

void Revenant::capture(int index) {
    Body& body = bodies_[index];
    body.first = 0;
    if (body.goes) deed_.sends.push_back(body.goes);
    play(body, kAnims[index][kIdle], true);
    body.state = State::Escape;
}

void Revenant::storm_ends() {
    --roofs_;
    fallen_[target_] = true;
    Body& delta = bodies_[kDelta];
    delta.hidden = true;
    delta.state = State::StormAway;
    if (unmerged_sends_) deed_.sends.push_back(unmerged_sends_);
    for (int i = 0; i < kDelta; ++i) {
        Body& body = bodies_[i];
        body.hidden = false;
        body.merging = false;
        body.place = delta.place;
        play(body, kAnims[i][kIdle], true);
        fly(body, body.apart, State::Unmerge);
    }
}

void Revenant::events(int index, float from, float to, const Chance& chance) {
    const Body& body = bodies_[index];
    if (!body.model) return;
    const auto track = body.model->tracks.find(body.animation);
    if (track == body.model->tracks.end()) return;
    std::vector<std::string> names;
    events_between(track->second, from, to, names);
    for (const std::string& name : names) {
        if (name == "fire") deed_.fired.push_back(index);
        if ((name == "start1" && roofs_ < 3) || (name == "start2" && roofs_ == 3)) pass(index, chance);
    }
}

void Revenant::think(int index, const Chance& chance) {
    Body& body = bodies_[index];
    const float from = body.time;
    body.time += kTicks;
    switch (body.state) {
        case State::Waits:
        case State::Gone:
        case State::Merged:
        case State::StormAway:
            return;
        case State::Intro:
            if (walk(body)) capture(index);
            return;
        case State::Escape: {
            const Vec3 at = position(index);
            const Vec3 way = {body.out.x - at.x, body.out.y - at.y, body.out.z - at.z};
            const float away = std::sqrt(way.x * way.x + way.y * way.y + way.z * way.z);
            if (away < kArrived) {
                fly(body, body.leave, State::Leave);
                return;
            }
            const float share = std::min(kFlight, away) / away;
            body.place.m[12] += way.x * share, body.place.m[13] += way.y * share, body.place.m[14] += way.z * share;
            return;
        }
        case State::Leave:
            if (walk(body)) body.state = State::Gone, body.hidden = true;
            return;
        case State::Popup:
            events(index, from, body.time, chance);
            if (!walk(body)) return;
            if (body.merging) {
                play(body, kAnims[index][kMergeAnim], false);
                fly_own(body, kAnims[index][kMergePath], State::Merge);
                body.multiplier = merge_multiplier_;
                if (index == kAlpha) {
                    deed_.joined = true;
                    deed_.sounds.emplace_back("Merge Sound", kDelta);
                }
                return;
            }
            if (roofs_ > 2) pass(index, chance);
            body.state = State::Hidden, body.hidden = true;
            return;
        case State::Dive:
            if (walk(body)) popup(index, chance);
            return;
        case State::Descend:
            if (walk(body)) body.state = State::Hidden, body.hidden = true;
            return;
        case State::Hidden:
            if (enough() || bodies_[kAlpha].state != State::Hidden || bodies_[kBeta].state != State::Hidden) return;
            for (int i = 0; i < kDelta; ++i) {
                bodies_[i].merging = true;
                popup(i, chance);
            }
            return;
        case State::Merge: {
            if (!walk(body)) return;
            Body& delta = bodies_[kDelta];
            const Vec3 at = position(index);
            delta.place.m[12] = at.x, delta.place.m[13] = at.y, delta.place.m[14] = at.z;
            for (int i = 0; i < kDelta; ++i) bodies_[i].state = State::Merged, bodies_[i].hidden = true;
            // The storm is for the roof of the player; with three left, for another one.
            if (roofs_ == 3) {
                const int across = (last_roof_ + 2) % kRoofs;
                target_ = across != roof_ ? roof_ : (last_roof_ + 1) % kRoofs;
            } else {
                target_ = last_roof_ = roof_;
            }
            delta.hidden = false;
            delta.state = State::Aim;
            play(delta, "a_delta_idle", true);
            if (merged_sends_) deed_.sends.push_back(merged_sends_);
            return;
        }
        case State::Unmerge:
            if (!walk(body)) return;
            body.multiplier = 1;
            play(body, kAnims[index][kFall], false);
            fly_own(body, kAnims[index][kFallPath], index == kAlpha ? State::Dive : State::Descend);
            return;
        case State::Aim: {
            const Vec3 at = position(index);
            const float wanted = std::atan2(towers_[target_].y - at.y, towers_[target_].x - at.x) / kRadians;
            const float off = std::remainder(wanted - yaw(index), 360.0f);
            const float turned = yaw(index) + std::max(-kTurn, std::min(kTurn, off));
            body.place = standing(at, turned);
            if (std::fabs(off) <= kTurn) {
                play(body, "a_delta_storm_antic", false);
                body.state = State::Antic;
            }
            return;
        }
        case State::Antic:
            if (body.time < length_of(body.model, "a_delta_storm_antic")) return;
            storm_left_ = roofs_ < 2 ? final_time_ : storm_time_;
            delay_left_ = roofs_ < 2 ? final_delay_ : storm_delay_;
            storm_sent_ = false;
            play(body, "a_delta_storm_idle", true);
            body.state = State::Storm;
            return;
        case State::Storm:
            storm_left_ -= kTicks;
            delay_left_ -= kTicks;
            if (delay_left_ >= 0) return;
            if (!storm_sent_) deed_.sends.push_back(storm_sends_[target_]);
            storm_sent_ = true;
            if (storm_left_ < 0) storm_ends();
            return;
    }
}

void Revenant::step(const Chance& chance) {
    for (int i = 0; i < kBodies && !dead(); ++i) think(i, chance);
}

void Revenant::hit(int index, float amount) {
    Body& body = bodies_[index];
    if (dead() || body.hidden) return;
    // In the fly past its own health, and every hit counts twice.
    if (body.state == State::Intro) {
        if (body.first <= 0) return;
        body.first -= amount;
        if (body.first <= 0) return;
        body.first -= amount;
        if (body.first <= 0) capture(index);
        return;
    }
    health -= body.multiplier * amount;
    if (health > 0) return;
    health = 0;
    if (death_sends_) deed_.sends.push_back(death_sends_);
}

}  // namespace sz
