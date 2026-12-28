// The language of the installation, as the original picks it: szOptions.ini [Localization] Version of the game folder,
// 0 English, 1 German, 2 French, 3 Italian, 4 Spanish (slavezero.exe 0x0040b530). It selects the strings table
// (0x00407870), the speech archive (0x004080e0) and the text of the prologue (wHud.dll 0x10002920). The original also
// has textures of each language (0x0043bcc0, suffix _ge and so on): only for screens this engine does not draw.
#pragma once
#include <map>
#include <string>

namespace sz {

// 0 to 4; English without the line or with another number.
int language_of(const std::string& game);
// The texts of strings.dat (section English), with those of the language over them where its table has them. Their
// keys are spelled as in strings.dat. Latin-1. Throws std::runtime_error without strings.dat.
std::map<std::string, std::string> game_texts(const std::string& game);
// The path of the speech archive: the language's, else vo.zip, else another language's. Without any: that of vo.zip.
std::string speech_archive(const std::string& game);
// The path of the prologue's text: the language's file if it is there, else prologue.txt.
std::string prologue_file(const std::string& game);
// Likewise that of the end credits, credits.txt.
std::string credits_file(const std::string& game);
// Words of this engine's menu, which the original's tables do not have: `english` in the language, in the Latin-1 of
// the game's font; as it is where there is none.
std::string own_word(int language, const std::string& english);

}  // namespace sz
