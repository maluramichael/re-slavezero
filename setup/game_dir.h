// What re-slavezero-setup knows about folders, without a window, so that tests have it.
#pragma once
#include <functional>
#include <string>
#include <vector>

namespace sz::setup {

// The first file of the game that `dir` lacks or holds empty, relative to it; empty: all there.
std::wstring missing_file(const std::wstring& dir);
// The music and speech archives that are not there. The game runs without them, silently in that part.
std::wstring missing_sound(const std::wstring& dir);
// Where an installed game may lie: GOG, Steam, the default folder of the CD's installer.
std::vector<std::wstring> likely_game_dirs();
// A target of the setup must be a full path (C:\... or \\server\...): a relative one would hang on where it was
// started.
bool is_full_path(const std::wstring& path);
// The setup never installs there: the original SlaveZero.exe would be overwritten, names ignore the case on Windows.
bool holds_a_game(const std::wstring& dir);

// The CD (or its mounted image) holds the game unpacked, but with music and speech in folders of their own. The
// GameData folder of the disc `dir` is, or whose COMMON folder it is; empty: no disc.
std::wstring disc_data(const std::wstring& dir);

struct Language {
    const wchar_t* key;       // of /lang
    const wchar_t* name;      // in the window
    const wchar_t* folder;    // below GameData
    const wchar_t* speech;    // in <folder>\data
    const wchar_t* prologue;  // in COMMON, the text of the intro
    const wchar_t* credits;   // there too, that of the end
    unsigned short windows;   // primary language id
};
extern const Language kLanguages[5];  // English first
// Those whose speech lies in the GameData folder `data`, as indexes of kLanguages.
std::vector<int> disc_languages(const std::wstring& data);

// Told after each step how many of all bytes are there; false ends the copy.
using Progress = std::function<bool(unsigned long long done, unsigned long long total)>;
// Makes the folder `target` of the disc's GameData `data` as the game's installer would: Data, Missions, music, the
// speech and the prologue of `language` under their names on the disc, and szOptions.ini with that language. A list
// of the copied files stays in `target`; what only an older copy had goes.
// Empty: done. Else what stood in the way.
std::wstring copy_disc(const std::wstring& data, int language, const std::wstring& target, const Progress& progress);
// Takes away what copy_disc made, and the folders if nothing else lies in them.
void remove_disc_copy(const std::wstring& target);
// True if `target` is missing or ours, so that copy_disc may write into it.
bool may_copy_to(const std::wstring& target);

}  // namespace sz::setup
