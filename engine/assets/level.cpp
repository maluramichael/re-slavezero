#include "assets/level.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <stdexcept>

#include "assets/bytes.h"

namespace sz {
namespace {

// Both files are made of records: u32 type, u32 size, payload.
struct Record {
    uint32_t type = 0;
    const uint8_t* data = nullptr;
    size_t size = 0;
};

std::vector<Record> records(const uint8_t* data, size_t size) {
    std::vector<Record> out;
    for (size_t at = 0; at < size;) {
        if (size - at < 8 || u32(data + at + 4) > size - at - 8) throw std::runtime_error("broken level record");
        out.push_back({u32(data + at), data + at + 8, u32(data + at + 4)});
        at += 8 + out.back().size;
    }
    return out;
}

float f32(const uint8_t* at) {
    float value;
    std::memcpy(&value, at, sizeof(value));
    return value;
}

Vec3 vec3(const uint8_t* at) {
    return {f32(at), f32(at + 4), f32(at + 8)};
}

Matrix matrix(const uint8_t* at) {
    Matrix out;
    std::memcpy(out.m, at, sizeof(out.m));
    return out;
}

// A name in a field of `size` bytes, ended by the first zero.
std::string name(const uint8_t* at, size_t size) {
    return lower(std::string(reinterpret_cast<const char*>(at), std::find(at, at + size, 0) - at));
}

constexpr uint32_t kStatic = 100, kAnimated = 101;
constexpr size_t kName = 32, kMatrix = 64, kPolygonSize = 40, kVertexSize = 24, kCornerSize = 12;

Model model(const uint8_t* data, size_t size) {
    Model out;
    const uint8_t* textures = nullptr;
    size_t textures_size = 0;
    for (const Record& record : records(data, size)) {
        const uint8_t* at = record.data;
        if (record.type == kStatic || record.type == kAnimated) {
            out.children.push_back(model(at, record.size));
        } else if (record.type == 102) {
            out.name = name(at, std::min(record.size, kName));
        } else if (record.type == 103 && record.size >= kMatrix) {
            out.matrix = matrix(at);
        } else if (record.type == 117) {
            for (size_t i = 0; i + kPolygonSize <= record.size; i += kPolygonSize) {
                Polygon polygon;
                polygon.normal = vec3(at + i);
                polygon.flags = at[i + 16];
                polygon.count = at[i + 17];
                polygon.first = u32(at + i + 20);
                out.polygons.push_back(polygon);
            }
        } else if (record.type == 118) {
            for (size_t i = 0; i + kVertexSize <= record.size; i += kVertexSize) out.vertices.push_back(vec3(at + i));
        } else if (record.type == 119) {
            for (size_t i = 0; i + kCornerSize <= record.size; i += kCornerSize)
                out.corners.push_back({f32(at + i), f32(at + i + 4), u32(at + i + 8)});
        } else if (record.type == 120) {
            textures = at;
            textures_size = record.size;
        }
    }
    for (const Corner& corner : out.corners)
        if (corner.vertex >= out.vertices.size()) throw std::runtime_error("model corner without vertex: " + out.name);
    for (size_t i = 0; i < out.polygons.size(); ++i) {
        Polygon& polygon = out.polygons[i];
        if (polygon.first > out.corners.size() || polygon.count > out.corners.size() - polygon.first)
            throw std::runtime_error("model polygon without corners: " + out.name);
        if ((i + 1) * kName <= textures_size) polygon.texture = name(textures + i * kName, kName);
        if (polygon.texture.empty()) polygon.texture = "phoney64";  // as the original
    }
    return out;
}

}  // namespace

std::string lower(std::string text) {
    for (char& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return text;
}

Matrix multiply(const Matrix& first, const Matrix& then) {
    Matrix out;
    for (int row = 0; row < 4; ++row)
        for (int col = 0; col < 4; ++col) {
            float sum = 0;
            for (int i = 0; i < 4; ++i) sum += first.m[row * 4 + i] * then.m[i * 4 + col];
            out.m[row * 4 + col] = sum;
        }
    return out;
}

Vec3 rotate(const Vec3& d, const Matrix& matrix) {
    const float* m = matrix.m;
    return {d.x * m[0] + d.y * m[4] + d.z * m[8], d.x * m[1] + d.y * m[5] + d.z * m[9],
            d.x * m[2] + d.y * m[6] + d.z * m[10]};
}

Vec3 transform(const Vec3& point, const Matrix& matrix) {
    const Vec3 turned = rotate(point, matrix);
    return {turned.x + matrix.m[12], turned.y + matrix.m[13], turned.z + matrix.m[14]};
}

void read_templates(const std::vector<uint8_t>& con, Templates& out) {
    // Blocks "CHCH", u32 size of the block, then one template record.
    for (size_t at = 0; at < con.size();) {
        if (con.size() - at < 16 || std::memcmp(&con[at], "CHCH", 4) != 0) throw std::runtime_error("not a .con file");
        const size_t size = u32(&con[at + 4]);
        if (size < 16 || size > con.size() - at) throw std::runtime_error("broken .con block");
        const std::vector<Record> top = records(&con[at + 8], size - 8);
        if (top.size() != 1 || (top[0].type != kStatic && top[0].type != kAnimated))
            throw std::runtime_error("unknown .con block");
        Model read = model(top[0].data, top[0].size);
        const std::string key = read.name;
        out.emplace(key, std::move(read));
        at += size;
    }
}

Region read_region(const std::vector<uint8_t>& reg) {
    constexpr size_t kInstanceSize = 132, kConrefSize = 32, kShadowSize = 52;
    if (reg.size() < 8 || std::memcmp(reg.data(), "CHCH", 4) != 0 || u32(&reg[4]) != reg.size())
        throw std::runtime_error("not a .reg file");
    Region out;
    Record statics, dynamics, conrefs, headers, texels;
    for (const Record& record : records(reg.data() + 8, reg.size() - 8)) {
        if (record.type == 200) statics = record;
        if (record.type == 201) dynamics = record;
        if (record.type == 202) conrefs = record;
        if (record.type == 209) headers = record;
        if (record.type == 210) texels = record;
    }
    for (size_t i = 0; i + 2 <= texels.size; i += 2) out.texels.push_back(u16(texels.data + i));
    for (size_t i = 0; i + kShadowSize <= headers.size; i += kShadowSize) {
        const uint8_t* at = headers.data + i;
        Shadow shadow;
        shadow.first = u32(at);
        for (int k = 0; k < 4; ++k) {
            shadow.u[k] = f32(at + 4 + k * 8);
            shadow.v[k] = f32(at + 8 + k * 8);
        }
        shadow.width = 1 << (at[44] >> 4);
        shadow.height = 1 << (at[44] & 15);
        if (shadow.first > out.texels.size() ||
            static_cast<size_t>(shadow.width) * shadow.height > out.texels.size() - shadow.first)
            throw std::runtime_error("broken .reg light map");
        out.shadows.push_back(shadow);
    }
    for (const Record* list : {&statics, &dynamics}) {
        for (size_t i = 0; i + kInstanceSize <= list->size; i += kInstanceSize) {
            const uint8_t* at = list->data + i;
            Instance instance;
            instance.flags = u32(at + 12);
            instance.name = name(at + 16, kName);
            instance.matrix = matrix(at + 48);
            const uint32_t conref = u32(at + 124);
            if (list == &statics && conref < conrefs.size / kConrefSize) {
                const uint32_t shadow = u32(conrefs.data + conref * kConrefSize + 16);
                if (shadow < out.shadows.size()) instance.shadow = static_cast<int>(shadow);
            }
            out.instances.push_back(std::move(instance));
        }
    }
    return out;
}

}  // namespace sz
