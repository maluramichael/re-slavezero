// The menu behind F10, the same in every rebuild (anvil re/menu.h): the settings while the game runs, the saved games
// in a mission, and for testers a teleporter into every section of the missions. The original has none of this. The
// teleporter only shows when "Cheats" is on, which only the launcher or slavezero.ini switch.
#pragma once
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "menu/menu.h"
#include "platform/window.h"
#include "re/menu.h"

namespace sz {

// A mission as SlaveZero.dat titles it ("Comm Tower"), and which sections of it the game folder has.
struct MissionEntry {
    int number = 0;
    std::string title;
    std::string sections;  // their letters: "abc"
};
std::vector<MissionEntry> missions_of(const std::string& game);

// What the player has after a jump: what they carry, what a new game starts with, or the best of everything.
enum class Kit { Carried, Fresh, Full };

// The saved games as the lists of the mission's menu name them, for the tab "Saves".
struct SavedTitles {
    std::vector<std::string> slots;
    std::string quick;  // empty: there is none
    bool can_save = false;
};

class InternalMenu {
public:
    // Reads and changes the settings of `host`, which also lends its font and pointer.
    InternalMenu(Menu& host, const std::string& game);
    InternalMenu(const InternalMenu&) = delete;
    InternalMenu& operator=(const InternalMenu&) = delete;

    // True: the input was for this menu, nobody else gets it.
    bool input(const Input& input);
    // The settings of the host were changed elsewhere: the rows show them.
    void reload();
    // The tab "Saves" of a mission; without a value (no mission runs) there is no such tab.
    void set_saves(std::optional<SavedTitles> saves);
    bool is_open() const { return menu_.is_open(); }
    // Over a picture of Menu::kHeight lines, in its middle; nothing while closed.
    void draw(Image& out) const;
    // The section the player chose to go to, once; empty: none.
    std::string take_destination();
    Kit kit() const { return static_cast<Kit>(menu_.value("weapons")); }
    // What the player chose under "Saves", once: Save (always the quick save) or Load.
    Pick take_pick();
    // Of the last Load, as Menu::slot(): the index in SavedTitles::slots; -1: the quick save.
    int slot() const { return slot_; }
    // The selected row and its value, for the log.
    std::string selected() const;
    Menu& host() { return host_; }

private:
    void open();
    void keep();
    void valid_section();
    void act(std::string_view id);
    std::string label(std::string_view id) const;
    std::string hint(std::string_view id) const;
    // The slot a row loads; -1: it is not the row of a slot.
    int slot_of(std::string_view id) const;
    void append_saves(std::vector<re::menu::Entry>& out) const;
    re::menu::Menu build();
    std::string destination() const;
    std::vector<re::menu::Entry> entries() const;
    re::menu::Canvas canvas(Image* out) const;
    re::menu::Store store();

    Menu& host_;
    std::vector<MissionEntry> missions_;
    std::vector<std::string> names_;    // of the missions, as the menu shows them
    std::vector<const char*> choices_;  // pointers to them
    IniValues values_;
    std::optional<SavedTitles> saves_;
    std::vector<std::string> slot_ids_;  // of the rows, one for each slot
    std::string go_;
    Pick pick_ = Pick::None;
    int slot_ = -1;
    int x_ = Menu::kWidth / 2, y_ = Menu::kHeight / 2;
    int held_ = 0;  // the key that opened or closed the menu, until it comes up: held down it repeats
    re::menu::Menu menu_;
};

}  // namespace sz
