// Tests for engine/core math.
#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <initializer_list>

#include "engine/core/math.h"
#include "engine/core/rng.h"

using namespace grim;

namespace {

bool approx(Vec3 a, Vec3 b, f32 eps = 1e-5f) { return nearly_equal(a, b, eps); }

Mat4 random_matrix(Rng& rng) {
    Mat4 m;
    for (f32& v : m.m) v = rng.range_f32(-2.0f, 2.0f);
    return m;
}

}  // namespace

TEST_CASE("Vec3 operations") {
    const Vec3 a(1, 2, 3), b(4, 5, 6);
    CHECK(a + b == Vec3(5, 7, 9));
    CHECK(b - a == Vec3(3, 3, 3));
    CHECK(a * 2.0f == Vec3(2, 4, 6));
    CHECK(dot(a, b) == doctest::Approx(32.0f));
    CHECK(cross(Vec3::unit_x(), Vec3::unit_y()) == Vec3::unit_z());
    CHECK(length(Vec3(3, 4, 0)) == doctest::Approx(5.0f));
    CHECK(length2d(Vec3(3, 4, 100)) == doctest::Approx(5.0f));
    CHECK(length_sq(a) == doctest::Approx(14.0f));
    CHECK(approx(normalize(Vec3(0, 0, 9)), Vec3(0, 0, 1)));
    CHECK(normalize(Vec3()) == Vec3());  // safe
    CHECK(lerp(a, b, 0.5f) == Vec3(2.5f, 3.5f, 4.5f));
    CHECK(min(a, Vec3(0, 5, 1)) == Vec3(0, 2, 1));
    CHECK(max(a, Vec3(0, 5, 1)) == Vec3(1, 5, 3));
    CHECK(clamp(Vec3(-5, 5, 0.5f), Vec3(0), Vec3(1)) == Vec3(0, 1, 0.5f));
    CHECK(abs(Vec3(-1, 2, -3)) == Vec3(1, 2, 3));
    Vec3 v(0, 3, 4);
    CHECK(normalize_in_place(v) == doctest::Approx(5.0f));
    CHECK(approx(v, Vec3(0, 0.6f, 0.8f)));
    CHECK(madd(Vec3(1, 1, 1), 2.0f, Vec3(1, 0, 0)) == Vec3(3, 1, 1));
    CHECK(approx(reflect(Vec3(1, -1, 0), Vec3(0, 1, 0)), Vec3(1, 1, 0)));
    CHECK(abs(-3) == 3);
    CHECK(min(2, 7) == 2);
    CHECK(clamp(15, 0, 10) == 10);
}

TEST_CASE("perpendicular_basis gives two unit vectors at right angles to the direction") {
    Rng rng(7, 1);
    const Vec3 fixed[] = {Vec3(0, 0, 1), Vec3(0, 0, -1), Vec3(1, 0, 0), Vec3(0, 1, 0),
                          normalize(Vec3(0.3f, 0.3f, 0.95f))};
    for (int i = 0; i < 200; ++i) {
        const Vec3 dir =
            i < 5 ? fixed[i] : normalize(Vec3(rng.range_f32(-1, 1), rng.range_f32(-1, 1), rng.range_f32(-1, 1)));
        Vec3 u, v;
        perpendicular_basis(dir, &u, &v);
        CAPTURE(i);
        CHECK(length(u) == doctest::Approx(1.0f).epsilon(1e-4));
        CHECK(length(v) == doctest::Approx(1.0f).epsilon(1e-4));
        CHECK(std::fabs(dot(u, dir)) < 1e-4f);
        CHECK(std::fabs(dot(v, dir)) < 1e-4f);
        CHECK(std::fabs(dot(u, v)) < 1e-4f);
        CHECK(length(cross(u, v) - dir) < 1e-3f);  // right-handed: u x v = dir
    }
}

TEST_CASE("angle_vectors follows the Quake conventions") {
    Vec3 f, r, u;
    angle_vectors(Angles(0, 0, 0), &f, &r, &u);
    CHECK(approx(f, Vec3(1, 0, 0)));
    CHECK(approx(r, Vec3(0, -1, 0)));
    CHECK(approx(u, Vec3(0, 0, 1)));

    angle_vectors(Angles(0, 90, 0), &f, &r, &u);
    CHECK(approx(f, Vec3(0, 1, 0)));
    CHECK(approx(r, Vec3(1, 0, 0)));

    angle_vectors(Angles(90, 0, 0), &f, nullptr, &u);  // positive pitch looks down
    CHECK(approx(f, Vec3(0, 0, -1)));
    CHECK(approx(u, Vec3(1, 0, 0)));

    angle_vectors(Angles(-45, 180, 0), &f, nullptr, nullptr);
    CHECK(approx(f, Vec3(-0.70710678f, 0, 0.70710678f)));

    // Roll 90: the right vector points down.
    angle_vectors(Angles(0, 0, 90), nullptr, &r, &u);
    CHECK(approx(r, Vec3(0, 0, -1)));
    CHECK(approx(u, Vec3(0, -1, 0)));

    // Orthonormal right-handed basis for arbitrary angles: forward x left = up.
    Rng rng(7);
    for (int i = 0; i < 200; ++i) {
        const Angles a(rng.range_f32(-89, 89), rng.range_f32(-360, 360), rng.range_f32(-180, 180));
        angle_vectors(a, &f, &r, &u);
        CHECK(length(f) == doctest::Approx(1.0f).epsilon(1e-5));
        CHECK(dot(f, r) == doctest::Approx(0.0f).epsilon(1e-5));
        CHECK(approx(cross(f, -r), u, 1e-5f));
    }
}

TEST_CASE("vec_to_angles round-trips through angle_vectors") {
    Rng rng(11);
    for (int i = 0; i < 500; ++i) {
        const Vec3 dir = normalize(Vec3(rng.range_f32(-1, 1), rng.range_f32(-1, 1), rng.range_f32(-1, 1)));
        if (length_sq(dir) < 0.5f) continue;
        const Angles a = vec_to_angles(dir);
        CHECK(a.pitch >= -90.0f);
        CHECK(a.pitch <= 90.0f);
        CHECK(a.yaw > -180.0f);
        CHECK(a.yaw <= 180.0f);
        CHECK(approx(angles_forward(a), dir, 1e-5f));
    }
    CHECK(vec_to_angles(Vec3(0, 0, -1)).pitch == 90.0f);
    CHECK(vec_to_angles(Vec3(0, 0, 1)).pitch == -90.0f);
    CHECK(vec_to_angles(Vec3(0, 1, 0)).yaw == doctest::Approx(90.0f));
    CHECK(vec_to_angles(Vec3(-1, 0, 0)).yaw == doctest::Approx(180.0f));
}

TEST_CASE("angle wrapping and interpolation") {
    CHECK(angle_mod(370.0f) == doctest::Approx(10.0f));
    CHECK(angle_mod(-10.0f) == doctest::Approx(350.0f));
    CHECK(angle_mod(360.0f) == 0.0f);
    CHECK(angle_normalize180(190.0f) == doctest::Approx(-170.0f));
    CHECK(angle_normalize180(-180.0f) == doctest::Approx(180.0f));
    CHECK(angle_normalize180(180.0f) == doctest::Approx(180.0f));
    CHECK(angle_lerp(350.0f, 10.0f, 0.5f) == doctest::Approx(0.0f).epsilon(1e-4));
    CHECK(angle_lerp(170.0f, -170.0f, 0.5f) == doctest::Approx(180.0f));
    CHECK(angle_delta(10.0f, 350.0f) == doctest::Approx(-20.0f));
}

TEST_CASE("angle and range quantisation") {
    CHECK(angle_to_u16(0.0f) == 0);
    CHECK(angle_to_u16(90.0f) == 16384);
    CHECK(angle_to_u16(-90.0f) == 49152);
    CHECK(angle_to_u16(359.999f) == 0);  // rounds up and wraps
    CHECK(u16_to_angle(16384) == doctest::Approx(90.0f));
    CHECK(u16_to_angle_signed(49152) == doctest::Approx(-90.0f));
    for (int i = 0; -720.0f + 7.3f * static_cast<f32>(i) < 720.0f; ++i) {
        const f32 a = -720.0f + 7.3f * static_cast<f32>(i);
        CHECK(std::fabs(angle_delta(a, u16_to_angle(angle_to_u16(a)))) <= 360.0f / 65536.0f);
    }
    CHECK(quantize_range(-5.0f, -5.0f, 5.0f, 8) == 0u);
    CHECK(quantize_range(5.0f, -5.0f, 5.0f, 8) == 255u);
    CHECK(quantize_range(100.0f, -5.0f, 5.0f, 8) == 255u);  // clamped
    CHECK(dequantize_range(255, -5.0f, 5.0f, 8) == 5.0f);
    CHECK(dequantize_range(0, -5.0f, 5.0f, 8) == -5.0f);
    CHECK(quantize_fixed(1.0625f, 8.0f) == 9);  // 8.5 rounds up
    CHECK(quantize_fixed(-1.0f, 8.0f) == -8);
    CHECK(dequantize_fixed(9, 8.0f) == 1.125f);
    CHECK(round_to_i32(1e20f) == 2147483647);
    CHECK(round_to_i32(std::nanf("")) == 0);
}

TEST_CASE("deterministic trigonometry accuracy sweep") {
    f64 max_sin = 0, max_cos = 0, max_atan2 = 0, max_acos = 0, max_asin = 0, max_atan = 0;
    bool sincos_agrees = true;  // det_sincos must match det_sin/det_cos bit-exactly
    for (int i = -200000; i <= 200000; ++i) {
        const f32 x = static_cast<f32>(i) * 0.0005f;  // [-100, 100] radians
        f32 s, c;
        det_sincos(x, &s, &c);
        sincos_agrees &= (s == det_sin(x)) && (c == det_cos(x));
        max_sin = std::max(max_sin, std::fabs(static_cast<f64>(s) - std::sin(static_cast<f64>(x))));
        max_cos = std::max(max_cos, std::fabs(static_cast<f64>(det_cos(x)) - std::cos(static_cast<f64>(x))));
    }
    // Large arguments are still accurate after range reduction.
    for (f32 x : {1000.0f, 12345.678f, 99999.5f, -54321.0f, 999999.0f}) {
        max_sin = std::max(max_sin, std::fabs(static_cast<f64>(det_sin(x)) - std::sin(static_cast<f64>(x))));
    }
    Rng rng(3);
    for (int i = 0; i < 200000; ++i) {
        const f32 y = rng.range_f32(-1000, 1000) * (rng.next_bool() ? 1.0f : 0.001f);
        const f32 x = rng.range_f32(-1000, 1000) * (rng.next_bool() ? 1.0f : 0.001f);
        max_atan2 = std::max(max_atan2, std::fabs(static_cast<f64>(det_atan2(y, x)) -
                                                  std::atan2(static_cast<f64>(y), static_cast<f64>(x))));
        const f32 t = rng.range_f32(-50, 50);
        max_atan = std::max(max_atan, std::fabs(static_cast<f64>(det_atan(t)) - std::atan(static_cast<f64>(t))));
        const f32 u = rng.range_f32(-1, 1);
        max_acos = std::max(max_acos, std::fabs(static_cast<f64>(det_acos(u)) - std::acos(static_cast<f64>(u))));
        max_asin = std::max(max_asin, std::fabs(static_cast<f64>(det_asin(u)) - std::asin(static_cast<f64>(u))));
    }
    MESSAGE("det max abs error: sin ", max_sin, " cos ", max_cos, " atan2 ", max_atan2, " atan ", max_atan, " acos ",
            max_acos, " asin ", max_asin);
    CHECK(sincos_agrees);
    CHECK(max_sin <= 1e-6);
    CHECK(max_cos <= 1e-6);
    CHECK(max_sin <= 6.0e-8);  // tighter documented bound
    CHECK(max_cos <= 6.0e-8);
    CHECK(max_atan2 <= 2.4e-7);
    CHECK(max_atan <= 1.2e-7);
    CHECK(max_acos <= 2.4e-7);
    CHECK(max_asin <= 2.4e-7);

    // Special values.
    CHECK(det_sin(0.0f) == 0.0f);
    CHECK(det_cos(0.0f) == 1.0f);
    CHECK(det_atan2(0.0f, 1.0f) == 0.0f);
    CHECK(det_atan2(0.0f, -1.0f) == doctest::Approx(kPi));
    CHECK(det_atan2(1.0f, 0.0f) == doctest::Approx(kHalfPi));
    CHECK(det_atan2(0.0f, 0.0f) == 0.0f);
    CHECK(det_acos(2.0f) == 0.0f);  // clamped
    CHECK(std::isnan(det_sin(std::nanf(""))));
    CHECK(det_sqrt(16.0f) == 4.0f);
}

TEST_CASE("deterministic trigonometry golden bits") {
    // Results are computed with exact double operations, so they must be the
    // correctly rounded float values on every compiler; spot-check a few.
    CHECK(det_sin(1.0f) == 0.84147096f);
    CHECK(det_cos(1.0f) == 0.54030228f);
    CHECK(det_sin(kPi) == static_cast<f32>(std::sin(static_cast<f64>(kPi))));
    CHECK(det_atan2(1.0f, 1.0f) == 0.78539819f);
}

TEST_CASE("Mat4 multiply, transpose and inverse") {
    const Mat4 t = Mat4::translation(Vec3(1, 2, 3));
    const Mat4 s = Mat4::scale(Vec3(2, 2, 2));
    const Mat4 ts = t * s;  // scale first, then translate
    CHECK(approx(transform_point(ts, Vec3(1, 1, 1)), Vec3(3, 4, 5)));
    CHECK(approx(transform_vector(ts, Vec3(1, 1, 1)), Vec3(2, 2, 2)));
    CHECK(ts.col(3) == Vec4(1, 2, 3, 1));
    CHECK(transpose(transpose(ts)).m[12] == ts.m[12]);
    CHECK(nearly_equal(inverse(ts) * ts, Mat4::identity()));
    CHECK(nearly_equal(inverse_affine(ts), inverse(ts)));

    const Mat4 r = Mat4::rotation(Vec3(0, 0, 1), kHalfPi);
    CHECK(approx(transform_point(r, Vec3(1, 0, 0)), Vec3(0, 1, 0)));

    Rng rng(99);
    for (int i = 0; i < 100; ++i) {
        const Mat4 m = random_matrix(rng);
        Mat4 inv;
        if (!try_inverse(m, &inv)) continue;
        CHECK(nearly_equal(m * inv, Mat4::identity(), 1e-3f));
        CHECK(nearly_equal(inv * m, Mat4::identity(), 1e-3f));
    }
    Mat4 singular = Mat4::zero();
    Mat4 out;
    CHECK_FALSE(try_inverse(singular, &out));
    CHECK(nearly_equal(inverse(singular), Mat4::identity()));

    const Mat3 m3 = Mat3::rotation(Vec3(1, 1, 0), 0.7f);
    Mat3 m3i;
    REQUIRE(try_inverse(m3, &m3i));
    const Mat3 should_be_identity = m3 * m3i;
    for (int k = 0; k < 9; ++k) CHECK(should_be_identity.m[k] == doctest::Approx(Mat3::identity().m[k]).epsilon(1e-5));
}

TEST_CASE("view_matrix maps engine space to GL view space") {
    const Vec3 eye(100, 200, 50);
    const Angles angles(0, 0, 0);
    const Mat4 view = view_matrix(eye, angles);
    // A point in front of the camera (+X in engine space) has negative view Z.
    const Vec3 front = transform_point(view, eye + Vec3(10, 0, 0));
    CHECK(front.z == doctest::Approx(-10.0f));
    CHECK(front.x == doctest::Approx(0.0f));
    // The player's right (-Y) maps to +X, up (+Z) maps to +Y.
    CHECK(transform_point(view, eye + Vec3(0, -5, 0)).x == doctest::Approx(5.0f));
    CHECK(transform_point(view, eye + Vec3(0, 0, 7)).y == doctest::Approx(7.0f));

    // Looking down (pitch 90): a point below the camera is in front.
    const Mat4 down = view_matrix(eye, Angles(90, 0, 0));
    CHECK(transform_point(down, eye + Vec3(0, 0, -20)).z == doctest::Approx(-20.0f));

    // Agrees with look_at for the same direction.
    const Angles a(-20, 135, 0);
    const Mat4 la = look_at(eye, eye + angles_forward(a) * 10.0f, Vec3(0, 0, 1));
    CHECK(nearly_equal(view_matrix(eye, a), la, 1e-4f));
}

TEST_CASE("perspective depth ranges") {
    const f32 n = 4.0f, f = 4096.0f;
    for (bool zero_to_one : {false, true}) {
        const Mat4 p = perspective(deg_to_rad(74.0f), 16.0f / 9.0f, n, f, zero_to_one);
        const Vec3 near_ndc = transform_point_projective(p, Vec3(0, 0, -n));
        const Vec3 far_ndc = transform_point_projective(p, Vec3(0, 0, -f));
        CHECK(near_ndc.z == doctest::Approx(zero_to_one ? 0.0f : -1.0f).epsilon(1e-4));
        CHECK(far_ndc.z == doctest::Approx(1.0f).epsilon(1e-4));
        // Vertical FOV edge maps to y = 1.
        const f32 y_edge = std::tan(deg_to_rad(37.0f)) * 100.0f;
        CHECK(transform_point_projective(p, Vec3(0, y_edge, -100)).y == doctest::Approx(1.0f).epsilon(1e-4));
    }
    // Horizontal FOV variant: the horizontal edge maps to x = 1.
    const Mat4 h = perspective_hfov(deg_to_rad(90.0f), 4.0f / 3.0f, n, f, false);
    CHECK(transform_point_projective(h, Vec3(100, 0, -100)).x == doctest::Approx(1.0f).epsilon(1e-4));
    // Hor+: 90 at 4:3 widens to ~106.26 at 16:9.
    CHECK(rad_to_deg(hor_plus_fov(deg_to_rad(90.0f), 16.0f / 9.0f)) == doctest::Approx(106.26f).epsilon(1e-3));

    const Mat4 o = ortho(0, 1280, 720, 0, -1, 1, true);
    CHECK(approx(transform_point(o, Vec3(0, 0, 0)), Vec3(-1, 1, 0.5f)));
    CHECK(approx(transform_point(o, Vec3(1280, 720, 0)), Vec3(1, -1, 0.5f)));
}

TEST_CASE("Quat rotation, slerp and matrix conversion") {
    const Quat q = Quat::from_axis_angle(Vec3(0, 0, 1), kHalfPi);
    CHECK(approx(rotate(q, Vec3(1, 0, 0)), Vec3(0, 1, 0)));
    CHECK(approx(to_mat3(q) * Vec3(1, 0, 0), Vec3(0, 1, 0)));
    const Quat back = Quat::from_mat3(to_mat3(q));
    CHECK(std::fabs(dot(back, q)) == doctest::Approx(1.0f));

    const Quat a = Quat::identity();
    const Quat b = Quat::from_axis_angle(Vec3(0, 0, 1), deg_to_rad(120.0f));
    const Quat mid = slerp(a, b, 0.5f);
    CHECK(approx(rotate(mid, Vec3(1, 0, 0)), Vec3(std::cos(deg_to_rad(60.0f)), std::sin(deg_to_rad(60.0f)), 0), 1e-5f));
    CHECK(approx(rotate(slerp(a, b, 0.0f), Vec3(1, 0, 0)), Vec3(1, 0, 0)));
    CHECK(approx(rotate(slerp(a, b, 1.0f), Vec3(1, 0, 0)), rotate(b, Vec3(1, 0, 0)), 1e-5f));
    // Shortest path: slerp toward -b behaves like toward b.
    const Quat neg_b(-b.x, -b.y, -b.z, -b.w);
    CHECK(approx(rotate(slerp(a, neg_b, 0.5f), Vec3(1, 0, 0)), rotate(mid, Vec3(1, 0, 0)), 1e-5f));
    CHECK(approx(rotate(nlerp(a, b, 0.5f), Vec3(1, 0, 0)), rotate(mid, Vec3(1, 0, 0)), 1e-4f));

    const Quat composed = b * q;  // q first, then b
    CHECK(approx(rotate(composed, Vec3(1, 0, 0)), rotate(b, rotate(q, Vec3(1, 0, 0))), 1e-5f));
    CHECK(approx(rotate(inverse(q), rotate(q, Vec3(3, 4, 5))), Vec3(3, 4, 5), 1e-5f));

    // Angles -> quaternion agrees with angle_vectors.
    const Angles ang(30, 60, 10);
    Vec3 f, r, u;
    angle_vectors(ang, &f, &r, &u);
    const Quat qa = angles_to_quat(ang);
    CHECK(approx(rotate(qa, Vec3(1, 0, 0)), f, 1e-5f));
    CHECK(approx(rotate(qa, Vec3(0, 1, 0)), -r, 1e-5f));
    const Mat4 trs = Mat4::from_trs(Vec3(1, 2, 3), q, Vec3(2, 2, 2));
    CHECK(approx(transform_point(trs, Vec3(1, 0, 0)), Vec3(1, 4, 3), 1e-5f));
}

TEST_CASE("Plane and Bounds") {
    const Plane p = Plane::from_points(Vec3(0, 0, 10), Vec3(1, 0, 10), Vec3(0, 1, 10));
    CHECK(approx(p.normal, Vec3(0, 0, 1)));
    CHECK(p.dist == doctest::Approx(10.0f));
    CHECK(p.distance(Vec3(5, 5, 15)) == doctest::Approx(5.0f));
    CHECK(p.flipped().distance(Vec3(5, 5, 15)) == doctest::Approx(-5.0f));
    CHECK(Plane(Vec3(0, 0, 2), 4).normalized().dist == doctest::Approx(2.0f));

    Bounds b;
    CHECK(b.empty());
    b.add_point(Vec3(1, 2, 3));
    CHECK_FALSE(b.empty());
    b.add_point(Vec3(-1, 0, 5));
    CHECK(b.mins == Vec3(-1, 0, 3));
    CHECK(b.maxs == Vec3(1, 2, 5));
    CHECK(b.center() == Vec3(0, 1, 4));
    CHECK(b.extents() == Vec3(1, 1, 1));
    CHECK(b.contains(Vec3(0, 1, 4)));
    CHECK_FALSE(b.contains(Vec3(0, 3, 4)));
    CHECK(b.intersects(Bounds(Vec3(1, 2, 5), Vec3(9, 9, 9))));  // touching
    CHECK_FALSE(b.intersects(Bounds(Vec3(2, 2, 5), Vec3(9, 9, 9))));
    const Bounds e = b.expanded(1.0f);
    CHECK(e.mins == Vec3(-2, -1, 2));
    Bounds u;
    u.add_bounds(b);
    u.add_bounds(Bounds());  // empty: no effect
    CHECK(u == b);
    const Bounds moved = transform_bounds(Mat4::translation(Vec3(10, 0, 0)), b);
    CHECK(moved.mins == Vec3(9, 0, 3));
    const Bounds rotated =
        transform_bounds(Mat4::rotation(Vec3(0, 0, 1), kHalfPi), Bounds(Vec3(0, 0, 0), Vec3(2, 1, 1)));
    CHECK(approx(rotated.mins, Vec3(-1, 0, 0), 1e-5f));
    CHECK(approx(rotated.maxs, Vec3(0, 2, 1), 1e-5f));
}

TEST_CASE("Frustum culling") {
    const Vec3 eye(0, 0, 0);
    const Frustum f = Frustum::from_camera(eye, Angles(0, 0, 0), deg_to_rad(90.0f), 4.0f / 3.0f, 4.0f, 1000.0f);
    CHECK(f.test_point(Vec3(100, 0, 0)));            // straight ahead
    CHECK_FALSE(f.test_point(Vec3(-100, 0, 0)));     // behind
    CHECK_FALSE(f.test_point(Vec3(2, 0, 0)));        // closer than znear
    CHECK_FALSE(f.test_point(Vec3(2000, 0, 0)));     // beyond zfar
    CHECK(f.test_point(Vec3(100, 90, 0)));           // inside 45 degree half angle
    CHECK_FALSE(f.test_point(Vec3(100, 110, 0)));    // outside to the left
    CHECK(f.test_sphere(Vec3(100, 110, 0), 20.0f));  // sphere reaches in
    CHECK(f.test_bounds(Bounds(Vec3(50, -5, -5), Vec3(60, 5, 5))));
    CHECK_FALSE(f.test_bounds(Bounds(Vec3(-60, -5, -5), Vec3(-50, 5, 5))));
    CHECK(f.test_bounds(Bounds(Vec3(-10, -10, -10), Vec3(10, 10, 10))));  // contains the eye region

    // Turned around (yaw 180) the result flips; also with D3D depth.
    const Mat4 vp =
        perspective_hfov(deg_to_rad(90.0f), 4.0f / 3.0f, 4.0f, 1000.0f, true) * view_matrix(eye, Angles(0, 180, 0));
    const Frustum back = Frustum::from_matrix(vp, true);
    CHECK(back.test_point(Vec3(-100, 0, 0)));
    CHECK_FALSE(back.test_point(Vec3(100, 0, 0)));
    CHECK_FALSE(back.test_point(Vec3(-2, 0, 0)));
}
