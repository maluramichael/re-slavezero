#include "game/zshiva.h"

#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <vector>

namespace sz {
namespace {

constexpr float kTicksPerStep = 4, kTicksPerSecond = 120;

float real(const Instance& instance, size_t index) {
    const uint32_t bits = word(instance, index);
    float value = 0;
    std::memcpy(&value, &bits, 4);
    return value;
}

}  // namespace

// zShiva.dll (0x100012b0): word 0 the sort, 1 to 4 and 8, 9 the distances of bolt, beam and rockets, 5 to 7 how the
// beam follows, 13 from how far on it chases and 14 up to where, 15 the number that wakes it, 16 the one it sends at
// its death, 27 what it gives up, 28 and 29 the numbers of its bar (with a bar it is the mini boss).
ZShiva::ZShiva(const Instance& instance, const Dat& dat, const Model* model) : model_(model) {
    section = word(instance, 0) == 0 ? "zShiva (Military)" : "zShiva (Sovkhan)";
    const auto read = [&](const char* key) {
        const auto found = dat.find(section);
        if (found != dat.end()) {
            const auto value = found->second.find(key);
            if (value != found->second.end()) return static_cast<float>(std::atof(value->second.c_str()));
        }
        throw std::runtime_error("SlaveZero.dat misses [" + section + "] " + key);
    };
    near_[kBolt] = real(instance, 1), far_[kBolt] = real(instance, 2);
    near_[kBeam] = real(instance, 3), far_[kBeam] = real(instance, 4);
    most = real(instance, 5), gain = real(instance, 6), brake = real(instance, 7);
    near_[kRockets] = real(instance, 8), far_[kRockets] = real(instance, 9);
    chase_ = real(instance, 13), approach_ = real(instance, 14);
    wakes = word(instance, 15);
    dies = word(instance, 16);
    item = word(instance, 27);
    bar_on = word(instance, 28);
    bar_off = word(instance, 29);
    health = read(bar_on ? "Mini Boss Health" : "Health");
    punch_damage = read("Punch Damage");
    punch_range = read("Hand Attack Range");
    punch_force = read("Punch Force");
    beam_damage = read("P400 Damage");
    beam_min_ = read("P400 Duration Min");
    beam_max_ = read("P400 Duration Max");
    bolt_damage = read("P200 Damage");
    bolt_splash = read("P200 Splatter Damage");
    bolt_radius = read("P200 Splatter Radius");
    bolt_start = read("P200 Start Speed");
    bolt_max = read("P200 Max Speed");
    rocket_damage = read("Rocket Damage");
    rocket_splash = read("Rocket Splatter Damage");
    rocket_radius = read("Rocket Splatter Radius");
    rocket_speed = read("Rocket Speed");
    rocket_life = read("Rocket Lifespan");
    rocket_limit = read("Rocket Turn Time Limit");
    delay_min_ = read("Shot Delay Min");
    delay_max_ = read("Shot Delay Max");
    death_radius = read("Death Radius");
    death_damage = read("Death Radius Damage");
    explode_below = read("Explode Hierarchy");
    big_ = read("Big Hit Damage");
}

const char* ZShiva::animation() const {
    static const char* const kNames[] = {"a_shiva_idle",
                                         "a_shiva_walk",
                                         "a_shiva_handattack",
                                         "a_shiva_fire_missle_antic",
                                         "a_shiva_fire_missle_fire",
                                         "a_shiva_fire_plasma200_antic",
                                         "a_shiva_fire_plasma200_fire",
                                         "a_shiva_fire_plasma400_antic",
                                         "a_shiva_fire_plasma400_fire",
                                         "a_shiva_stumbleback"};
    return kNames[static_cast<int>(state_)];
}

float ZShiva::length() const {
    if (!model_) return 0;
    const auto track = model_->tracks.find(animation());
    return track == model_->tracks.end() ? 0 : track->second.length;
}

bool ZShiva::passed(const char* event) const {
    if (!model_) return false;
    const auto track = model_->tracks.find(animation());
    if (track == model_->tracks.end()) return false;
    std::vector<std::string> events;
    events_between(track->second, time_ - kTicksPerStep, time_, events);
    for (const std::string& name : events)
        if (name == event) return true;
    return false;
}

void ZShiva::go(State state) {
    state_ = state;
    time_ = 0;
    thrown_ = false;
}

void ZShiva::hit(float amount) {
    if (amount >= big_ && state_ != State::Stumble) go(State::Stumble);
}

ZShiva::Deed ZShiva::step(const Sight& sight, float dice) {
    Deed deed;
    time_ += kTicksPerStep;
    wait_ -= kTicksPerStep;
    const bool over = time_ >= length();
    const bool close = sight.distance < punch_range;
    const auto rest = [&] {
        wait_ = (delay_min_ + (delay_max_ - delay_min_) * dice) * kTicksPerSecond;
        go(State::Stand);
    };
    // The one blow or shot of an animation, on its event; without the animation as it ends.
    const auto once = [&](const char* event) {
        if (thrown_ || !(passed(event) || over)) return false;
        thrown_ = true;
        return true;
    };
    switch (state_) {
        case State::Stand:
        case State::Walk: {
            deed.turn = true;
            deed.walk = state_ == State::Walk;
            if (sight.ahead && sight.sees && close) {
                go(State::Punch);
                break;
            }
            if (sight.ahead && sight.sees && wait_ <= 0) {
                int attack = kAttacks;
                for (int i = 0; i < kAttacks && attack == kAttacks; ++i) {
                    const int which = (next_ + i) % kAttacks;
                    if (sight.distance >= near_[which] && sight.distance <= far_[which]) attack = which;
                }
                if (attack != kAttacks) {
                    next_ = (attack + 1) % kAttacks;
                    deed.charge = attack == kBeam;
                    go(attack == kRockets ? State::RocketAntic : attack == kBeam ? State::BeamAntic : State::BoltAntic);
                    break;
                }
            }
            if (state_ == State::Stand && (!sight.sees || sight.distance > chase_))
                go(State::Walk);
            else if (state_ == State::Walk && sight.sees && sight.distance <= approach_)
                go(State::Stand);
            break;
        }
        case State::Punch:
            deed.punch = close && once("punch");
            if (over) rest();
            break;
        case State::RocketAntic:
            deed.turn = true;
            if (over) go(State::Rockets);
            break;
        case State::Rockets:
            deed.rockets = once("rocket_fire");
            if (over) rest();
            break;
        case State::BoltAntic:
            deed.turn = true;
            if (over) go(State::Bolt);
            break;
        case State::Bolt:
            deed.plasma200 = once("plasma200_fire");
            if (over) rest();
            break;
        case State::BeamAntic:
            deed.turn = true;
            if (!over) break;
            burns_ = (beam_min_ + (beam_max_ - beam_min_) * dice) * kTicksPerSecond;
            go(State::Beam);
            break;
        case State::Beam:
            deed.turn = deed.beam = true;
            if (time_ >= burns_) rest();
            break;
        case State::Stumble:
            if (over) rest();
            break;
    }
    return deed;
}

}  // namespace sz
