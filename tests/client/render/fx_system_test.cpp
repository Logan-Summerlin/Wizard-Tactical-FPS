// The data-driven effect system (engine/render/fx.h) on the CPU: one-shot and persistent lifecycles, motion, stop, sound
// hints, dynamic lights, the instance pool's priorities, particle density, ring emitters, and no heap use while running.
#include "engine/render/fx.h"

#include <doctest.h>

#include <cmath>
#include <string>

#include "engine/core/cvar.h"
#include "engine/core/memory.h"
#include "engine/render/fx_defs.h"
#include "engine/render/lights.h"
#include "engine/render/particle.h"
#include "engine/render/scene_internal.h"
#include "engine/render/sprite.h"
#include "engine/render/view.h"
#include "test_support.h"

using namespace grim;

namespace {

constexpr f32 kFrame = 1.0f / 60.0f;

void parse_fx(const std::string& text) {
    fx_stop_all();
    u32 warnings = 99;
    REQUIRE(fx_defs_parse(text, "fx.gdf", &warnings).ok());
    CHECK(warnings == 0);
}

// The effect system with the content's definitions; starts and ends without effects or particles.
struct FxWorld {
    RenderView view;
    f64 time = 0.0;

    FxWorld() {
        REQUIRE(scene_detail::particles_init());
        REQUIRE(scene_detail::decals_init());
        REQUIRE(scene_detail::trails_init());
        REQUIRE(scene_detail::fx_init());
        REQUIRE(
            sprite_defs_parse(grim_test::read_source_text("content/sprites/sprites.gdf"), "sprites.gdf", false).ok());
        parse_fx(grim_test::read_source_text("content/defs/fx.gdf"));
        particles_clear_all();
        FxSoundEvent drain[kMaxFxSoundEvents];
        fx_drain_sound_events(drain, kMaxFxSoundEvents);
        view.origin = Vec3(-256.0f, 0.0f, 64.0f);
        view.fov_x_deg = 106.26f;
        render_view_compute(&view, 1280, 720, false);
    }
    ~FxWorld() {
        fx_stop_all();
        particles_clear_all();
    }
    FxWorld(const FxWorld&) = delete;
    FxWorld& operator=(const FxWorld&) = delete;

    // The dynamic light list restarts as in render_begin_frame, then the effects advance.
    void frame(f32 dt = kFrame) {
        if (std::isfinite(dt)) time += dt;
        lights_begin_frame(time);
        fx_update(dt, view);
    }
    void run(f32 seconds, f32 dt = kFrame) {
        for (int i = 0; i < static_cast<int>(std::ceil(seconds / dt)); ++i) frame(dt);
    }
};

FxSpawnParams at(Vec3 p) {
    FxSpawnParams s;
    s.origin = p;
    return s;
}

const FxDef& def(const char* name) { return *fx_def(fx_find(name)); }

}  // namespace

TEST_CASE("fx: a one-shot explosion lights, emits and frees itself") {
    FxWorld w;
    const Vec3 p(100.0f, 0.0f, 0.0f);
    const FxHandle h = fx_spawn("explosion_fire", at(p));
    REQUIRE(h.valid());
    CHECK((fx_alive(h) && fx_active_count() == 1));
    w.frame();
    REQUIRE(render_dlight_count() >= 1);
    const DynamicLight& l = render_dlights()[0];
    CHECK((l.radius > 200.0f && l.color.x > l.color.z && length(l.origin - p) < 64.0f));  // warm, at the impact
    CHECK(particle_pool_stats().alive > 10);
    w.run(def("explosion_fire").duration + 0.2f);
    CHECK((!fx_alive(h) && fx_active_count() == 0));
    w.frame();
    CHECK(render_dlight_count() == 0);
}

TEST_CASE("fx: a persistent effect follows its owner until stopped, or until max_lifetime") {
    FxWorld w;
    FxSpawnParams sp = at(Vec3(0.0f, 0.0f, 32.0f));
    sp.direction = Vec3(1.0f, 0.0f, 0.0f);
    sp.velocity = Vec3(1650.0f, 0.0f, 0.0f);
    const FxHandle h = fx_spawn("fireball", sp);
    REQUIRE(h.valid());
    Vec3 pos = sp.origin;
    for (int i = 0; i < 60; ++i) {
        pos += sp.velocity * kFrame;
        fx_set_motion(h, pos, sp.direction, sp.velocity);
        w.frame();
    }
    CHECK(fx_alive(h));
    REQUIRE(render_dlight_count() == 1);
    CHECK(length(render_dlights()[0].origin - pos) < 1.0f);  // the light rides along
    CHECK(particle_pool_stats().alive > 20);                 // ember trail
    fx_stop(h, false);
    CHECK(fx_alive(h));  // fades out first
    w.run(1.5f);
    CHECK_FALSE(fx_alive(h));

    const FxHandle now = fx_spawn("fireball", sp);
    fx_stop(now, true);
    CHECK_FALSE(fx_alive(now));
    fx_set_origin(now, Vec3(1.0f, 2.0f, 3.0f));  // dead handles are harmless
    fx_set_endpoints(now, Vec3(), Vec3(1.0f, 0.0f, 0.0f));
    fx_stop(now, false);
    fx_stop(FxHandle{}, true);
    CHECK_FALSE(fx_alive(FxHandle{}));

    const FxHandle forgotten = fx_spawn("fireball", sp);
    w.run(def("fireball").max_lifetime + 1.0f, 0.05f);
    CHECK_FALSE(fx_alive(forgotten));
}

TEST_CASE("fx: a beam effect's endpoints move and it ends by itself") {
    FxWorld w;
    FxSpawnParams sp = at(Vec3(0.0f, 0.0f, 64.0f));
    sp.end = Vec3(600.0f, 0.0f, 64.0f);
    sp.has_end = true;
    const FxHandle h = fx_spawn("storm_bolt", sp);
    w.frame();
    CHECK(fx_alive(h));
    fx_set_endpoints(h, Vec3(0.0f, 10.0f, 64.0f), Vec3(500.0f, 10.0f, 64.0f));
    w.run(0.5f);
    CHECK_FALSE(fx_alive(h));
}

TEST_CASE("fx: sound hints and spawn flags") {
    FxWorld w;
    FxSpawnParams sp = at(Vec3(10.0f, 20.0f, 30.0f));
    sp.owner_key = 7;
    REQUIRE(fx_spawn("spawn_flash", sp).valid());
    w.run(0.2f);
    FxSoundEvent ev[4];
    REQUIRE(fx_drain_sound_events(ev, 4) == 1);  // once, although several frames ran
    CHECK((std::string(ev[0].sound) == "player/spawn" && ev[0].owner_key == 7 && ev[0].fx == fx_find("spawn_flash")));
    CHECK(length(ev[0].origin - sp.origin) < 1e-3f);

    fx_stop_all();
    sp.flags = FX_SPAWN_NO_SOUND | FX_SPAWN_NO_DLIGHT;
    REQUIRE(fx_spawn("spawn_flash", sp).valid());
    w.frame();
    CHECK(fx_drain_sound_events(ev, 4) == 0);
    CHECK(render_dlight_count() == 0);

    fx_stop_all();
    sp.flags = FX_SPAWN_VIEWMODEL;  // first-person casts light the viewmodel
    REQUIRE(fx_spawn("fire_cast", sp).valid());
    w.frame();
    REQUIRE(render_dlight_count() == 1);
    CHECK((render_dlights()[0].flags & kDLightViewmodel) != 0);
}

TEST_CASE("fx: a full pool replaces its oldest cosmetic effect and never a gameplay one") {
    FxWorld w;
    const auto fill = [](const char* name) {
        const FxHandle first = fx_spawn(name, at(Vec3()));
        for (u32 i = 1; i < kMaxFxInstances; ++i) REQUIRE(fx_spawn(name, at(Vec3())).valid());
        CHECK(fx_active_count() == kMaxFxInstances);
        return first;
    };
    FxHandle first = fill("fireball");  // gameplay
    CHECK_FALSE(fx_spawn("fireball", at(Vec3())).valid());
    CHECK_FALSE(fx_spawn("fire_cast", at(Vec3())).valid());
    CHECK(fx_alive(first));
    fx_stop_all();
    CHECK(fx_active_count() == 0);
    first = fill("fire_cast");  // cosmetic
    CHECK(fx_spawn("explosion_fire", at(Vec3())).valid());
    CHECK_FALSE(fx_alive(first));
    CHECK(fx_active_count() == kMaxFxInstances);
}

TEST_CASE("fx: invalid spawns are refused or sanitised") {
    FxWorld w;
    CHECK_FALSE(fx_spawn(kFxNone, at(Vec3())).valid());
    CHECK_FALSE(fx_spawn("no_such_effect", at(Vec3())).valid());
    CHECK_FALSE(fx_spawn("fire_cast", at(Vec3(std::nanf(""), 0.0f, 0.0f))).valid());
    FxSpawnParams sp = at(Vec3());
    sp.scale = -3.0f;
    sp.normal = sp.direction = Vec3();
    CHECK(fx_spawn("explosion_fire", sp).valid());
    w.frame(std::nanf(""));  // treated as 0
    w.frame();
    CHECK(fx_active_count() == 1);
}

TEST_CASE("fx: r_particle_density thins cosmetic particles only") {
    FxWorld w;
    parse_fx(R"(effect cosmetic { particles { sprite spark count 200 life 5 5 } }
                effect gameplay { gameplay true particles { sprite spark count 200 life 5 5 } })");
    const auto particles = [&](const char* density, const char* effect) {
        cvar_set("r_particle_density", density, CvarSource::Code);
        particles_clear_all();
        REQUIRE(fx_spawn(effect, at(Vec3())).valid());
        w.frame();
        return particle_pool_stats().alive;
    };
    CHECK(particles("0", "cosmetic") == 0);
    CHECK(particles("0", "gameplay") == 200);
    const u32 half = particles("0.5", "cosmetic");
    CHECK((half >= 99 && half <= 101));
    cvar_set("r_particle_density", "-1", CvarSource::Code);
}

TEST_CASE("fx: ring emitters start on the scaled circle; outward particles leave the centre") {
    FxWorld w;
    parse_fx(R"(effect edge { gameplay true
                    particles { sprite spark count 64 shape ring radius 50 axis up cone_angle 0 speed 10 10 life 5 5 } }
                effect wave { gameplay true
                    particles { sprite spark count 64 shape ring radius 20 axis outward cone_angle 0 speed 100 100
                                life 5 5 } })");
    const Vec3 centre(100.0f, -40.0f, 8.0f);
    const auto emit = [&](const char* effect, f32 scale, auto check_particle) {
        particles_clear_all();
        FxSpawnParams sp = at(centre);
        sp.scale = scale;
        REQUIRE(fx_spawn(effect, sp).valid());
        w.frame();
        REQUIRE(particle_pool_stats().alive == 64);
        for (u32 i = 0; i < 64; ++i) {
            ParticleView pv;
            REQUIRE(particle_get(i, &pv));
            check_particle(pv.position - centre, pv.velocity);
        }
    };
    emit("edge", 2.0f, [](Vec3 out, Vec3 velocity) {
        CHECK(std::hypot(out.x, out.y) == doctest::Approx(100.0f).epsilon(0.001));
        CHECK(velocity.z > 0.0f);
    });
    emit("wave", 1.0f, [](Vec3 out, Vec3 velocity) {
        CHECK(std::fabs(out.z) < 1e-3f);  // on the floor plane
        CHECK(dot(normalize(out), normalize(velocity)) > 0.999f);
    });
}

TEST_CASE("fx: running effects allocate nothing") {
    FxWorld w;
    mem_begin_frame();
    for (int frame = 0; frame < 120; ++frame) {
        if (frame % 10 == 0) {
            FxSpawnParams sp = at(Vec3(static_cast<f32>(frame), 0.0f, 0.0f));
            sp.end = sp.origin + Vec3(0.0f, 400.0f, 0.0f);
            sp.has_end = true;
            for (const char* effect : {"explosion_fire", "storm_bolt", "bolt_impact"}) fx_spawn(effect, sp);
            fx_set_origin(fx_spawn("fireball", sp), sp.origin + Vec3(0.0f, 0.0f, 8.0f));
        }
        w.frame();
    }
    CHECK(mem_frame_alloc_count() == 0);
}
