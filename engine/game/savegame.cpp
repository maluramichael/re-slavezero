#include "game/savegame.h"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iomanip>

#include "platform/system.h"

namespace sz {
namespace {

constexpr const char* kMagic = "slavezero-save";
constexpr int kVersion = 2;                       // 1 had no difficulty, every game was Medium
constexpr size_t kMostSteps = 30 * 60 * 60 * 10;  // ten hours in one section
constexpr int kMostSlots = 99;
// Far above what a mech can carry; more would overflow on the next pickup or in the display.
constexpr int kMostCarried = 1000000;

std::string slot_path(const std::string& folder, int number) {
    char name[32];
    std::snprintf(name, sizeof(name), "savegame%02d.sav", number);
    return folder + name;
}

// The order is the file's: only ever add at the end.
constexpr bool Keys::* kKeys[] = {&Keys::forward,   &Keys::back,          &Keys::left,    &Keys::right,
                                  &Keys::turn_left, &Keys::turn_right,    &Keys::look_up, &Keys::look_down,
                                  &Keys::center,    &Keys::jump,          &Keys::fire,    &Keys::rockets,
                                  &Keys::stomp,     &Keys::switch_weapon, &Keys::view};
// Not a key: the game was loaded before this step (Save::rehear).
constexpr unsigned kReheard = 1u << 31;

}  // namespace

void Save::step(World& world, Player& player, Battle& battle, const Keys& held) {
    unsigned bits = 0;
    for (size_t i = 0; i < std::size(kKeys); ++i) bits |= static_cast<unsigned>(held.*kKeys[i]) << i;
    if (reheard_) bits |= kReheard;
    reheard_ = false;
    steps_.push_back({bits, player.yaw(), player.pitch()});
    player.step(world, battle.takes_keys() ? held : Keys{});
    battle.step(world, player, held);
    end_ = player.position();
    end_health_ = battle.arms().health;
}

bool Save::replay(World& world, Player& player, Battle& battle, const std::function<bool(size_t)>& after) const {
    size_t done = 0;
    for (const Step& step : steps_) {
        Keys held;
        for (size_t i = 0; i < std::size(kKeys); ++i) held.*kKeys[i] = (step.keys >> i & 1) != 0;
        if (step.keys & kReheard) battle.rehear();
        player.face(step.yaw, step.pitch);
        player.step(world, battle.takes_keys() ? held : Keys{});
        battle.step(world, player, held);
        if (after && !after(++done)) return false;
    }
    if (steps_.empty()) return true;
    const Vec3& at = player.position();
    return std::fabs(at.x - end_.x) < 0.1f && std::fabs(at.y - end_.y) < 0.1f && std::fabs(at.z - end_.z) < 0.1f &&
           std::fabs(battle.arms().health - end_health_) < 0.1f;
}

bool Save::write(const std::string& path) const {
    const std::string fresh = path + ".new";
    {
        std::ofstream out(stream_name(fresh), std::ios::binary | std::ios::trunc);
        out << std::setprecision(9);  // a float comes back to the bit
        out << kMagic << ' ' << kVersion << '\n'
            << level_ << ' ' << first_person_ << ' ' << static_cast<int>(difficulty_) << '\n';
        out << carried_.health;
        for (int i = 0; i < kAmmoKinds; ++i) out << ' ' << carried_.ammo[i] << ' ' << carried_.ammo_max[i];
        // The slug gun: 0 the Avenger, 1 the Iron Roar, 2 the Cyclone, 3 the siege cannon. The launcher: 0 the
        // Shrieker, 1 the Stone Dog, 2 the Valhalla, 3 the Zulu. The energy gun: 0 none, 1 the Plasma 200, 2 the PS(7),
        // 3 the Hellspike, 4 the PS-400, 5 the Dark Matter rifle.
        out << ' '
            << (carried_.siege       ? 3
                : carried_.cyclone   ? 2
                : carried_.iron_roar ? 1
                                     : 0)
            << ' '
            << (carried_.zulu        ? 3
                : carried_.valhalla  ? 2
                : carried_.stone_dog ? 1
                                     : 0)
            << ' '
            << (carried_.dmat   ? 5
                : carried_.beam ? 4
                : carried_.rail ? 3
                                : carried_.plasma + carried_.burst)
            << ' ' << carried_.energy_in_hand << '\n';
        out << end_.x << ' ' << end_.y << ' ' << end_.z << ' ' << end_health_ << '\n' << steps_.size() << '\n';
        for (const Step& step : steps_) out << step.keys << ' ' << step.yaw << ' ' << step.pitch << '\n';
        out.flush();
        if (!out) return false;
    }
    return replace_file(fresh, path);
}

bool Save::read(const std::string& path) {
    std::ifstream in(stream_name(path), std::ios::binary);
    std::string magic;
    int version = 0;
    Save save;
    size_t count = 0;
    in >> magic >> version;
    if (!in || magic != kMagic || version < 1 || version > kVersion) return false;
    in >> save.level_ >> save.first_person_;
    if (version >= 2) {
        int difficulty = 0;
        in >> difficulty;
        if (difficulty < 0 || difficulty >= static_cast<int>(std::size(kDifficultyNames))) return false;
        save.difficulty_ = static_cast<Difficulty>(difficulty);
    }
    in >> save.carried_.health;
    for (int i = 0; i < kAmmoKinds; ++i) in >> save.carried_.ammo[i] >> save.carried_.ammo_max[i];
    int slug_gun = 0, launcher = 0, energy_gun = 0;
    in >> slug_gun >> launcher >> energy_gun >> save.carried_.energy_in_hand;
    save.carried_.iron_roar = slug_gun == 1;
    save.carried_.cyclone = slug_gun == 2;
    save.carried_.stone_dog = launcher == 1;
    save.carried_.valhalla = launcher == 2;
    save.carried_.siege = slug_gun == 3;
    save.carried_.zulu = launcher == 3;
    save.carried_.plasma = energy_gun > 0;
    save.carried_.burst = energy_gun == 2;
    save.carried_.rail = energy_gun == 3;
    save.carried_.beam = energy_gun == 4;
    save.carried_.dmat = energy_gun == 5;
    in >> save.end_.x >> save.end_.y >> save.end_.z >> save.end_health_ >> count;
    if (!in || count > kMostSteps) return false;
    const auto carried = [](int value) { return value >= 0 && value <= kMostCarried; };
    if (!(save.carried_.health >= 0 && save.carried_.health <= kMostCarried)) return false;
    for (int i = 0; i < kAmmoKinds; ++i)
        if (!carried(save.carried_.ammo[i]) || !carried(save.carried_.ammo_max[i])) return false;
    // The name of the section becomes part of a file name.
    for (const char c : save.level_)
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_') return false;
    for (size_t i = 0; i < count; ++i) {
        Step step = {};
        if (!(in >> step.keys >> step.yaw >> step.pitch)) return false;
        save.steps_.push_back(step);
    }
    *this = std::move(save);
    return true;
}

std::vector<std::string> saved_slots(const std::string& folder) {
    std::vector<std::string> out;
    for (int i = 1; i <= kMostSlots; ++i)
        if (file_exists(slot_path(folder, i))) out.push_back(slot_path(folder, i));
    return out;
}

std::string free_slot(const std::string& folder) {
    for (int i = 1; i <= kMostSlots; ++i)
        if (!file_exists(slot_path(folder, i))) return slot_path(folder, i);
    return {};
}

std::string save_title(const std::string& path, const std::map<std::string, std::string>& levels) {
    // ponytail: reads the whole game for its first line, fine for a handful of files.
    Save save;
    std::tm at = {};
    if (!save.read(path) || !modified_at(path, at)) return {};
    std::string name = save.level();
    for (const auto& level : levels)
        if (lower(level.first) == lower(name)) name = level.second;
    char when[32];
    std::snprintf(when, sizeof(when), " %d/%d/%d %d:%02d.%02d%s", at.tm_mon + 1, at.tm_mday, at.tm_year % 100,
                  (at.tm_hour + 11) % 12 + 1, at.tm_min, at.tm_sec, at.tm_hour < 12 ? "AM" : "PM");
    return name + when;
}

}  // namespace sz
