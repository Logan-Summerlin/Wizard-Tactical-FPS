// r_fixed_time (render-time freeze for reference screenshots, tests/render):
// render_time_frozen() and its pinning of the light style clock, which must
// win over the time the game (or the map viewer) sets every frame. No GPU.
#include <doctest.h>

#include "engine/render/lights.h"
#include "engine/render/render.h"

using namespace grim;

namespace {

// Restores the global state the cases touch.
struct FixedTimeGuard {
    FixedTimeGuard() { render_lightstyles_reset(); }
    FixedTimeGuard(const FixedTimeGuard&) = delete;
    FixedTimeGuard& operator=(const FixedTimeGuard&) = delete;
    ~FixedTimeGuard() {
        r_fixed_time.set_f(-1.0f);
        render_lightstyles_reset();
        render_set_lightstyle_time(0.0);
    }
};

}  // namespace

TEST_CASE("r_fixed_time: live by default, frozen at the cvar value") {
    FixedTimeGuard guard;
    f64 t = -5.0;
    CHECK(r_fixed_time.f() == -1.0f);
    CHECK_FALSE(render_time_frozen(&t));
    CHECK(t == -5.0);  // untouched while live
    r_fixed_time.set_f(2.5f);
    CHECK(render_time_frozen(&t));
    CHECK(t == 2.5);
    CHECK(render_time_frozen(nullptr));
    r_fixed_time.set_f(0.0f);  // 0 is a valid frozen time
    CHECK(render_time_frozen(&t));
    CHECK(t == 0.0);
    r_fixed_time.set_f(-1.0f);
    CHECK_FALSE(render_time_frozen(&t));
}

TEST_CASE("r_fixed_time pins the light style clock over the game's time") {
    FixedTimeGuard guard;
    render_set_lightstyle(6, "zzaaaaaaaa");  // defs/lightstyles.gdf style 6, 10 Hz
    render_set_lightstyle_time(7.0);
    CHECK(render_lightstyle_time() == 7.0);  // live: the caller's clock

    r_fixed_time.set_f(0.05f);
    // The game keeps setting its own clock, but the frozen time wins.
    render_set_lightstyle_time(7.0);
    CHECK(render_lightstyle_time() == doctest::Approx(0.05));
    CHECK(render_lightstyle_value(6) == doctest::Approx(25.0f / 12.0f));  // 'z'
    const u64 frame = render_lightstyle_frame();
    render_set_lightstyle_time(123.0);
    CHECK(render_lightstyle_frame() == frame);  // no new 10 Hz step while frozen

    r_fixed_time.set_f(0.25f);
    render_set_lightstyle_time(7.0);
    CHECK(render_lightstyle_value(6) == doctest::Approx(0.0f));  // 'a'
    CHECK(render_lightstyle_frame() != frame);

    // The per-frame hook (render_begin_frame passes the frozen time) also wins
    // when the game set a clock before.
    lights_begin_frame(0.05);
    CHECK(render_lightstyle_time() == doctest::Approx(0.05));

    r_fixed_time.set_f(-1.0f);
    render_set_lightstyle_time(7.0);
    CHECK(render_lightstyle_time() == 7.0);
}
