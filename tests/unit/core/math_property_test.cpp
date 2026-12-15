// Property and reference tests for engine/core math on seeded random input:
//   * Frustum culling is conservative against a double-precision clip-space
//     reference (a box or sphere holding a point inside the view volume is
//     never culled; points well inside/outside classify like the reference);
//   * transform_bounds() contains every transformed point of the box and is
//     tight (its faces are reached by transformed corners);
//   * Mat4 identities: inverse / inverse_affine / transpose / associativity,
//     transform_point against a double-precision product;
//   * Quat <-> Mat3 agreement, rotation preserves length, slerp stays on the
//     unit sphere and moves at constant angular speed; angles_to_quat and
//     angles_to_mat3 agree with angle_vectors for arbitrary angles;
//   * normalize() of tiny, denormal, huge and zero vectors never yields NaN
//     and is unit length over the documented range;
//   * angle wrapping ranges, angle_lerp endpoints and quantize_range error
//     bounds, including hostile values.
#include <doctest.h>

#include <cfloat>
#include <cmath>
#include <limits>

#include "engine/core/math.h"
#include "engine/core/rng.h"

using namespace grim;

namespace {

Vec3 rand_vec(Rng& rng, f32 extent) {
    const f32 x = rng.range_f32(-extent, extent);
    const f32 y = rng.range_f32(-extent, extent);
    const f32 z = rng.range_f32(-extent, extent);
    return Vec3(x, y, z);
}

Vec3 rand_unit(Rng& rng) {
    for (;;) {
        const Vec3 v = rand_vec(rng, 1.0f);
        const f32 l = length_sq(v);
        if (l > 0.01f && l <= 1.0f) return normalize(v);
    }
}

Quat rand_quat(Rng& rng) {
    const Vec3 axis = rand_unit(rng);
    return Quat::from_axis_angle(axis, rng.range_f32(-kPi, kPi));
}

Angles rand_angles(Rng& rng) {
    const f32 p = rng.range_f32(-89.0f, 89.0f);
    const f32 y = rng.range_f32(-720.0f, 720.0f);
    const f32 r = rng.range_f32(-180.0f, 180.0f);
    return Angles(p, y, r);
}

// Clip-space position (double precision) of p under the column-major m.
struct DClip {
    f64 x, y, z, w;
};
DClip clip_of(const Mat4& m, Vec3 p) {
    DClip c{};
    f64* out[4] = {&c.x, &c.y, &c.z, &c.w};
    for (int r = 0; r < 4; ++r) {
        *out[r] = static_cast<f64>(m.at(r, 0)) * p.x + static_cast<f64>(m.at(r, 1)) * p.y +
                  static_cast<f64>(m.at(r, 2)) * p.z + static_cast<f64>(m.at(r, 3));
    }
    return c;
}

// +1 inside the GL clip volume by `margin` (relative to w), -1 outside by
// `margin`, 0 near a boundary.
int clip_class(const DClip& c, f64 margin) {
    if (c.w <= 0.0) return -1;
    const f64 e = margin * c.w;
    const f64 d[6] = {c.w + c.x, c.w - c.x, c.w + c.y, c.w - c.y, c.w + c.z, c.w - c.z};
    int inside = 1;
    for (f64 v : d) {
        if (v < -e) return -1;
        if (v < e) inside = 0;
    }
    return inside;
}

bool approx(Vec3 a, Vec3 b, f32 tol) { return nearly_equal(a, b, tol); }

}  // namespace

TEST_CASE("math property: frustum culling is conservative against a clip-space reference") {
    Rng rng(1234, 9);
    int inside_points = 0, culled_boxes = 0, kept_boxes = 0;
    for (int cam = 0; cam < 60; ++cam) {
        CAPTURE(cam);
        const Vec3 eye = rand_vec(rng, 1000.0f);
        const Angles ang = rand_angles(rng);
        const f32 hfov = deg_to_rad(rng.range_f32(60.0f, 120.0f));
        const f32 aspect = rng.range_f32(1.0f, 2.4f);
        const f32 znear = rng.range_f32(1.0f, 8.0f);
        const f32 zfar = rng.range_f32(1000.0f, 8000.0f);
        const Mat4 vp = perspective_hfov(hfov, aspect, znear, zfar, false) * view_matrix(eye, ang);
        const Frustum f = Frustum::from_camera(eye, ang, hfov, aspect, znear, zfar);
        const Vec3 fwd = angles_forward(ang);
        for (int i = 0; i < 400; ++i) {
            // Boxes and spheres around the view volume (biased forward).
            const f32 ahead = rng.range_f32(-200.0f, 3000.0f);
            const Vec3 c = eye + fwd * ahead + rand_vec(rng, 1500.0f);
            const Vec3 h{rng.range_f32(0.0f, 300.0f), rng.range_f32(0.0f, 300.0f), rng.range_f32(0.0f, 300.0f)};
            const Bounds b(c - h, c + h);
            const f32 radius = rng.range_f32(0.0f, 300.0f);
            bool box_has_inside = false, sphere_has_inside = false;
            for (int s = 0; s < 40; ++s) {
                Vec3 p;
                if (s < 8) {
                    p = Vec3((s & 1) ? b.maxs.x : b.mins.x, (s & 2) ? b.maxs.y : b.mins.y,
                             (s & 4) ? b.maxs.z : b.mins.z);
                } else {
                    p = Vec3{rng.range_f32(b.mins.x, b.maxs.x), rng.range_f32(b.mins.y, b.maxs.y),
                             rng.range_f32(b.mins.z, b.maxs.z)};
                }
                const int cls = clip_class(clip_of(vp, p), 1e-4);
                if (cls > 0) {
                    box_has_inside = true;
                    ++inside_points;
                    CHECK(f.test_point(p));
                } else if (cls < 0) {
                    CHECK_FALSE(f.test_point(p));
                }
                const Vec3 dir = rand_unit(rng);
                const Vec3 q = c + dir * (radius * rng.next_f32());
                if (clip_class(clip_of(vp, q), 1e-4) > 0) sphere_has_inside = true;
            }
            if (box_has_inside) CHECK(f.test_bounds(b));
            if (sphere_has_inside) CHECK(f.test_sphere(c, radius));
            if (f.test_bounds(b)) {
                ++kept_boxes;
            } else {
                ++culled_boxes;
            }
        }
    }
    CHECK(inside_points > 10000);
    CHECK(culled_boxes > 1000);
    CHECK(kept_boxes > 1000);
}

TEST_CASE("math property: transform_bounds contains every transformed point and is tight") {
    Rng rng(77);
    for (int i = 0; i < 2000; ++i) {
        CAPTURE(i);
        const Vec3 tr = rand_vec(rng, 500.0f);
        const Quat rot = rand_quat(rng);
        const Vec3 sc{rng.range_f32(0.1f, 4.0f), rng.range_f32(0.1f, 4.0f), rng.range_f32(0.1f, 4.0f)};
        const Mat4 m = Mat4::from_trs(tr, rot, sc);
        const Vec3 c = rand_vec(rng, 300.0f);
        const Vec3 h{rng.range_f32(0.0f, 100.0f), rng.range_f32(0.0f, 100.0f), rng.range_f32(0.0f, 100.0f)};
        const Bounds b(c - h, c + h);
        const Bounds tb = transform_bounds(m, b);
        const f32 tol = 1e-4f * (1.0f + length(tb.maxs - tb.mins) + length(tb.center()));
        Vec3 reached_min(FLT_MAX, FLT_MAX, FLT_MAX), reached_max(-FLT_MAX, -FLT_MAX, -FLT_MAX);
        for (int s = 0; s < 24; ++s) {
            const Vec3 p = s < 8 ? Vec3((s & 1) ? b.maxs.x : b.mins.x, (s & 2) ? b.maxs.y : b.mins.y,
                                        (s & 4) ? b.maxs.z : b.mins.z)
                                 : Vec3{rng.range_f32(b.mins.x, b.maxs.x), rng.range_f32(b.mins.y, b.maxs.y),
                                        rng.range_f32(b.mins.z, b.maxs.z)};
            const Vec3 t = transform_point(m, p);
            for (usize k = 0; k < 3; ++k) {
                CHECK(t[k] >= tb.mins[k] - tol);
                CHECK(t[k] <= tb.maxs[k] + tol);
            }
            if (s < 8) {
                reached_min = min(reached_min, t);
                reached_max = max(reached_max, t);
            }
        }
        CHECK(approx(reached_min, tb.mins, tol));
        CHECK(approx(reached_max, tb.maxs, tol));
    }
}

TEST_CASE("math property: Mat4 products, transposes and inverses against references") {
    Rng rng(4321);
    for (int i = 0; i < 1000; ++i) {
        CAPTURE(i);
        // One draw per statement: argument evaluation order differs between
        // compilers, and a seed must give the same input everywhere.
        const Vec3 ta = rand_vec(rng, 100.0f);
        const Quat ra = rand_quat(rng);
        const Vec3 sa{rng.range_f32(0.25f, 3.0f), rng.range_f32(0.25f, 3.0f), rng.range_f32(0.25f, 3.0f)};
        const Vec3 tb = rand_vec(rng, 100.0f);
        const Quat rb = rand_quat(rng);
        const Vec3 tc = rand_vec(rng, 10.0f);
        const Quat rc = rand_quat(rng);
        const Mat4 a = Mat4::from_trs(ta, ra, sa);
        const Mat4 b = Mat4::from_trs(tb, rb, Vec3(1.0f, 1.0f, 1.0f));
        const Mat4 c = Mat4::from_trs(tc, rc, Vec3(2.0f, 0.5f, 1.0f));
        // (ab)c == a(bc); (ab)^T == b^T a^T; transpose is an involution.
        CHECK(nearly_equal((a * b) * c, a * (b * c), 1e-2f));
        CHECK(nearly_equal(transpose(a * b), transpose(b) * transpose(a), 1e-3f));
        CHECK(nearly_equal(transpose(transpose(a)), a, 0.0f));
        // Inverses of affine matrices: both algorithms agree and invert.
        const Mat4 inv = inverse(a);
        const Mat4 inv_aff = inverse_affine(a);
        CHECK(nearly_equal(inv, inv_aff, 1e-4f));
        CHECK(nearly_equal(a * inv_aff, Mat4::identity(), 1e-4f));
        CHECK(nearly_equal(inverse(inverse(a)), a, 1e-2f));
        // transform_point equals the double-precision product (no FMA, no
        // fast-math: the float result is within a few ulps of the exact one).
        const Vec3 p = rand_vec(rng, 1000.0f);
        const DClip d = clip_of(a, p);
        const Vec3 t = transform_point(a, p);
        CHECK(std::fabs(t.x - d.x) <= 1e-5 * (1.0 + std::fabs(d.x)) + 1e-3);
        CHECK(std::fabs(t.y - d.y) <= 1e-5 * (1.0 + std::fabs(d.y)) + 1e-3);
        CHECK(std::fabs(t.z - d.z) <= 1e-5 * (1.0 + std::fabs(d.z)) + 1e-3);
        // Points round-trip through the inverse; vectors ignore translation.
        CHECK(approx(transform_point(inv_aff, t), p, 1e-2f));
        CHECK(approx(transform_vector(Mat4::translation(rand_vec(rng, 50.0f)), p), p, 0.0f));
    }
}

TEST_CASE("math property: quaternions agree with matrices, slerp is uniform and unit length") {
    Rng rng(2468);
    for (int i = 0; i < 3000; ++i) {
        CAPTURE(i);
        const Quat q = rand_quat(rng);
        const Quat r = rand_quat(rng);
        const Vec3 v = rand_vec(rng, 100.0f);
        const Mat3 m = to_mat3(q);
        CHECK(approx(m * v, rotate(q, v), 1e-3f));
        CHECK(std::fabs(length(rotate(q, v)) - length(v)) <= 1e-4f * (1.0f + length(v)));
        CHECK(std::fabs(determinant(m) - 1.0f) <= 1e-5f);
        const Quat back = Quat::from_mat3(m);
        CHECK(std::fabs(std::fabs(dot(back, q)) - 1.0f) <= 1e-5f);  // q and -q are the same rotation
        CHECK(approx(rotate(q * r, v), rotate(q, rotate(r, v)), 1e-3f));
        CHECK(approx(rotate(inverse(q), rotate(q, v)), v, 1e-3f));
        // Slerp: unit length, endpoints, constant angular speed along the
        // shortest arc.
        const f32 cos_full = std::fabs(dot(q, r));
        const f32 full = 2.0f * std::acos(std::fmin(1.0f, cos_full));
        const f32 t = rng.next_f32();
        const Quat s = slerp(q, r, t);
        CHECK(std::fabs(dot(s, s) - 1.0f) <= 1e-5f);
        if (full > 0.05f && full < kPi - 0.05f) {
            const f32 from_q = 2.0f * std::acos(std::fmin(1.0f, std::fabs(dot(q, s))));
            CHECK(std::fabs(from_q - t * full) <= 1e-3f);
        }
        CHECK(approx(rotate(slerp(q, r, 0.0f), v), rotate(q, v), 1e-3f));
        CHECK(approx(rotate(slerp(q, r, 1.0f), v), rotate(r, v), 1e-3f));
        const Quat n = nlerp(q, r, t);
        CHECK(std::fabs(dot(n, n) - 1.0f) <= 1e-5f);
    }
}

TEST_CASE("math property: angles_to_quat and angles_to_mat3 agree with angle_vectors") {
    Rng rng(1357);
    for (int i = 0; i < 3000; ++i) {
        const Angles a = rand_angles(rng);
        CAPTURE(a.pitch);
        CAPTURE(a.yaw);
        CAPTURE(a.roll);
        Vec3 f, r, u;
        angle_vectors(a, &f, &r, &u);
        const Quat q = angles_to_quat(a);
        const Mat3 m = angles_to_mat3(a);
        CHECK(approx(rotate(q, Vec3(1, 0, 0)), f, 1e-5f));
        CHECK(approx(rotate(q, Vec3(0, 1, 0)), -r, 1e-5f));
        CHECK(approx(rotate(q, Vec3(0, 0, 1)), u, 1e-5f));
        CHECK(approx(m.col(0), f, 1e-5f));
        CHECK(approx(m.col(1), -r, 1e-5f));
        CHECK(approx(m.col(2), u, 1e-5f));
        // The basis is right-handed and orthonormal: forward x left = up.
        CHECK(approx(cross(f, -r), u, 1e-5f));
        CHECK(std::fabs(dot(f, u)) <= 1e-5f);
        CHECK(std::fabs(length(r) - 1.0f) <= 1e-5f);
        // Wrapping yaw by whole turns does not change the basis.
        Vec3 f2;
        angle_vectors(Angles(a.pitch, a.yaw + 360.0f, a.roll), &f2, nullptr, nullptr);
        CHECK(approx(f, f2, 1e-4f));
    }
}

TEST_CASE("math property: normalize never yields NaN and is unit over the documented range") {
    Rng rng(8642);
    const f32 denorm = std::numeric_limits<f32>::denorm_min();
    const Vec3 specials[] = {Vec3(),
                             Vec3(denorm, 0, 0),
                             Vec3(denorm, denorm, denorm),
                             Vec3(FLT_MIN, 0, 0),
                             Vec3(-1e-30f, 1e-30f, 0),
                             Vec3(1e-6f, 0, 0),
                             Vec3(1e30f, 0, 0),
                             Vec3(-1e30f, 1e30f, 1e30f),
                             Vec3(FLT_MAX, 0, 0)};
    for (const Vec3& v : specials) {
        CAPTURE(v.x);
        CAPTURE(v.y);
        const Vec3 n = normalize(v);
        CHECK(std::isfinite(n.x));
        CHECK(std::isfinite(n.y));
        CHECK(std::isfinite(n.z));
        const f32 len = length(n);
        CHECK((len == 0.0f || std::fabs(len - 1.0f) <= 1e-5f));
        Vec3 w = v;
        const f32 l = normalize_in_place(w);
        CHECK(std::isfinite(w.x));
        CHECK_FALSE(std::isnan(l));
    }
    // Squared lengths in (1e-12, FLT_MAX): the result is a unit vector in the
    // input direction.
    for (int i = 0; i < 20000; ++i) {
        const Vec3 dir = rand_unit(rng);
        const f32 scale = std::pow(10.0f, rng.range_f32(-5.9f, 18.0f));
        const Vec3 v = dir * scale;
        CAPTURE(scale);
        const Vec3 n = normalize(v);
        CHECK(std::fabs(length(n) - 1.0f) <= 2e-6f);
        CHECK(dot(n, dir) >= 1.0f - 2e-6f);
    }
}

TEST_CASE("math property: angle wrapping, interpolation and quantisation bounds") {
    Rng rng(97531);
    for (int i = 0; i < 50000; ++i) {
        const f32 a0 = rng.range_f32(-1e5f, 1e5f);
        const f32 a = a0 * (rng.next_bool() ? 1.0f : 1e-3f);
        const f32 b = rng.range_f32(-1e4f, 1e4f);
        CAPTURE(a);
        CAPTURE(b);
        const f32 m = angle_mod(a);
        CHECK(m >= 0.0f);
        CHECK(m < 360.0f);
        const f32 n = angle_normalize180(a);
        CHECK(n > -180.0f);
        CHECK(n <= 180.0f);
        // Same direction: differ by a whole number of turns (to float precision).
        const f64 turns = (static_cast<f64>(a) - n) / 360.0;
        CHECK(std::fabs(turns - std::round(turns)) <= 1e-6 * (1.0 + std::fabs(static_cast<f64>(a))) / 360.0 + 1e-6);
        const f32 d = angle_delta(a, b);
        CHECK(d > -180.0f);
        CHECK(d <= 180.0f);
        // Endpoints of angle_lerp are the inputs (mod 360).
        CHECK(std::fabs(angle_delta(angle_lerp(a, b, 0.0f), a)) <= 1e-2f);
        CHECK(std::fabs(angle_delta(angle_lerp(a, b, 1.0f), b)) <= 1e-2f);
        const f32 mid = angle_lerp(a, b, 0.5f);
        CHECK(std::fabs(angle_delta(a, mid) - 0.5f * d) <= 1e-2f);
    }
    // Hostile values.
    CHECK(angle_mod(std::numeric_limits<f32>::infinity()) == 0.0f);
    CHECK(angle_mod(std::nanf("")) == 0.0f);
    CHECK(angle_normalize180(-std::numeric_limits<f32>::infinity()) == 0.0f);

    // quantize_range: round trip within half a step, monotonic, endpoints exact.
    for (int i = 0; i < 20000; ++i) {
        const u32 bits = 1 + rng.next_below(24);
        const f32 lo = rng.range_f32(-1000.0f, 1000.0f);
        const f32 hi = lo + rng.range_f32(0.01f, 2000.0f);
        const f32 v = rng.range_f32(lo, hi);
        CAPTURE(bits);
        CAPTURE(lo);
        CAPTURE(hi);
        CAPTURE(v);
        const u32 q = quantize_range(v, lo, hi, bits);
        const f64 step = (static_cast<f64>(hi) - lo) / static_cast<f64>((1u << bits) - 1u);
        CHECK(q <= (1u << bits) - 1u);
        CHECK(std::fabs(static_cast<f64>(dequantize_range(q, lo, hi, bits)) - v) <=
              step * 0.5 + 1e-4 * (1.0 + std::fabs(v)));
        const f32 w = rng.range_f32(lo, hi);
        if (w > v) CHECK(quantize_range(w, lo, hi, bits) >= q);
        CHECK(quantize_range(lo, lo, hi, bits) == 0u);
        CHECK(quantize_range(hi, lo, hi, bits) == (1u << bits) - 1u);
        CHECK(quantize_range(std::nanf(""), lo, hi, bits) == 0u);
        CHECK(quantize_range(1e30f, lo, hi, bits) == (1u << bits) - 1u);
    }
}
