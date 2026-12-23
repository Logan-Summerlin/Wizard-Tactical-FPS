// The data-driven effect system (fx.h) on the CPU: one-shot and persistent
// lifecycles, attachment, stop, sound hints, dynamic lights, shakes, the
// instance pool's priorities, cosmetic particle density and the absence of
// heap allocations while effects run. The pools are created through the
// internal scene hooks (scene_internal.h); nothing here needs a GPU: the
// sprite/glow/beam records are CPU lists consumed by the render stages.
#include <doctest.h>

#include <cmath>
#include <fstream>
#include <iterator>
#include <string>

#include "engine/core/cvar.h"
#include "engine/core/memory.h"
#include "engine/render/fx.h"
#include "engine/render/fx_defs.h"
#include "engine/render/lights.h"
#include "engine/render/particle.h"
#include "engine/render/scene_internal.h"
#include "engine/render/sprite.h"
#include "engine/render/view.h"
#include "test_support.h"

using namespace grim;

namespace {

std::string read_text(const char* rel) {
    std::ifstream f(grim_test::source_path(rel), std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}

void load_content_defs() {
    fx_stop_all();
    u32 w = 0;
    REQUIRE(sprite_defs_parse(read_text("content/sprites/sprites.gdf"), "sprites.gdf", false, &w).ok());
    REQUIRE(fx_defs_parse(read_text("content/defs/fx.gdf"), "fx.gdf", &w).ok());
    CHECK(w == 0);
}

struct FxWorld {
    RenderView view;
    f64 time = 0.0;
    FxWorld(const FxWorld&) = delete;
    FxWorld& operator=(const FxWorld&) = delete;

    FxWorld() {
        REQUIRE(scene_detail::particles_init());
        REQUIRE(scene_detail::decals_init());
        REQUIRE(scene_detail::trails_init());
        REQUIRE(scene_detail::fx_init());
        load_content_defs();
        particles_clear_all();
        FxSoundEvent drain[kMaxFxSoundEvents];
        fx_drain_sound_events(drain, kMaxFxSoundEvents);
        view.origin = Vec3(-256.0f, 0.0f, 64.0f);
        view.angles = Angles(0.0f, 0.0f, 0.0f);
        view.fov_x_deg = 106.26f;
        render_view_compute(&view, 1280, 720, false);
    }
    ~FxWorld() {
        fx_stop_all();
        particles_clear_all();
    }
    // One simulated frame: the dynamic light list restarts like in
    // render_begin_frame, then the effects advance.
    void frame(f32 dt) {
        if (std::isfinite(dt)) time += dt;
        lights_begin_frame(time);
        fx_update(dt, view);
    }
    void run(f32 seconds, f32 dt = 1.0f / 60.0f) {
        // NOLINTNEXTLINE(clang-analyzer-security.FloatLoopCounter): accumulates dt like a frame loop (the scenario)
        for (f32 t = 0.0f; t < seconds; t += dt) frame(dt);
    }
};

const DynamicLight* last_light() {
    const u32 n = render_dlight_count();
    return n > 0 ? &render_dlights()[n - 1] : nullptr;
}

FxSpawnParams at(Vec3 p) {
    FxSpawnParams s;
    s.origin = p;
    return s;
}

}  // namespace

TEST_CASE("one-shot effect: explosion lifecycle, light, shake") {
    FxWorld w;
    const Vec3 p(100.0f, 0.0f, 0.0f);
    FxSpawnParams sp = at(p);
    sp.normal = Vec3(0.0f, 0.0f, 1.0f);
    const FxHandle h = fx_spawn("explosion_fire", sp);
    REQUIRE(h.valid());
    CHECK(fx_alive(h));
    CHECK(fx_active_count() == 1);

    w.frame(1.0f / 60.0f);
    // A warm light at the impact point.
    REQUIRE(render_dlight_count() >= 1);
    const DynamicLight* l = last_light();
    CHECK(l->radius > 200.0f);
    CHECK(l->color.x > l->color.z);
    CHECK(length(l->origin - p) < 64.0f);
    // Sparks and smoke were emitted.
    CHECK(particle_pool_stats().alive > 10);
    // The shake is felt nearby and not far away.
    CHECK(fx_shake_at(p) > 0.0f);
    CHECK(fx_shake_at(p + Vec3(5000.0f, 0.0f, 0.0f)) == 0.0f);

    // One-shot: it frees itself once every component has played.
    const FxDef* def = fx_def(fx_find("explosion_fire"));
    REQUIRE(def != nullptr);
    w.run(def->duration + 0.2f);
    CHECK_FALSE(fx_alive(h));
    CHECK(fx_active_count() == 0);
    // The light is gone too.
    w.frame(1.0f / 60.0f);
    CHECK(render_dlight_count() == 0);
}

TEST_CASE("persistent effect: follows its owner until stopped") {
    FxWorld w;
    FxSpawnParams sp = at(Vec3(0.0f, 0.0f, 32.0f));
    sp.direction = Vec3(1.0f, 0.0f, 0.0f);
    sp.velocity = Vec3(1650.0f, 0.0f, 0.0f);
    const FxHandle h = fx_spawn("fireball", sp);
    REQUIRE(h.valid());
    // Projectile flight: move it every frame.
    Vec3 pos = sp.origin;
    for (int i = 0; i < 60; ++i) {
        pos += sp.velocity * (1.0f / 60.0f);
        fx_set_motion(h, pos, sp.direction, sp.velocity);
        w.frame(1.0f / 60.0f);
    }
    CHECK(fx_alive(h));  // persistent: alive after a second
    const DynamicLight* l = last_light();
    REQUIRE(l != nullptr);
    CHECK(length(l->origin - pos) < 1.0f);    // the light rides along
    CHECK(particle_pool_stats().alive > 20);  // ember trail (rate 70/s)

    // Stopping detaches: the light and sprite fade out, then it frees itself.
    fx_stop(h, false);
    CHECK(fx_alive(h));
    w.run(1.5f);
    CHECK_FALSE(fx_alive(h));

    // Immediate stop.
    const FxHandle h2 = fx_spawn("fireball", sp);
    REQUIRE(h2.valid());
    w.frame(1.0f / 60.0f);
    fx_stop(h2, true);
    CHECK_FALSE(fx_alive(h2));
    // Operations on dead handles are harmless.
    fx_set_origin(h2, Vec3(1.0f, 2.0f, 3.0f));
    fx_set_endpoints(h2, Vec3(), Vec3(1.0f, 0.0f, 0.0f));
    fx_stop(h2, false);
    fx_stop(FxHandle{}, true);
    CHECK_FALSE(fx_alive(FxHandle{}));
}

TEST_CASE("persistent effects are capped by max_lifetime") {
    FxWorld w;
    const FxHandle h = fx_spawn("fireball", at(Vec3()));
    REQUIRE(h.valid());
    const FxDef* def = fx_def(fx_find("fireball"));
    REQUIRE(def != nullptr);
    w.run(def->max_lifetime + 1.0f, 0.05f);
    CHECK_FALSE(fx_alive(h));
}

TEST_CASE("beam effect endpoints") {
    FxWorld w;
    FxSpawnParams sp = at(Vec3(0.0f, 0.0f, 64.0f));
    sp.end = Vec3(600.0f, 0.0f, 64.0f);
    sp.has_end = true;
    const FxHandle h = fx_spawn("storm_bolt", sp);
    REQUIRE(h.valid());
    w.frame(1.0f / 60.0f);
    CHECK(fx_alive(h));
    fx_set_endpoints(h, Vec3(0.0f, 10.0f, 64.0f), Vec3(500.0f, 10.0f, 64.0f));
    w.frame(1.0f / 60.0f);
    // The bolt is brief (about 0.15 s with its fade).
    w.run(0.5f);
    CHECK_FALSE(fx_alive(h));
}

TEST_CASE("sound hints and spawn flags") {
    FxWorld w;
    const Vec3 p(10.0f, 20.0f, 30.0f);
    FxSpawnParams sp = at(p);
    sp.owner_key = 7;
    const FxHandle h = fx_spawn("spawn_flash", sp);
    REQUIRE(h.valid());
    w.frame(1.0f / 60.0f);
    FxSoundEvent ev[4];
    REQUIRE(fx_drain_sound_events(ev, 4) == 1);
    CHECK(std::string(ev[0].sound) == "player/spawn");
    CHECK(length(ev[0].origin - p) < 1e-3f);
    CHECK(ev[0].owner_key == 7);
    CHECK(ev[0].fx == fx_find("spawn_flash"));
    w.run(0.2f);
    CHECK(fx_drain_sound_events(ev, 4) == 0);  // one-shot

    // FX_SPAWN_NO_SOUND and FX_SPAWN_NO_DLIGHT.
    sp.flags = FX_SPAWN_NO_SOUND | FX_SPAWN_NO_DLIGHT;
    REQUIRE(fx_spawn("spawn_flash", sp).valid());
    fx_stop_all();
    REQUIRE(fx_spawn("spawn_flash", sp).valid());
    w.frame(1.0f / 60.0f);
    CHECK(fx_drain_sound_events(ev, 4) == 0);
    CHECK(render_dlight_count() == 0);

    // First-person casts light the viewmodel.
    fx_stop_all();
    FxSpawnParams vm = at(p);
    vm.flags = FX_SPAWN_VIEWMODEL;
    REQUIRE(fx_spawn("fire_cast", vm).valid());
    w.frame(1.0f / 60.0f);
    const DynamicLight* l = last_light();
    REQUIRE(l != nullptr);
    CHECK((l->flags & kDLightViewmodel) != 0);
}

TEST_CASE("instance pool: cosmetic effects yield to new ones, gameplay effects are kept") {
    FxWorld w;
    FxHandle first{};
    for (u32 i = 0; i < kMaxFxInstances; ++i) {
        const FxHandle h = fx_spawn("fireball", at(Vec3(static_cast<f32>(i), 0.0f, 0.0f)));  // gameplay, persistent
        REQUIRE(h.valid());
        if (i == 0) first = h;
    }
    CHECK(fx_active_count() == kMaxFxInstances);
    // Full of gameplay effects: new spawns are refused, nothing is evicted.
    CHECK_FALSE(fx_spawn("fireball", at(Vec3())).valid());
    CHECK_FALSE(fx_spawn("fire_cast", at(Vec3())).valid());
    CHECK(fx_alive(first));
    fx_stop_all();
    CHECK(fx_active_count() == 0);

    // Full of cosmetic effects: the oldest is replaced.
    for (u32 i = 0; i < kMaxFxInstances; ++i) {
        const FxHandle h = fx_spawn("fire_cast", at(Vec3()));
        REQUIRE(h.valid());
        if (i == 0) first = h;
    }
    const FxHandle newer = fx_spawn("explosion_fire", at(Vec3()));
    CHECK(newer.valid());
    CHECK_FALSE(fx_alive(first));
    CHECK(fx_active_count() == kMaxFxInstances);
}

TEST_CASE("invalid spawns") {
    FxWorld w;
    CHECK_FALSE(fx_spawn(kFxNone, at(Vec3())).valid());
    CHECK_FALSE(fx_spawn("no_such_effect", at(Vec3())).valid());
    CHECK_FALSE(fx_spawn("fire_cast", at(Vec3(std::nanf(""), 0.0f, 0.0f))).valid());
    FxSpawnParams sp = at(Vec3());
    sp.scale = -3.0f;       // sanitised to 1
    sp.normal = Vec3();     // sanitised to +Z
    sp.direction = Vec3();  // sanitised to +X
    CHECK(fx_spawn("explosion_fire", sp).valid());
    w.frame(std::nanf(""));  // a bad dt is treated as 0
    w.frame(1.0f / 60.0f);
    CHECK(fx_active_count() == 1);
}

TEST_CASE("cosmetic particle density; gameplay particles are never thinned") {
    FxWorld w;
    fx_stop_all();
    u32 warnings = 0;
    REQUIRE(
        fx_defs_parse("effect burst_cosmetic {\n particles { sprite spark  count 200  life 5 5 }\n}\n"
                      "effect burst_gameplay {\n gameplay true\n particles { sprite spark  count 200  life 5 5 }\n}\n",
                      "density.gdf", &warnings)
            .ok());
    CHECK(warnings == 0);
    Cvar* density = cvar_find("r_particle_density");
    REQUIRE(density != nullptr);

    cvar_set("r_particle_density", "0", CvarSource::Code);
    particles_clear_all();
    REQUIRE(fx_spawn("burst_cosmetic", at(Vec3())).valid());
    w.frame(1.0f / 60.0f);
    CHECK(particle_pool_stats().alive == 0);
    REQUIRE(fx_spawn("burst_gameplay", at(Vec3())).valid());
    w.frame(1.0f / 60.0f);
    CHECK(particle_pool_stats().alive == 200);

    cvar_set("r_particle_density", "0.5", CvarSource::Code);
    particles_clear_all();
    REQUIRE(fx_spawn("burst_cosmetic", at(Vec3())).valid());
    w.frame(1.0f / 60.0f);
    CHECK(particle_pool_stats().alive >= 99);
    CHECK(particle_pool_stats().alive <= 101);

    cvar_set("r_particle_density", "-1", CvarSource::Code);
    fx_stop_all();
    load_content_defs();
}

TEST_CASE("ring emitters start on the circle; outward particles move away from the centre") {
    FxWorld w;
    fx_stop_all();
    u32 warnings = 0;
    REQUIRE(fx_defs_parse("effect edge {\n gameplay true\n particles { sprite spark  count 64  shape ring  radius 50  "
                          "axis up  cone_angle 0  speed 10 10  life 5 5 }\n}\n"
                          "effect wave {\n gameplay true\n particles { sprite spark  count 64  shape ring  radius 20  "
                          "axis outward  cone_angle 0  speed 100 100  life 5 5 }\n}\n",
                          "ring.gdf", &warnings)
                .ok());
    CHECK(warnings == 0);
    const Vec3 centre(100.0f, -40.0f, 8.0f);
    FxSpawnParams sp = at(centre);
    sp.scale = 2.0f;  // a field's effect follows the field's radius through the spawn scale
    particles_clear_all();
    REQUIRE(fx_spawn("edge", sp).valid());
    w.frame(1.0f / 60.0f);
    REQUIRE(particle_pool_stats().alive == 64);
    for (u32 i = 0; i < 64; ++i) {
        ParticleView pv;
        REQUIRE(particle_get(i, &pv));
        const Vec3 flat = Vec3(pv.position.x, pv.position.y, centre.z) - centre;
        CHECK(length(flat) == doctest::Approx(100.0f).epsilon(0.001));  // radius 50 x scale 2, about the up axis
        CHECK(pv.velocity.z > 0.0f);
    }

    particles_clear_all();
    REQUIRE(fx_spawn("wave", at(centre)).valid());
    w.frame(1.0f / 60.0f);
    REQUIRE(particle_pool_stats().alive == 64);
    for (u32 i = 0; i < 64; ++i) {
        ParticleView pv;
        REQUIRE(particle_get(i, &pv));
        const Vec3 out = pv.position - centre;
        CHECK(std::fabs(out.z) < 1e-3f);                              // on the floor plane (the spawn normal is up)
        CHECK(dot(normalize(out), normalize(pv.velocity)) > 0.999f);  // straight away from the centre
    }
    fx_stop_all();
    load_content_defs();
}

TEST_CASE("running effects allocate nothing") {
    FxWorld w;
    mem_begin_frame();
    const u32 before = mem_frame_alloc_count();
    for (int frame = 0; frame < 120; ++frame) {
        if (frame % 10 == 0) {
            FxSpawnParams sp = at(Vec3(static_cast<f32>(frame), 0.0f, 0.0f));
            fx_spawn("explosion_fire", sp);
            sp.end = sp.origin + Vec3(0.0f, 400.0f, 0.0f);
            sp.has_end = true;
            fx_spawn("storm_bolt", sp);
            fx_spawn("bolt_impact", sp);
            const FxHandle fb = fx_spawn("fireball", sp);
            fx_set_origin(fb, sp.origin + Vec3(0.0f, 0.0f, 8.0f));
        }
        w.frame(1.0f / 60.0f);
    }
    CHECK(mem_frame_alloc_count() == before);
}
