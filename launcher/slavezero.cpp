#include "slavezero.h"

#ifdef _WIN32
#include <windows.h>
#endif

#include <cstdio>

#include "game/controls.h"
#include "game/settings.h"
#include "game_files.h"
#include "re/launcher/performance.h"
#ifdef _WIN32
#include "game_dir.h"
#endif

extern const unsigned char slavezero_title[], slavezero_lettering[], slavezero_spine[], slavezero_icon[];
extern const unsigned int slavezero_title_size, slavezero_lettering_size, slavezero_spine_size, slavezero_icon_size;

namespace sz::launcher {

using namespace re::launcher;
namespace ui = re::launcher::ui;

namespace {

// The engine and its file functions take paths in the ANSI code page of Windows.
std::string ansi(const std::string& utf8) {
    std::string out;
    return to_ansi(utf8, &out) ? out : utf8;
}

// "0.500000" as "0.5", "1.000000" as "1"; everything else as it is.
std::string short_number(std::string value) {
    if (value.find('.') == std::string::npos) return value;
    while (value.back() == '0') value.pop_back();
    if (value.back() == '.') value.pop_back();
    return value;
}

ui::Theme colours() {
    ui::Theme t;
    t.dark = ui::rgb(0x14242C);
    t.light = ui::rgb(0xE6F4F2);
    t.main = ui::rgb(0x4FD6C8);  // the accent of the icon
    t.on_main = ui::rgb(0x0C1014);
    t.hot = ui::rgb(0xA5F0E6);
    t.table = ui::rgb(0x0C1014);
    t.play = ui::rgb(0xE8352C);
    t.on_play = ui::rgb(0xFFFFFF);
    return t;
}

const struct {
    const char *action, *label, *group;
} kKeys[] = {{"FORWARD", "Forward", "Move"},
             {"BACKWARD", "Backward", "Move"},
             {"STRAFE_LEFT", "Strafe left", "Move"},
             {"STRAFE_RIGHT", "Strafe right", "Move"},
             {"JUMP", "Jump", "Move"},
             {"TURN_LEFT", "Turn left", "Look"},
             {"TURN_RIGHT", "Turn right", "Look"},
             {"LOOK_UP", "Look up", "Look"},
             {"LOOK_DOWN", "Look down", "Look"},
             {"CENTER_LOOK", "Look ahead", "Look"},
             {"VIEW", "Change view", "Look"},
             {"FIRE1", "Fire", "Fight"},
             {"FIRE2", "Rockets", "Fight"},
             {"STOMP", "Stomp", "Fight"},
             {"SWITCH_WEAPON", "Change weapon", "Fight"}};

}  // namespace

Info info() {
    return {"re-slavezero", "Slave Zero", SLAVEZERO_VERSION, "SLAVEZERO", {"slavezero"}, true};
}

ui::Theme theme() {
    ui::Theme t = colours();
    ui::decode_png(slavezero_title, slavezero_title_size, &t.title);
    ui::decode_png(slavezero_lettering, slavezero_lettering_size, &t.lettering);
    ui::decode_png(slavezero_spine, slavezero_spine_size, &t.spine);
    ui::decode_png(slavezero_icon, slavezero_icon_size, &t.icon);
    t.name = "Slave Zero";
    t.folder_hint = "Choose the folder with Data and Missions.";
    return t;
}

std::string View::key_name(const ui::KeyInput& input) const {
    // The others differ from the file's names in case only.
    if (input.name == "Ctrl") return "CONTROL";
    if (input.name == "MouseLeft") return "LEFT_MOUSE";
    if (input.name == "MouseRight") return "RIGHT_MOUSE";
    if (input.name == "MouseMiddle") return "MIDDLE_MOUSE";
    return input.name;
}

void Launcher::declare() {
    texts.language = "en";  // the labels of this game have no other language yet, a mix of two reads badly
    IniSpec game{"game", "slavezero.ini"};
    game.beside_only = true;  // the engine reads no other place
    IniSpec own{"own", "launcher.ini"};
    own.ansi = true;             // the setup writes it with the functions of Windows
    own.read_unattended = true;  // the game folder the setup stored
    add_ini(game);               // first: the one -ini names
    add_ini(own);

    const IniValues defaults = ini_values(Settings().text());
    const auto setting = [&](const char* page, Kind kind, const char* key, const char* label,
                             const char* section) -> Control& {
        Control& c = model.add(page, kind, key, label);
        c.stored("game", section, key);
        if (kind == Kind::Check && std::string(key) == "Fly Mode") c.with_words("3", "0");
        return c.with_default(short_number(defaults.at(key)));
    };

    model.add("", Kind::Path, "game_dir", "Game folder").stored("own", "launcher", "data").as_switch("-data");

    model.add_page("game", "Game");
    setting("game", Kind::Check, "Skip Movies", "Skip movies", "Video");
    setting("game", Kind::Check, "Modern Controls", "Modern controls", "Controls")
        .with_help("Space jumps too, V changes the view, F5 and F9 save and load, mouse up looks up.");
    setting("game", Kind::Check, "Fly Mode", "First person view", "Controls");

    Control& menu_key = setting("game", Kind::Choice, "Menu Key", "Key of the settings menu", "Controls");
    menu_key.with_help("Opens the settings while you play.");
    for (int f = 1; f <= 12; ++f) menu_key.choices.push_back({std::to_string(f), "F" + std::to_string(f)});

    model.add_page("picture", "Picture");
    setting("picture", Kind::Check, "Fullscreen", "Fullscreen (borderless)", "Video");
    Control& resolution = setting("picture", Kind::Choice, "Resolution", "Resolution", "Video");
    for (const int lines : kResolutions)
        resolution.choices.push_back(
            {std::to_string(lines),
             lines ? std::to_string(lines * 4 / 3) + " x " + std::to_string(lines) : "Automatic"});
    setting("picture", Kind::Check, "Widescreen", "Widescreen", "Video")
        .with_help("A wider window shows more to the sides instead of black bars.");
    setting("picture", Kind::Number, "Gamma", "Gamma", "Video")
        .with_range(0.1, 20, 0.1)
        .with_help("1 is off, the original has 1.866667.");
    setting("picture", Kind::Check, "Master Bumpmapping", "Bump mapping", "Video")
        .with_help("The armour of your mech gets a relief. The original has this switched off.");
    setting("picture", Kind::Choice, "Renderer", "Renderer", "Video")
        .with_choices({{"auto", "Automatic"}, {"d3d9", "Direct3D 9"}, {"gdi", "Software (GDI)"}});
    re::launcher::add_performance_display(model, "picture", "game", "Video");

    model.add_page("sound", "Sound");
    setting("sound", Kind::Check, "Audio On", "Sound", "Audio");
    setting("sound", Kind::Check, "Music On", "Music", "Audio");
    setting("sound", Kind::Check, "Ambient On", "Ambient sound", "Audio");
    setting("sound", Kind::Slider, "Music Volume", "Music volume", "Audio").with_range(0, 1, 0.05);
    setting("sound", Kind::Slider, "SFX Volume", "Effects volume", "Audio").with_range(0, 1, 0.05);
    setting("sound", Kind::Check, "Reverb", "Reverb", "Audio")
        .with_help("Rooms echo, as the original's sound cards did.")
        .disabled_when([](const re::launcher::Model& m) {
            return m.checked("Modern Controls") ? "" : "Needs Modern controls (Game).";
        });

    model.add_page("controls", "Controls");
    setting("controls", Kind::Check, "Invert Mouse", "Invert mouse", "Controls").in_group("Mouse");
    setting("controls", Kind::Slider, "Mouse Sensitivity", "Mouse speed", "Controls")
        .with_range(0.25, 3, 0.25)
        .in_group("Mouse");
    std::vector<std::string> names;
    for (int code = 1; code < 256; ++code)
        if (!sz::key_name(code).empty()) names.push_back(sz::key_name(code));
    for (const auto& key : kKeys) {
        Control& c = model.add("controls", Kind::Keys, key.action, key.label);
        c.in_group(key.group);
        c.separator = " ";
        c.max_keys = 3;
        c.mouse = true;
        c.key_names = names;
        for (const char* number : {"_1", "_2", "_3"}) c.stored("game", "Controls", std::string(key.action) + number);
        for (const Binding& binding : key_bindings(""))
            if (binding.action == key.action && !binding.keys.empty()) c.with_default(binding.keys.front());
    }

    model.add_page("workshop", "Workshop", true);
    setting("workshop", Kind::Check, "Cheats", "Teleporter for testers", "Testing")
        .in_group("Testing")
        .with_help("In the game F10 opens a menu that takes you into every mission.");
    // For one start only: passed to the game, never stored.
    const char* const once = "For one start";
    model.add("workshop", Kind::Text, "-level", "Start in a mission")
        .in_group(once)
        .with_help("m01_a, for example.")
        .as_switch("-level");
    model.add("workshop", Kind::Text, "-camera", "Free camera")
        .in_group(once)
        .with_help("x,y,z,yaw,pitch in the mission above.")
        .as_switch("-camera")
        .with_check([](const re::launcher::Model&, const std::string& v) {
            float f[5];
            return v.empty() || std::sscanf(v.c_str(), "%f,%f,%f,%f,%f", f, f + 1, f + 2, f + 3, f + 4) == 5
                       ? std::string()
                       : "Free camera: x,y,z,yaw,pitch with commas.";
        });
    model.add("workshop", Kind::Number, "-autopilot", "Autopilot")
        .in_group(once)
        .with_help("Seconds it plays unseen first.")
        .with_range(0, 100000, 10)
        .as_switch("-autopilot");
    model.add("workshop", Kind::Choice, "-controls", "Controls for this start")
        .in_group(once)
        .with_choices({{"", "As set"}, {"modern", "Modern"}, {"classic", "Classic"}})
        .as_switch("-controls");
    model.add("workshop", Kind::Choice, "-renderer", "Renderer for this start")
        .in_group(once)
        .with_choices({{"", "As set"}, {"auto", "Automatic"}, {"d3d9", "Direct3D 9"}, {"gdi", "GDI"}})
        .as_switch("-renderer");
    model.add("workshop", Kind::Text, "-res", "Window size")
        .in_group(once)
        .with_help("1600x1200, for example.")
        .as_switch("-res")
        .with_check([](const re::launcher::Model&, const std::string& v) {
            int w = 0, h = 0;
            return v.empty() || (std::sscanf(v.c_str(), "%dx%d", &w, &h) == 2 && w > 0 && h > 0)
                       ? std::string()
                       : "Window size: width x height, as in 1600x1200.";
        });
    model.add("workshop", Kind::Check, "-skipintro", "Skip movies this time").in_group(once).as_flag({"-skipintro"});
    const char* const files = "Pictures and scenarios";
    Control& shot = model.add("workshop", Kind::Path, "-shot", "Write one picture and end");
    shot.in_group(files).as_switch("-shot");
    shot.path_kind = PathKind::SaveFile;
    shot.filter = "Picture|*.bmp";
    const char* const video = "Video of the autopilot";
    Control& record = model.add("workshop", Kind::Path, "-showcase-record", "Record the autopilot to");
    record.in_group(video).as_switch("-showcase-record");
    record.path_kind = PathKind::SaveFile;
    record.filter = "Video|*.mp4";
    record.with_help("From the mission above (m01_a) on, unseen, 1920x1080 with sound. Needs ffmpeg in the PATH.");
    model.add("workshop", Kind::Number, "-showcase-speed", "Video speed")
        .in_group(video)
        .with_help("2 takes every second step into the video. 1 is as it is played.")
        .with_range(1, 100, 0.5)
        .as_switch("-showcase-speed");
    model.add("workshop", Kind::Number, "-showcase-seconds", "Video length in seconds")
        .in_group(video)
        .with_help("Ends the video after that long, 0: when the run does.")
        .with_range(0, 100000, 10)
        .as_switch("-showcase-seconds");
    model.add("workshop", Kind::Check, "-showcase-nomusic", "Video without music")
        .in_group(video)
        .with_help("Effects, ambience and speech stay.")
        .as_flag({"-showcase-nomusic"});
    Control& scenario = model.add("workshop", Kind::Path, "-scenario", "Play an oracle scenario");
    scenario.in_group(files).as_switch("-scenario").with_check([](const re::launcher::Model& m, const std::string& v) {
        // The game plays it unseen: what would not let it end, or end it without a word, is refused here.
        return v.empty() || (!m.value("-level").empty() && !m.value("-soundlog").empty() && m.value("-camera").empty())
                   ? std::string()
                   : "Scenario: needs a mission, a sound log and no free camera.";
    });
    scenario.path_kind = PathKind::OpenFile;
    scenario.filter = "Scenario|*.txt";
    Control& log = model.add("workshop", Kind::Path, "-soundlog", "Sound log of the scenario");
    log.in_group(files).as_switch("-soundlog");
    log.path_kind = PathKind::SaveFile;
    log.filter = "Log|*.log";
}

void Launcher::loaded() {
    // 0.1.x kept its renderer choice in launcher.ini and passed it as a switch: it stays chosen, as the setting.
    if (ini_values(file_text(join_path(dir(), "slavezero.ini"))).count("Renderer")) return;
    IniFile old;
    old.parse(file_text(join_path(dir(), "launcher.ini")));
    const std::optional<std::string> renderer = old.get("launcher", "renderer");
    if (renderer && !renderer->empty() && model.value("Renderer") == "auto") model.set("Renderer", *renderer);
}

std::vector<std::string> Launcher::folder_candidates() {
    std::vector<std::string> out;
#ifdef _WIN32
    // Where the setup would look: GOG, Steam, the default folder of the CD's installer.
    for (const std::wstring& dir : setup::likely_game_dirs()) {
        const int size = WideCharToMultiByte(CP_UTF8, 0, dir.c_str(), -1, nullptr, 0, nullptr, nullptr);
        std::string utf8(static_cast<size_t>(size), '\0');
        WideCharToMultiByte(CP_UTF8, 0, dir.c_str(), -1, &utf8[0], size, nullptr, nullptr);
        out.emplace_back(utf8.c_str());
    }
#endif
    return out;
}

FolderState Launcher::check_folder(const std::string& folder) {
    FolderState base = re::launcher::Launcher::check_folder(folder);
    if (!base.ok) return base;
    for (const char* file : kGameFiles) {
        const std::string path = find_nocase(folder, file);
        if (path.empty() || !file_size(path))
            return {false, Severity::Error,
                    tr("The game folder has no %1: choose the folder with the files of your game.", {file})};
    }
    return base;
}

std::optional<std::string> Launcher::read_value(const Control& control, const IniFile& ini, const IniRef& ref) {
    if (ref.ini != "game") return ini.get(ref.section, ref.key);
    // As the game reads it: szOptions.ini of the game folder, then slavezero.ini, sections aside, the last line wins.
    const std::string text = file_text(ansi(folder()) + "/szOptions.ini") + "\r\n" + ini.text();
    if (control.kind == Kind::Keys) {
        for (const Binding& binding : key_bindings(text)) {
            if (binding.action != control.id) continue;
            std::string keys;
            for (const std::string& key : binding.keys) keys += (keys.empty() ? "" : " ") + key;
            return keys;
        }
    }
    return short_number(ini_values(Settings::read(text).text())[ref.key]);
}

bool Launcher::write_value(const Control& control, IniFile& ini, const std::string& ini_id) {
    if (ini_id != "game") return re::launcher::Launcher::write_value(control, ini, ini_id);
    IniValues lines;
    if (control.kind == Kind::Keys) {
        const std::vector<std::string> keys = key_list(control.value, control.separator);
        for (size_t i = 0; i < control.ini.size(); ++i) lines[control.ini[i].key] = i < keys.size() ? keys[i] : "NONE";
    } else {
        lines[control.ini[0].key] = control.normalized();
    }
    ini.parse(with_values(ini.text(), lines));
    return true;
}

}  // namespace sz::launcher
