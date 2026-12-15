// Double-precision affine math for modelc (offline: precision over speed).
//
//   DVec3, DQuat (Hamilton, x y z w; a * b applies b first), DAffine (3x4,
//   row-major: m[row][col], column 3 = translation; points are columns).
#pragma once

#include <cmath>

namespace modelc {

struct DVec3 {
    double x = 0.0, y = 0.0, z = 0.0;
    DVec3() = default;
    DVec3(double x_, double y_, double z_) : x(x_), y(y_), z(z_) {}
    double operator[](int i) const { return i == 0 ? x : (i == 1 ? y : z); }
    double& operator[](int i) { return i == 0 ? x : (i == 1 ? y : z); }
};
inline DVec3 operator+(DVec3 a, DVec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline DVec3 operator-(DVec3 a, DVec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline DVec3 operator-(DVec3 a) { return {-a.x, -a.y, -a.z}; }
inline DVec3 operator*(DVec3 a, double s) { return {a.x * s, a.y * s, a.z * s}; }
inline double dot(DVec3 a, DVec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline DVec3 cross(DVec3 a, DVec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline double length(DVec3 a) { return std::sqrt(dot(a, a)); }
inline DVec3 normalize(DVec3 a, DVec3 fallback = DVec3(0, 0, 1)) {
    const double l = length(a);
    return l > 1e-300 ? a * (1.0 / l) : fallback;
}
inline DVec3 lerp(DVec3 a, DVec3 b, double t) { return a + (b - a) * t; }

struct DQuat {
    double x = 0.0, y = 0.0, z = 0.0, w = 1.0;
    DQuat() = default;
    DQuat(double x_, double y_, double z_, double w_) : x(x_), y(y_), z(z_), w(w_) {}
};
inline DQuat operator*(const DQuat& a, const DQuat& b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
inline double dot(const DQuat& a, const DQuat& b) { return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; }
inline DQuat conjugate(const DQuat& q) { return {-q.x, -q.y, -q.z, q.w}; }
inline DQuat normalize(const DQuat& q) {
    const double l = std::sqrt(dot(q, q));
    if (!(l > 1e-300)) return {};
    return {q.x / l, q.y / l, q.z / l, q.w / l};
}
inline DVec3 rotate(const DQuat& q, DVec3 v) {
    const DVec3 u(q.x, q.y, q.z);
    const DVec3 t = cross(u, v) + v * q.w;
    return v + cross(u, t) * 2.0;
}
// Shortest-arc spherical interpolation (the glTF reference slerp).
inline DQuat slerp(const DQuat& a, DQuat b, double t) {
    double d = dot(a, b);
    if (d < 0.0) {
        d = -d;
        b = {-b.x, -b.y, -b.z, -b.w};
    }
    double wa, wb;
    if (d > 0.9999995) {
        wa = 1.0 - t;
        wb = t;
    } else {
        const double theta = std::acos(d);
        const double s = std::sin(theta);
        wa = std::sin((1.0 - t) * theta) / s;
        wb = std::sin(t * theta) / s;
    }
    return normalize(DQuat(a.x * wa + b.x * wb, a.y * wa + b.y * wb, a.z * wa + b.z * wb, a.w * wa + b.w * wb));
}

// 3x4 affine transform, row-major.
struct DAffine {
    double m[3][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}};

    static DAffine identity() { return DAffine(); }
    static DAffine translation(DVec3 t) {
        DAffine r;
        r.m[0][3] = t.x;
        r.m[1][3] = t.y;
        r.m[2][3] = t.z;
        return r;
    }
    // translation * rotation * scale
    static DAffine from_trs(DVec3 t, const DQuat& q_in, DVec3 s) {
        const DQuat q = normalize(q_in);
        const double xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z;
        const double xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z;
        const double wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z;
        DAffine r;
        const double rot[3][3] = {{1 - 2 * (yy + zz), 2 * (xy - wz), 2 * (xz + wy)},
                                  {2 * (xy + wz), 1 - 2 * (xx + zz), 2 * (yz - wx)},
                                  {2 * (xz - wy), 2 * (yz + wx), 1 - 2 * (xx + yy)}};
        const double sc[3] = {s.x, s.y, s.z};
        for (int row = 0; row < 3; ++row) {
            for (int col = 0; col < 3; ++col) r.m[row][col] = rot[row][col] * sc[col];
        }
        r.m[0][3] = t.x;
        r.m[1][3] = t.y;
        r.m[2][3] = t.z;
        return r;
    }
    // glTF column-major 4x4 (last row ignored).
    static DAffine from_gltf_matrix(const float* c) {
        DAffine r;
        for (int row = 0; row < 3; ++row) {
            for (int col = 0; col < 4; ++col) r.m[row][col] = c[col * 4 + row];
        }
        return r;
    }

    DVec3 col(int c) const { return {m[0][c], m[1][c], m[2][c]}; }
    DVec3 translation_part() const { return col(3); }
    DVec3 transform_point(DVec3 p) const {
        return {m[0][0] * p.x + m[0][1] * p.y + m[0][2] * p.z + m[0][3],
                m[1][0] * p.x + m[1][1] * p.y + m[1][2] * p.z + m[1][3],
                m[2][0] * p.x + m[2][1] * p.y + m[2][2] * p.z + m[2][3]};
    }
    DVec3 transform_vector(DVec3 v) const {
        return {m[0][0] * v.x + m[0][1] * v.y + m[0][2] * v.z, m[1][0] * v.x + m[1][1] * v.y + m[1][2] * v.z,
                m[2][0] * v.x + m[2][1] * v.y + m[2][2] * v.z};
    }
    double det3() const {
        return m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
               m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
    }
};

inline DAffine operator*(const DAffine& a, const DAffine& b) {
    DAffine r;
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 4; ++col) {
            double v = a.m[row][0] * b.m[0][col] + a.m[row][1] * b.m[1][col] + a.m[row][2] * b.m[2][col];
            if (col == 3) v += a.m[row][3];
            r.m[row][col] = v;
        }
    }
    return r;
}

// Inverse of an affine transform; returns false when singular.
inline bool inverse(const DAffine& a, DAffine* out) {
    const double det = a.det3();
    if (!(std::fabs(det) > 1e-300)) return false;
    const double inv = 1.0 / det;
    DAffine r;
    r.m[0][0] = (a.m[1][1] * a.m[2][2] - a.m[1][2] * a.m[2][1]) * inv;
    r.m[0][1] = (a.m[0][2] * a.m[2][1] - a.m[0][1] * a.m[2][2]) * inv;
    r.m[0][2] = (a.m[0][1] * a.m[1][2] - a.m[0][2] * a.m[1][1]) * inv;
    r.m[1][0] = (a.m[1][2] * a.m[2][0] - a.m[1][0] * a.m[2][2]) * inv;
    r.m[1][1] = (a.m[0][0] * a.m[2][2] - a.m[0][2] * a.m[2][0]) * inv;
    r.m[1][2] = (a.m[0][2] * a.m[1][0] - a.m[0][0] * a.m[1][2]) * inv;
    r.m[2][0] = (a.m[1][0] * a.m[2][1] - a.m[1][1] * a.m[2][0]) * inv;
    r.m[2][1] = (a.m[0][1] * a.m[2][0] - a.m[0][0] * a.m[2][1]) * inv;
    r.m[2][2] = (a.m[0][0] * a.m[1][1] - a.m[0][1] * a.m[1][0]) * inv;
    const DVec3 t = a.translation_part();
    for (int row = 0; row < 3; ++row) {
        r.m[row][3] = -(r.m[row][0] * t.x + r.m[row][1] * t.y + r.m[row][2] * t.z);
    }
    *out = r;
    return true;
}

inline double max_abs_diff(const DAffine& a, const DAffine& b, bool translation) {
    double d = 0.0;
    for (int row = 0; row < 3; ++row) {
        for (int col = translation ? 3 : 0; col < (translation ? 4 : 3); ++col) {
            d = std::fmax(d, std::fabs(a.m[row][col] - b.m[row][col]));
        }
    }
    return d;
}

// Rotation of an orthonormal 3x3 (rows/cols of `m`'s upper part).
inline DQuat quat_from_rotation(const double r[3][3]) {
    const double trace = r[0][0] + r[1][1] + r[2][2];
    DQuat q;
    if (trace > 0.0) {
        const double s = std::sqrt(trace + 1.0) * 2.0;
        q.w = 0.25 * s;
        q.x = (r[2][1] - r[1][2]) / s;
        q.y = (r[0][2] - r[2][0]) / s;
        q.z = (r[1][0] - r[0][1]) / s;
    } else if (r[0][0] > r[1][1] && r[0][0] > r[2][2]) {
        const double s = std::sqrt(1.0 + r[0][0] - r[1][1] - r[2][2]) * 2.0;
        q.w = (r[2][1] - r[1][2]) / s;
        q.x = 0.25 * s;
        q.y = (r[0][1] + r[1][0]) / s;
        q.z = (r[0][2] + r[2][0]) / s;
    } else if (r[1][1] > r[2][2]) {
        const double s = std::sqrt(1.0 + r[1][1] - r[0][0] - r[2][2]) * 2.0;
        q.w = (r[0][2] - r[2][0]) / s;
        q.x = (r[0][1] + r[1][0]) / s;
        q.y = 0.25 * s;
        q.z = (r[1][2] + r[2][1]) / s;
    } else {
        const double s = std::sqrt(1.0 + r[2][2] - r[0][0] - r[1][1]) * 2.0;
        q.w = (r[1][0] - r[0][1]) / s;
        q.x = (r[0][2] + r[2][0]) / s;
        q.y = (r[1][2] + r[2][1]) / s;
        q.z = 0.25 * s;
    }
    return normalize(q);
}

// Splits an affine transform into translation, rotation and (per-axis)
// scale. Shear is discarded (the rotation is re-orthonormalised); a negative
// determinant becomes a negative x scale. Returns the largest deviation of
// TRS(result) from `a` in the upper 3x3 (0 for a clean TRS).
inline double decompose(const DAffine& a, DVec3* t, DQuat* q, DVec3* s) {
    *t = a.translation_part();
    DVec3 c0 = a.col(0), c1 = a.col(1), c2 = a.col(2);
    double sx = length(c0), sy = length(c1), sz = length(c2);
    if (a.det3() < 0.0) sx = -sx;
    c0 = sx != 0.0 ? c0 * (1.0 / sx) : DVec3(1, 0, 0);
    // Gram-Schmidt to remove shear and rounding.
    c1 = normalize(c1 - c0 * dot(c0, c1), DVec3(0, 1, 0));
    c2 = cross(c0, c1);
    const double r[3][3] = {{c0.x, c1.x, c2.x}, {c0.y, c1.y, c2.y}, {c0.z, c1.z, c2.z}};
    *q = quat_from_rotation(r);
    *s = DVec3(sx, sy, sz);
    const DAffine back = DAffine::from_trs(*t, *q, *s);
    return max_abs_diff(back, a, false);
}

}  // namespace modelc
