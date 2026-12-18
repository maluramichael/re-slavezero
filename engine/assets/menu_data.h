// The files the main menu is built from: .tex pictures, .dat tables, the font table and object positions in .reg
// (docs/exploration.md). All readers throw std::runtime_error on data they do not understand.
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace sz {

struct Texture {
    int width = 0, height = 0;
    std::vector<uint32_t> pixels;  // 0xAARRGGBB, rows from the top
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

struct Position {
    float x = 0, y = 0, z = 0;
};

// First frame of a .tex file, 32 bit BGRA or 16 bit ARGB1555.
Texture read_tex(const std::vector<uint8_t>& data);
Dat read_dat(const std::vector<uint8_t>& data);
Font read_font(const std::vector<uint8_t>& text);
// Where the object of this name stands in a .reg file.
Position object_position(const std::vector<uint8_t>& reg, const std::string& name);

}  // namespace sz
