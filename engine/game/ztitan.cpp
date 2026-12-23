#include "game/ztitan.h"

#include <cstdlib>
#include <cstring>
#include <stdexcept>

namespace sz {
namespace {

constexpr float kTicksPerStep = 4, kTicksPerSecond = 120;
constexpr float kFlinchWait = 240;  // ticks between two flinches, of the script

float real(const Instance& instance, size_t index) {
    const uint32_t bits = word(instance, index);
    float value = 0;
    std::memcpy(&value, &bits, 4);
    return value;
}

}  // namespace

ZTitan::ZTitan(const Instance& instance, const Dat& dat, const Model* model) : model_(model) {
    // The first word picks the sort.
    const std::string sort = word(instance, 0) == 0 ? "zTitan (Police)" : "zTitan (Military)";
    const auto of = [&](const std::string& section, const char* key) {
        const auto found = dat.find(section);
        if (found != dat.end()) {
            const auto value = found->second.find(key);
            if (value != found->second.end()) return static_cast<float>(std::atof(value->second.c_str()));
        }
        throw std::runtime_error("SlaveZero.dat misses [" + section + "] " + key);
    };
    const auto read = [&](const char* key) { return of(sort, key); };
    range_ = real(instance, 1);
    chase_ = real(instance, 7);
    keep_ = real(instance, 8);
    aim_off = real(instance, 4);
    aim_high = real(instance, 5);
    wakes = word(instance, 9);
    dies = word(instance, 10);
    bar_on = word(instance, 22);
    bar_off = word(instance, 23);
    // With a health bar it is the mini boss.
    health = read(bar_on ? "Mini Boss Health" : "Health");
    rail_damage = read("Rail Damage");
    sabre_damage = read("Punch Damage");
    sabre_range = read("Hand Attack Range");
    streak_damage = read("Cluster Damage");
    streak_splash = read("Cluster Explostion Damage");  // so spelled in the file
    streak_radius = read("Cluster Explostion Radius");
    streak_height = of("zTitanCluster", "Height");
    streak_delay_ = read("Cluster Shot Delay");
    delay_min_ = read("Rail Shot Delay Min");
    delay_max_ = read("Rail Shot Delay Max");
    // zTitan.dll (0x10005ed0) takes the acceleration for a second and the speed for a frame.
    fall_height = read("Fall Height");
    fall_faster = read("Fall Acceleration") * kTicksPerStep / kTicksPerSecond;
    fall_most = read("Max Fall Speed");
    death_radius = read("Death Radius");
    death_damage = read("Death Radius Damage");
}

const char* ZTitan::animation() const {
    static const char* const kNames[] = {
        "a_titan_idle",       "a_titan_walkforward", "a_titan_fireweap_antic", "a_titan_fireweap_recoil",
        "a_titan_saberslice", "a_titan_takehit",     "a_titan_shellup",        "a_titan_shellup_fire_cluster",
        "a_titan_fall",       "a_titan_land"};
    return kNames[static_cast<int>(state_)];
}

std::vector<std::string> ZTitan::unseen(const std::string& animation, float time) {
    const bool blade = animation == "a_titan_saberslice";
    std::vector<std::string> out;
    // The recoil shows the two glows too, but without opacity keys they stay as faded as the antic left them.
    if (!blade && animation != "a_titan_fireweap_antic") out = {"suck", "swell"};
    // From the note "effect_start" of a_titan_sweepfx, which runs beside the slice.
    if (!blade || time < 190) out.emplace_back("sweep");
    if (animation != "a_titan_shellup_fire_cluster") out.emplace_back("a_titan_cluster_fire");
    return out;
}

float ZTitan::length() const {
    if (!model_) return 0;
    const auto track = model_->tracks.find(animation());
    return track == model_->tracks.end() ? 0 : track->second.length;
}

bool ZTitan::passed(const char* event) const {
    if (!model_) return false;
    const auto track = model_->tracks.find(animation());
    if (track == model_->tracks.end()) return false;
    std::vector<std::string> events;
    events_between(track->second, time_ - kTicksPerStep, time_, events);
    for (const std::string& name : events)
        if (name == event) return true;
    return false;
}

void ZTitan::go(State state) {
    state_ = state;
    time_ = 0;
}

bool ZTitan::shelled() const {
    // The shell has to close first.
    return state_ == State::Streaks || (state_ == State::Shell && time_ >= length());
}

void ZTitan::fall() {
    if (!falls()) go(State::Fall);
}

void ZTitan::land() {
    go(State::Land);
}

void ZTitan::hit(bool sees) {
    if (state_ == State::Fall || state_ == State::Land) return;  // assumed
    if (state_ == State::Aim || state_ == State::Sabre || state_ == State::Shell || state_ == State::Streaks) return;
    if (state_ != State::Flinch && flinch_wait_ <= 0) {
        flinch_wait_ = kFlinchWait;
        go(State::Flinch);
    } else if (rail_wait_ > 0 && sees) {  // hurt and not ready to answer: the shell
        streak_wait_ = streak_delay_ * kTicksPerSecond;
        go(State::Shell);
    }
}

ZTitan::Deed ZTitan::step(const Sight& sight, float dice) {
    Deed deed;
    time_ += kTicksPerStep;
    rail_wait_ -= kTicksPerStep;
    streak_wait_ -= kTicksPerStep;
    flinch_wait_ -= kTicksPerStep;
    const bool close = sight.distance < sabre_range;
    const bool shoot = rail_wait_ <= 0 && sight.sees && sight.ahead && sight.distance <= range_;
    const bool over = time_ >= length();
    switch (state_) {
        case State::Stand:
        case State::Walk:
            deed.turn = true;
            deed.walk = state_ == State::Walk;
            if (close)
                go(State::Sabre);
            else if (shoot)
                go(State::Aim);
            else if (state_ == State::Stand && sight.sees && sight.distance >= chase_)
                go(State::Walk);
            else if (state_ == State::Walk && (!sight.sees || sight.distance <= keep_))
                go(State::Stand);
            break;
        case State::Aim:
            // The gun follows the player up to its "stop_tracking": who moves then is not hit.
            if (passed("stop_tracking")) deed.lock = true;
            deed.turn = !deed.lock;
            if (over) {
                deed.rail = true;
                rail_wait_ = (delay_min_ + (delay_max_ - delay_min_) * dice) * kTicksPerSecond;
                go(State::Recoil);
            }
            break;
        case State::Sabre:
            deed.sabre = close && passed("hand_attack_hit");
            if (over) go(State::Stand);
            break;
        case State::Recoil:
            if (over) go(State::Stand);
            break;
        case State::Fall:
            break;
        case State::Land:
            if (!over) break;
            rail_wait_ = (delay_min_ + (delay_max_ - delay_min_) * dice) * kTicksPerSecond;
            go(State::Stand);
            break;
        case State::Flinch:
            if (!over) break;
            if (rail_wait_ <= 0 || !sight.sees) {
                go(State::Stand);
            } else {
                streak_wait_ = streak_delay_ * kTicksPerSecond;
                go(State::Shell);
            }
            break;
        case State::Shell:
            deed.turn = true;
            if (!over) break;
            if (rail_wait_ <= 0 || close) {
                go(State::Stand);
            } else if (streak_wait_ <= 0) {
                deed.streaks = true;
                streak_wait_ = streak_delay_ * kTicksPerSecond;
                go(State::Streaks);
            }
            break;
        case State::Streaks:
            deed.turn = true;
            if (over) {
                go(State::Shell);
                time_ = length();  // still closed
            }
            break;
    }
    return deed;
}

}  // namespace sz
