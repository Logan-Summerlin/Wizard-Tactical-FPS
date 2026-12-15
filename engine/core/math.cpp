// Matrices, quaternions, angles and geometry (see math_*.h).
#include "engine/core/math.h"

#include <cmath>

namespace grim {

// ---------------------------------------------------------------------------
// Mat3
// ---------------------------------------------------------------------------

Mat3 Mat3::rotation(Vec3 axis, f32 radians) { return to_mat3(Quat::from_axis_angle(axis, radians)); }

bool try_inverse(const Mat3& a, Mat3* out) {
    const Vec3 c0 = a.col(0), c1 = a.col(1), c2 = a.col(2);
    const Vec3 r0 = cross(c1, c2);
    const Vec3 r1 = cross(c2, c0);
    const Vec3 r2 = cross(c0, c1);
    const f32 det = dot(c0, r0);
    if (std::fabs(det) < 1e-20f) return false;
    const f32 inv_det = 1.0f / det;
    // The inverse's rows are r0, r1, r2 (scaled): store them column-major.
    Mat3 r;
    for (int c = 0; c < 3; ++c) {
        r.m[c * 3 + 0] = r0[static_cast<usize>(c)] * inv_det;
        r.m[c * 3 + 1] = r1[static_cast<usize>(c)] * inv_det;
        r.m[c * 3 + 2] = r2[static_cast<usize>(c)] * inv_det;
    }
    *out = r;
    return true;
}

Mat3 inverse(const Mat3& a) {
    Mat3 r;
    return try_inverse(a, &r) ? r : Mat3::identity();
}

// ---------------------------------------------------------------------------
// Mat4
// ---------------------------------------------------------------------------

Mat4 Mat4::rotation(Vec3 axis, f32 radians) { return from_mat3(Mat3::rotation(axis, radians)); }

Mat4 Mat4::from_mat3(const Mat3& r, Vec3 translation) {
    Mat4 out;
    for (int c = 0; c < 3; ++c) {
        for (int row = 0; row < 3; ++row) out.m[c * 4 + row] = r.m[c * 3 + row];
        out.m[c * 4 + 3] = 0.0f;
    }
    out.m[12] = translation.x;
    out.m[13] = translation.y;
    out.m[14] = translation.z;
    out.m[15] = 1.0f;
    return out;
}

Mat4 Mat4::from_trs(Vec3 translation, const Quat& rotation, Vec3 scale) {
    Mat3 r = to_mat3(rotation);
    for (int row = 0; row < 3; ++row) {
        r.m[0 + row] *= scale.x;
        r.m[3 + row] *= scale.y;
        r.m[6 + row] *= scale.z;
    }
    return from_mat3(r, translation);
}

bool try_inverse(const Mat4& m, Mat4* out) {
    // Laplace expansion by 2x2 minors of the top two and bottom two rows.
    auto a = [&m](int row, int col) { return m.m[col * 4 + row]; };
    const f32 s0 = a(0, 0) * a(1, 1) - a(1, 0) * a(0, 1);
    const f32 s1 = a(0, 0) * a(1, 2) - a(1, 0) * a(0, 2);
    const f32 s2 = a(0, 0) * a(1, 3) - a(1, 0) * a(0, 3);
    const f32 s3 = a(0, 1) * a(1, 2) - a(1, 1) * a(0, 2);
    const f32 s4 = a(0, 1) * a(1, 3) - a(1, 1) * a(0, 3);
    const f32 s5 = a(0, 2) * a(1, 3) - a(1, 2) * a(0, 3);
    const f32 c5 = a(2, 2) * a(3, 3) - a(3, 2) * a(2, 3);
    const f32 c4 = a(2, 1) * a(3, 3) - a(3, 1) * a(2, 3);
    const f32 c3 = a(2, 1) * a(3, 2) - a(3, 1) * a(2, 2);
    const f32 c2 = a(2, 0) * a(3, 3) - a(3, 0) * a(2, 3);
    const f32 c1 = a(2, 0) * a(3, 2) - a(3, 0) * a(2, 2);
    const f32 c0 = a(2, 0) * a(3, 1) - a(3, 0) * a(2, 1);
    const f32 det = s0 * c5 - s1 * c4 + s2 * c3 + s3 * c2 - s4 * c1 + s5 * c0;
    if (std::fabs(det) < 1e-30f || !std::isfinite(det)) return false;
    const f32 k = 1.0f / det;

    Mat4 r;
    auto set = [&r](int row, int col, f32 v) { r.m[col * 4 + row] = v; };
    set(0, 0, (a(1, 1) * c5 - a(1, 2) * c4 + a(1, 3) * c3) * k);
    set(0, 1, (-a(0, 1) * c5 + a(0, 2) * c4 - a(0, 3) * c3) * k);
    set(0, 2, (a(3, 1) * s5 - a(3, 2) * s4 + a(3, 3) * s3) * k);
    set(0, 3, (-a(2, 1) * s5 + a(2, 2) * s4 - a(2, 3) * s3) * k);
    set(1, 0, (-a(1, 0) * c5 + a(1, 2) * c2 - a(1, 3) * c1) * k);
    set(1, 1, (a(0, 0) * c5 - a(0, 2) * c2 + a(0, 3) * c1) * k);
    set(1, 2, (-a(3, 0) * s5 + a(3, 2) * s2 - a(3, 3) * s1) * k);
    set(1, 3, (a(2, 0) * s5 - a(2, 2) * s2 + a(2, 3) * s1) * k);
    set(2, 0, (a(1, 0) * c4 - a(1, 1) * c2 + a(1, 3) * c0) * k);
    set(2, 1, (-a(0, 0) * c4 + a(0, 1) * c2 - a(0, 3) * c0) * k);
    set(2, 2, (a(3, 0) * s4 - a(3, 1) * s2 + a(3, 3) * s0) * k);
    set(2, 3, (-a(2, 0) * s4 + a(2, 1) * s2 - a(2, 3) * s0) * k);
    set(3, 0, (-a(1, 0) * c3 + a(1, 1) * c1 - a(1, 2) * c0) * k);
    set(3, 1, (a(0, 0) * c3 - a(0, 1) * c1 + a(0, 2) * c0) * k);
    set(3, 2, (-a(3, 0) * s3 + a(3, 1) * s1 - a(3, 2) * s0) * k);
    set(3, 3, (a(2, 0) * s3 - a(2, 1) * s1 + a(2, 2) * s0) * k);
    *out = r;
    return true;
}

Mat4 inverse(const Mat4& a) {
    Mat4 r;
    return try_inverse(a, &r) ? r : Mat4::identity();
}

Mat4 inverse_affine(const Mat4& a) {
    const Mat3 inv = inverse(a.upper3x3());
    const Vec3 t = inv * a.translation_part();
    return Mat4::from_mat3(inv, -t);
}

bool nearly_equal(const Mat4& a, const Mat4& b, f32 tolerance) {
    for (int i = 0; i < 16; ++i) {
        if (std::fabs(a.m[i] - b.m[i]) > tolerance) return false;
    }
    return true;
}

Mat4 perspective(f32 fovy_radians, f32 aspect, f32 znear, f32 zfar, bool depth_zero_to_one) {
    const f32 f = 1.0f / std::tan(fovy_radians * 0.5f);
    Mat4 r = Mat4::zero();
    r.m[0] = f / aspect;
    r.m[5] = f;
    r.m[11] = -1.0f;
    if (depth_zero_to_one) {
        r.m[10] = zfar / (znear - zfar);
        r.m[14] = (znear * zfar) / (znear - zfar);
    } else {
        r.m[10] = (zfar + znear) / (znear - zfar);
        r.m[14] = (2.0f * zfar * znear) / (znear - zfar);
    }
    return r;
}

Mat4 perspective_hfov(f32 hfov_radians, f32 aspect, f32 znear, f32 zfar, bool depth_zero_to_one) {
    const f32 fovy = 2.0f * std::atan(std::tan(hfov_radians * 0.5f) / aspect);
    return perspective(fovy, aspect, znear, zfar, depth_zero_to_one);
}

f32 hor_plus_fov(f32 fov_at_4_3_radians, f32 aspect) {
    return 2.0f * std::atan(std::tan(fov_at_4_3_radians * 0.5f) * aspect * 0.75f);
}

Mat4 ortho(f32 left, f32 right, f32 bottom, f32 top, f32 znear, f32 zfar, bool depth_zero_to_one) {
    Mat4 r;
    r.m[0] = 2.0f / (right - left);
    r.m[5] = 2.0f / (top - bottom);
    r.m[12] = -(right + left) / (right - left);
    r.m[13] = -(top + bottom) / (top - bottom);
    if (depth_zero_to_one) {
        r.m[10] = -1.0f / (zfar - znear);
        r.m[14] = -znear / (zfar - znear);
    } else {
        r.m[10] = -2.0f / (zfar - znear);
        r.m[14] = -(zfar + znear) / (zfar - znear);
    }
    return r;
}

Mat4 look_at(Vec3 eye, Vec3 target, Vec3 up) {
    const Vec3 f = normalize(target - eye);
    const Vec3 s = normalize(cross(f, up));
    const Vec3 u = cross(s, f);
    Mat4 r;
    r.m[0] = s.x, r.m[4] = s.y, r.m[8] = s.z;
    r.m[1] = u.x, r.m[5] = u.y, r.m[9] = u.z;
    r.m[2] = -f.x, r.m[6] = -f.y, r.m[10] = -f.z;
    r.m[3] = 0.0f, r.m[7] = 0.0f, r.m[11] = 0.0f;
    r.m[12] = -dot(s, eye);
    r.m[13] = -dot(u, eye);
    r.m[14] = dot(f, eye);
    r.m[15] = 1.0f;
    return r;
}

// ---------------------------------------------------------------------------
// Quaternions
// ---------------------------------------------------------------------------

Quat Quat::from_axis_angle(Vec3 axis, f32 radians) {
    const Vec3 n = normalize(axis);
    const f32 s = std::sin(radians * 0.5f);
    return Quat(n.x * s, n.y * s, n.z * s, std::cos(radians * 0.5f));
}

Quat Quat::from_mat3(const Mat3& m) {
    const f32 m00 = m.at(0, 0), m11 = m.at(1, 1), m22 = m.at(2, 2);
    const f32 trace = m00 + m11 + m22;
    Quat q;
    if (trace > 0.0f) {
        const f32 s = std::sqrt(trace + 1.0f) * 2.0f;  // 4w
        q.w = 0.25f * s;
        q.x = (m.at(2, 1) - m.at(1, 2)) / s;
        q.y = (m.at(0, 2) - m.at(2, 0)) / s;
        q.z = (m.at(1, 0) - m.at(0, 1)) / s;
    } else if (m00 > m11 && m00 > m22) {
        const f32 s = std::sqrt(1.0f + m00 - m11 - m22) * 2.0f;  // 4x
        q.w = (m.at(2, 1) - m.at(1, 2)) / s;
        q.x = 0.25f * s;
        q.y = (m.at(0, 1) + m.at(1, 0)) / s;
        q.z = (m.at(0, 2) + m.at(2, 0)) / s;
    } else if (m11 > m22) {
        const f32 s = std::sqrt(1.0f + m11 - m00 - m22) * 2.0f;  // 4y
        q.w = (m.at(0, 2) - m.at(2, 0)) / s;
        q.x = (m.at(0, 1) + m.at(1, 0)) / s;
        q.y = 0.25f * s;
        q.z = (m.at(1, 2) + m.at(2, 1)) / s;
    } else {
        const f32 s = std::sqrt(1.0f + m22 - m00 - m11) * 2.0f;  // 4z
        q.w = (m.at(1, 0) - m.at(0, 1)) / s;
        q.x = (m.at(0, 2) + m.at(2, 0)) / s;
        q.y = (m.at(1, 2) + m.at(2, 1)) / s;
        q.z = 0.25f * s;
    }
    return normalize(q);
}

Quat normalize(const Quat& q) {
    const f32 sq = dot(q, q);
    if (sq <= 1e-20f) return Quat::identity();
    const f32 inv = 1.0f / std::sqrt(sq);
    return Quat(q.x * inv, q.y * inv, q.z * inv, q.w * inv);
}

Quat inverse(const Quat& q) {
    const f32 sq = dot(q, q);
    if (sq <= 1e-20f) return Quat::identity();
    const f32 inv = 1.0f / sq;
    return Quat(-q.x * inv, -q.y * inv, -q.z * inv, q.w * inv);
}

Vec3 rotate(const Quat& q, Vec3 v) {
    // v' = v + 2 * cross(u, cross(u, v) + w * v), u = q.xyz
    const Vec3 u(q.x, q.y, q.z);
    const Vec3 t = cross(u, v) + v * q.w;
    return v + cross(u, t) * 2.0f;
}

Quat nlerp(const Quat& a, const Quat& b, f32 t) {
    const f32 sign = dot(a, b) < 0.0f ? -1.0f : 1.0f;
    const f32 wa = 1.0f - t;
    const f32 wb = t * sign;
    return normalize(Quat(a.x * wa + b.x * wb, a.y * wa + b.y * wb, a.z * wa + b.z * wb, a.w * wa + b.w * wb));
}

Quat slerp(const Quat& a, const Quat& b, f32 t) {
    f32 d = dot(a, b);
    Quat end = b;
    if (d < 0.0f) {
        d = -d;
        end = Quat(-b.x, -b.y, -b.z, -b.w);
    }
    if (d > 0.9995f) return nlerp(a, end, t);
    const f32 theta = std::acos(clamp(d, -1.0f, 1.0f));
    const f32 sin_theta = std::sin(theta);
    const f32 wa = std::sin((1.0f - t) * theta) / sin_theta;
    const f32 wb = std::sin(t * theta) / sin_theta;
    return Quat(a.x * wa + end.x * wb, a.y * wa + end.y * wb, a.z * wa + end.z * wb, a.w * wa + end.w * wb);
}

Mat3 to_mat3(const Quat& q) {
    const f32 xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z;
    const f32 xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z;
    const f32 wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z;
    Mat3 r;
    r.at(0, 0) = 1.0f - 2.0f * (yy + zz);
    r.at(0, 1) = 2.0f * (xy - wz);
    r.at(0, 2) = 2.0f * (xz + wy);
    r.at(1, 0) = 2.0f * (xy + wz);
    r.at(1, 1) = 1.0f - 2.0f * (xx + zz);
    r.at(1, 2) = 2.0f * (yz - wx);
    r.at(2, 0) = 2.0f * (xz - wy);
    r.at(2, 1) = 2.0f * (yz + wx);
    r.at(2, 2) = 1.0f - 2.0f * (xx + yy);
    return r;
}

Mat4 to_mat4(const Quat& q) { return Mat4::from_mat3(to_mat3(q)); }

// ---------------------------------------------------------------------------
// Angles
// ---------------------------------------------------------------------------

void angle_vectors(const Angles& angles, Vec3* forward, Vec3* right, Vec3* up) {
    f32 sp, cp, sy, cy;
    det_sincos(angles.pitch * kDegToRad, &sp, &cp);
    det_sincos(angles.yaw * kDegToRad, &sy, &cy);
    if (forward) *forward = Vec3(cp * cy, cp * sy, -sp);
    if (right || up) {
        f32 sr, cr;
        det_sincos(angles.roll * kDegToRad, &sr, &cr);
        // Before roll: right0 = (sy, -cy, 0), up0 = (sp*cy, sp*sy, cp).
        // Roll turns both about the forward axis.
        if (right) *right = Vec3(cr * sy - sr * sp * cy, -cr * cy - sr * sp * sy, -sr * cp);
        if (up) *up = Vec3(cr * sp * cy + sr * sy, cr * sp * sy - sr * cy, cr * cp);
    }
}

Angles vec_to_angles(Vec3 dir) {
    Angles a;
    if (dir.x == 0.0f && dir.y == 0.0f) {
        a.yaw = 0.0f;
        a.pitch = dir.z > 0.0f ? -90.0f : (dir.z < 0.0f ? 90.0f : 0.0f);
        return a;
    }
    a.yaw = angle_normalize180(det_atan2(dir.y, dir.x) * kRadToDeg);
    const f32 horizontal = det_sqrt(dir.x * dir.x + dir.y * dir.y);
    a.pitch = -det_atan2(dir.z, horizontal) * kRadToDeg;
    return a;
}

Angles angles_normalize180(const Angles& a) {
    return Angles(angle_normalize180(a.pitch), angle_normalize180(a.yaw), angle_normalize180(a.roll));
}

Angles angles_lerp(const Angles& from, const Angles& to, f32 t) {
    return Angles(angle_lerp(from.pitch, to.pitch, t), angle_lerp(from.yaw, to.yaw, t), angle_lerp(from.roll, to.roll, t));
}

Mat3 angles_to_mat3(const Angles& angles) {
    Vec3 f, r, u;
    angle_vectors(angles, &f, &r, &u);
    return Mat3::from_columns(f, -r, u);
}

Quat angles_to_quat(const Angles& angles) { return Quat::from_mat3(angles_to_mat3(angles)); }

Mat4 view_matrix(Vec3 eye, const Angles& angles) {
    Vec3 f, r, u;
    angle_vectors(angles, &f, &r, &u);
    // Rows of the rotation: right -> +X, up -> +Y, forward -> -Z.
    Mat4 m;
    m.m[0] = r.x, m.m[4] = r.y, m.m[8] = r.z;
    m.m[1] = u.x, m.m[5] = u.y, m.m[9] = u.z;
    m.m[2] = -f.x, m.m[6] = -f.y, m.m[10] = -f.z;
    m.m[3] = 0.0f, m.m[7] = 0.0f, m.m[11] = 0.0f;
    m.m[12] = -dot(r, eye);
    m.m[13] = -dot(u, eye);
    m.m[14] = dot(f, eye);
    m.m[15] = 1.0f;
    return m;
}

// ---------------------------------------------------------------------------
// Geometry
// ---------------------------------------------------------------------------

Plane Plane::from_points(Vec3 a, Vec3 b, Vec3 c) {
    const Vec3 n = normalize(cross(b - a, c - a));
    return Plane(n, dot(n, a));
}

Plane Plane::normalized() const {
    const f32 len = length(normal);
    if (len <= 0.0f) return *this;
    const f32 inv = 1.0f / len;
    return Plane(normal * inv, dist * inv);
}

Bounds transform_bounds(const Mat4& m, const Bounds& b) {
    if (b.empty()) return b;
    const Vec3 center = transform_point(m, b.center());
    const Vec3 e = b.extents();
    const Vec3 new_extents(std::fabs(m.m[0]) * e.x + std::fabs(m.m[4]) * e.y + std::fabs(m.m[8]) * e.z,
                           std::fabs(m.m[1]) * e.x + std::fabs(m.m[5]) * e.y + std::fabs(m.m[9]) * e.z,
                           std::fabs(m.m[2]) * e.x + std::fabs(m.m[6]) * e.y + std::fabs(m.m[10]) * e.z);
    return Bounds(center - new_extents, center + new_extents);
}

Frustum Frustum::from_matrix(const Mat4& vp, bool depth_zero_to_one) {
    const Vec4 r0 = vp.row(0), r1 = vp.row(1), r2 = vp.row(2), r3 = vp.row(3);
    const Vec4 eq[kPlaneCount] = {
        r3 + r0,                                // left
        r3 - r0,                                // right
        r3 + r1,                                // bottom
        r3 - r1,                                // top
        depth_zero_to_one ? r2 : r3 + r2,       // near
        r3 - r2,                                // far
    };
    Frustum f;
    for (int i = 0; i < kPlaneCount; ++i) {
        // a*x + b*y + c*z + d >= 0 inside  ->  normal = (a,b,c), dist = -d.
        f.planes[i] = Plane(eq[i].xyz(), -eq[i].w).normalized();
    }
    return f;
}

Frustum Frustum::from_camera(Vec3 eye, const Angles& angles, f32 hfov_radians, f32 aspect, f32 znear, f32 zfar) {
    const Mat4 vp = perspective_hfov(hfov_radians, aspect, znear, zfar, false) * view_matrix(eye, angles);
    return from_matrix(vp, false);
}

bool Frustum::test_bounds(const Bounds& b) const {
    for (const Plane& p : planes) {
        const Vec3 positive(p.normal.x >= 0.0f ? b.maxs.x : b.mins.x, p.normal.y >= 0.0f ? b.maxs.y : b.mins.y,
                            p.normal.z >= 0.0f ? b.maxs.z : b.mins.z);
        if (p.distance(positive) < 0.0f) return false;
    }
    return true;
}

bool Frustum::test_sphere(Vec3 center, f32 radius) const {
    for (const Plane& p : planes) {
        if (p.distance(center) < -radius) return false;
    }
    return true;
}

}  // namespace grim
