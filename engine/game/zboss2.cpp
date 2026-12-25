// zBoss2.dll: the hits at 0x10001d60, the numbers at 0x10001860, the end of an animation at 0x10002440, the attacks at
// 0x10004d40 and 0x10004010, the flight at 0x10004b10.
#include "game/zboss2.h"

#include <algorithm>
#include <cstdlib>
#include <stdexcept>

#include "game/messages.h"
#include "game/zplayer.h"

namespace sz {
namespace {

constexpr float kTicks = 4;                        // a step
constexpr float kReady = 20, kNever = 1e9f;        // ticks to the first bolt, and until the gun is raised
constexpr float kFlinchRest = 360, kDeath = 720;   // ticks
constexpr float kHitSoundRest = 120;               // assumed: the original waits until the last one is over
constexpr float kBurnWait = 99999;                 // until the beam has its own times
constexpr uint32_t kDeathSends = 42;               // the outro starts on it
constexpr const char* kDivePart = "a_boss2_path";  // whose track takes it down
constexpr const char* kDiveTrack = "a_boss2_fall to water_path";
constexpr const char* kAnims[] = {"a_boss2_hover",
                                  "a_boss2_flyup",
                                  "a_boss2_burst our of water",
                                  "a_boss2_fall to water",
                                  "a_boss2_death",
                                  "a_boss2_fire_plasma_ready",
                                  "a_boss2_fire_plasma_fire",
                                  "a_boss2_fire_rocket_ready",
                                  "a_boss2_fire_rocket_fire",
                                  "a_boss2_fire_plas&rock_ready",
                                  "a_boss2_fire_plas&rock_fire",
                                  "a_boss2_fire_super_ready",
                                  "a_boss2_fire_super_charge",
                                  "a_boss2_fire_super_fire",
                                  "a_boss2_takehit_light",
                                  "a_boss2_takehit_heavy"};

const Model* child(const Model& model, const char* name) {
    if (model.name == name) return &model;
    for (const Model& part : model.children)
        if (const Model* found = child(part, name)) return found;
    return nullptr;
}

}  // namespace

Sangonar::Sangonar(const Dat& dat, const Model* model, const ZPath& first, const ZPath& second, const ZPath& third)
    : model_(model), paths_{first, second, third} {
    const auto read = [&](const char* key) {
        const auto section = dat.find("zBoss2");
        if (section != dat.end()) {
            const auto value = section->second.find(key);
            if (value != section->second.end()) return static_cast<float>(std::atof(value->second.c_str()));
        }
        throw std::runtime_error(std::string("SlaveZero.dat misses [zBoss2] ") + key);
    };
    const auto number = [&](const char* key) { return static_cast<uint32_t>(read(key)); };
    const auto ticks = [&](const char* key) { return read(key) * 120; };
    health = at_phase_ = read("Health");
    height_ = read("Height Distance");
    height_end_ = read("Height End Distance");
    heavy_ = read("Heavy Hit");
    bar_on = number("Health Meter Start Trigger");
    bar_off = number("Health Meter End Trigger");
    meter_at = read("Health Meter Screen Percentage") / 100;
    starts_ = number("Phase One Start Trigger");
    again_ = number("Phase Two Trigger");
    third_ = number("Phase Three Start Trigger");
    third_path_ = number("Phase Three Trigger");
    const char* const kPhase[] = {"One", "Two", "Three"};
    for (int i = 0; i < 3; ++i) {
        const std::string phase = std::string("Phase ") + kPhase[i] + " ";
        phase_wait_[i] = ticks((phase + "Timer").c_str());
        phase_damage_[i] = i ? read((phase + "Damage").c_str()) : 0;
        shots_on_[i] = number((phase + "Shot Start Trigger").c_str());
        shots_off_[i] = number((phase + "Shot End Trigger").c_str());
    }
    for (int i = 0; i < 4; ++i) fire_number_[i] = number(("FM" + std::to_string(i + 1) + " Shot Trigger").c_str());
    shots_min_ = read("FM1 Num Shots Min");
    shots_max_ = read("FM1 Num Shots Max");
    delay_min_ = ticks("FM1 Shot Delay Min");
    delay_max_ = ticks("FM1 Shot Delay Max");
    bolt_damage = read("FM1 Shot Damage");
    bolt_splash = read("FM1 Splatter Damage");
    bolt_radius = read("FM1 Splatter Radius");
    bolt_speed = read("FM1 Start Speed");
    bolt_top = read("FM1 Max Speed");
    bolt_scatter[0] = read("FM1 Horizontal Inaccuracy");
    bolt_scatter[1] = read("FM1 Verticle Inaccuracy");  // so spelled in the file
    rocket_damage = read("FM2 Shot Damage");
    rocket_speed = read("FM2 MissileSpeed");
    rocket_yaw = read("FM2 MissileYawClipValue");
    rocket_pitch = read("FM2 MissilePitchClipValue");
    rocket_limit = ticks("FM2 MissileTurnTimeLimit");
    rocket_life = ticks("FM2 MissileLifespan");
    mega_wait_ = ticks("Megashot Timer");
    charge_ = ticks("Megashot Charge Time");
    burn_ = ticks("Megashot Fire Time");
    beam_damage = read("Megashot Damage");
    interrupt_most_ = read("Megashot Interrupt Damage");
    turn_most = read("Megashot Turn Rate Max");
    turn_gain = read("Megashot Acceleration");
    turn_brake = read("Megashot Decceleration");
    wait_ = phase_wait_[0];
    if (paths_[0]) position_ = paths_[0].at(0);
}

const char* Sangonar::animation() const {
    return kAnims[static_cast<int>(anim_)];
}

bool Sangonar::loops() const {
    return anim_ == Anim::Hover || anim_ == Anim::FlyUp || anim_ == Anim::PlasmaFire || anim_ == Anim::BothFire ||
           anim_ == Anim::SuperFire;
}

bool Sangonar::turns() const {
    return phase_ > 0 && !dead() && state_ != State::Path && state_ != State::Under;
}

float Sangonar::length() const {
    if (!model_) return 0;
    const auto track = model_->tracks.find(animation());
    return track == model_->tracks.end() ? 0 : track->second.length;
}

void Sangonar::go(Anim anim) {
    anim_ = anim;
    time_ = 0;
}

Sangonar::Deed Sangonar::take() {
    Deed out;
    std::swap(out, deed_);
    return out;
}

void Sangonar::follow(const ZPath& path, float ticks) {
    if (!path) return;
    const float to = std::clamp(walked_ + ticks, 0.0f, path.length() - 1);
    std::vector<std::string> events;
    if (to > walked_) path.events(walked_, to, events);
    for (const std::string& event : events)
        if (const uint32_t number = event_number(event)) deed_.sends.push_back(number);
    walked_ = to;
    position_ = path.at(walked_);
}

void Sangonar::dive() {
    go(Anim::Dive);
    state_ = State::Path;
    fire_ = kNone;
    struck_ = false;
    walked_ = 0;
    from_ = position_;
}

void Sangonar::to_path(int phase) {
    walked_ = 0;
    if (paths_[phase - 1]) position_ = paths_[phase - 1].at(0);
    state_ = State::Hover;
    at_phase_ = health;
    out_ = false;
    go(Anim::Hover);
}

void Sangonar::receive(uint32_t number) {
    if (dead()) return;
    if (number == starts_ && phase_ <= 1) {
        phase_ = 1;
        state_ = State::Hover;
        out_ = true;
        fire_ = asked_ = kNone;
        mega_ = mega_wait_;
        deed_.sends.push_back(shots_on_[0]);
        go(Anim::Hover);
        return;
    }
    if (phase_ == 0) return;
    for (int i = 0; i < 4; ++i)
        if (number == fire_number_[i]) asked_ = i + 1;
    if (number == again_ && phase_ == 2 && state_ == State::Under) to_path(2);
    if (number == third_ && phase_ == 2) {
        if (state_ == State::Under)
            wait_ = phase_wait_[2];
        else if (state_ != State::Path)
            dive();
        deed_.sends.push_back(shots_off_[1]);
        phase_ = 3;
    }
    if (number == third_path_ && phase_ == 3 && state_ == State::Under) to_path(3);
}

void Sangonar::set_fire(int fire, const Chance& chance) {
    const auto shots = [&] { return static_cast<int>(chance(shots_min_, shots_max_ + 1)); };
    fire_ = fire;
    delay_ = kNever;
    switch (fire) {
        case kRockets:
            deed_.sounds.push_back("Fm2OpenSound");
            go(Anim::RocketReady);
            break;
        case kBoth:
            deed_.sounds.push_back("Fm2OpenSound");
            go(Anim::BothReady);
            shots_ = shots();
            rockets_at_ = 1 + static_cast<int>(chance(0, static_cast<float>(shots_)));  // assumed
            break;
        case kSuper:
            go(Anim::SuperReady);
            interrupt_ = 0;
            wait_ = kBurnWait;
            state_ = State::Super;
            break;
        default:  // 4: rockets at a chunk of pipe no level has, so plasma
            fire_ = kPlasma;
            go(Anim::PlasmaReady);
            shots_ = shots();
    }
}

void Sangonar::stop_fire() {
    fire_ = asked_ = kNone;
}

void Sangonar::plasma(const Chance& chance) {
    if (delay_ > 0) return;
    if (fire_ == kBoth && shots_ == rockets_at_) deed_.salvo = true, deed_.sounds.push_back("FM2FireSound");
    deed_.bolt = true;
    deed_.sounds.push_back("FM1FireSound");
    if (--shots_ <= 0) {
        stop_fire();
        go(Anim::Hover);
    } else {
        delay_ = chance(delay_min_, delay_max_);
    }
}

// Phases two and three: it comes out of the acid, and from then on fires what is asked for.
void Sangonar::attack(int start, const Chance& chance) {
    if (state_ == State::Path || state_ == State::Under) return;
    if (!out_) {
        deed_.sends.push_back(shots_on_[start]);
        out_ = true;
        stop_fire();
        mega_ = mega_wait_;
        go(Anim::Burst);
        state_ = State::Hover;
        deed_.splash = true;
        deed_.sounds.push_back("BOOWSound");
        return;
    }
    if (mega_ <= 0 && asked_ == kNone && !struck_) asked_ = kSuper;
    if (asked_ == kNone || struck_) return;
    if (fire_ == kNone) set_fire(asked_, chance);
    if (fire_ == kPlasma || fire_ == kBoth) plasma(chance);
}

// Up or down its path with the player, until it is level with them.
bool Sangonar::climb_with(const Vec3& player, float margin) {
    const float higher = player.z - position_.z;
    if (std::abs(higher) <= margin) return false;
    follow(paths_[phase_ - 1], higher > 0 ? kTicks : -kTicks);
    if (fire_ == kNone && !struck_ && anim_ != Anim::Hover && anim_ != Anim::FlyUp && anim_ != Anim::Burst)
        go(Anim::Hover);
    return true;
}

void Sangonar::ended() {
    if (anim_ == Anim::Death || anim_ == Anim::Dive) return;  // the dive ends with its path
    if (anim_ == Anim::Burst) return go(Anim::FlyUp);
    if (struck_) {
        struck_ = false;
        hurt_wait_ = kFlinchRest;
        return go(Anim::Hover);
    }
    switch (anim_) {
        case Anim::PlasmaReady:
            delay_ = kReady;
            return go(Anim::PlasmaFire);
        case Anim::BothReady:
            delay_ = kReady;
            return go(Anim::BothFire);
        case Anim::RocketReady:
            deed_.salvo = true;
            deed_.sounds.push_back("FM2FireSound");
            return go(Anim::RocketFire);
        case Anim::SuperReady:
            wait_ = charge_;
            return go(Anim::SuperCharge);
        case Anim::SuperCharge:
            wait_ = burn_;
            return go(Anim::SuperFire);
        case Anim::RocketFire:
            deed_.sounds.push_back("Fm2OpenSound");
            stop_fire();
            return go(Anim::Hover);
        default:
            return go(Anim::Hover);
    }
}

void Sangonar::step(const Vec3& player, float surface, const Chance& chance) {
    if (phase_ == 0) return;
    time_ += kTicks;
    if (dead()) {
        death_ -= kTicks;
        return;
    }
    wait_ -= kTicks;
    mega_ -= kTicks;
    delay_ -= kTicks;
    hurt_wait_ -= kTicks;
    hurt_sound_ -= kTicks;
    if (!loops() && time_ >= length()) ended();
    if (state_ == State::Super && anim_ == Anim::SuperFire && wait_ <= 0) {
        stop_fire();
        mega_ = mega_wait_;
        state_ = State::Hover;
        go(Anim::Hover);
    }
    if (state_ == State::Under) {
        if (phase_ > 1 && wait_ <= 0) to_path(phase_);
        return;
    }
    if (phase_ == 1) {
        if (state_ == State::Path) {
            follow(paths_[0], kTicks);
            if (paths_[0] && walked_ < paths_[0].length() - 1) return;
            wait_ = phase_wait_[1];
            state_ = State::Under;
            phase_ = 2;
            out_ = false;
        } else if (state_ == State::Super) {
            return;
        } else if (mega_ > 0 || asked_ != kNone || struck_) {
            if (wait_ > 0 || asked_ != kNone || struck_) {
                if (asked_ == kNone || struck_) return;
                if (fire_ == kNone) set_fire(asked_, chance);
                if (fire_ == kPlasma) plasma(chance);
            } else {
                deed_.sends.push_back(shots_off_[0]);
                go(Anim::FlyUp);
                state_ = State::Path;
                walked_ = 0;
            }
        } else {
            set_fire(kSuper, chance);
        }
        return;
    }
    if (state_ == State::Path) {
        const Model* part = model_ ? child(*model_, kDivePart) : nullptr;
        const auto track = part ? part->tracks.find(kDiveTrack) : std::map<std::string, Track>::const_iterator{};
        walked_ += kTicks;
        if (part && track != part->tracks.end()) {
            const Vec3 offset = part_pose(*part, kDiveTrack, walked_, false).offset;
            position_ = {from_.x + offset.x, from_.y + offset.y, from_.z + offset.z};  // ponytail: not turned with it
            if (out_ && position_.z <= surface) {
                out_ = false;
                deed_.splash = true;
                deed_.sounds.push_back("BIW");
            }
            if (walked_ < track->second.length) return;
        }
        state_ = State::Under;
        wait_ = phase_wait_[phase_ - 1];
        out_ = false;
        return;
    }
    if (state_ == State::Hover && climb_with(player, height_))
        state_ = State::Climb;
    else if (state_ == State::Climb && !climb_with(player, height_end_))
        state_ = State::Hover;
    attack(phase_ - 1, chance);
}

void Sangonar::hit(float amount, const Chance& chance) {
    if (!shown() || dead()) return;
    health -= amount;
    if (health <= 0) {
        health = 0;
        deed_.sounds.push_back("DeathSound");
        deed_.sends.push_back(kDeathSends);
        go(Anim::Death);
        death_ = kDeath;
        phase_ = 4;
        fire_ = kNone;
        return;
    }
    if (hurt_sound_ <= 0) {
        const char* const kHits[] = {"Hit1Sound", "Hit2Sound", "Hit3Sound"};
        deed_.sounds.push_back(kHits[std::min(static_cast<int>(chance(0, 3)), 2)]);
        hurt_sound_ = kHitSoundRest;
    }
    if (state_ == State::Path || state_ == State::Under) return;
    mega_ = mega_wait_;
    if (phase_ > 1 && health < at_phase_ - phase_damage_[phase_ - 1] && state_ != State::Super) {
        deed_.sends.push_back(shots_off_[phase_ - 1]);
        dive();
    } else if (fire_ == kNone) {
        if (struck_ || hurt_wait_ > 0) return;
        struck_ = true;
        go(amount >= heavy_ ? Anim::HitHeavy : Anim::HitLight);
    } else if (fire_ == kSuper && anim_ != Anim::SuperFire) {
        interrupt_ += amount;
        if (interrupt_ < interrupt_most_) return;
        struck_ = true;
        go(Anim::HitHeavy);
        fire_ = kNone;
        state_ = State::Hover;
    }
}

}  // namespace sz
