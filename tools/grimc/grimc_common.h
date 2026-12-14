// grimc: shared helpers (errors, diagnostics, files, strings, double math).
//
// grimc is tool code: it uses the STL and reports fatal errors with
// exceptions (grimc::Error), which main() turns into a non-zero exit code.
#pragma once

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "engine/core/types.h"

namespace grimc {

namespace fs = std::filesystem;
using grim::f32;
using grim::f64;
using grim::i32;
using grim::i64;
using grim::u16;
using grim::u32;
using grim::u64;
using grim::u8;

// Fatal error: thrown by fail(), caught by main() (and by tests).
struct Error : std::runtime_error {
    using std::runtime_error::runtime_error;
};

[[noreturn]] void fail(const char* fmt, ...) GRIM_PRINTF_FMT(1, 2);
std::string format(const char* fmt, ...) GRIM_PRINTF_FMT(1, 2);

// Diagnostics. note() prints to stdout unless quiet; warn() prints
// "warning: ..." to stderr and counts. Tests can capture warnings.
void note(const char* fmt, ...) GRIM_PRINTF_FMT(1, 2);
void warn(const char* fmt, ...) GRIM_PRINTF_FMT(1, 2);
void set_quiet(bool quiet);
bool quiet();
int warning_count();
void reset_warning_count();
// While set, warnings are appended to *sink (and still counted).
void set_warning_capture(std::vector<std::string>* sink);

// Files (throw Error on failure).
std::vector<u8> read_file(const fs::path& path);
std::string read_text_file(const fs::path& path);
void write_file(const fs::path& path, const void* data, size_t size);
inline void write_file(const fs::path& path, const std::string& text) { write_file(path, text.data(), text.size()); }

// Strings.
std::string to_lower(std::string_view s);
std::string_view trim_view(std::string_view s);
std::vector<std::string_view> split_ws(std::string_view s);
bool starts_with(std::string_view s, std::string_view prefix);
bool parse_double(std::string_view s, double* out);
bool parse_int(std::string_view s, int* out);
// Parses exactly `n` whitespace-separated numbers; false otherwise.
bool parse_doubles(std::string_view s, double* out, int n);
// Compact number text: integers without a decimal point, other values with
// up to 6 decimals and no trailing zeros; never "-0" (mapgen's fmt_num).
std::string fmt_num(double v);

// ---------------------------------------------------------------------------
// Double-precision vector for compiler geometry.
// ---------------------------------------------------------------------------
struct DVec3 {
    double x = 0, y = 0, z = 0;
    constexpr DVec3() = default;
    constexpr DVec3(double x_, double y_, double z_) : x(x_), y(y_), z(z_) {}
    double& operator[](int i) { return i == 0 ? x : (i == 1 ? y : z); }
    double operator[](int i) const { return i == 0 ? x : (i == 1 ? y : z); }
};
inline DVec3 operator+(DVec3 a, DVec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline DVec3 operator-(DVec3 a, DVec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline DVec3 operator-(DVec3 a) { return {-a.x, -a.y, -a.z}; }
inline DVec3 operator*(DVec3 a, double s) { return {a.x * s, a.y * s, a.z * s}; }
inline DVec3 operator*(double s, DVec3 a) { return a * s; }
inline double dot(DVec3 a, DVec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline DVec3 cross(DVec3 a, DVec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline double length(DVec3 a) { return std::sqrt(dot(a, a)); }
inline DVec3 normalize(DVec3 a) {
    const double l = length(a);
    return l > 1e-12 ? a * (1.0 / l) : DVec3();
}
inline DVec3 vmin(DVec3 a, DVec3 b) { return {std::fmin(a.x, b.x), std::fmin(a.y, b.y), std::fmin(a.z, b.z)}; }
inline DVec3 vmax(DVec3 a, DVec3 b) { return {std::fmax(a.x, b.x), std::fmax(a.y, b.y), std::fmax(a.z, b.z)}; }

struct DBounds {
    DVec3 mins{1e300, 1e300, 1e300};
    DVec3 maxs{-1e300, -1e300, -1e300};
    bool empty() const { return mins.x > maxs.x || mins.y > maxs.y || mins.z > maxs.z; }
    void add(DVec3 p) {
        mins = vmin(mins, p);
        maxs = vmax(maxs, p);
    }
    void add(const DBounds& b) {
        if (b.empty()) return;
        add(b.mins);
        add(b.maxs);
    }
    bool intersects(const DBounds& b, double eps = 0) const {
        return mins.x <= b.maxs.x + eps && maxs.x >= b.mins.x - eps && mins.y <= b.maxs.y + eps &&
               maxs.y >= b.mins.y - eps && mins.z <= b.maxs.z + eps && maxs.z >= b.mins.z - eps;
    }
    bool contains(DVec3 p, double eps = 0) const {
        return p.x >= mins.x - eps && p.x <= maxs.x + eps && p.y >= mins.y - eps && p.y <= maxs.y + eps &&
               p.z >= mins.z - eps && p.z <= maxs.z + eps;
    }
    DVec3 center() const { return (mins + maxs) * 0.5; }
};

// Plane with dot(normal, p) == dist on the plane; front is dot > dist.
struct DPlane {
    DVec3 normal;
    double dist = 0;
    double distance(DVec3 p) const { return dot(normal, p) - dist; }
};

// Snaps near-axial normals to exact axes and near-integer distances to
// integers (stabilises planes built from integer brush points).
DPlane snap_plane(DPlane p);

}  // namespace grimc
