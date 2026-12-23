// What re-slavezero-launcher adds to the launcher of anvil (re::launcher): the controls of this game, its ini files,
// its game folder, its key names and its box. One control per setting of slavezero.ini, per action of the keys and per
// start switch of slavezero.exe (tests/test_launcher.cpp holds this).
#pragma once
#include <optional>
#include <string>

#include "re/launcher/box_view.h"

namespace sz::launcher {

re::launcher::Info info();
// Colours, icon and our own picture; with a game folder the box shows the game's title screen instead.
re::launcher::ui::Theme theme();

// The box, storing keys under the names of szOptions.ini.
class View : public re::launcher::ui::BoxView {
public:
    using BoxView::BoxView;

protected:
    std::string key_name(const re::launcher::ui::KeyInput& input) const override;
};

class Launcher : public re::launcher::Launcher {
public:
    using re::launcher::Launcher::Launcher;

    // The head of the mech from the start screen of the player's data, empty without it.
    re::launcher::Picture title_picture() override;

protected:
    void declare() override;
    void loaded() override;
    std::vector<std::string> folder_candidates() override;
    re::launcher::FolderState check_folder(const std::string& folder) override;
    std::optional<std::string> read_value(const re::launcher::Control& control, const re::launcher::IniFile& ini,
                                          const re::launcher::IniRef& ref) override;
    bool write_value(const re::launcher::Control& control, re::launcher::IniFile& ini,
                     const std::string& ini_id) override;
};

}  // namespace sz::launcher
