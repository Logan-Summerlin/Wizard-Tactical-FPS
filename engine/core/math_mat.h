// Matrices and quaternions.
//
// Mat3/Mat4 are COLUMN-MAJOR (GLSL convention; also what sokol-shdc expects
// for HLSL uniform blocks): element (row r, column c) is m[c * N + r], and
// col(i) returns column i. Vectors are columns: v' = M * v, so `A * B`
// applies B first.
//
// Projections map a right-handed view space (camera looks down -Z, +Y up,
// +X right) to clip space; `depth_zero_to_one` selects D3D-style [0, 1]
// depth (true) or GL-style [-1, 1] (false).
#pragma once

#include <cmath>

#include "engine/core/math_vec.h"
#include "engine/core/types.h"

namespace grim {

struct Quat;

struct Mat3 {
    f32 m[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};

    static constexpr Mat3 identity() { return Mat3(); }
    static constexpr Mat3 from_columns(Vec3 c0, Vec3 c1, Vec3 c2) {
        Mat3 r;
        r.m[0] = c0.x, r.m[1] = c0.y, r.m[2] = c0.z;
        r.m[3] = c1.x, r.m[4] = c1.y, r.m[5] = c1.z;
        r.m[6] = c2.x, r.m[7] = c2.y, r.m[8] = c2.z;
        return r;
    }
    static Mat3 rotation(Vec3 axis, f32 radians);
    static constexpr Mat3 scale(Vec3 s) {
        Mat3 r;
        r.m[0] = s.x, r.m[4] = s.y, r.m[8] = s.z;
        return r;
    }

    constexpr f32& at(int row, int column) { return m[column * 3 + row]; }
    constexpr f32 at(int row, int column) const { return m[column * 3 + row]; }
    constexpr Vec3 col(int i) const { return Vec3(m[i * 3], m[i * 3 + 1], m[i * 3 + 2]); }
    constexpr Vec3 row(int i) const { return Vec3(m[i], m[3 + i], m[6 + i]); }
};

struct Mat4 {
    f32 m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

    static constexpr Mat4 identity() { return Mat4(); }
    static constexpr Mat4 zero() {
        Mat4 r;
        for (f32& v : r.m) v = 0.0f;
        return r;
    }
    static constexpr Mat4 from_columns(Vec4 c0, Vec4 c1, Vec4 c2, Vec4 c3) {
        Mat4 r;
        const Vec4 cols[4] = {c0, c1, c2, c3};
        for (int c = 0; c < 4; ++c) {
            r.m[c * 4 + 0] = cols[c].x;
            r.m[c * 4 + 1] = cols[c].y;
            r.m[c * 4 + 2] = cols[c].z;
            r.m[c * 4 + 3] = cols[c].w;
        }
        return r;
    }
    static constexpr Mat4 translation(Vec3 t) {
        Mat4 r;
        r.m[12] = t.x, r.m[13] = t.y, r.m[14] = t.z;
        return r;
    }
    static constexpr Mat4 scale(Vec3 s) {
        Mat4 r;
        r.m[0] = s.x, r.m[5] = s.y, r.m[10] = s.z;
        return r;
    }
    // Right-handed rotation about a (not necessarily unit) axis.
    static Mat4 rotation(Vec3 axis, f32 radians);
    static Mat4 from_mat3(const Mat3& r, Vec3 translation = Vec3());
    // translation * rotation * scale
    static Mat4 from_trs(Vec3 translation, const Quat& rotation, Vec3 scale);

    constexpr f32& at(int row, int column) { return m[column * 4 + row]; }
    constexpr f32 at(int row, int column) const { return m[column * 4 + row]; }
    constexpr Vec4 col(int i) const { return Vec4(m[i * 4], m[i * 4 + 1], m[i * 4 + 2], m[i * 4 + 3]); }
    constexpr Vec4 row(int i) const { return Vec4(m[i], m[4 + i], m[8 + i], m[12 + i]); }
    constexpr Vec3 translation_part() const { return Vec3(m[12], m[13], m[14]); }
    Mat3 upper3x3() const {
        Mat3 r;
        for (int c = 0; c < 3; ++c)
            for (int rr = 0; rr < 3; ++rr) r.m[c * 3 + rr] = m[c * 4 + rr];
        return r;
    }
};

struct Quat {
    f32 x = 0.0f, y = 0.0f, z = 0.0f, w = 1.0f;

    constexpr Quat() = default;
    constexpr Quat(f32 x_, f32 y_, f32 z_, f32 w_) : x(x_), y(y_), z(z_), w(w_) {}
    static constexpr Quat identity() { return Quat(); }
    // Right-handed rotation of `radians` about `axis` (normalised internally).
    static Quat from_axis_angle(Vec3 axis, f32 radians);
    // Rotation part of an orthonormal matrix.
    static Quat from_mat3(const Mat3& m);
    constexpr bool operator==(const Quat&) const = default;
};

// ---------------------------------------------------------------------------
// Mat3 operations
// ---------------------------------------------------------------------------
constexpr Mat3 operator*(const Mat3& a, const Mat3& b) {
    Mat3 r;
    for (int c = 0; c < 3; ++c) {
        for (int row = 0; row < 3; ++row) {
            r.m[c * 3 + row] = a.m[row] * b.m[c * 3] + a.m[3 + row] * b.m[c * 3 + 1] + a.m[6 + row] * b.m[c * 3 + 2];
        }
    }
    return r;
}
constexpr Vec3 operator*(const Mat3& a, Vec3 v) {
    return Vec3(a.m[0] * v.x + a.m[3] * v.y + a.m[6] * v.z, a.m[1] * v.x + a.m[4] * v.y + a.m[7] * v.z,
                a.m[2] * v.x + a.m[5] * v.y + a.m[8] * v.z);
}
constexpr Mat3 transpose(const Mat3& a) {
    Mat3 r;
    for (int c = 0; c < 3; ++c)
        for (int row = 0; row < 3; ++row) r.m[c * 3 + row] = a.m[row * 3 + c];
    return r;
}
constexpr f32 determinant(const Mat3& a) { return dot(a.col(0), cross(a.col(1), a.col(2))); }
// Inverse; returns identity for a singular matrix (use try_inverse to detect).
Mat3 inverse(const Mat3& a);
bool try_inverse(const Mat3& a, Mat3* out);

// ---------------------------------------------------------------------------
// Mat4 operations
// ---------------------------------------------------------------------------
constexpr Mat4 operator*(const Mat4& a, const Mat4& b) {
    Mat4 r;
    for (int c = 0; c < 4; ++c) {
        for (int row = 0; row < 4; ++row) {
            r.m[c * 4 + row] = a.m[row] * b.m[c * 4] + a.m[4 + row] * b.m[c * 4 + 1] + a.m[8 + row] * b.m[c * 4 + 2] +
                               a.m[12 + row] * b.m[c * 4 + 3];
        }
    }
    return r;
}
constexpr Mat4 multiply(const Mat4& a, const Mat4& b) { return a * b; }
constexpr Vec4 operator*(const Mat4& a, Vec4 v) {
    return Vec4(a.m[0] * v.x + a.m[4] * v.y + a.m[8] * v.z + a.m[12] * v.w,
                a.m[1] * v.x + a.m[5] * v.y + a.m[9] * v.z + a.m[13] * v.w,
                a.m[2] * v.x + a.m[6] * v.y + a.m[10] * v.z + a.m[14] * v.w,
                a.m[3] * v.x + a.m[7] * v.y + a.m[11] * v.z + a.m[15] * v.w);
}
// M * (p, 1) without the perspective divide.
constexpr Vec3 transform_point(const Mat4& a, Vec3 p) {
    return Vec3(a.m[0] * p.x + a.m[4] * p.y + a.m[8] * p.z + a.m[12],
                a.m[1] * p.x + a.m[5] * p.y + a.m[9] * p.z + a.m[13],
                a.m[2] * p.x + a.m[6] * p.y + a.m[10] * p.z + a.m[14]);
}
// M * (v, 0).
constexpr Vec3 transform_vector(const Mat4& a, Vec3 v) {
    return Vec3(a.m[0] * v.x + a.m[4] * v.y + a.m[8] * v.z, a.m[1] * v.x + a.m[5] * v.y + a.m[9] * v.z,
                a.m[2] * v.x + a.m[6] * v.y + a.m[10] * v.z);
}
// M * (p, 1) followed by the divide by w.
inline Vec3 transform_point_projective(const Mat4& a, Vec3 p) {
    const Vec4 r = a * Vec4(p, 1.0f);
    return r.w != 0.0f ? r.xyz() / r.w : r.xyz();
}
constexpr Mat4 transpose(const Mat4& a) {
    Mat4 r;
    for (int c = 0; c < 4; ++c)
        for (int row = 0; row < 4; ++row) r.m[c * 4 + row] = a.m[row * 4 + c];
    return r;
}
// General inverse (cofactor expansion); identity for a singular matrix.
Mat4 inverse(const Mat4& a);
bool try_inverse(const Mat4& a, Mat4* out);
// Fast inverse for affine matrices (last row 0 0 0 1); handles scale/shear.
Mat4 inverse_affine(const Mat4& a);
bool nearly_equal(const Mat4& a, const Mat4& b, f32 tolerance = 1e-5f);

// Perspective projection. fovy_radians = vertical field of view.
Mat4 perspective(f32 fovy_radians, f32 aspect, f32 znear, f32 zfar, bool depth_zero_to_one);
// Perspective from a horizontal field of view.
Mat4 perspective_hfov(f32 hfov_radians, f32 aspect, f32 znear, f32 zfar, bool depth_zero_to_one);
// Horizontal FOV (radians) at `aspect` for a FOV defined at 4:3 (Hor+,
// fov_desired semantics, Appendix A).
f32 hor_plus_fov(f32 fov_at_4_3_radians, f32 aspect);
Mat4 ortho(f32 left, f32 right, f32 bottom, f32 top, f32 znear, f32 zfar, bool depth_zero_to_one);
// Right-handed look-at view matrix (camera looks down -Z, `up` maps to +Y).
// The vectors here are in whatever space eye/target are given in.
Mat4 look_at(Vec3 eye, Vec3 target, Vec3 up);

// ---------------------------------------------------------------------------
// Quaternions (unit quaternions represent rotations; Hamilton convention)
// ---------------------------------------------------------------------------
constexpr Quat operator*(const Quat& a, const Quat& b) {
    return Quat(a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
                a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z);
}
// a * b: rotates by b first, then a.
constexpr Quat mul(const Quat& a, const Quat& b) { return a * b; }
constexpr f32 dot(const Quat& a, const Quat& b) { return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; }
constexpr Quat conjugate(const Quat& q) { return Quat(-q.x, -q.y, -q.z, q.w); }
Quat normalize(const Quat& q);
// Inverse of a unit quaternion is its conjugate; this handles any length.
Quat inverse(const Quat& q);
Vec3 rotate(const Quat& q, Vec3 v);
// Spherical interpolation along the shortest arc (falls back to nlerp for
// nearly parallel inputs).
Quat slerp(const Quat& a, const Quat& b, f32 t);
// Normalised linear interpolation along the shortest arc.
Quat nlerp(const Quat& a, const Quat& b, f32 t);
Mat3 to_mat3(const Quat& q);
Mat4 to_mat4(const Quat& q);

}  // namespace grim
