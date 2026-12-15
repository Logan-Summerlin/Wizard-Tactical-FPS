// View math: Hor+ field of view, projection depth conventions (GL -1..1,
// D3D11 0..1), engine axes, frustum, viewmodel depth compression.
#include <doctest.h>

#include <cmath>
#include <initializer_list>

#include "engine/render/view.h"

using namespace grim;

namespace {

Vec3 ndc(const RenderView& v, Vec3 p) { return transform_point_projective(v.view_proj, p); }

RenderView make_view(bool d01, i32 w = 1280, i32 h = 720) {
    RenderView v;
    v.origin = Vec3(0.0f, 0.0f, 0.0f);
    v.angles = Angles(0.0f, 0.0f, 0.0f);  // looking down +X
    v.fov_x_deg = render_fov_x(90.0f, static_cast<f32>(w) / static_cast<f32>(h));
    v.znear = 4.0f;
    v.zfar = 8192.0f;
    render_view_compute(&v, w, h, d01);
    return v;
}

}  // namespace

TEST_CASE("Hor+ horizontal FOV") {
    CHECK(render_fov_x(90.0f, 4.0f / 3.0f) == doctest::Approx(90.0f).epsilon(1e-4));
    CHECK(render_fov_x(90.0f, 16.0f / 9.0f) == doctest::Approx(106.260f).epsilon(1e-4));
    CHECK(render_fov_x(90.0f, 16.0f / 10.0f) == doctest::Approx(100.389f).epsilon(1e-4));
    CHECK(render_fov_x(90.0f, 21.0f / 9.0f) == doctest::Approx(kRenderMaxFovX));  // capped
    CHECK(render_fov_x(110.0f, 4.0f / 3.0f) == doctest::Approx(110.0f));
    CHECK(render_fov_x(75.0f, 5.0f / 4.0f) < 75.0f);  // narrower than 4:3 -> narrower FOV
    // Robust against nonsense.
    CHECK(render_fov_x(0.0f, 16.0f / 9.0f) > 0.0f);
    CHECK(std::isfinite(render_fov_x(NAN, NAN)));
    CHECK(render_fov_x(500.0f, 4.0f / 3.0f) <= kRenderMaxFovX);
}

TEST_CASE("Hor+ keeps the vertical FOV constant") {
    const f32 v43 = render_fov_y_from_x(render_fov_x(90.0f, 4.0f / 3.0f), 4.0f / 3.0f);
    const f32 v169 = render_fov_y_from_x(render_fov_x(90.0f, 16.0f / 9.0f), 16.0f / 9.0f);
    const f32 v1610 = render_fov_y_from_x(render_fov_x(90.0f, 16.0f / 10.0f), 16.0f / 10.0f);
    CHECK(v43 == doctest::Approx(73.7398f).epsilon(1e-4));
    CHECK(v169 == doctest::Approx(v43).epsilon(1e-4));
    CHECK(v1610 == doctest::Approx(v43).epsilon(1e-4));
    CHECK(render_fov_y_from_x(90.0f, 1.0f) == doctest::Approx(90.0f));
}

TEST_CASE("projection depth conventions") {
    for (const bool d01 : {false, true}) {
        CAPTURE(d01);
        const RenderView v = make_view(d01);
        const f32 near_z = d01 ? 0.0f : -1.0f;
        CHECK(ndc(v, Vec3(4.0f, 0.0f, 0.0f)).z == doctest::Approx(near_z).epsilon(1e-4));
        CHECK(ndc(v, Vec3(8192.0f, 0.0f, 0.0f)).z == doctest::Approx(1.0f).epsilon(1e-4));
        // Depth grows with distance.
        CHECK(ndc(v, Vec3(100.0f, 0.0f, 0.0f)).z < ndc(v, Vec3(1000.0f, 0.0f, 0.0f)).z);
        CHECK(v.depth_zero_to_one == d01);
    }
}

TEST_CASE("engine axes map to screen directions") {
    const RenderView v = make_view(false);
    const Vec3 ahead = ndc(v, Vec3(100.0f, 0.0f, 0.0f));
    CHECK(ahead.x == doctest::Approx(0.0f).epsilon(1e-5));
    CHECK(ahead.y == doctest::Approx(0.0f).epsilon(1e-5));
    CHECK(ndc(v, Vec3(100.0f, -20.0f, 0.0f)).x > 0.0f);  // -Y is the player's right
    CHECK(ndc(v, Vec3(100.0f, 20.0f, 0.0f)).x < 0.0f);   // +Y is left
    CHECK(ndc(v, Vec3(100.0f, 0.0f, 20.0f)).y > 0.0f);   // +Z is up
    // At the edge of the horizontal FOV a point lands on x = 1.
    const f32 half = v.fov_x_deg * 0.5f * kDegToRad;
    CHECK(ndc(v, Vec3(100.0f, -100.0f * std::tan(half), 0.0f)).x == doctest::Approx(1.0f).epsilon(1e-4));
    // Positive pitch looks down.
    RenderView down = v;
    down.angles = Angles(30.0f, 0.0f, 0.0f);
    render_view_compute(&down, 1280, 720, false);
    CHECK(down.forward.z < 0.0f);
    CHECK(ndc(down, Vec3(100.0f, 0.0f, -57.735f)).y == doctest::Approx(0.0f).epsilon(1e-3));
    // Yaw 90 looks down +Y.
    RenderView left = v;
    left.angles = Angles(0.0f, 90.0f, 0.0f);
    render_view_compute(&left, 1280, 720, false);
    const Vec3 p = ndc(left, Vec3(0.0f, 100.0f, 0.0f));
    CHECK(p.x == doctest::Approx(0.0f).epsilon(1e-4));
    CHECK(p.z > -1.0f);
    CHECK(p.z < 1.0f);
}

TEST_CASE("frustum and viewport") {
    const RenderView v = make_view(true);
    CHECK(v.frustum.test_point(Vec3(100.0f, 0.0f, 0.0f)));
    CHECK_FALSE(v.frustum.test_point(Vec3(-100.0f, 0.0f, 0.0f)));   // behind
    CHECK_FALSE(v.frustum.test_point(Vec3(2.0f, 0.0f, 0.0f)));      // before the near plane
    CHECK_FALSE(v.frustum.test_point(Vec3(9000.0f, 0.0f, 0.0f)));   // beyond the far plane
    CHECK_FALSE(v.frustum.test_point(Vec3(100.0f, 0.0f, 500.0f)));  // above
    CHECK(v.pixels.width == 1280);
    CHECK(v.pixels.height == 720);
    CHECK(v.aspect == doctest::Approx(16.0f / 9.0f));

    RenderView sub;
    sub.viewport = RenderViewport{10, 20, 400, 300};
    render_view_compute(&sub, 1280, 720, false);
    CHECK(sub.pixels.x == 10);
    CHECK(sub.aspect == doctest::Approx(4.0f / 3.0f));

    Vec2 px;
    REQUIRE(render_project_point(v, Vec3(100.0f, 0.0f, 0.0f), &px));
    CHECK(px.x == doctest::Approx(640.0f));
    CHECK(px.y == doctest::Approx(360.0f));
    REQUIRE(render_project_point(v, Vec3(100.0f, 0.0f, 10.0f), &px));
    CHECK(px.y < 360.0f);  // up is towards the top of the screen
    CHECK_FALSE(render_project_point(v, Vec3(-100.0f, 0.0f, 0.0f), &px));

    // A zero-sized drawable must not produce NaNs.
    RenderView empty;
    render_view_compute(&empty, 0, 0, false);
    CHECK(std::isfinite(empty.proj.m[0]));
}

TEST_CASE("depth compression for the viewmodel") {
    for (const bool d01 : {false, true}) {
        CAPTURE(d01);
        const RenderView v = make_view(d01);
        const Mat4 vm_proj = render_viewmodel_projection(v, 68.0f);
        const Mat4 vm = vm_proj * v.view;
        const f32 lo = d01 ? 0.0f : -1.0f;
        const f32 hi = d01 ? kViewmodelDepthFraction : -1.0f + 2.0f * kViewmodelDepthFraction;
        // The viewmodel's whole depth range (1 .. 512 units) lands in the nearest 5%.
        CHECK(transform_point_projective(vm, Vec3(1.0f, 0.0f, 0.0f)).z == doctest::Approx(lo).epsilon(1e-4));
        CHECK(transform_point_projective(vm, Vec3(512.0f, 0.0f, 0.0f)).z == doctest::Approx(hi).epsilon(1e-4));
        // World geometry a few units away is already deeper than any viewmodel pixel.
        CHECK(ndc(v, Vec3(5.0f, 0.0f, 0.0f)).z > hi);
        // x and y are those of a normal projection with the viewmodel FOV.
        const Mat4 plain = perspective_hfov(68.0f * kDegToRad, v.aspect, 1.0f, 512.0f, d01);
        const Vec3 a = transform_point_projective(plain * v.view, Vec3(30.0f, -5.0f, 3.0f));
        const Vec3 b = transform_point_projective(vm, Vec3(30.0f, -5.0f, 3.0f));
        CHECK(a.x == doctest::Approx(b.x));
        CHECK(a.y == doctest::Approx(b.y));
    }
    // render_compress_depth leaves w untouched.
    const Mat4 p = perspective(1.0f, 1.5f, 2.0f, 100.0f, false);
    const Mat4 c = render_compress_depth(p, 0.25f, false);
    for (int col = 0; col < 4; ++col) {
        CHECK(c.m[col * 4 + 3] == p.m[col * 4 + 3]);
        CHECK(c.m[col * 4 + 0] == p.m[col * 4 + 0]);
    }
}
