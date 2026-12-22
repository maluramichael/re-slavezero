// What re-slavezero-setup knows about folders, without a window, so that tests have it.
#pragma once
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

}  // namespace sz::setup
