#include "assets/chunks.h"

#include <cstring>
#include <stdexcept>
#include <string>

#include "assets/bytes.h"

namespace sz {

std::vector<Chunk> read_chunks(const std::vector<uint8_t>& data) {
    constexpr size_t kHeader = 12;
    std::vector<Chunk> out;
    for (size_t at = 0; at < data.size();) {
        const size_t left = data.size() - at;
        if (left < kHeader || std::memcmp(&data[at], "CHCH", 4) != 0)
            throw std::runtime_error("no chunk at " + std::to_string(at));
        const size_t size = u32(&data[at + 4]);
        if (size < kHeader || size > left)
            throw std::runtime_error("bad chunk size " + std::to_string(size) + " at " + std::to_string(at));
        out.push_back({u32(&data[at + 8]), at, size});
        at += size;
    }
    return out;
}

}  // namespace sz
