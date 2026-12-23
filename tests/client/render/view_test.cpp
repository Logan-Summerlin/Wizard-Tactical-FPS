// View math (engine/render/view.h): Hor+ field of view, projection depth conventions (GL -1..1, D3D11 0..1), engine
// axes, frustum, viewmodel depth compression; and the frozen render time of reference screenshots (r_fixed_time).
#include "engine/render/view.h"

#include <doctest.h>

#include <cmath>

#include "engine/render/lights.h"
#include "engine/render/render.h"

using namespace grim;
using doctest::Approx;

namespace {

RenderView make_view(bool zero_to_one = false, Angles angles = Angles()) {
    RenderView v;  // at the origin; no angles: looking down +X
    v.angles = angles;
    v.fov_x_deg = render_fov_x(90.0f, 16.0f / 9.0f);
    v.znear = 4.0f;
    v.zfar = 8192.0f;
    render_view_compute(&v, 1280, 720, zero_to_one);
    return v;
}

Vec3 ndc(const RenderView& v, Vec3 p) { return transform_point_projective(v.view_proj, p); }

}  // namespace

TEST_CASE("view: Hor+ FOV widens with the aspect ratio and keeps the vertical FOV") {
    for (const auto& [aspect, fov] :
         {std::pair(4.0f / 3.0f, 90.0f), std::pair(16.0f / 9.0f, 106.260f), std::pair(16.0f / 10.0f, 100.389f)}) {
        CHECK(render_fov_x(90.0f, aspect) == Approx(fov).epsilon(1e-4));
        CHECK(render_fov_y_from_x(render_fov_x(90.0f, aspect), aspect) == Approx(73.7398f).epsilon(1e-4));
    }
    CHECK(render_fov_x(90.0f, 21.0f / 9.0f) == Approx(kRenderMaxFovX));  // capped
    CHECK(render_fov_x(75.0f, 5.0f / 4.0f) < 75.0f);
    CHECK(render_fov_x(0.0f, 16.0f / 9.0f) > 0.0f);  // nonsense
    CHECK(std::isfinite(render_fov_x(NAN, NAN)));
    CHECK(render_fov_x(500.0f, 4.0f / 3.0f) <= kRenderMaxFovX);
}

TEST_CASE("view: engine axes map to screen directions") {
    const RenderView v = make_view();
    CHECK(ndc(v, Vec3(100.0f, 0.0f, 0.0f)).x == Approx(0.0f).epsilon(1e-5));
    CHECK(ndc(v, Vec3(100.0f, 0.0f, 0.0f)).y == Approx(0.0f).epsilon(1e-5));
    CHECK(ndc(v, Vec3(100.0f, -20.0f, 0.0f)).x > 0.0f);  // -Y is the player's right
    CHECK(ndc(v, Vec3(100.0f, 0.0f, 20.0f)).y > 0.0f);   // +Z is up
    const f32 edge = 100.0f * std::tan(v.fov_x_deg * 0.5f * kDegToRad);
    CHECK(ndc(v, Vec3(100.0f, -edge, 0.0f)).x == Approx(1.0f).epsilon(1e-4));
    const Vec3 down = ndc(make_view(false, Angles(30.0f, 0.0f, 0.0f)), Vec3(100.0f, 0.0f, -57.735f));
    CHECK(down.y == Approx(0.0f).epsilon(1e-3));  // positive pitch looks down
    const Vec3 left = ndc(make_view(false, Angles(0.0f, 90.0f, 0.0f)), Vec3(0.0f, 100.0f, 0.0f));
    CHECK(left.x == Approx(0.0f).epsilon(1e-4));  // yaw 90 looks down +Y
    CHECK((left.z > -1.0f && left.z < 1.0f));
}

TEST_CASE("view: frustum and viewport") {
    const RenderView v = make_view(true);
    CHECK(v.frustum.test_point(Vec3(100.0f, 0.0f, 0.0f)));
    for (const Vec3 outside :
         {Vec3(-100.0f, 0.0f, 0.0f), Vec3(2.0f, 0.0f, 0.0f), Vec3(9000.0f, 0.0f, 0.0f), Vec3(100.0f, 0.0f, 500.0f)}) {
        CHECK_FALSE(v.frustum.test_point(outside));  // behind, before the near plane, beyond the far plane, above
    }
    CHECK((v.pixels.width == 1280 && v.pixels.height == 720 && v.aspect == Approx(16.0f / 9.0f)));
    RenderView sub;
    sub.viewport = RenderViewport{10, 20, 400, 300};
    render_view_compute(&sub, 1280, 720, false);
    CHECK((sub.pixels.x == 10 && sub.aspect == Approx(4.0f / 3.0f)));
    RenderView empty;  // a zero-sized drawable must not produce NaNs
    render_view_compute(&empty, 0, 0, false);
    CHECK(std::isfinite(empty.proj.m[0]));
}

TEST_CASE("view: depth conventions; the viewmodel uses the nearest 5% of the depth range") {
    for (const bool zero_to_one : {false, true}) {
        CAPTURE(zero_to_one);
        const RenderView v = make_view(zero_to_one);
        const f32 lo = zero_to_one ? 0.0f : -1.0f;
        CHECK(v.depth_zero_to_one == zero_to_one);
        CHECK(ndc(v, Vec3(4.0f, 0.0f, 0.0f)).z == Approx(lo).epsilon(1e-4));
        CHECK(ndc(v, Vec3(8192.0f, 0.0f, 0.0f)).z == Approx(1.0f).epsilon(1e-4));
        CHECK(ndc(v, Vec3(100.0f, 0.0f, 0.0f)).z < ndc(v, Vec3(1000.0f, 0.0f, 0.0f)).z);

        const Mat4 vm = render_viewmodel_projection(v, 68.0f) * v.view;
        const f32 hi = lo + (1.0f - lo) * kViewmodelDepthFraction;
        CHECK(transform_point_projective(vm, Vec3(1.0f, 0.0f, 0.0f)).z == Approx(lo).epsilon(1e-4));
        CHECK(transform_point_projective(vm, Vec3(512.0f, 0.0f, 0.0f)).z == Approx(hi).epsilon(1e-4));
        CHECK(ndc(v, Vec3(5.0f, 0.0f, 0.0f)).z > hi);  // the world is always deeper
        const Mat4 plain = perspective_hfov(68.0f * kDegToRad, v.aspect, 1.0f, 512.0f, zero_to_one) * v.view;
        const Vec3 a = transform_point_projective(plain, Vec3(30.0f, -5.0f, 3.0f));
        const Vec3 b = transform_point_projective(vm, Vec3(30.0f, -5.0f, 3.0f));
        CHECK((a.x == Approx(b.x) && a.y == Approx(b.y)));
    }
}

TEST_CASE("r_fixed_time freezes the render time and pins the light style clock over the game's") {
    f64 t = -5.0;
    CHECK(r_fixed_time.f() == -1.0f);
    CHECK_FALSE(render_time_frozen(&t));
    CHECK(t == -5.0);  // untouched while live
    for (const f32 frozen : {2.5f, 0.0f}) {
        r_fixed_time.set_f(frozen);
        CHECK((render_time_frozen(&t) && t == static_cast<f64>(frozen)));
    }

    r_fixed_time.set_f(-1.0f);
    render_lightstyles_reset();
    render_set_lightstyle(6, "zzaaaaaaaa");  // 10 Hz
    render_set_lightstyle_time(7.0);
    CHECK(render_lightstyle_time() == 7.0);
    r_fixed_time.set_f(0.05f);
    render_set_lightstyle_time(7.0);  // the game keeps setting its own clock
    CHECK(render_lightstyle_time() == Approx(0.05));
    CHECK(render_lightstyle_value(6) == Approx(25.0f / 12.0f));  // 'z'
    const u64 frame = render_lightstyle_frame();
    render_set_lightstyle_time(123.0);
    CHECK(render_lightstyle_frame() == frame);
    r_fixed_time.set_f(0.25f);
    render_set_lightstyle_time(7.0);
    CHECK((render_lightstyle_value(6) == 0.0f && render_lightstyle_frame() != frame));  // 'a'
    lights_begin_frame(0.05);  // render_begin_frame passes the frozen time
    CHECK(render_lightstyle_time() == Approx(0.05));

    r_fixed_time.set_f(-1.0f);
    render_lightstyles_reset();
    render_set_lightstyle_time(0.0);
}
