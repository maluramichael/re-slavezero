#include "game/savegame.h"

#include <windows.h>

#include <cctype>
#include <cmath>
#include <fstream>
#include <iomanip>

namespace sz {
namespace {

constexpr const char* kMagic = "slavezero-save";
constexpr int kVersion = 1;
constexpr size_t kMostSteps = 30 * 60 * 60 * 10;  // ten hours in one section

// The order is the file's: only ever add at the end.
constexpr bool Keys::* kKeys[] = {&Keys::forward,   &Keys::back,          &Keys::left,    &Keys::right,
                                  &Keys::turn_left, &Keys::turn_right,    &Keys::look_up, &Keys::look_down,
                                  &Keys::center,    &Keys::jump,          &Keys::fire,    &Keys::rockets,
                                  &Keys::stomp,     &Keys::switch_weapon, &Keys::view};

}  // namespace

void Save::step(World& world, Player& player, Battle& battle, const Keys& held) {
    unsigned bits = 0;
    for (size_t i = 0; i < std::size(kKeys); ++i) bits |= static_cast<unsigned>(held.*kKeys[i]) << i;
    steps_.push_back({bits, player.yaw(), player.pitch()});
    player.step(world, battle.takes_keys() ? held : Keys{});
    battle.step(world, player, held);
    end_ = player.position();
    end_health_ = battle.arms().health;
}

bool Save::replay(World& world, Player& player, Battle& battle) const {
    for (const Step& step : steps_) {
        Keys held;
        for (size_t i = 0; i < std::size(kKeys); ++i) held.*kKeys[i] = (step.keys >> i & 1) != 0;
        player.face(step.yaw, step.pitch);
        player.step(world, battle.takes_keys() ? held : Keys{});
        battle.step(world, player, held);
    }
    if (steps_.empty()) return true;
    const Vec3& at = player.position();
    return std::fabs(at.x - end_.x) < 0.1f && std::fabs(at.y - end_.y) < 0.1f && std::fabs(at.z - end_.z) < 0.1f &&
           std::fabs(battle.arms().health - end_health_) < 0.1f;
}

bool Save::write(const std::string& path) const {
    const std::string fresh = path + ".new";
    {
        std::ofstream out(fresh, std::ios::binary | std::ios::trunc);
        out << std::setprecision(9);  // a float comes back to the bit
        out << kMagic << ' ' << kVersion << '\n' << level_ << ' ' << first_person_ << '\n';
        out << carried_.health;
        for (int i = 0; i < kAmmoKinds; ++i) out << ' ' << carried_.ammo[i] << ' ' << carried_.ammo_max[i];
        out << ' ' << carried_.iron_roar << ' ' << carried_.stone_dog << ' ' << carried_.plasma << ' '
            << carried_.energy_in_hand << '\n';
        out << end_.x << ' ' << end_.y << ' ' << end_.z << ' ' << end_health_ << '\n' << steps_.size() << '\n';
        for (const Step& step : steps_) out << step.keys << ' ' << step.yaw << ' ' << step.pitch << '\n';
        out.flush();
        if (!out) return false;
    }
    return MoveFileExA(fresh.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
}

bool Save::read(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::string magic;
    int version = 0;
    Save save;
    size_t count = 0;
    in >> magic >> version;
    if (!in || magic != kMagic || version != kVersion) return false;
    in >> save.level_ >> save.first_person_ >> save.carried_.health;
    for (int i = 0; i < kAmmoKinds; ++i) in >> save.carried_.ammo[i] >> save.carried_.ammo_max[i];
    in >> save.carried_.iron_roar >> save.carried_.stone_dog >> save.carried_.plasma >> save.carried_.energy_in_hand;
    in >> save.end_.x >> save.end_.y >> save.end_.z >> save.end_health_ >> count;
    if (!in || count > kMostSteps) return false;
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

}  // namespace sz
