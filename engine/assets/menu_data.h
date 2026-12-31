// The files the main menu is built from: .tex pictures, .dat tables and the font table
// (docs/exploration.md). All readers throw std::runtime_error on data they do not understand.
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace sz {

// How a surface with this texture is drawn. 0x4 asks for adding, the original's Direct3D driver blends it by alpha.
// 0x40 halves the opacity only while "Use True Color Textures" is off: with it on, as shipped, loading clears the flag.
// 0x20: there is a relief to it, see scene/relief.h.
constexpr uint32_t kTexAlpha = 0x1, kTexAdditive = 0x4, kTexBump = 0x20;

struct Texture {
    int width = 0, height = 0;
    std::vector<uint32_t> pixels;   // 0xAARRGGBB, rows from the top
    uint32_t flags = 0;             // of the .tex file, see kTex...
    int frames = 1;                 // of the .tex file, above 1: animated
    std::vector<uint32_t> smaller;  // the smaller levels of the file behind each other, the largest first
    int levels = 1;                 // of them and `pixels` together
};

// Section name to key to value, texts in Latin-1.
using Dat = std::map<std::string, std::map<std::string, std::string>>;

struct Glyph {
    int x = 0, y = 0, width = 0;  // width 0: no picture for this character
};

struct Font {
    int height = 0, space = 0;  // texels
    Glyph glyphs[256];
};

// One frame of a .tex file, the first by default: 32 bit BGRA, 16 bit ARGB1555 or 8 bit grey.
Texture read_tex(const std::vector<uint8_t>& data, int frame = 0);
Dat read_dat(const std::vector<uint8_t>& data);
// A number in a text of the game (a table, an event), as atof() reads it, but never more than a count or a time in
// ticks can hold; what is no number: 0.
float text_number(const char* text);
inline float text_number(const std::string& text) {
    return text_number(text.c_str());
}
// The number something waits for or sends, as a table has it: nothing below 0.
inline uint32_t trigger_number(float value) {
    return value > 0 ? static_cast<uint32_t>(value) : 0;
}
Font read_font(const std::vector<uint8_t>& text);

}  // namespace sz
