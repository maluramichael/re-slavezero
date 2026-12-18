#include "assets/menu_data.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <stdexcept>

#include "assets/bytes.h"

namespace sz {

Texture read_tex(const std::vector<uint8_t>& data) {
    constexpr size_t kHeader = 16;
    constexpr uint32_t k1555 = 0x80, k8888 = 0x200, kMaxSide = 2048;
    if (data.size() < kHeader) throw std::runtime_error("truncated .tex");
    const uint32_t width = u32(&data[0]), height = u32(&data[4]), flags = u32(&data[12]);
    const size_t bytes = (flags & k8888) ? 4 : (flags & k1555) ? 2 : 0;
    if (!bytes) throw std::runtime_error("unknown .tex pixel format");
    if (!width || !height || width > kMaxSide || height > kMaxSide || data.size() - kHeader < width * height * bytes)
        throw std::runtime_error("broken .tex size");
    Texture out;
    out.width = static_cast<int>(width);
    out.height = static_cast<int>(height);
    out.pixels.resize(static_cast<size_t>(width) * height);
    for (uint32_t row = 0; row < height; ++row) {
        const uint8_t* from = &data[kHeader + static_cast<size_t>(height - 1 - row) * width * bytes];  // bottom first
        uint32_t* to = &out.pixels[static_cast<size_t>(row) * width];
        for (uint32_t col = 0; col < width; ++col) {
            if (bytes == 4) {
                to[col] = u32(from + col * 4);
            } else {
                const uint32_t v = u16(from + col * 2);
                const auto wide = [](uint32_t five) { return five << 3 | five >> 2; };
                to[col] = ((v & 0x8000) ? 0xFF000000u : 0u) | wide(v >> 10 & 31) << 16 | wide(v >> 5 & 31) << 8 |
                          wide(v & 31);
            }
        }
    }
    return out;
}

Dat read_dat(const std::vector<uint8_t>& data) {
    constexpr size_t kHeader = 28;
    constexpr uint32_t kSection = 1, kEntry = 2;
    if (data.size() < kHeader || u32(&data[8]) != 16) throw std::runtime_error("not a .dat file");
    Dat out;
    std::string section;
    size_t at = kHeader;
    // The stored lengths count the closing zero byte.
    const auto text = [&](size_t length) {
        if (!length || length > data.size() - at || data[at + length - 1] != 0)
            throw std::runtime_error("broken .dat string");
        const std::string value(reinterpret_cast<const char*>(&data[at]), length - 1);
        at += length;
        return value;
    };
    while (at < data.size()) {
        if (data.size() - at < 12) throw std::runtime_error("truncated .dat record");
        const uint32_t kind = u32(&data[at]), first = u32(&data[at + 4]), second = u32(&data[at + 8]);
        at += 12;
        if (kind == kSection) {
            section = text(first);
        } else if (kind == kEntry) {
            const std::string key = text(first);
            out[section][key] = text(second);
        } else {
            throw std::runtime_error("unknown .dat record");
        }
    }
    return out;
}

Font read_font(const std::vector<uint8_t>& text) {
    Font font;
    size_t at = 0;
    int number = 0;
    while (at < text.size()) {
        const auto end = std::find(text.begin() + at, text.end(), '\n');
        std::string line(text.begin() + at, end);
        at = static_cast<size_t>(end - text.begin()) + 1;
        if (number == 0) {
            sscanf_s(line.c_str(), "%d", &font.height);
        } else if (number == 1) {
            sscanf_s(line.c_str(), "%d", &font.space);
        } else if (!line.empty()) {
            // "<character> <x> <y> <width>"; lines starting with '#' without three numbers are commands.
            Glyph glyph;
            if (sscanf_s(line.c_str() + 1, "%d %d %d", &glyph.x, &glyph.y, &glyph.width) == 3)
                font.glyphs[static_cast<uint8_t>(line[0])] = glyph;
        }
        ++number;
    }
    if (font.height <= 0 || font.space <= 0) throw std::runtime_error("broken font table");
    return font;
}

Position object_position(const std::vector<uint8_t>& reg, const std::string& name) {
    // Object record: u32 5, char name[32], float matrix[4][4] with the position in its last row.
    constexpr size_t kName = 32, kRecord = 4 + kName + 64, kAt = 4 + kName + 48;
    if (name.size() >= kName) throw std::runtime_error("object name too long: " + name);
    uint8_t key[4 + kName] = {5};
    std::copy(name.begin(), name.end(), key + 4);
    const auto found = std::search(reg.begin(), reg.end(), std::begin(key), std::end(key));
    if (static_cast<size_t>(reg.end() - found) < kRecord) throw std::runtime_error("object missing: " + name);
    Position out;
    std::memcpy(&out, &*found + kAt, sizeof(out));
    return out;
}

}  // namespace sz
