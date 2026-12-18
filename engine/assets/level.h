// The game's level files: templates (.con) and placed regions (.reg), docs/exploration.md. World coordinates are
// z up. All readers throw std::runtime_error on data they do not understand.
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace sz {

struct Vec3 {
    float x = 0, y = 0, z = 0;
};

// 4x4, row by row, the position in the last row: a point is a row vector multiplied from the left.
struct Matrix {
    float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
};

struct Corner {
    float u = 0, v = 0;
    uint32_t vertex = 0;
};

constexpr uint8_t kPolygonTwoSided = 0x4, kPolygonHalfAlpha = 0x8, kPolygonFullbright = 0x10;

// Convex, corners [first, first + count) of the model.
struct Polygon {
    Vec3 normal;
    uint8_t flags = 0;
    uint32_t first = 0, count = 0;
    std::string texture;  // lower case, without ".tex"
};

struct Model {
    std::string name;
    Matrix matrix;  // of a child: its place in the parent; of a whole template: not used
    std::vector<Vec3> vertices;
    std::vector<Corner> corners;
    std::vector<Polygon> polygons;
    std::vector<Model> children;
};

// By name in lower case.
using Templates = std::map<std::string, Model>;

constexpr uint32_t kInstanceHidden = 0x40;

struct Instance {
    std::string name;  // of the template, lower case; empty: nothing to draw
    uint32_t flags = 0;
    Matrix matrix;
    int shadow = -1;  // index of the light map of its first polygon, -1: none
};

// Light map of one polygon: width x height texels and the place of each of its corners on it.
struct Shadow {
    float u[4] = {}, v[4] = {};
    int width = 0, height = 0;
    size_t first = 0;  // in Region::texels
};

struct Region {
    std::vector<Instance> instances;
    std::vector<Shadow> shadows;
    std::vector<uint16_t> texels;  // ARGB1555
};

std::string lower(std::string text);
Matrix multiply(const Matrix& first, const Matrix& then);
Vec3 transform(const Vec3& point, const Matrix& matrix);
Vec3 rotate(const Vec3& direction, const Matrix& matrix);

// Adds all templates of a .con file (one or many, one after another); the first of a name stays.
void read_templates(const std::vector<uint8_t>& con, Templates& out);
Region read_region(const std::vector<uint8_t>& reg);

}  // namespace sz
