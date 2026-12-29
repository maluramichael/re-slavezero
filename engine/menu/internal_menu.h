// The menu behind F10, the same in every rebuild (anvil re/menu.h): the settings while the game runs, and for testers a
// teleporter into every section of the missions. The original has none of this. The teleporter only shows when "Cheats"
// is on, which only the launcher or slavezero.ini switch.
#pragma once
#include <map>
#include <string>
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
    bool is_open() const { return menu_.is_open(); }
    // Over a picture of Menu::kHeight lines, in its middle; nothing while closed.
    void draw(Image& out) const;
    // The section the player chose to go to, once; empty: none.
    std::string take_destination();
    Kit kit() const { return static_cast<Kit>(menu_.value("weapons")); }
    // The selected row and its value, for the log.
    std::string selected() const;
    Menu& host() { return host_; }

private:
    void open();
    void keep();
    void valid_section();
    std::string destination() const;
    std::vector<re::menu::Entry> entries() const;
    re::menu::Canvas canvas(Image* out) const;
    re::menu::Store store();

    Menu& host_;
    std::vector<MissionEntry> missions_;
    std::vector<std::string> names_;    // of the missions, as the menu shows them
    std::vector<const char*> choices_;  // pointers to them
    IniValues values_;
    std::string go_;
    int x_ = Menu::kWidth / 2, y_ = Menu::kHeight / 2;
    int held_ = 0;  // the key that opened or closed the menu, until it comes up: held down it repeats
    re::menu::Menu menu_;
};

}  // namespace sz
