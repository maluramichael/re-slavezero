// The files of the main menu, the way through its screens and its pictures against the original.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include "assets/language.h"
#include "assets/menu_data.h"
#include "assets/sound.h"
#include "assets/zip.h"
#include "audio/audio.h"
#include "game/controls.h"
#include "game/whud.h"
#include "menu/internal_menu.h"
#include "menu/menu.h"
#include "platform.h"
#include "platform/bmp.h"
#include "platform/keys.h"
#include "platform/system.h"
#include "re/log.h"
#include "re/test.h"
#include "slavezero.h"

using re::test::check;

namespace {

void add32(std::vector<uint8_t>& out, uint32_t v) {
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<uint8_t>(v >> (8 * i)));
}

void add_text(std::vector<uint8_t>& out, const std::string& text) {
    out.insert(out.end(), text.begin(), text.end());
    out.push_back(0);
}

template <class F>
bool throws(F&& f) {
    try {
        f();
    } catch (const std::runtime_error&) {
        return true;
    }
    return false;
}

// 1x2 pixels, the first stored row is the bottom one.
std::vector<uint8_t> tex(uint32_t flags, const std::vector<uint8_t>& pixels) {
    std::vector<uint8_t> out;
    for (const uint32_t v : {1u, 2u, 1u, flags}) add32(out, v);
    out.insert(out.end(), pixels.begin(), pixels.end());
    return out;
}

// The pictures tools/oracle.py took of the original: 32 bit BMP, rows from the top.
sz::Image read_bmp(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    const std::vector<char> data{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    sz::Image out;
    if (data.size() != 54 + size_t{640} * 480 * 4) return out;
    out.width = 640;
    out.height = 480;
    out.pixels.resize(size_t{640} * 480);
    std::memcpy(out.pixels.data(), data.data() + 54, out.pixels.size() * 4);
    for (uint32_t& pixel : out.pixels) pixel &= 0xFFFFFF;
    return out;
}

// Of the pixels the menu lights up, the share the original has in nearly the same colour. The menu is drawn without
// the scene behind it, so dark pixels are not compared.
void compare(sz::Menu& menu, const std::string& name, const std::string& run = "menu-1") {
    const sz::Image original = read_bmp(std::string(SLAVEZERO_ORACLE) + "/" + run + "/" + name + ".bmp");
    check(!original.pixels.empty(), name + ": picture of the original");
    if (original.pixels.empty()) return;
    menu.settle();
    sz::Image engine;
    menu.render(engine, true);
    size_t lit = 0, same = 0;
    for (size_t i = 0; i < engine.pixels.size(); ++i) {
        const uint32_t a = engine.pixels[i], b = original.pixels[i];
        if ((a >> 16 & 255) < 50 && (a >> 8 & 255) < 50) continue;
        ++lit;
        bool near_enough = true;
        for (int shift = 0; shift <= 16; shift += 8)
            near_enough &= std::abs(static_cast<int>(a >> shift & 255) - static_cast<int>(b >> shift & 255)) <= 32;
        same += near_enough;
    }
    std::printf("  menu against the original, %s: %zu of %zu lit pixels\n", name.c_str(), same, lit);
    check(lit > 2000 && same * 100 >= lit * 85, name + ": " + std::to_string(same) + " of " + std::to_string(lit));
}

}  // namespace

RE_TEST(menu_readers) {
    const sz::Texture wide = sz::read_tex(tex(0x200, {1, 2, 3, 4, 5, 6, 7, 8}));
    check(wide.width == 1 && wide.height == 2 && wide.pixels[0] == 0x08070605u && wide.pixels[1] == 0x04030201u,
          "32 bit, bottom row first");
    const sz::Texture narrow = sz::read_tex(tex(0x80, {0x00, 0x7C, 0x20, 0x80}));
    check(narrow.pixels[0] == 0xFF000800u && narrow.pixels[1] == 0x00FF0000u, "16 bit 1555");
    check(throws([] { sz::read_tex(tex(0, {0, 0, 0, 0})); }), "unknown format");
    check(throws([] { sz::read_tex(tex(0x200, {1, 2, 3, 4})); }), "pixels cut off");
    std::vector<uint8_t> moving = tex(0x200, {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16});
    moving[8] = 2;  // two frames of 1 x 2
    const sz::Texture second = sz::read_tex(moving, 1);
    check(second.frames == 2 && second.pixels[0] == 0x100F0E0Du && second.pixels[1] == 0x0C0B0A09u, "second frame");
    check(throws([&] { sz::read_tex(moving, 2); }), "frame past the end");

    std::vector<uint8_t> dat;
    for (const uint32_t v : {0u, 0u, 16u, 1u, 0u, 1u, 1u, 1u, 4u, 0u}) add32(dat, v);
    add_text(dat, "Eng");
    for (const uint32_t v : {2u, 4u, 3u}) add32(dat, v);
    add_text(dat, "key");
    add_text(dat, "ab");
    check(sz::read_dat(dat)["Eng"]["key"] == "ab", "section, key, value");
    dat.pop_back();
    check(throws([&] { sz::read_dat(dat); }), "string cut off");

    const std::string table = "25\r\n20\r\nA\t25\t75 24\r\n# 50 0 21\r\n#scroll 1\r\n";
    const sz::Font font = sz::read_font({table.begin(), table.end()});
    check(font.height == 25 && font.space == 20 && font.glyphs['A'].x == 25 && font.glyphs['A'].y == 75 &&
              font.glyphs['A'].width == 24 && font.glyphs['#'].width == 21 && font.glyphs['B'].width == 0,
          "font table, commands skipped");
}

RE_TEST_DATA(menu_difficulty_is_reported) {
    sz::Menu menu(game_dir);
    check(menu.difficulty() == sz::Difficulty::Medium, "medium before anybody chose");
    const std::pair<const char*, sz::Difficulty> entries[] = {
        {"Easy", sz::Difficulty::Easy}, {"Medium", sz::Difficulty::Medium}, {"Hard", sz::Difficulty::Hard}};
    for (int i = 0; i < 3; ++i) {
        menu.title();
        menu.activate();  // New Game
        menu.select(i);
        check(menu.selected_label() == entries[i].first, "selected: " + menu.selected_label());
        menu.activate();
        check(menu.take_pick() == sz::Pick::NewGame && menu.difficulty() == entries[i].second,
              std::string("a new game on ") + entries[i].first);
    }
    menu.title();
    menu.activate();
    menu.select(3);
    menu.activate();
    check(menu.take_pick() == sz::Pick::None && menu.difficulty() == sz::Difficulty::Hard, "back chooses nothing");
}

RE_TEST_DATA(menu_screens) {
    sz::Menu menu(game_dir);
    const auto at = [&](sz::Screen screen, const char* label) {
        check(menu.screen() == screen && menu.selected_label() == label,
              std::string("expected ") + sz::screen_name(screen) + " " + label + ", got " +
                  sz::screen_name(menu.screen()) + " " + menu.selected_label());
    };
    at(sz::Screen::Main, "New Game");
    menu.move(320, 285);
    at(sz::Screen::Main, "Options");
    menu.move(600, 100);
    at(sz::Screen::Main, "Options");  // the choice stays where the pointer left it
    menu.activate();
    at(sz::Screen::Options, "Audio");
    menu.activate();
    at(sz::Screen::Audio, "Audio Enable");
    menu.back();
    at(sz::Screen::Options, "Audio");  // back to the options, not past them
    menu.click(320, 411);
    at(sz::Screen::Main, "New Game");
    menu.activate();
    at(sz::Screen::Difficulty, "Easy");
    menu.activate();
    at(sz::Screen::Mission, "");
    check(menu.take_pick() == sz::Pick::NewGame && menu.take_pick() == sz::Pick::None, "asked once for a new game");
    sz::Image empty;
    menu.render(empty, true);
    check(std::all_of(empty.pixels.begin(), empty.pixels.end(), [](uint32_t p) { return p == 0; }), "empty mission");
    menu.title();
    menu.move(320, 188);
    at(sz::Screen::Main, "Load Game");
    menu.activate();
    at(sz::Screen::LoadList, "Back");  // nothing saved yet: nothing to load or delete
    menu.activate();
    at(sz::Screen::Main, "New Game");
    menu.move(320, 335);
    menu.activate();
    at(sz::Screen::Confirm, "NO");
    menu.activate();
    at(sz::Screen::Main, "New Game");
    check(!menu.quit(), "no does not quit");
    menu.click(320, 335);
    menu.click(282, 262);
    check(menu.quit(), "yes quits");
}

RE_TEST(settings_files) {
    // szOptions.ini first, the engine's own file after it wins.
    const std::string original = "[Audio]\r\nMusic On=0\r\nMusic Volume=0.500000\r\n[Settings]\r\nFly Mode=3\r\n";
    sz::Settings s = sz::Settings::read(original);
    check(!s.music && s.music_volume == 0.5f && s.first_person && s.audio && s.sfx_volume == 1 && s.modern,
          "the original's keys, the rest as it was");
    check(s.skip_movies && !sz::Settings::read("Skip Movies=0\r\n").skip_movies, "movies are skipped unless turned on");
    check(s.gamma == 1.866667f && sz::Settings::read("Gamma=1.0\r\n").gamma == 1.0f,
          "the gamma of the file, or the game's");
    s = sz::Settings::read("Fly Mode=0\r\nMouse Sensitivity=9\r\nFullscreen=1\r\n", s);
    check(!s.first_person && s.mouse_speed == 3 && s.fullscreen && !s.music,
          "a later file wins, numbers stay in range");
    sz::Settings changed;
    changed.audio = false;
    changed.music_volume = 0.3f;
    changed.mouse_speed = 1.75f;
    changed.reverb = changed.invert_mouse = changed.first_person = changed.fullscreen = true;
    changed.modern = changed.skip_movies = false;
    changed.resolution = 960;
    changed.widescreen = changed.cheats = changed.bump_mapping = true;
    changed.menu_key = 7;
    const sz::Settings again = sz::Settings::read(changed.text());
    check(!again.audio && std::fabs(again.music_volume - 0.3f) < 0.001f && again.mouse_speed == 1.75f && again.reverb &&
              again.invert_mouse && again.first_person && again.fullscreen && !again.modern && !again.skip_movies &&
              again.resolution == 960 && again.widescreen && again.cheats && again.menu_key == 7 && again.bump_mapping,
          "what is written reads back");
    // The same text steers the keys: the sensitivity, the mouse direction and the view of the mech.
    const sz::Controls controls(original + changed.text(), changed.modern);
    check(controls.first_person() && !controls.modern() && controls.yaw(4) == -4 * 0.25f * 1.75f,
          "Controls read the engine's keys");
}

// Paths are UTF-8: a folder named with a letter of the Western code page and one outside it.
RE_TEST(settings_in_a_foreign_folder) {
    const std::string folder = temp_dir() + "slavezero-\u00fc\u0436";
    make_folder(folder);
    const std::string own = folder + "/slavezero.ini", fresh = own + ".new";
    sz::delete_file(own);
    check(!sz::file_exists(own), "nothing there yet");
    sz::Settings changed;
    changed.menu_key = 7;
    check(changed.save(own) && sz::file_exists(own), "the settings are written");
    check(sz::Settings::load(folder, own).menu_key == 7, "and read back");
    std::tm when = {};
    check(sz::modified_at(own, when), "the file has a time");
    check(changed.save(fresh) && sz::replace_file(fresh, own) && !sz::file_exists(fresh), "replaced in one step");
    sz::delete_file(own);
    check(!sz::file_exists(own), "and deleted");
    const std::string log = folder + "/slavezero.log";
    re::log_open(log);
    re::log_open("");  // closes it
    check(sz::file_exists(log), "the log is written there too");
    sz::delete_file(log);
    remove_folder(folder);
}

// The language is that of szOptions.ini, and a folder that lacks its files still has speech and a prologue.
RE_TEST(language_files) {
    const std::string game = temp_dir() + "slavezero-language-files";
    make_folder(game);
    make_folder(game + "/Data");
    for (const char* name :
         {"/szOptions.ini", "/GermanPrologue.txt", "/Data/vo.zip", "/Data/vo_gr.zip", "/Data/vo_it.zip"})
        std::remove((game + name).c_str());
    const auto put = [&](const std::string& name, const std::string& text) {
        std::ofstream(game + name, std::ios::binary) << text;
    };
    check(sz::language_of(game) == 0, "English without szOptions.ini");
    put("/szOptions.ini", "[Settings]\r\nVersion=12\r\n");
    check(sz::language_of(game) == 0, "the version of the file is not that of the language");
    put("/szOptions.ini", "[Settings]\r\nVersion=12\r\n[Localization]\r\nVersion = 1\r\nFilter Violence=0\r\n");
    check(sz::language_of(game) == 1, "German");
    check(sz::speech_archive(game) == game + "/Data/vo.zip", "without any speech the usual name");
    put("/Data/vo_it.zip", "x");
    check(sz::speech_archive(game) == game + "/Data/vo_it.zip", "what there is");
    put("/Data/vo.zip", "x");
    check(sz::speech_archive(game) == game + "/Data/vo.zip", "an older copy: German speech as vo.zip");
    put("/Data/vo_gr.zip", "x");
    check(sz::speech_archive(game) == game + "/Data/vo_gr.zip", "the archive of the language first");
    check(sz::prologue_file(game) == game + "/prologue.txt", "an older copy: its prologue is prologue.txt");
    put("/GermanPrologue.txt", "x");
    check(sz::prologue_file(game) == game + "/GermanPrologue.txt", "the prologue of the language");
    put("/szOptions.ini", "[localization]\nversion=0\n");
    check(sz::language_of(game) == 0 && sz::speech_archive(game) == game + "/Data/vo.zip", "English again");
    put("/szOptions.ini", "[Localization]\nVersion=7\n");
    check(sz::language_of(game) == 0, "a language it does not have");
    check(sz::own_word(0, "music") == "music" &&
              sz::own_word(1, "backward") ==
                  "R\xDC"
                  "CKW\xC4RTS" &&
              sz::own_word(4, "lines") == "l\xEDneas" && sz::own_word(2, "w") == "w",
          "the engine's own words, in the font's Latin-1");
}

// Menu, HUD and speech of the game in each language of the CD, from a folder that has only that language's speech.
RE_TEST_DATA(language_of_the_installation) {
    const std::string game = temp_dir() + "slavezero-language";
    make_folder(game);
    make_folder(game + "/Data");
    make_folder(game + "/Missions");
    for (const char* name : {"/Data/dat.zip", "/Data/textures.zip", "/Data/Gallery.zip", "/Data/i_font_menu.txt",
                             "/Missions/m00_startup.zip", "/Missions/m01_a.zip", "/prologue.txt", "/GermanPrologue.txt",
                             "/FrenchPrologue.txt", "/ItalianPrologue.txt", "/SpanishPrologue.txt"})
        link_file(game_dir + name, game + name);
    sz::ZipArchive tables(game_dir + "/Data/dat.zip");
    const char* const files[] = {"strings.dat", "GermanStrings.dat", "FrenchStrings.dat", "ItalianStrings.dat",
                                 "SpanishStrings.dat"};
    const char* const speech[] = {"vo.zip", "vo_gr.zip", "vo_fr.zip", "vo_it.zip", "vo_sp.zip"};
    const char* const prologues[] = {"prologue.txt", "GermanPrologue.txt", "FrenchPrologue.txt", "ItalianPrologue.txt",
                                     "SpanishPrologue.txt"};
    std::set<std::string> new_game, death, own;
    for (int language = 0; language < 5; ++language) {
        const std::string what = std::string(speech[language]) + ": ";
        std::ofstream(game + "/szOptions.ini") << "[Localization]\nVersion=" << language << "\n";
        for (const char* name : speech) std::remove((game + "/Data/" + name).c_str());
        // The speech of the test data is English; only its name matters.
        link_file(game_dir + "/Data/vo.zip", game + "/Data/" + speech[language]);
        std::map<std::string, std::string> table = sz::read_dat(tables.read(files[language]))["English"];

        check(sz::sound_seconds(game)("vo_m1cgw_li_01a") > 0, what + "speech");
        sz::Audio audio(game);
        audio.unplug();
        check(audio.sound("vo_m1cgw_li_01a") != nullptr, what + "the mixer has the speech");
        check(sz::prologue_file(game) == game + "/" + prologues[language], what + "prologue");
        std::map<std::string, std::string> texts = sz::game_texts(game);
        check(texts["Player Death Line2"] == table["Player Death Line2"], what + "the HUD's texts");
        check(!texts["MENU_HELP_TEXT_Viewport Size"].empty(), what + "a key its table spells otherwise or lacks");
        const sz::Hud hud(game);
        sz::Image scene;
        hud.draw_scene(scene, 30);
        check(std::count_if(scene.pixels.begin(), scene.pixels.end(),
                            [](uint32_t p) { return p != sz::kClear && (p >> 8 & 0xFF) > 0x40; }) > 500,
              what + "the text of the prologue");

        // The menu has every text it needs, on all its pages.
        sz::Menu menu(game);
        check(menu.selected_text() == table["MENU_TEXT_New Game"] &&
                  menu.selected_help() == table["MENU_HELP_TEXT_New Game"],
              what + "the main menu");
        new_game.insert(menu.selected_text());
        death.insert(texts["Player Death Line2"]);
        menu.move(320, 285);
        menu.activate();  // options
        menu.activate();  // audio
        menu.select(1);
        check(menu.selected_label() == "Music" && menu.selected_text() == sz::own_word(language, "music"),
              what + "an entry of the engine");
        own.insert(menu.selected_text());
        sz::Image page;
        menu.render(page, true);
    }
    check(new_game.size() == 5 && death.size() == 5 && own.size() == 5, "the five differ");
}

// The pages of the options: what a key or a click changes, and that the page shows it.
RE_TEST_DATA(menu_options_pages) {
    sz::Menu menu(game_dir);
    const auto at = [&](sz::Screen screen, const char* label) {
        check(menu.screen() == screen && menu.selected_label() == label,
              std::string("expected ") + sz::screen_name(screen) + " " + label + ", got " +
                  sz::screen_name(menu.screen()) + " " + menu.selected_label());
    };
    check(!menu.take_changed(), "nothing changed yet");
    menu.move(320, 285);
    menu.activate();  // Options
    at(sz::Screen::Options, "Audio");
    menu.activate();
    at(sz::Screen::Audio, "Audio Enable");
    menu.activate();
    check(!menu.settings().audio && menu.take_changed() && !menu.take_changed(), "enter turns a switch, once");
    menu.adjust(1);
    check(menu.settings().audio, "right turns it back");
    menu.select(1);
    menu.select(1);
    at(sz::Screen::Audio, "Ambient");
    menu.select(1);
    at(sz::Screen::Audio, "Music Volume");
    menu.adjust(-1);
    check(std::fabs(menu.settings().music_volume - 0.9f) < 0.001f, "left lowers a slider by a step");
    for (int i = 0; i < 20; ++i) menu.adjust(-1);
    check(menu.settings().music_volume == 0, "a slider stops at its end with the arrows");
    menu.activate();
    check(std::fabs(menu.settings().music_volume - 0.1f) < 0.001f, "enter goes on");
    for (int i = 0; i < 9; ++i) menu.activate();
    check(menu.settings().music_volume == 1, "up to the top");
    menu.activate();
    check(menu.settings().music_volume == 0, "and round again");
    sz::Image page;
    menu.render(page, false);
    // The bar of the selected slider is empty, the one below it (SFX volume, full) is not.
    const auto filled = [&](int y) {
        int n = 0;
        for (int x = 322; x < 442; ++x) n += (page.pixels[static_cast<size_t>(y) * 640 + x] & 0xFFFFFF) == 0x2E8A00;
        return n;
    };
    check(filled(150 + 3 * 38) == 0 && filled(150 + 4 * 38) == 120, "the bars show the values");
    // A click on the bar sets it there.
    menu.click(322 + 60, 150 + 4 * 38);
    check(std::fabs(menu.settings().sfx_volume - 0.5f) < 0.001f, "a click on the bar");
    menu.select(1);
    at(sz::Screen::Audio, "Reverb");
    check(!menu.settings().reverb, "no reverb unless turned on");
    menu.activate();
    check(menu.settings().reverb, "reverb");
    menu.tab(1);
    at(sz::Screen::Audio, "Back");
    menu.activate();
    at(sz::Screen::Options, "Audio");

    menu.select(1);
    menu.activate();
    at(sz::Screen::Video, "Fullscreen");
    menu.adjust(1);
    check(menu.settings().fullscreen, "fullscreen");
    menu.select(1);
    at(sz::Screen::Video, "Resolution");
    menu.adjust(-1);
    check(menu.settings().resolution == 0, "auto is the lowest choice");
    menu.adjust(1);
    check(menu.settings().resolution == 480, "right goes to the original's size");
    for (int i = 0; i < 20; ++i) menu.adjust(1);
    check(menu.settings().resolution == 1440, "the arrows stop at the largest");
    menu.activate();
    check(menu.settings().resolution == 0, "enter goes round to auto");
    sz::Settings odd = menu.settings();
    odd.resolution = 1080;  // from -res
    menu.set_settings(odd);
    menu.adjust(-1);
    check(menu.settings().resolution == 960, "from a height of its own to the next one");
    menu.select(1);
    at(sz::Screen::Video, "Widescreen");
    check(!menu.settings().widescreen, "off unless turned on");
    menu.adjust(1);
    check(menu.settings().widescreen, "widescreen");
    // The menu stands in the middle of a wider picture.
    sz::Image narrow, wide;
    menu.render(narrow, false, menu.backdrop());
    menu.render(wide, false, menu.backdrop(), 854);
    bool same = wide.width == 854 && wide.height == 480;
    for (int y = 0; same && y < 480; ++y)
        same = std::equal(narrow.pixels.begin() + y * 640, narrow.pixels.begin() + (y + 1) * 640,
                          wide.pixels.begin() + y * 854 + 107) &&
               wide.pixels[static_cast<size_t>(y) * 854] == 0;
    check(same, "as in 4:3, black beside the start screen");
    menu.select(1);
    at(sz::Screen::Video, "Gamma");
    const auto line = [&](const char* name) { return sz::ini_values(menu.settings().text())[name]; };
    menu.adjust(-1);
    check(line("Gamma") == "1.800000", "gamma a step down: " + line("Gamma"));
    menu.adjust(1);
    check(line("Gamma") == "1.866667", "and back to the original's: " + line("Gamma"));
    menu.select(1);
    at(sz::Screen::Video, "Bump Mapping");
    check(!menu.settings().bump_mapping, "off as the original ships it");
    menu.adjust(1);
    check(line("Master Bumpmapping") == "1", "written under the original's key");
    menu.select(1);
    at(sz::Screen::Video, "Renderer");
    menu.adjust(-1);
    check(menu.settings().renderer == "auto", "auto is the first renderer");
    menu.adjust(1);
    menu.adjust(1);
    menu.adjust(1);
    check(menu.settings().renderer == "gdi", "the arrows stop at the last");
    menu.activate();
    check(menu.settings().renderer == "auto", "enter goes round");
    menu.select(1);
    at(sz::Screen::Video, "Skip Movies");
    menu.adjust(1);
    check(!menu.settings().skip_movies, "skip movies off");
    menu.back();
    menu.select(2);
    menu.activate();
    at(sz::Screen::Controls, "Mouse Speed");
    for (int i = 0; i < 20; ++i) menu.adjust(1);
    check(menu.settings().mouse_speed == 3, "mouse speed up to 3");
    menu.select(2);
    at(sz::Screen::Controls, "First Person View");
    menu.activate();
    check(menu.settings().first_person, "first person view");

    // Settings given from outside show on the pages.
    sz::Settings given;
    given.invert_mouse = true;
    menu.set_settings(given);
    menu.select(-1);
    at(sz::Screen::Controls, "Invert Mouse");
    menu.activate();
    check(!menu.settings().invert_mouse, "the page works on the given settings");

    // The keys page behind the controls page.
    menu.select(3);
    at(sz::Screen::Controls, "Configure Controls");
    menu.activate();
    at(sz::Screen::Keys, "FORWARD");
    menu.take_changed();
    check(!menu.capture('G'), "waits for no key yet");
    menu.activate();
    check(menu.capture(VK_ESCAPE) && !menu.take_changed() && menu.screen() == sz::Screen::Keys, "escape keeps the key");
    menu.activate();
    check(menu.capture(VK_F5) && !menu.take_changed(), "a key the file has no name for");
    check(menu.capture('G') && menu.take_changed() && line("FORWARD_1") == "G" && line("FORWARD_2") == "NONE",
          "forward on G");
    menu.select(1);
    at(sz::Screen::Keys, "BACKWARD");
    menu.activate();
    menu.capture('G');
    check(line("BACKWARD_1") == "G" && line("FORWARD_1") == "NONE", "a key does one thing");
    // By the mouse: the click that starts the wait is not the key, the next one is.
    menu.take_changed();
    menu.click(290, 62 + 11 * 22);
    at(sz::Screen::Keys, "FIRE2");
    check(menu.capture(VK_LBUTTON) && !menu.take_changed(), "the button of that click");
    menu.move(290, 62);
    at(sz::Screen::Keys, "FIRE2");
    menu.click(290, 62);
    check(line("FIRE2_1") == "LEFT_MOUSE" && line("FIRE1_1") == "NONE", "rockets on the left button");
    menu.select(-1);
    menu.activate();
    menu.capture(VK_SPACE);
    const sz::Controls chosen(menu.settings().text(), true);
    check(chosen.keys({VK_SPACE}).fire && !chosen.keys({VK_SPACE}).jump, "space fires and no longer jumps");
    check(chosen.keys({'G'}).back && !chosen.keys({'G'}).forward && chosen.keys({VK_LBUTTON}).rockets,
          "the chosen keys");
    const sz::Settings again = sz::Settings::read(menu.settings().text());
    check(again.keys == menu.settings().keys && !again.keys.empty(), "the keys are read back");
    menu.back();
    at(sz::Screen::Controls, "Configure Controls");
}

// Whatever the launcher offers can be changed in the game as well.
RE_TEST_DATA(menu_changes_every_setting) {
    sz::Menu menu(game_dir);
    std::set<std::string> changed;
    // What `change` turned in the lines of the settings.
    const auto note = [&](const auto& change) {
        sz::IniValues before = sz::ini_values(menu.settings().text());
        change();
        for (const auto& [name, value] : sz::ini_values(menu.settings().text()))
            if (before[name] != value) changed.insert(name);
    };
    menu.move(320, 285);
    menu.activate();  // Options
    for (int page = 0; page < 3; ++page) {
        for (int i = 0; i < page; ++i) menu.select(1);
        menu.activate();
        for (; menu.selected_label() != "Back"; menu.select(1)) {
            if (menu.selected_label() != "Configure Controls") {
                note([&] { menu.activate(); });
                continue;
            }
            menu.activate();
            for (; menu.selected_label() != "Back"; menu.select(1))
                note([&] {
                    menu.activate();
                    menu.capture('G');
                });
            menu.back();
        }
        menu.back();
    }
    // The launcher's keys of slavezero.ini (launcher_every_setting_has_a_control), one per action for the bindings.
    re::launcher::ui::BoxView view(sz::launcher::theme());
    sz::launcher::Launcher launcher(sz::launcher::info(), view);
    launcher.start(game_dir, {"-background"});
    for (const re::launcher::Control& control : launcher.model.controls()) {
        if (control.ini.empty() || control.ini[0].ini != "game") continue;
        // Those of the menu behind F10 (internal_menu_teleports).
        const std::string& key = control.ini[0].key;
        if (key == "Menu Key" || key == "Cheats" || key.rfind("performance_", 0) == 0) continue;
        check(changed.count(control.ini[0].key) == 1, control.ini[0].key + " can be changed in the menu");
    }
}

RE_TEST_DATA(menu_pause_and_lists) {
    sz::Menu menu(game_dir);
    const auto at = [&](sz::Screen screen, const char* label, const char* what) {
        check(menu.screen() == screen && menu.selected_label() == label,
              std::string(what) + ": expected " + sz::screen_name(screen) + " " + label + ", got " +
                  sz::screen_name(menu.screen()) + " " + menu.selected_label());
    };
    const auto choose = [&](int entry) {  // of the menu of a mission, from its first
        menu.pause();
        for (int i = 0; i < entry; ++i) menu.select(1);
        menu.activate();
    };
    const auto yes = [&] {
        menu.tab(-1);
        menu.activate();
    };

    menu.pause();
    at(sz::Screen::Pause, "Resume Game", "Esc opens the menu");
    menu.move(320, 240);
    at(sz::Screen::Pause, "Resume Game", "the pointer put to the middle selects nothing");
    menu.back();
    check(menu.screen() == sz::Screen::Mission && menu.take_pick() == sz::Pick::Resume, "Esc again resumes");

    menu.set_slots({});
    choose(4);
    at(sz::Screen::SaveList, "Save", "the save list");
    menu.tab(1);
    at(sz::Screen::SaveList, "Back", "nothing to delete on the new one");
    menu.tab(1);
    menu.activate();
    check(menu.take_pick() == sz::Pick::Save && menu.slot() == -1, "a new save asks nothing");

    menu.set_slots({"A", "B"}, "QUICK: C");
    choose(4);
    menu.select(1);
    menu.activate();
    at(sz::Screen::Confirm, "NO", "asks before it writes over one");
    menu.activate();
    at(sz::Screen::SaveList, "Save", "no");
    check(menu.take_pick() == sz::Pick::None && menu.row() == 1, "and nothing is written");
    menu.activate();
    yes();
    check(menu.take_pick() == sz::Pick::Save && menu.slot() == 0, "yes writes over the first");

    choose(4);
    menu.click(400, 115);  // the third row
    check(menu.row() == 2, "a click takes a row");
    menu.tab(1);
    menu.activate();
    at(sz::Screen::Confirm, "NO", "asks before it deletes");
    yes();
    at(sz::Screen::SaveList, "Save", "stays in the list");
    check(menu.take_pick() == sz::Pick::Delete && menu.slot() == 1, "deletes the second");
    menu.set_slots({"A"}, "QUICK: C");
    check(menu.row() == 1, "the row stays inside the shorter list");
    menu.back();
    at(sz::Screen::Pause, "Resume Game", "Esc leads out of the list");

    choose(3);
    at(sz::Screen::LoadList, "Load Game", "the load list");
    menu.activate();
    check(menu.take_pick() == sz::Pick::Load && menu.slot() == -1, "first the quick save");
    choose(3);
    menu.select(1);
    menu.activate();
    check(menu.take_pick() == sz::Pick::Load && menu.slot() == 0, "then the saves");

    menu.set_slots({"A"}, {}, false);
    choose(4);
    at(sz::Screen::SaveList, "Back", "dead: nothing to save");
    choose(1);
    check(menu.take_pick() == sz::Pick::Restart, "restart level");
    choose(2);
    at(sz::Screen::Difficulty, "Easy", "new game");
    menu.back();
    at(sz::Screen::Pause, "Resume Game", "back to the menu of the mission");
    choose(6);
    menu.back();
    at(sz::Screen::Pause, "Resume Game", "options and back");
    choose(7);
    yes();
    check(menu.quit(), "quit");
}

// Needs the game data and the pictures of the original; the frame's macros name only one of the two.
RE_TEST_CASE_(menu_pause_picture_like_original, true, SLAVEZERO_ORACLE) {
    sz::Menu menu(game_dir);
    // The states of tools/oracle/scenarios/pause_menu.txt, with its one saved game.
    const std::string run = "pause_menu-1", saved = "COMM TOWER A 1/1/0 1:00.00AM";
    const auto choose = [&](int entry) {
        menu.pause();
        for (int i = 0; i < entry; ++i) menu.select(1);
        menu.activate();
    };
    menu.pause();
    compare(menu, "pause", run);
    menu.set_slots({});
    choose(4);
    compare(menu, "save_empty", run);
    menu.set_slots({saved});
    choose(4);
    menu.select(1);
    compare(menu, "save_slot", run);
    menu.activate();
    compare(menu, "overwrite", run);
    choose(3);
    compare(menu, "load", run);
    menu.tab(1);
    compare(menu, "load_delete", run);
}

RE_TEST_CASE_(menu_picture_like_original, true, SLAVEZERO_ORACLE) {
    sz::Menu menu(game_dir);
    // The same way as tools/oracle/scenarios/menu.txt.
    compare(menu, "menu");
    menu.move(320, 285);
    menu.activate();
    compare(menu, "options");
    menu.move(320, 411);
    menu.activate();
    menu.move(320, 130);
    menu.activate();
    compare(menu, "difficulty");
    menu.move(320, 411);
    menu.activate();
    menu.move(320, 335);
    menu.activate();
    compare(menu, "quit");
}

// Every section the game folder has can be reached, and without "Cheats" there is no teleporter.
RE_TEST_DATA(internal_menu_teleports) {
    const std::vector<sz::MissionEntry> missions = sz::missions_of(game_dir);
    size_t sections = 0;
    for (const sz::MissionEntry& mission : missions) sections += mission.sections.size();
    check(missions.size() == 14 && sections == 36,
          std::to_string(missions.size()) + " missions, " + std::to_string(sections) + " sections");
    check(missions[5].title == "Escort Run" && missions[5].sections == "a", "mission 6 has one section");

    sz::Menu host(game_dir);
    const auto press = [](sz::InternalMenu& menu, int key) {
        menu.input({sz::Input::Kind::Key, 0, 0, key});
        menu.input({sz::Input::Kind::KeyUp, 0, 0, key});
    };
    constexpr int kF10 = 0x79;
    sz::InternalMenu plain(host, game_dir);
    check(!plain.input({sz::Input::Kind::Key, 0, 0, VK_UP}), "closed it takes no keys");
    press(plain, kF10);
    press(plain, VK_PRIOR);
    check(plain.selected().rfind("Controls ", 0) == 0, "the last tab without cheats: " + plain.selected());

    // The performance display has its two rows at the end of the picture tab.
    press(plain, VK_NEXT);
    press(plain, VK_NEXT);
    press(plain, VK_UP);
    press(plain, VK_RIGHT);
    press(plain, VK_UP);
    press(plain, VK_RIGHT);
    check(host.settings().performance_display == "small" && host.settings().performance_corner == "bottom_left",
          "changed: " + plain.selected() + ", corner " + host.settings().performance_corner);

    sz::Settings settings;
    settings.cheats = true;
    settings.menu_key = 2;
    host.set_settings(settings);
    sz::InternalMenu menu(host, game_dir);
    press(menu, kF10);
    check(!menu.is_open(), "another key was chosen");
    press(menu, kF10 - 8);
    press(menu, VK_PRIOR);
    std::set<std::string> reached;
    for (size_t mission = 0; mission < missions.size(); ++mission) {
        for (int section = 0; section < 3; ++section) {
            press(menu, VK_UP);  // from the first row to the last
            press(menu, VK_RETURN);
            reached.insert(menu.take_destination());
            check(!menu.is_open(), "gone after a jump");
            press(menu, kF10 - 8);
            press(menu, VK_UP);
            press(menu, VK_UP);
            press(menu, VK_RIGHT);
            press(menu, VK_UP);
        }
        press(menu, VK_RIGHT);
    }
    check(reached.size() == sections, "destinations: " + std::to_string(reached.size()));
    check(menu.take_destination().empty(), "each only once");

    // Pictures of every tab for the eye, as in a mission.
    menu.set_saves(sz::SavedTitles{{"COMM TOWER A 12/30/26 9:15.00PM", "LOWER CITY B 12/30/26 9:48.12PM"},
                                   "LAB ATTACK A 12/30/26 10:05.41PM",
                                   true});
    sz::Image picture;
    picture.width = 854;
    picture.height = 480;
    for (int tab = 0; tab < 6; ++tab) {
        picture.pixels.assign(static_cast<size_t>(854) * 480, 0x203040);
        menu.draw(picture);
        const std::string path = sz::exe_folder() + "internal-menu-" + std::to_string(tab) + ".bmp";
        check(sz::write_bmp({path.begin(), path.end()}, 854, 480, picture.pixels.data()), "picture");
        press(menu, VK_NEXT);
    }
}

// The tab "Saves" is there while a mission runs; its rows report what the program is to save or load.
RE_TEST_DATA(internal_menu_saves_and_loads) {
    constexpr int kF10 = 0x79;
    sz::Menu host(game_dir);
    sz::InternalMenu menu(host, game_dir);
    const auto press = [&](int key) {
        menu.input({sz::Input::Kind::Key, 0, 0, key});
        menu.input({sz::Input::Kind::KeyUp, 0, 0, key});
    };
    const auto at = [&](const std::string& row, const char* what) {
        check(menu.selected() == row, std::string(what) + ": expected " + row + ", got " + menu.selected());
    };
    const auto chosen = [&](sz::Pick pick, int slot, const char* what) {
        press(VK_RETURN);
        check(!menu.is_open() && menu.take_pick() == pick && menu.slot() == slot, what);
        check(menu.take_pick() == sz::Pick::None, std::string(what) + ", once");
        press(kF10);
    };
    press(kF10);
    press(VK_PRIOR);
    at("Controls invert_mouse off", "no saves without a mission");

    menu.set_saves(sz::SavedTitles{{"A", "B"}, "C", true});
    at("Controls invert_mouse off", "open and where it was");
    press(VK_NEXT);
    press(VK_PRIOR);
    press(VK_NEXT);
    press(VK_PRIOR);
    at("Controls invert_mouse off", "still there");
    press(VK_NEXT);
    at("Saves quick_save", "behind the controls");
    chosen(sz::Pick::Save, -1, "quick save");
    press(VK_DOWN);
    at("Saves quick_load", "quick load");
    chosen(sz::Pick::Load, -1, "quick load");
    press(VK_DOWN);
    press(VK_DOWN);
    at("Saves slot 2", "a row for each slot");
    chosen(sz::Pick::Load, 1, "the second slot");
    press(VK_DOWN);
    at("Saves quick_save", "no more rows");

    menu.set_saves(sz::SavedTitles{{"A"}, "C", false});
    at("Saves quick_load", "nothing can be saved: that row is skipped");
    menu.set_saves(sz::SavedTitles{{"A"}, {}, false});
    at("Saves slot 1", "and that of a quick save that is not there");
    menu.set_saves(sz::SavedTitles{});
    press(VK_RETURN);
    check(menu.is_open() && menu.take_pick() == sz::Pick::None, "nothing to choose at all");

    // As many as there can be: the last ones fit into the picture.
    menu.set_saves(sz::SavedTitles{std::vector<std::string>(99, "COMM TOWER A 12/30/26 9:15.00PM"), "C", true});
    press(VK_UP);
    at("Saves slot 99", "the last of all slots");
    sz::Image picture;
    picture.width = sz::Menu::kWidth;
    picture.height = sz::Menu::kHeight;
    picture.pixels.assign(static_cast<size_t>(picture.width) * picture.height, 0x203040);
    menu.draw(picture);
    const std::string path = sz::exe_folder() + "internal-menu-full.bmp";
    check(sz::write_bmp({path.begin(), path.end()}, picture.width, picture.height, picture.pixels.data()), "picture");
    menu.input({sz::Input::Kind::Click, 320, 410, 0});
    check(!menu.is_open() && menu.take_pick() == sz::Pick::Load && menu.slot() == 98, "its row can be clicked");
    menu.set_saves({});
    press(kF10);
    at("Game skip_movies on", "the mission is over: the tab is gone");
}
