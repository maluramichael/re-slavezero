// Chunk container of .con, .reg and .bp files: "CHCH", u32 size, u32 type, size counting the whole chunk
// (docs/exploration.md). Same check as tools/formats.py.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace sz {

struct Chunk {
    uint32_t type;
    size_t offset;  // of the header
    size_t size;    // header included
};

// Top level chunks; throws std::runtime_error if they do not cover the data exactly.
std::vector<Chunk> read_chunks(const std::vector<uint8_t>& data);

}  // namespace sz
