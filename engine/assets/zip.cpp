#include <re/ci_path.h>

#include "assets/zip.h"

#include <zlib.h>

#include <algorithm>
#include <cctype>
#include <iterator>
#include <stdexcept>

#include "assets/bytes.h"
#include "platform/system.h"

namespace sz {
namespace {

constexpr uint32_t kEndSignature = 0x06054b50, kCentralSignature = 0x02014b50, kLocalSignature = 0x04034b50;
constexpr size_t kEndSize = 22, kCentralSize = 46, kLocalSize = 30, kMaxComment = 0xFFFF;
constexpr uint16_t kStored = 0, kDeflated = 8;
constexpr uint32_t kMaxEntry = 256u << 20;  // far above any file of the game, stops a broken size field
constexpr uint64_t kMostDeflate = 1032;     // the most bytes one byte of a deflate stream can stand for

std::vector<uint8_t> inflate_raw(const std::vector<uint8_t>& packed, size_t size) {
    std::vector<uint8_t> out(size);
    z_stream stream = {};
    if (inflateInit2(&stream, -MAX_WBITS) != Z_OK) throw std::runtime_error("inflate init failed");
    uint8_t none = 0;  // zlib wants a valid pointer even for an empty entry
    stream.next_in = const_cast<Bytef*>(packed.data());
    stream.avail_in = static_cast<uInt>(packed.size());
    stream.next_out = out.empty() ? &none : out.data();
    stream.avail_out = static_cast<uInt>(out.size());
    const int result = inflate(&stream, Z_FINISH);
    const bool complete = result == Z_STREAM_END && stream.total_out == size;
    inflateEnd(&stream);
    if (!complete) throw std::runtime_error("broken deflate data");
    return out;
}

}  // namespace

ZipArchive::ZipArchive(const std::string& path) : path_(path), file_(stream_name(re::ci_path(path)), std::ios::binary) {
    if (!file_) throw std::runtime_error("cannot open " + path);
    file_.seekg(0, std::ios::end);
    length_ = static_cast<uint64_t>(file_.tellg());
    if (length_ < kEndSize) throw std::runtime_error("not a ZIP file: " + path);

    // The end record sits at the very end, followed only by a comment.
    const size_t tail_size = static_cast<size_t>(std::min<uint64_t>(length_, kEndSize + kMaxComment));
    const std::vector<uint8_t> tail = bytes(length_ - tail_size, tail_size);
    size_t end = tail_size - kEndSize;
    while (u32(&tail[end]) != kEndSignature) {
        if (end == 0) throw std::runtime_error("not a ZIP file: " + path);
        --end;
    }
    const uint16_t count = u16(&tail[end + 10]);
    const uint32_t directory_size = u32(&tail[end + 12]), directory_at = u32(&tail[end + 16]);
    const std::vector<uint8_t> directory = bytes(directory_at, directory_size);

    size_t at = 0;
    entries_.reserve(count);
    for (uint16_t i = 0; i < count; ++i) {
        if (at + kCentralSize > directory.size() || u32(&directory[at]) != kCentralSignature)
            throw std::runtime_error("broken ZIP directory: " + path);
        const uint8_t* p = &directory[at];
        const size_t name = u16(p + 28), extra = u16(p + 30), comment = u16(p + 32);
        if (at + kCentralSize + name > directory.size()) throw std::runtime_error("broken ZIP directory: " + path);
        ZipEntry entry;
        entry.method = u16(p + 10);
        entry.crc = u32(p + 16);
        entry.packed = u32(p + 20);
        entry.size = u32(p + 24);
        entry.header = u32(p + 42);
        entry.name.assign(reinterpret_cast<const char*>(p + kCentralSize), name);
        entries_.push_back(std::move(entry));
        at += kCentralSize + name + extra + comment;
    }
}

std::vector<uint8_t> ZipArchive::bytes(uint64_t at, size_t count) {
    if (at > length_ || count > length_ - at) throw std::runtime_error("truncated ZIP file: " + path_);
    std::vector<uint8_t> out(count);
    file_.clear();
    file_.seekg(static_cast<std::streamoff>(at));
    if (count && !file_.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(count)))
        throw std::runtime_error("cannot read " + path_);
    return out;
}

uint64_t ZipArchive::data_at(const ZipEntry& entry, const std::string& where) {
    const std::vector<uint8_t> local = bytes(entry.header, kLocalSize);
    if (u32(local.data()) != kLocalSignature) throw std::runtime_error("broken ZIP entry " + where);
    if (entry.packed > kMaxEntry || entry.size > kMaxEntry || entry.size > (entry.packed + 1) * kMostDeflate)
        throw std::runtime_error("oversized entry " + where);
    // Name and extra field of the local header can differ in length from the central directory.
    return uint64_t{entry.header} + kLocalSize + u16(&local[26]) + u16(&local[28]);
}

std::vector<uint8_t> ZipArchive::read_start(const ZipEntry& entry, size_t count) {
    if (entry.method != kStored) {
        std::vector<uint8_t> data = read(entry);
        data.resize(std::min(count, data.size()));
        return data;
    }
    const std::string where = path_ + ": " + entry.name;
    const uint64_t at = data_at(entry, where);
    if (entry.packed != entry.size) throw std::runtime_error("unsupported ZIP entry " + where);
    return bytes(at, std::min<size_t>(count, entry.size));
}

std::vector<uint8_t> ZipArchive::read(const ZipEntry& entry) {
    const std::string where = path_ + ": " + entry.name;
    std::vector<uint8_t> data = bytes(data_at(entry, where), entry.packed);
    if (entry.method == kDeflated)
        data = inflate_raw(data, entry.size);
    else if (entry.method != kStored || entry.packed != entry.size)
        throw std::runtime_error("unsupported ZIP entry " + where);
    const uLong crc = crc32(crc32(0, nullptr, 0), data.data(), static_cast<uInt>(data.size()));
    if (!data.empty() && crc != entry.crc) throw std::runtime_error("CRC mismatch in " + where);
    return data;
}

const ZipEntry* ZipArchive::find(const std::string& name) const {
    for (const ZipEntry& entry : entries_)
        if (entry.name == name) return &entry;
    // As the original: a script's "i_hud_boss2" is the file i_hud_Boss2.tex.
    const auto same = [](char a, char b) {
        return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
    };
    for (const ZipEntry& entry : entries_)
        if (std::equal(entry.name.begin(), entry.name.end(), name.begin(), name.end(), same)) return &entry;
    return nullptr;
}

std::vector<uint8_t> ZipArchive::read(const std::string& name) {
    if (const ZipEntry* entry = find(name)) return read(*entry);
    throw std::runtime_error("missing in the game data: " + name);
}

std::vector<uint8_t> read_file(const std::string& path) {
    std::ifstream in(stream_name(re::ci_path(path)), std::ios::binary);
    if (!in) throw std::runtime_error("cannot open " + path);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

}  // namespace sz
