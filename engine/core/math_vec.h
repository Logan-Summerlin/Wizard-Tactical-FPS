// Vectors: Vec2, Vec3, Vec4 (plain aggregates, header-only, constexpr).
//
// Engine space: 1 unit = 1 inch, +X forward, +Y left, +Z up.
// normalize() is "safe": vectors shorter than 1e-12 (squared length) return
// zero instead of NaN.
#pragma once

#include <cmath>

#include "engine/core/math_scalar.h"
#include "engine/core/types.h"

namespace grim {

struct Vec2 {
    f32 x = 0.0f, y = 0.0f;

    constexpr Vec2() = default;
    constexpr Vec2(f32 x_, f32 y_) : x(x_), y(y_) {}
    constexpr explicit Vec2(f32 s) : x(s), y(s) {}

    constexpr f32& operator[](usize i) { return i == 0 ? x : y; }
    constexpr f32 operator[](usize i) const { return i == 0 ? x : y; }
    constexpr bool operator==(const Vec2&) const = default;
};

struct Vec3 {
    f32 x = 0.0f, y = 0.0f, z = 0.0f;

    constexpr Vec3() = default;
    constexpr Vec3(f32 x_, f32 y_, f32 z_) : x(x_), y(y_), z(z_) {}
    constexpr explicit Vec3(f32 s) : x(s), y(s), z(s) {}

    constexpr f32& operator[](usize i) { return i == 0 ? x : (i == 1 ? y : z); }
    constexpr f32 operator[](usize i) const { return i == 0 ? x : (i == 1 ? y : z); }
    f32* data() { return &x; }
    const f32* data() const { return &x; }
    constexpr bool operator==(const Vec3&) const = default;

    static constexpr Vec3 zero() { return Vec3(0.0f, 0.0f, 0.0f); }
    static constexpr Vec3 one() { return Vec3(1.0f, 1.0f, 1.0f); }
    static constexpr Vec3 unit_x() { return Vec3(1.0f, 0.0f, 0.0f); }
    static constexpr Vec3 unit_y() { return Vec3(0.0f, 1.0f, 0.0f); }
    static constexpr Vec3 unit_z() { return Vec3(0.0f, 0.0f, 1.0f); }
};

struct Vec4 {
    f32 x = 0.0f, y = 0.0f, z = 0.0f, w = 0.0f;

    constexpr Vec4() = default;
    constexpr Vec4(f32 x_, f32 y_, f32 z_, f32 w_) : x(x_), y(y_), z(z_), w(w_) {}
    constexpr Vec4(const Vec3& v, f32 w_) : x(v.x), y(v.y), z(v.z), w(w_) {}
    constexpr explicit Vec4(f32 s) : x(s), y(s), z(s), w(s) {}

    constexpr f32& operator[](usize i) { return i == 0 ? x : (i == 1 ? y : (i == 2 ? z : w)); }
    constexpr f32 operator[](usize i) const { return i == 0 ? x : (i == 1 ? y : (i == 2 ? z : w)); }
    constexpr Vec3 xyz() const { return Vec3(x, y, z); }
    f32* data() { return &x; }
    const f32* data() const { return &x; }
    constexpr bool operator==(const Vec4&) const = default;
};

// ---------------------------------------------------------------------------
// Vec2
// ---------------------------------------------------------------------------
constexpr Vec2 operator+(Vec2 a, Vec2 b) { return Vec2(a.x + b.x, a.y + b.y); }
constexpr Vec2 operator-(Vec2 a, Vec2 b) { return Vec2(a.x - b.x, a.y - b.y); }
constexpr Vec2 operator-(Vec2 a) { return Vec2(-a.x, -a.y); }
constexpr Vec2 operator*(Vec2 a, f32 s) { return Vec2(a.x * s, a.y * s); }
constexpr Vec2 operator*(f32 s, Vec2 a) { return Vec2(a.x * s, a.y * s); }
constexpr Vec2 operator*(Vec2 a, Vec2 b) { return Vec2(a.x * b.x, a.y * b.y); }
constexpr Vec2 operator/(Vec2 a, f32 s) { return Vec2(a.x / s, a.y / s); }
constexpr Vec2& operator+=(Vec2& a, Vec2 b) { return a = a + b; }
constexpr Vec2& operator-=(Vec2& a, Vec2 b) { return a = a - b; }
constexpr Vec2& operator*=(Vec2& a, f32 s) { return a = a * s; }
constexpr f32 dot(Vec2 a, Vec2 b) { return a.x * b.x + a.y * b.y; }
constexpr f32 length_sq(Vec2 a) { return dot(a, a); }
inline f32 length(Vec2 a) { return std::sqrt(length_sq(a)); }
inline Vec2 normalize(Vec2 a) {
    const f32 sq = length_sq(a);
    return sq > 1e-12f ? a * (1.0f / std::sqrt(sq)) : Vec2();
}
constexpr Vec2 lerp(Vec2 a, Vec2 b, f32 t) { return a + (b - a) * t; }
constexpr Vec2 min(Vec2 a, Vec2 b) { return Vec2(min(a.x, b.x), min(a.y, b.y)); }
constexpr Vec2 max(Vec2 a, Vec2 b) { return Vec2(max(a.x, b.x), max(a.y, b.y)); }

// ---------------------------------------------------------------------------
// Vec3
// ---------------------------------------------------------------------------
constexpr Vec3 operator+(Vec3 a, Vec3 b) { return Vec3(a.x + b.x, a.y + b.y, a.z + b.z); }
constexpr Vec3 operator-(Vec3 a, Vec3 b) { return Vec3(a.x - b.x, a.y - b.y, a.z - b.z); }
constexpr Vec3 operator-(Vec3 a) { return Vec3(-a.x, -a.y, -a.z); }
constexpr Vec3 operator*(Vec3 a, f32 s) { return Vec3(a.x * s, a.y * s, a.z * s); }
constexpr Vec3 operator*(f32 s, Vec3 a) { return Vec3(a.x * s, a.y * s, a.z * s); }
constexpr Vec3 operator*(Vec3 a, Vec3 b) { return Vec3(a.x * b.x, a.y * b.y, a.z * b.z); }
constexpr Vec3 operator/(Vec3 a, f32 s) { return Vec3(a.x / s, a.y / s, a.z / s); }
constexpr Vec3 operator/(Vec3 a, Vec3 b) { return Vec3(a.x / b.x, a.y / b.y, a.z / b.z); }
constexpr Vec3& operator+=(Vec3& a, Vec3 b) { return a = a + b; }
constexpr Vec3& operator-=(Vec3& a, Vec3 b) { return a = a - b; }
constexpr Vec3& operator*=(Vec3& a, f32 s) { return a = a * s; }
constexpr Vec3& operator*=(Vec3& a, Vec3 b) { return a = a * b; }
constexpr Vec3& operator/=(Vec3& a, f32 s) { return a = a / s; }

constexpr f32 dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
constexpr Vec3 cross(Vec3 a, Vec3 b) {
    return Vec3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}
constexpr f32 length_sq(Vec3 a) { return dot(a, a); }
inline f32 length(Vec3 a) { return std::sqrt(length_sq(a)); }
// Length of the horizontal (XY) part.
inline f32 length2d(Vec3 a) { return std::sqrt(a.x * a.x + a.y * a.y); }
constexpr f32 distance_sq(Vec3 a, Vec3 b) { return length_sq(a - b); }
inline f32 distance(Vec3 a, Vec3 b) { return length(a - b); }

inline Vec3 normalize(Vec3 a) {
    const f32 sq = length_sq(a);
    return sq > 1e-12f ? a * (1.0f / std::sqrt(sq)) : Vec3();
}
inline Vec3 normalize_or(Vec3 a, Vec3 fallback) {
    const f32 sq = length_sq(a);
    return sq > 1e-12f ? a * (1.0f / std::sqrt(sq)) : fallback;
}
// Normalises in place and returns the original length (0 leaves v at zero).
inline f32 normalize_in_place(Vec3& v) {
    const f32 len = length(v);
    if (len > 1e-6f) {
        v *= 1.0f / len;
    } else {
        v = Vec3();
        return 0.0f;
    }
    return len;
}

constexpr Vec3 lerp(Vec3 a, Vec3 b, f32 t) { return a + (b - a) * t; }
constexpr Vec3 min(Vec3 a, Vec3 b) { return Vec3(min(a.x, b.x), min(a.y, b.y), min(a.z, b.z)); }
constexpr Vec3 max(Vec3 a, Vec3 b) { return Vec3(max(a.x, b.x), max(a.y, b.y), max(a.z, b.z)); }
constexpr Vec3 clamp(Vec3 v, Vec3 lo, Vec3 hi) {
    return Vec3(clamp(v.x, lo.x, hi.x), clamp(v.y, lo.y, hi.y), clamp(v.z, lo.z, hi.z));
}
constexpr Vec3 abs(Vec3 a) { return Vec3(abs(a.x), abs(a.y), abs(a.z)); }
inline bool nearly_equal(Vec3 a, Vec3 b, f32 tolerance = 1e-5f) {
    return nearly_equal(a.x, b.x, tolerance) && nearly_equal(a.y, b.y, tolerance) && nearly_equal(a.z, b.z, tolerance);
}
inline bool is_finite(Vec3 a) { return is_finite(a.x) && is_finite(a.y) && is_finite(a.z); }
// v + dir * scale (Quake's VectorMA).
constexpr Vec3 madd(Vec3 v, f32 scale, Vec3 dir) {
    return Vec3(v.x + dir.x * scale, v.y + dir.y * scale, v.z + dir.z * scale);
}
// Component of v perpendicular to unit normal n.
constexpr Vec3 reject(Vec3 v, Vec3 n) { return v - n * dot(v, n); }
// Reflection of v about unit normal n.
constexpr Vec3 reflect(Vec3 v, Vec3 n) { return v - n * (2.0f * dot(v, n)); }
// Two unit vectors u, v perpendicular to the unit vector `dir` and to each other (u x v = dir).
// Which pair you get is arbitrary but fixed for a given `dir`; used to spread points around an axis.
inline void perpendicular_basis(Vec3 dir, Vec3* u, Vec3* v) {
    const Vec3 helper = std::fabs(dir.z) < 0.9f ? Vec3(0.0f, 0.0f, 1.0f) : Vec3(1.0f, 0.0f, 0.0f);
    *u = normalize(cross(dir, helper));
    *v = cross(dir, *u);
}

// ---------------------------------------------------------------------------
// Vec4
// ---------------------------------------------------------------------------
constexpr Vec4 operator+(Vec4 a, Vec4 b) { return Vec4(a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w); }
constexpr Vec4 operator-(Vec4 a, Vec4 b) { return Vec4(a.x - b.x, a.y - b.y, a.z - b.z, a.w - b.w); }
constexpr Vec4 operator-(Vec4 a) { return Vec4(-a.x, -a.y, -a.z, -a.w); }
constexpr Vec4 operator*(Vec4 a, f32 s) { return Vec4(a.x * s, a.y * s, a.z * s, a.w * s); }
constexpr Vec4 operator*(f32 s, Vec4 a) { return a * s; }
constexpr Vec4 operator*(Vec4 a, Vec4 b) { return Vec4(a.x * b.x, a.y * b.y, a.z * b.z, a.w * b.w); }
constexpr Vec4 operator/(Vec4 a, f32 s) { return Vec4(a.x / s, a.y / s, a.z / s, a.w / s); }
constexpr Vec4& operator+=(Vec4& a, Vec4 b) { return a = a + b; }
constexpr Vec4& operator*=(Vec4& a, f32 s) { return a = a * s; }
constexpr f32 dot(Vec4 a, Vec4 b) { return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; }
constexpr f32 length_sq(Vec4 a) { return dot(a, a); }
inline f32 length(Vec4 a) { return std::sqrt(length_sq(a)); }
inline Vec4 normalize(Vec4 a) {
    const f32 sq = length_sq(a);
    return sq > 1e-12f ? a * (1.0f / std::sqrt(sq)) : Vec4();
}
constexpr Vec4 lerp(Vec4 a, Vec4 b, f32 t) { return a + (b - a) * t; }
constexpr Vec4 min(Vec4 a, Vec4 b) { return Vec4(min(a.x, b.x), min(a.y, b.y), min(a.z, b.z), min(a.w, b.w)); }
constexpr Vec4 max(Vec4 a, Vec4 b) { return Vec4(max(a.x, b.x), max(a.y, b.y), max(a.z, b.z), max(a.w, b.w)); }

}  // namespace grim
