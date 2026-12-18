#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "assets/chunks.h"
#include "assets/zip.h"
#include "re/test.h"

using re::test::check;

namespace {

// Written by Python's zipfile: a stored "a.txt", a deflated "dir/b.txt", an empty "empty" and a comment.
const uint8_t kZip[] = {
    0x50, 0x4b, 0x03, 0x04, 0x14, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x21, 0x00, 0x86, 0xa6, 0x10, 0x36, 0x05,
    0x00, 0x00, 0x00, 0x05, 0x00, 0x00, 0x00, 0x05, 0x00, 0x00, 0x00, 0x61, 0x2e, 0x74, 0x78, 0x74, 0x68, 0x65, 0x6c,
    0x6c, 0x6f, 0x50, 0x4b, 0x03, 0x04, 0x14, 0x00, 0x00, 0x00, 0x08, 0x00, 0x00, 0x00, 0x21, 0x00, 0x79, 0x9c, 0x96,
    0xa0, 0x10, 0x00, 0x00, 0x00, 0xdc, 0x00, 0x00, 0x00, 0x09, 0x00, 0x00, 0x00, 0x64, 0x69, 0x72, 0x2f, 0x62, 0x2e,
    0x74, 0x78, 0x74, 0x2b, 0xce, 0x49, 0x2c, 0x4b, 0x55, 0xa8, 0x4a, 0x2d, 0xca, 0x57, 0x28, 0x1e, 0x6e, 0x4c, 0x00,
    0x50, 0x4b, 0x03, 0x04, 0x14, 0x00, 0x00, 0x00, 0x08, 0x00, 0x00, 0x00, 0x21, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05, 0x00, 0x00, 0x00, 0x65, 0x6d, 0x70, 0x74, 0x79, 0x03, 0x00, 0x50,
    0x4b, 0x01, 0x02, 0x14, 0x00, 0x14, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x21, 0x00, 0x86, 0xa6, 0x10, 0x36,
    0x05, 0x00, 0x00, 0x00, 0x05, 0x00, 0x00, 0x00, 0x05, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x80, 0x01, 0x00, 0x00, 0x00, 0x00, 0x61, 0x2e, 0x74, 0x78, 0x74, 0x50, 0x4b, 0x01, 0x02, 0x14, 0x00, 0x14,
    0x00, 0x00, 0x00, 0x08, 0x00, 0x00, 0x00, 0x21, 0x00, 0x79, 0x9c, 0x96, 0xa0, 0x10, 0x00, 0x00, 0x00, 0xdc, 0x00,
    0x00, 0x00, 0x09, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x01, 0x28, 0x00, 0x00,
    0x00, 0x64, 0x69, 0x72, 0x2f, 0x62, 0x2e, 0x74, 0x78, 0x74, 0x50, 0x4b, 0x01, 0x02, 0x14, 0x00, 0x14, 0x00, 0x00,
    0x00, 0x08, 0x00, 0x00, 0x00, 0x21, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x05, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x01, 0x5f, 0x00, 0x00, 0x00, 0x65,
    0x6d, 0x70, 0x74, 0x79, 0x50, 0x4b, 0x05, 0x06, 0x00, 0x00, 0x00, 0x00, 0x03, 0x00, 0x03, 0x00, 0x9d, 0x00, 0x00,
    0x00, 0x84, 0x00, 0x00, 0x00, 0x04, 0x00, 0x6e, 0x6f, 0x74, 0x65,
};

std::string temp_file(const std::vector<uint8_t>& content) {
    char dir[MAX_PATH] = {};
    GetTempPathA(MAX_PATH, dir);  // the test frame points it next to the exe
    const std::string path = std::string(dir) + "slavezero_test.zip";
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(content.data()), static_cast<std::streamsize>(content.size()));
    return path;
}

template <class F>
bool throws(F&& f) {
    try {
        f();
    } catch (const std::runtime_error&) {
        return true;
    }
    return false;
}

void read_all(const std::vector<uint8_t>& zip) {
    sz::ZipArchive archive(temp_file(zip));
    for (const sz::ZipEntry& entry : archive.entries()) archive.read(entry);
}

std::vector<std::string> find_zips(const std::string& folder) {
    std::vector<std::string> out;
    WIN32_FIND_DATAA found;
    const HANDLE search = FindFirstFileA((folder + "/*.zip").c_str(), &found);
    if (search == INVALID_HANDLE_VALUE) return out;
    do {
        out.push_back(folder + "/" + found.cFileName);
    } while (FindNextFileA(search, &found));
    FindClose(search);
    std::sort(out.begin(), out.end());
    return out;
}

bool chunked(const std::string& name) {
    const size_t dot = name.find_last_of('.');
    if (dot == std::string::npos) return false;
    const char* suffix = name.c_str() + dot;
    return lstrcmpiA(suffix, ".con") == 0 || lstrcmpiA(suffix, ".reg") == 0 || lstrcmpiA(suffix, ".bp") == 0;
}

}  // namespace

RE_TEST(assets_zip_stored_and_deflated) {
    const std::vector<uint8_t> zip(std::begin(kZip), std::end(kZip));
    sz::ZipArchive archive(temp_file(zip));
    const auto& entries = archive.entries();
    check(entries.size() == 3, "three entries");
    if (entries.size() != 3) return;
    const auto a = archive.read(entries[0]);
    check(entries[0].name == "a.txt" && std::string(a.begin(), a.end()) == "hello", "stored entry");
    std::string expected;
    for (int i = 0; i < 20; ++i) expected += "slave zero ";
    const auto b = archive.read(entries[1]);
    check(entries[1].name == "dir/b.txt" && std::string(b.begin(), b.end()) == expected, "deflated entry");
    check(archive.read(entries[2]).empty(), "empty entry");
}

RE_TEST(assets_zip_rejects_broken_files) {
    const std::vector<uint8_t> zip(std::begin(kZip), std::end(kZip));
    check(throws([&] { read_all({1, 2, 3}); }), "too short");
    check(throws([&] { read_all(std::vector<uint8_t>(zip.begin() + 50, zip.end())); }), "front cut off");
    std::vector<uint8_t> flipped = zip;
    flipped[35] ^= 1;  // first byte of "hello"
    check(throws([&] { read_all(flipped); }), "content does not match the CRC");
    std::vector<uint8_t> garbled = zip;
    garbled[79] ^= 0xFF;  // first byte of the deflate stream
    check(throws([&] { read_all(garbled); }), "broken deflate data");
}

RE_TEST(assets_chunks) {
    const std::vector<uint8_t> two = {'C', 'H', 'C', 'H', 13, 0, 0, 0, 100, 0, 0, 0, 7,
                                      'C', 'H', 'C', 'H', 12, 0, 0, 0, 101, 0, 0, 0};
    const auto chunks = sz::read_chunks(two);
    check(chunks.size() == 2 && chunks[0].type == 100 && chunks[0].size == 13 && chunks[1].type == 101 &&
              chunks[1].offset == 13,
          "two chunks");
    auto bad = two;
    bad[4] = 200;
    check(throws([&] { sz::read_chunks(bad); }), "size beyond the end");
    bad[4] = 4;
    check(throws([&] { sz::read_chunks(bad); }), "size smaller than the header");
    check(throws([&] { sz::read_chunks({'C', 'H', 'C', 'H', 1}); }), "cut header");
}

RE_TEST_DATA(assets_missions_all) {
    const auto archives = find_zips(game_dir + "/Missions");
    check(archives.size() == 51, "51 mission archives, found " + std::to_string(archives.size()));
    long long entries = 0, containers = 0, failed = 0;
    for (const std::string& path : archives) {
        try {
            sz::ZipArchive archive(path);
            for (const sz::ZipEntry& entry : archive.entries()) {
                const auto data = archive.read(entry);
                ++entries;
                if (chunked(entry.name)) {
                    sz::read_chunks(data);
                    ++containers;
                }
            }
        } catch (const std::exception& error) {
            check(false, path + ": " + error.what());
            ++failed;
        }
    }
    check(failed == 0 && containers > 0,
          "read " + std::to_string(entries) + " entries, " + std::to_string(containers) + " chunk containers");
    re::test::progress("mission_archives", static_cast<long long>(archives.size()) - failed, 51);
}
