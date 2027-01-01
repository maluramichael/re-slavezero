// Reader for the game's ZIP archives: stored and deflated entries, no ZIP64, no encryption.
#pragma once
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <string>
#include <vector>

namespace sz {

struct ZipEntry {
    std::string name;
    uint32_t crc = 0;
    uint32_t packed = 0;
    uint32_t size = 0;
    uint32_t header = 0;  // offset of the local header
    uint16_t method = 0;
};

// Throws std::runtime_error on anything it cannot read.
class ZipArchive {
public:
    explicit ZipArchive(const std::string& path);

    const std::vector<ZipEntry>& entries() const { return entries_; }
    // Unpacked content, checked against the stored CRC.
    std::vector<uint8_t> read(const ZipEntry& entry);
    // The first `count` bytes, fewer if the entry is shorter. A stored entry is read only that far, so without the
    // CRC check, which needs all of it.
    std::vector<uint8_t> read_start(const ZipEntry& entry, size_t count);
    // The entry of this name, else one that differs only in case; nullptr: none.
    const ZipEntry* find(const std::string& name) const;
    std::vector<uint8_t> read(const std::string& name);

private:
    std::vector<uint8_t> bytes(uint64_t at, size_t count);
    uint64_t data_at(const ZipEntry& entry, const std::string& where);

    std::string path_;
    std::ifstream file_;
    uint64_t length_ = 0;
    std::vector<ZipEntry> entries_;
};

// A file lying loose on the disk. Throws std::runtime_error.
std::vector<uint8_t> read_file(const std::string& path);

}  // namespace sz
