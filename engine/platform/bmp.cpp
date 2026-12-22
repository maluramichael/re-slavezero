#include "platform/bmp.h"

#include <cstdio>

#include "platform/system.h"

namespace sz {

bool write_bmp(const std::wstring& path, int width, int height, const uint32_t* pixels) {
    const uint32_t bytes = static_cast<uint32_t>(width) * static_cast<uint32_t>(height) * 4;  // 32 bit per pixel
    uint8_t header[14 + 40] = {'B', 'M'};
    const auto put = [&](size_t at, uint32_t value) {
        for (size_t i = 0; i < 4; ++i) header[at + i] = static_cast<uint8_t>(value >> (8 * i));
    };
    put(2, sizeof(header) + bytes);
    put(10, sizeof(header));
    put(14, 40);
    put(18, static_cast<uint32_t>(width));
    put(22, static_cast<uint32_t>(-height));  // rows from the top
    put(26, 1 | 32 << 16);                    // one plane, bits per pixel
    FILE* out = create_file(path);
    if (!out) return false;
    const bool written =
        std::fwrite(header, sizeof(header), 1, out) == 1 && std::fwrite(pixels, 1, bytes, out) == bytes;
    return std::fclose(out) == 0 && written;
}

}  // namespace sz
