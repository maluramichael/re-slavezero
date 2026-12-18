// Little-endian fields of the file formats, readable at any alignment.
#pragma once
#include <cstdint>

namespace sz {

inline uint16_t u16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0] | p[1] << 8);
}
inline uint32_t u32(const uint8_t* p) {
    return uint32_t{u16(p)} | uint32_t{u16(p + 2)} << 16;
}

}  // namespace sz
