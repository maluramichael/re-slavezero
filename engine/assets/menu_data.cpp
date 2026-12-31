#include "assets/menu_data.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <stdexcept>

#include "assets/bytes.h"

namespace sz {

Texture read_tex(const std::vector<uint8_t>& data, int frame) {
    constexpr size_t kHeader = 16;
    constexpr uint32_t k1555 = 0x80, k8888 = 0x200, kGrey = 0x800, kMips = 0x8, kMaxSide = 2048, kMaxFrames = 256;
    if (data.size() < kHeader) throw std::runtime_error("truncated .tex");
    const uint32_t width = u32(&data[0]), height = u32(&data[4]), frames = u32(&data[8]), flags = u32(&data[12]);
    const size_t bytes = (flags & k8888) ? 4 : (flags & k1555) ? 2 : (flags & kGrey) ? 1 : 0;
    if (!bytes) throw std::runtime_error("unknown .tex pixel format");
    if (!width || !height || width > kMaxSide || height > kMaxSide || data.size() - kHeader < width * height * bytes)
        throw std::runtime_error("broken .tex size");
    // The frames follow each other, each with its smaller levels down to 1 x 1 behind it.
    size_t step = width * height * bytes;
    for (uint32_t w = width, h = height; (flags & kMips) && (w > 1 || h > 1);) {
        w = w > 1 ? w / 2 : 1;
        h = h > 1 ? h / 2 : 1;
        step += w * h * bytes;
    }
    // By division: frame * step does not fit 32 bits for large frames.
    if (frame < 0 ||
        (frame > 0 && (static_cast<uint32_t>(frame) >= std::min(frames, kMaxFrames) ||
                       static_cast<size_t>(frame) > (data.size() - kHeader - width * height * bytes) / step)))
        throw std::runtime_error("no such .tex frame");
    Texture out;
    out.width = static_cast<int>(width);
    out.height = static_cast<int>(height);
    out.flags = flags;
    out.frames = static_cast<int>(std::max(1u, std::min(frames, kMaxFrames)));
    // Appends the w x h pixels that lie `at` bytes into the file, their rows bottom first.
    const auto decode = [&](size_t at, uint32_t w, uint32_t h, std::vector<uint32_t>& into) {
        const size_t start = into.size();
        into.resize(start + static_cast<size_t>(w) * h);
        for (uint32_t row = 0; row < h; ++row) {
            const uint8_t* from = &data[at + static_cast<size_t>(h - 1 - row) * w * bytes];
            uint32_t* to = &into[start + static_cast<size_t>(row) * w];
            for (uint32_t col = 0; col < w; ++col) {
                if (bytes == 1) {
                    to[col] = 0xFF000000u | from[col] * 0x010101u;
                } else if (bytes == 4) {
                    to[col] = u32(from + col * 4);
                } else {
                    const uint32_t v = u16(from + col * 2);
                    const auto wide = [](uint32_t five) { return five << 3 | five >> 2; };
                    to[col] = ((v & 0x8000) ? 0xFF000000u : 0u) | wide(v >> 10 & 31) << 16 | wide(v >> 5 & 31) << 8 |
                              wide(v & 31);
                }
            }
        }
    };
    size_t at = kHeader + frame * step;
    decode(at, width, height, out.pixels);
    at += static_cast<size_t>(width) * height * bytes;
    for (uint32_t w = width, h = height; (flags & kMips) && (w > 1 || h > 1);) {
        w = w > 1 ? w / 2 : 1;
        h = h > 1 ? h / 2 : 1;
        if (data.size() - at < static_cast<size_t>(w) * h * bytes) break;  // a file without all its levels
        decode(at, w, h, out.smaller);
        at += static_cast<size_t>(w) * h * bytes;
        ++out.levels;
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

float text_number(const char* text) {
    constexpr double kMost = 1e6;  // the largest of the game's tables are below 1e5
    const double value = std::atof(text);
    return std::isfinite(value) ? static_cast<float>(std::clamp(value, -kMost, kMost)) : 0.0f;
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
            std::sscanf(line.c_str(), "%d", &font.height);
        } else if (number == 1) {
            std::sscanf(line.c_str(), "%d", &font.space);
        } else if (!line.empty()) {
            // "<character> <x> <y> <width>"; lines starting with '#' without three numbers are commands.
            Glyph glyph;
            if (std::sscanf(line.c_str() + 1, "%d %d %d", &glyph.x, &glyph.y, &glyph.width) == 3)
                font.glyphs[static_cast<uint8_t>(line[0])] = glyph;
        }
        ++number;
    }
    // Texels of a texture; the drawing turns sums of them into integers.
    static constexpr int kMostTexels = 4096;
    const auto texels = [](int value) { return value >= 0 && value <= kMostTexels; };
    bool sane = font.height > 0 && texels(font.height) && font.space > 0 && texels(font.space);
    for (const Glyph& glyph : font.glyphs) sane = sane && texels(glyph.x) && texels(glyph.y) && texels(glyph.width);
    if (!sane) throw std::runtime_error("broken font table");
    return font;
}

}  // namespace sz
