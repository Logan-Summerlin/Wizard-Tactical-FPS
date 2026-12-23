// Tests for engine/core math: conventions by example, everything else by properties on seeded random input against
// double-precision references.
#include <doctest.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <limits>

#include "engine/core/math.h"
#include "engine/core/rng.h"

using namespace grim;

namespace {

constexpr f32 kInf = std::numeric_limits<f32>::infinity();
constexpr f32 kNan = std::numeric_limits<f32>::quiet_NaN();

bool approx(Vec3 a, Vec3 b, f32 eps = 1e-5f) { return nearly_equal(a, b, eps); }
bool approx(f32 a, f32 b, f32 eps = 1e-5f) { return std::fabs(a - b) <= eps; }

// One draw per statement: argument evaluation order differs between compilers, and a seed must give the same input
// everywhere.
Vec3 rand_vec(Rng& rng, f32 lo, f32 hi) {
    const f32 x = rng.range_f32(lo, hi);
    const f32 y = rng.range_f32(lo, hi);
    const f32 z = rng.range_f32(lo, hi);
    return Vec3(x, y, z);
}
Vec3 rand_vec(Rng& rng, f32 extent) { return rand_vec(rng, -extent, extent); }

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

// Corner i (0..7) of b, or a random point in it for larger i.
Vec3 point_in(const Bounds& b, int i, Rng& rng) {
    if (i < 8) return Vec3((i & 1) ? b.maxs.x : b.mins.x, (i & 2) ? b.maxs.y : b.mins.y, (i & 4) ? b.maxs.z : b.mins.z);
    const Vec3 t = rand_vec(rng, 0.0f, 1.0f);
    const Vec3 d = b.maxs - b.mins;
    return min(b.mins + Vec3(d.x * t.x, d.y * t.y, d.z * t.z), b.maxs);
}

// +1 when p is inside the GL clip volume of m by a small margin, -1 when it is outside, 0 near a boundary.
int clip_class(const Mat4& m, Vec3 p) {
    f64 c[4];
    for (int r = 0; r < 4; ++r) {
        c[r] = static_cast<f64>(m.at(r, 0)) * p.x + static_cast<f64>(m.at(r, 1)) * p.y +
               static_cast<f64>(m.at(r, 2)) * p.z + static_cast<f64>(m.at(r, 3));
    }
    if (c[3] <= 0.0) return -1;
    f64 nearest = DBL_MAX;
    for (int k = 0; k < 3; ++k) nearest = std::min({nearest, c[3] + c[k], c[3] - c[k]});
    const f64 margin = 1e-4 * c[3];
    return nearest > margin ? 1 : nearest < -margin ? -1 : 0;
}

}  // namespace

TEST_CASE("Vec3 operations") {
    const Vec3 a(1, 2, 3), b(4, 5, 6);
    CHECK(a + b == Vec3(5, 7, 9));
    CHECK(b - a == Vec3(3, 3, 3));
    CHECK(a * 2.0f == Vec3(2, 4, 6));
    CHECK(dot(a, b) == 32.0f);
    CHECK(cross(Vec3(1, 0, 0), Vec3(0, 1, 0)) == Vec3(0, 0, 1));
    CHECK(length(Vec3(3, 4, 0)) == 5.0f);
    CHECK(length2d(Vec3(3, 4, 100)) == 5.0f);
    CHECK(length_sq(a) == 14.0f);
    CHECK(lerp(a, b, 0.5f) == Vec3(2.5f, 3.5f, 4.5f));
    CHECK(min(a, Vec3(0, 5, 1)) == Vec3(0, 2, 1));
    CHECK(max(a, Vec3(0, 5, 1)) == Vec3(1, 5, 3));
    CHECK(clamp(Vec3(-5, 5, 0.5f), Vec3(0), Vec3(1)) == Vec3(0, 1, 0.5f));
    CHECK(abs(Vec3(-1, 2, -3)) == Vec3(1, 2, 3));
}

TEST_CASE("math property: normalize never yields NaN and is unit over the documented range") {
    const f32 denorm = std::numeric_limits<f32>::denorm_min();
    for (const Vec3& v :
         {Vec3(), Vec3(denorm, denorm, 0), Vec3(-1e-30f, 1e-30f, 0), Vec3(-1e30f, 1e30f, 1e30f), Vec3(FLT_MAX, 0, 0)}) {
        CAPTURE(v.x);
        const f32 len = length(normalize(v));
        CHECK((len == 0.0f || approx(len, 1.0f)));
    }
    Rng rng(8642);
    for (int i = 0; i < 5000; ++i) {
        const Vec3 dir = rand_unit(rng);
        const f32 scale = std::pow(10.0f, rng.range_f32(-5.9f, 18.0f));
        CAPTURE(scale);
        const Vec3 n = normalize(dir * scale);
        CHECK(approx(length(n), 1.0f, 2e-6f));
        CHECK(dot(n, dir) >= 1.0f - 2e-6f);
    }
}

TEST_CASE("perpendicular_basis gives a right-handed orthonormal basis") {
    Rng rng(7, 1);
    for (int i = 0; i < 200; ++i) {
        CAPTURE(i);
        const Vec3 fixed[] = {Vec3(0, 0, 1), Vec3(0, 0, -1), Vec3(1, 0, 0), Vec3(0, 1, 0)};
        const Vec3 dir = i < 4 ? fixed[i] : rand_unit(rng);
        Vec3 u, v;
        perpendicular_basis(dir, &u, &v);
        CHECK(approx(length(u), 1.0f, 1e-4f));
        CHECK(approx(length(v), 1.0f, 1e-4f));
        CHECK(approx(dot(u, v), 0.0f, 1e-4f));
        CHECK(approx(cross(u, v), dir, 1e-3f));
    }
}

TEST_CASE("angle_vectors follows the Quake conventions") {
    const struct {
        Angles angles;
        Vec3 forward, right, up;
    } cases[] = {
        {Angles(0, 0, 0), Vec3(1, 0, 0), Vec3(0, -1, 0), Vec3(0, 0, 1)},
        {Angles(0, 90, 0), Vec3(0, 1, 0), Vec3(1, 0, 0), Vec3(0, 0, 1)},
        {Angles(90, 0, 0), Vec3(0, 0, -1), Vec3(0, -1, 0), Vec3(1, 0, 0)},  // positive pitch looks down
        {Angles(0, 0, 90), Vec3(1, 0, 0), Vec3(0, 0, -1), Vec3(0, -1, 0)},
    };
    for (const auto& c : cases) {
        Vec3 f, r, u;
        angle_vectors(c.angles, &f, &r, &u);
        CHECK(approx(f, c.forward));
        CHECK(approx(r, c.right));
        CHECK(approx(u, c.up));
    }
}

TEST_CASE("math property: quaternion, matrix and vector forms of angles agree") {
    Rng rng(1357);
    for (int i = 0; i < 2000; ++i) {
        const Angles a = rand_angles(rng);
        CAPTURE(a.pitch);
        CAPTURE(a.yaw);
        CAPTURE(a.roll);
        Vec3 f, r, u;
        angle_vectors(a, &f, &r, &u);
        CHECK(approx(cross(f, -r), u));  // right-handed: forward x left = up
        CHECK(approx(length(r), 1.0f));
        const Quat q = angles_to_quat(a);
        CHECK(approx(rotate(q, Vec3(1, 0, 0)), f));
        CHECK(approx(rotate(q, Vec3(0, 1, 0)), -r));
        CHECK(approx(rotate(q, Vec3(0, 0, 1)), u));
        const Mat3 m = angles_to_mat3(a);
        CHECK(approx(m.col(0), f));
        CHECK(approx(m.col(1), -r));
        CHECK(approx(m.col(2), u));

        const Angles back = vec_to_angles(f);
        CHECK(std::fabs(back.pitch) <= 90.0f);
        CHECK(back.yaw > -180.0f);
        CHECK(back.yaw <= 180.0f);
        CHECK(approx(angles_forward(back), f));
    }
    CHECK(vec_to_angles(Vec3(0, 0, -1)).pitch == 90.0f);
    CHECK(vec_to_angles(Vec3(0, 0, 1)).pitch == -90.0f);
    CHECK(approx(vec_to_angles(Vec3(-1, 0, 0)).yaw, 180.0f));
}

TEST_CASE("angle wrapping and 16-bit angles") {
    CHECK(angle_normalize180(190.0f) == -170.0f);
    CHECK(angle_normalize180(-180.0f) == 180.0f);
    CHECK(angle_mod(kInf) == 0.0f);
    CHECK(angle_mod(kNan) == 0.0f);
    CHECK(angle_normalize180(-kInf) == 0.0f);
    CHECK(angle_to_u16(90.0f) == 16384);
    CHECK(angle_to_u16(-90.0f) == 49152);
    CHECK(angle_to_u16(359.999f) == 0);  // rounds up and wraps
    CHECK(u16_to_angle_signed(49152) == -90.0f);
    CHECK(round_to_i32(1e20f) == 2147483647);
    CHECK(round_to_i32(kNan) == 0);
    Rng rng(97531);
    for (int i = 0; i < 20000; ++i) {
        const f32 a = rng.range_f32(-1e5f, 1e5f);
        CAPTURE(a);
        const f32 m = angle_mod(a);
        CHECK(m >= 0.0f);
        CHECK(m < 360.0f);
        const f32 n = angle_normalize180(a);
        CHECK(n > -180.0f);
        CHECK(n <= 180.0f);
        const f64 turns = (static_cast<f64>(a) - n) / 360.0;  // same direction
        CHECK(std::fabs(turns - std::round(turns)) <= 1e-8 * std::fabs(static_cast<f64>(a)) + 1e-6);
        CHECK(std::fabs(angle_normalize180(u16_to_angle(angle_to_u16(n)) - n)) <= 360.0f / 65536.0f);
    }
}

TEST_CASE("deterministic trigonometry: accuracy, exact values and non-finite input") {
    const auto error = [](f32 value, f64 exact) { return std::fabs(static_cast<f64>(value) - exact); };
    f64 sin_error = 0, cos_error = 0, atan_error = 0, atan2_error = 0;
    bool sincos_agrees = true;  // det_sincos must match det_sin/det_cos bit-exactly
    Rng rng(3);
    for (int i = 0; i < 200000; ++i) {
        const f32 x = rng.range_f32(-1.0f, 1.0f) * (i % 50 == 0 ? 1e6f : 100.0f);
        f32 s, c;
        det_sincos(x, &s, &c);
        sincos_agrees &= s == det_sin(x) && c == det_cos(x);
        sin_error = std::max(sin_error, error(s, std::sin(static_cast<f64>(x))));
        cos_error = std::max(cos_error, error(c, std::cos(static_cast<f64>(x))));
        atan_error = std::max(atan_error, error(det_atan(x), std::atan(static_cast<f64>(x))));
        const f32 ay = rng.range_f32(-1000, 1000) * (rng.next_bool() ? 1.0f : 0.001f);
        const f32 ax = rng.range_f32(-1000, 1000) * (rng.next_bool() ? 1.0f : 0.001f);
        atan2_error =
            std::max(atan2_error, error(det_atan2(ay, ax), std::atan2(static_cast<f64>(ay), static_cast<f64>(ax))));
    }
    CHECK(sincos_agrees);
    CHECK(sin_error <= 6.0e-8);
    CHECK(cos_error <= 6.0e-8);
    CHECK(atan_error <= 1.2e-7);
    CHECK(atan2_error <= 2.4e-7);

    // Exact double operations: the same correctly rounded value on every compiler.
    CHECK(det_sin(1.0f) == 0.84147096f);
    CHECK(det_cos(1.0f) == 0.54030228f);
    CHECK(det_atan2(1.0f, 1.0f) == 0.78539819f);
    CHECK(det_sin(0.0f) == 0.0f);
    CHECK(det_cos(0.0f) == 1.0f);
    CHECK(det_atan2(0.0f, -1.0f) == kPi);
    CHECK(det_atan2(1.0f, 0.0f) == det_atan2(1.0f, 1.0f) * 2.0f);
    CHECK(det_atan2(0.0f, 0.0f) == 0.0f);
    CHECK(det_sqrt(16.0f) == 4.0f);

    // Regression: the range reduction converted a NaN quadrant to an integer.
    for (const f32 x : {kNan, kInf, -kInf}) {
        f32 s = 0.0f, c = 0.0f;
        det_sincos(x, &s, &c);
        CHECK((std::isnan(s) && std::isnan(c) && std::isnan(det_sin(x)) && std::isnan(det_cos(x))));
    }
    CHECK(std::isfinite(det_cos(-3.4e38f)));
}

TEST_CASE("math property: Mat4 products, transposes and inverses") {
    const Mat4 ts = Mat4::translation(Vec3(1, 2, 3)) * Mat4::scale(Vec3(2, 2, 2));  // scale first, then translate
    CHECK(transform_point(ts, Vec3(1, 1, 1)) == Vec3(3, 4, 5));
    CHECK(transform_vector(ts, Vec3(1, 1, 1)) == Vec3(2, 2, 2));
    CHECK(ts.col(3) == Vec4(1, 2, 3, 1));
    CHECK(approx(transform_point(Mat4::rotation(Vec3(0, 0, 1), kHalfPi), Vec3(1, 0, 0)), Vec3(0, 1, 0)));
    CHECK(nearly_equal(inverse(Mat4::zero()), Mat4::identity()));  // singular

    Rng rng(4321);
    const auto rand_trs = [&rng] {
        const Vec3 t = rand_vec(rng, 100.0f);
        const Quat r = rand_quat(rng);
        return Mat4::from_trs(t, r, rand_vec(rng, 0.25f, 3.0f));
    };
    for (int i = 0; i < 1000; ++i) {
        CAPTURE(i);
        const Mat4 a = rand_trs();
        const Mat4 b = rand_trs();
        const Vec3 p = rand_vec(rng, 100.0f);
        CHECK(approx(transform_point(a * b, p), transform_point(a, transform_point(b, p)), 5e-2f));
        CHECK(nearly_equal(transpose(a * b), transpose(b) * transpose(a), 1e-3f));
        // Both inverse algorithms agree and invert.
        CHECK(nearly_equal(inverse(a), inverse_affine(a), 1e-4f));
        CHECK(nearly_equal(a * inverse_affine(a), Mat4::identity(), 1e-4f));
    }
}

TEST_CASE("math property: quaternions agree with matrices, nlerp stays unit length") {
    CHECK(approx(rotate(Quat::from_axis_angle(Vec3(0, 0, 1), kHalfPi), Vec3(1, 0, 0)), Vec3(0, 1, 0)));
    Rng rng(2468);
    for (int i = 0; i < 2000; ++i) {
        CAPTURE(i);
        const Quat q = rand_quat(rng);
        const Quat r = rand_quat(rng);
        const Vec3 v = rand_vec(rng, 100.0f);
        const Mat3 m = to_mat3(q);
        CHECK(approx(m * v, rotate(q, v), 1e-3f));
        CHECK(approx(determinant(m), 1.0f));
        CHECK(approx(std::fabs(dot(Quat::from_mat3(m), q)), 1.0f));  // q and -q are the same rotation
        CHECK(approx(rotate(q * r, v), rotate(q, rotate(r, v)), 1e-3f));
        CHECK(approx(rotate(inverse(q), rotate(q, v)), v, 1e-3f));
        const Quat n = nlerp(q, r, rng.next_f32());
        CHECK(approx(dot(n, n), 1.0f));
        CHECK(approx(rotate(nlerp(q, r, 0.0f), v), rotate(q, v), 1e-3f));
        CHECK(approx(rotate(nlerp(q, r, 1.0f), v), rotate(r, v), 1e-3f));
    }
}

TEST_CASE("view_matrix maps engine space to GL view space") {
    const Vec3 eye(100, 200, 50);
    const Mat4 view = view_matrix(eye, Angles(0, 0, 0));
    // Forward (+X) becomes -Z, right (-Y) becomes +X, up (+Z) becomes +Y.
    CHECK(approx(transform_point(view, eye + Vec3(10, -5, 7)), Vec3(5, 7, -10)));
    const Angles a(-20, 135, 0);
    Vec3 f, r, u;
    angle_vectors(a, &f, &r, &u);
    CHECK(approx(transform_point(view_matrix(eye, a), eye + f * 10.0f + r * 5.0f + u * 7.0f), Vec3(5, 7, -10), 1e-3f));
}

TEST_CASE("perspective and orthographic projections") {
    const auto project = [](const Mat4& m, Vec3 p) {
        const Vec4 c = m * Vec4(p.x, p.y, p.z, 1.0f);
        return Vec3(c.x / c.w, c.y / c.w, c.z / c.w);
    };
    const f32 n = 4.0f, f = 4096.0f;
    for (const bool zero_to_one : {false, true}) {
        const Mat4 p = perspective(deg_to_rad(74.0f), 16.0f / 9.0f, n, f, zero_to_one);
        CHECK(approx(project(p, Vec3(0, 0, -n)).z, zero_to_one ? 0.0f : -1.0f, 1e-4f));
        CHECK(approx(project(p, Vec3(0, 0, -f)).z, 1.0f, 1e-4f));
        CHECK(approx(project(p, Vec3(0, std::tan(deg_to_rad(37.0f)) * 100.0f, -100)).y, 1.0f, 1e-4f));
    }
    const Mat4 h = perspective_hfov(deg_to_rad(90.0f), 4.0f / 3.0f, n, f, false);
    CHECK(approx(project(h, Vec3(100, 0, -100)).x, 1.0f, 1e-4f));
    CHECK(approx(rad_to_deg(hor_plus_fov(deg_to_rad(90.0f), 16.0f / 9.0f)), 106.26f, 0.01f));

    const Mat4 o = ortho(0, 1280, 720, 0, -1, 1, true);
    CHECK(approx(transform_point(o, Vec3(0, 0, 0)), Vec3(-1, 1, 0.5f)));
    CHECK(approx(transform_point(o, Vec3(1280, 720, 0)), Vec3(1, -1, 0.5f)));
    CHECK(approx(transform_point(ortho(0, 1280, 720, 0, -1, 1, false), Vec3(1280, 720, 0)), Vec3(1, -1, 0)));
}

TEST_CASE("Plane and Bounds") {
    const Plane p = Plane(Vec3(0, 0, 2), 4).normalized();
    CHECK(p.dist == 2.0f);
    CHECK(p.distance(Vec3(5, 5, 15)) == 13.0f);

    Bounds b;
    CHECK(b.empty());
    b.add_point(Vec3(1, 2, 3));
    CHECK_FALSE(b.empty());
    b.add_point(Vec3(-1, 0, 5));
    CHECK(b == Bounds(Vec3(-1, 0, 3), Vec3(1, 2, 5)));
    CHECK(b.center() == Vec3(0, 1, 4));
    CHECK(b.extents() == Vec3(1, 1, 1));
    CHECK(b.contains(Vec3(0, 1, 4)));
    CHECK_FALSE(b.contains(Vec3(0, 3, 4)));
    CHECK(b.intersects(Bounds(Vec3(1, 2, 5), Vec3(9, 9, 9))));  // touching
    CHECK_FALSE(b.intersects(Bounds(Vec3(2, 2, 5), Vec3(9, 9, 9))));
    CHECK(b.expanded(1.0f).mins == Vec3(-2, -1, 2));
    Bounds u;
    u.add_bounds(b);
    u.add_bounds(Bounds());  // empty: no effect
    CHECK(u == b);
}

TEST_CASE("math property: transform_bounds contains every transformed point and is tight") {
    Rng rng(77);
    for (int i = 0; i < 1000; ++i) {
        CAPTURE(i);
        const Vec3 t = rand_vec(rng, 500.0f);
        const Quat r = rand_quat(rng);
        const Mat4 m = Mat4::from_trs(t, r, rand_vec(rng, 0.1f, 4.0f));
        const Vec3 c = rand_vec(rng, 300.0f);
        const Vec3 h = rand_vec(rng, 0.0f, 100.0f);
        const Bounds b(c - h, c + h);
        const Bounds tb = transform_bounds(m, b);
        const f32 tol = 1e-4f * (1.0f + length(tb.maxs - tb.mins) + length(tb.center()));
        Bounds reached;
        for (int s = 0; s < 16; ++s) {
            const Vec3 p = transform_point(m, point_in(b, s, rng));
            CHECK(tb.expanded(tol).contains(p));
            reached.add_point(p);
        }
        CHECK(approx(reached.mins, tb.mins, tol));
        CHECK(approx(reached.maxs, tb.maxs, tol));
    }
}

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
        for (int i = 0; i < 100; ++i) {
            // Boxes and spheres around the view volume (biased forward).
            const Vec3 ahead = angles_forward(ang) * rng.range_f32(-200.0f, 3000.0f);
            const Vec3 c = eye + ahead + rand_vec(rng, 1500.0f);
            const Vec3 h = rand_vec(rng, 0.0f, 300.0f);
            const Bounds b(c - h, c + h);
            const f32 radius = rng.range_f32(0.0f, 300.0f);
            const bool kept = f.test_bounds(b);
            ++(kept ? kept_boxes : culled_boxes);
            for (int s = 0; s < 40; ++s) {
                const Vec3 p = point_in(b, s, rng);
                const int cls = clip_class(vp, p);
                if (cls != 0) CHECK(f.test_sphere(p, 0.0f) == (cls > 0));
                if (cls > 0) CHECK(kept);
                inside_points += cls > 0;
                const Vec3 q = c + rand_unit(rng) * (radius * rng.next_f32());
                if (clip_class(vp, q) > 0) CHECK(f.test_sphere(c, radius));
            }
        }
    }
    CHECK(inside_points > 1000);
    CHECK(culled_boxes > 1000);
    CHECK(kept_boxes > 500);

    // Direct3D depth (0..1).
    const Mat4 d3d =
        perspective_hfov(deg_to_rad(90.0f), 4.0f / 3.0f, 4.0f, 1000.0f, true) * view_matrix(Vec3(), Angles(0, 180, 0));
    const Frustum back = Frustum::from_matrix(d3d, true);
    CHECK(back.test_sphere(Vec3(-100, 0, 0), 0.0f));
    CHECK_FALSE(back.test_sphere(Vec3(100, 0, 0), 0.0f));
    CHECK_FALSE(back.test_sphere(Vec3(-2, 0, 0), 0.0f));  // closer than znear
}
