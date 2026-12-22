// What re-slavezero-launcher shows and does, without a window. One row per control: every setting of slavezero.ini,
// every action of the keys and every start switch of slavezero.exe (tests/test_launcher.cpp holds this).
#pragma once
#include <string>
#include <vector>

#include "game/settings.h"

namespace sz::launcher {

enum class Tab { Game, Video, Controls, Developer };
constexpr const char* kTabs[] = {"Game", "Video", "Controls", "Developer"};

// Setting: a key of slavezero.ini. Binding: an action of the keys, NAME_1..3 there. Switch: of the command line, for
// one start.
enum class Store { Setting, Binding, Switch };
enum class Kind { Check, Text, Choice, Folder };

struct Row {
    Store store;
    Tab tab;
    Kind kind;
    const char* id;     // the key, the action or the switch
    const char* label;  // in the window
    // Check: what a tick writes, nullptr: 1. Choice: "value=shown|...", nullptr: the resolutions of the game.
    const char* extra;
};
const std::vector<Row>& rows();

// Values by the id of their row. A check is ticked with anything but "" and "0"; a binding is the names of its keys
// with spaces between.
using Values = IniValues;

// The choices of a Choice row as (value, shown).
std::vector<std::pair<std::string, std::string>> choices(const Row& row);
// Settings and keys as the game in `game` would have them, `own` being slavezero.ini next to the program.
Values game_values(const std::string& game, const std::string& own);
// The lines of slavezero.ini for what `now` changes against `before`.
IniValues changed_lines(const Values& before, const Values& now);
// The command line of slavezero.exe without its name, the switches that are set, quoted.
std::string arguments(const Values& values);
// An argument as CommandLineToArgvW and the C runtime take it apart again.
std::string quoted(const std::string& argument);
// Why Play would not do what is asked; empty: nothing stands in the way.
std::string problem(const std::string& game, const Values& values);

}  // namespace sz::launcher
