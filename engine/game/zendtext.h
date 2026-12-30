// The script zEndText: the words of the screen after a mission, from the Strings.dat of the installation.
#pragma once
#include <map>
#include <string>
#include <vector>

namespace sz {

// The lines for the mission `level` ("m01_b"): its place in the game, how it went, and the text to it broken into lines
// of at most `width` letters. `texts` is game_texts() of assets/language.h.
std::vector<std::string> end_text(const std::map<std::string, std::string>& texts, const std::string& level, bool won,
                                  size_t width = 40);

}  // namespace sz
