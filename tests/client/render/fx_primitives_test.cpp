// Effect primitives on the CPU: the particle pool (capacity, drop/reclaim,
// simulation, no allocation after init), beam point generation (endpoints,
// bounded noise, 20 Hz windows), decal projection and clipping on synthetic
// faces (Quake 3 mark fragments), glow readability and occlusion fades, and
// the blob/planar shadow helpers. No GPU.
#include <doctest.h>

#include <cmath>

#include "engine/core/memory.h"
#include "engine/render/beam.h"
#include "engine/render/decal.h"
#include "engine/render/glow.h"
#include "engine/render/particle.h"
#include "engine/render/shadow.h"

using namespace grim;

namespace {

ParticleSpawn cosmetic_spark(f32 life = 1.0f) {
    ParticleSpawn p;
    p.origin = Vec3(0.0f, 0.0f, 100.0f);
    p.life = life;
    return p;
}

f32 dist_to_segment_axes(Vec3 p, Vec3 a, Vec3 b, f32* along) {
    const Vec3 d = b - a;
    const f32 t = dot(p - a, d) / length_sq(d);
    *along = t;
    return length(p - (a + d * t));
}

bool near(Vec3 a, Vec3 b, f32 eps = 1e-3f) { return length(a - b) <= eps; }

}  // namespace

// ---------------------------------------------------------------------------
// Particles
// ---------------------------------------------------------------------------

TEST_CASE("particle pool capacity, drops and gameplay reclaim") {
    REQUIRE(particles_init_pool());
    particles_clear_all();
    ParticlePoolStats st = particle_pool_stats();
    CHECK(st.capacity == kMaxParticles);
    CHECK(kMaxParticles == 4096);
    CHECK(st.alive == 0);

    // Fill with cosmetic particles of increasing age fraction.
    for (u32 i = 0; i < kMaxParticles; ++i)
        REQUIRE(particle_spawn(cosmetic_spark(1.0f + static_cast<f32>(i) * 0.001f)));
    st = particle_pool_stats();
    CHECK(st.alive == kMaxParticles);
    CHECK(st.spawned == kMaxParticles);

    // A full pool refuses cosmetic spawns...
    CHECK_FALSE(particle_spawn(cosmetic_spark()));
    st = particle_pool_stats();
    CHECK(st.dropped == 1);
    CHECK(st.alive == kMaxParticles);

    // ...but a gameplay spawn replaces the cosmetic particle closest to death.
    particles_update(0.5f * 0.5f);  // age everything by 0.25 s (the update clamp)
    ParticleSpawn g = cosmetic_spark(2.0f);
    g.flags = PARTICLE_GAMEPLAY;
    g.origin = Vec3(1.0f, 2.0f, 3.0f);
    CHECK(particle_spawn(g));
    st = particle_pool_stats();
    CHECK(st.reclaimed == 1);
    CHECK(st.alive == kMaxParticles);
    u32 gameplay = 0;
    for (u32 i = 0; i < kMaxParticles; ++i) {
        ParticleView v;
        REQUIRE(particle_get(i, &v));
        if (v.flags & PARTICLE_GAMEPLAY) ++gameplay;
    }
    CHECK(gameplay == 1);

    // A pool full of gameplay particles drops even gameplay spawns.
    particles_clear_all();
    for (u32 i = 0; i < kMaxParticles; ++i) REQUIRE(particle_spawn(g));
    CHECK_FALSE(particle_spawn(g));
    CHECK(particle_pool_stats().dropped == 1);
    particles_clear_all();
    CHECK(particle_pool_stats().alive == 0);
}

TEST_CASE("particle simulation: lifetime, gravity, drag, invalid input") {
    REQUIRE(particles_init_pool());
    particles_clear_all();
    ParticleSpawn p;
    p.origin = Vec3(0.0f, 0.0f, 0.0f);
    p.velocity = Vec3(100.0f, 0.0f, 0.0f);
    p.life = 0.5f;
    p.gravity = 1.0f;
    REQUIRE(particle_spawn(p));
    ParticleSpawn q = p;
    q.life = 2.0f;
    q.gravity = 0.0f;
    q.drag = 1.0f;
    REQUIRE(particle_spawn(q));
    // Invalid spawns are refused.
    ParticleSpawn bad = p;
    bad.life = 0.0f;
    CHECK_FALSE(particle_spawn(bad));
    bad = p;
    bad.origin = Vec3(std::nanf(""), 0.0f, 0.0f);
    CHECK_FALSE(particle_spawn(bad));
    CHECK(particle_pool_stats().alive == 2);

    particles_update(0.1f);
    ParticleView a, b;
    REQUIRE(particle_get(0, &a));
    REQUIRE(particle_get(1, &b));
    CHECK(a.age == doctest::Approx(0.1f));
    CHECK(a.position.x == doctest::Approx(10.0f));
    CHECK(a.velocity.z == doctest::Approx(-kParticleGravity * 0.1f));  // gravity scale 1
    CHECK(b.velocity.x == doctest::Approx(100.0f / 1.1f));             // drag 1/s
    CHECK(b.velocity.z == doctest::Approx(0.0f));

    // The short-lived particle dies; the pool stays dense.
    for (int i = 0; i < 5; ++i) particles_update(0.1f);
    CHECK(particle_pool_stats().alive == 1);
    REQUIRE(particle_get(0, &a));
    CHECK(a.life == doctest::Approx(2.0f));
    CHECK_FALSE(particle_get(1, &a));
    particles_update(5.0f);  // clamped to 0.25 s per call
    CHECK(particle_pool_stats().alive == 1);
    for (int i = 0; i < 8; ++i) particles_update(0.25f);
    CHECK(particle_pool_stats().alive == 0);
}

TEST_CASE("particles allocate nothing after the pool exists") {
    REQUIRE(particles_init_pool());
    particles_clear_all();
    mem_begin_frame();
    const u32 before = mem_frame_alloc_count();
    for (int frame = 0; frame < 10; ++frame) {
        for (u32 i = 0; i < 600; ++i) particle_spawn(cosmetic_spark(0.3f));
        particles_update(0.05f);
    }
    CHECK(mem_frame_alloc_count() == before);
    particles_clear_all();
}

// ---------------------------------------------------------------------------
// Beams
// ---------------------------------------------------------------------------

TEST_CASE("beam points: exact endpoints, bounded noise, no-noise straight line") {
    const Vec3 a(0.0f, 0.0f, 0.0f);
    const Vec3 b(512.0f, 128.0f, 64.0f);
    Vec3 pts[kMaxBeamSegments + 1];
    const u32 n = beam_generate_points(a, b, 12, 8.0f, 1234u, pts, kMaxBeamSegments + 1);
    REQUIRE(n == 13);
    CHECK(near(pts[0], a, 0.0f));
    CHECK(near(pts[12], b, 0.0f));
    bool any_offset = false;
    for (u32 i = 1; i < 12; ++i) {
        f32 t = 0.0f;
        const f32 off = dist_to_segment_axes(pts[i], a, b, &t);
        // Offsets are perpendicular: the point stays at its own fraction.
        CHECK(t == doctest::Approx(static_cast<f32>(i) / 12.0f).epsilon(1e-3));
        // Two perpendicular axes, each at most `noise`.
        CHECK(off <= 8.0f * std::sqrt(2.0f) + 1e-3f);
        // The envelope tapers towards the ends.
        const f32 env = std::fmin(1.0f, 4.0f * std::fmin(t, 1.0f - t));
        CHECK(off <= 8.0f * std::sqrt(2.0f) * env + 1e-3f);
        if (off > 0.5f) any_offset = true;
    }
    CHECK(any_offset);

    const u32 m = beam_generate_points(a, b, 4, 0.0f, 99u, pts, kMaxBeamSegments + 1);
    REQUIRE(m == 5);
    for (u32 i = 0; i < 5; ++i) CHECK(near(pts[i], a + (b - a) * (static_cast<f32>(i) / 4.0f)));

    // Segment count clamps to the output buffer and to kMaxBeamSegments.
    CHECK(beam_generate_points(a, b, 100, 4.0f, 1u, pts, 8) == 8);
    CHECK(near(pts[7], b, 0.0f));
    CHECK(beam_generate_points(a, b, 1000, 4.0f, 1u, pts, kMaxBeamSegments + 1) == kMaxBeamSegments + 1);
    CHECK(beam_generate_points(a, b, 4, 4.0f, 1u, pts, 1) == 0);
}

TEST_CASE("beam noise re-randomises at 20 Hz") {
    const u32 s0 = beam_noise_seed(7u, 0.101f, 20.0f);
    CHECK(beam_noise_seed(7u, 0.149f, 20.0f) == s0);                            // same 50 ms window
    CHECK(beam_noise_seed(7u, 0.151f, 20.0f) != s0);                            // next window
    CHECK(beam_noise_seed(8u, 0.101f, 20.0f) != s0);                            // per-beam seed
    CHECK(beam_noise_seed(7u, 0.0f, 0.0f) == beam_noise_seed(7u, 5.0f, 0.0f));  // rate 0: static

    const Vec3 a(0.0f, 0.0f, 0.0f), b(256.0f, 0.0f, 0.0f);
    Vec3 p0[13], p1[13], p2[13];
    beam_generate_points(a, b, 12, 6.0f, beam_noise_seed(7u, 0.10f, 20.0f), p0, 13);
    beam_generate_points(a, b, 12, 6.0f, beam_noise_seed(7u, 0.14f, 20.0f), p1, 13);
    beam_generate_points(a, b, 12, 6.0f, beam_noise_seed(7u, 0.16f, 20.0f), p2, 13);
    bool same = true, differs = false;
    for (u32 i = 0; i < 13; ++i) {
        same &= near(p0[i], p1[i], 0.0f);
        differs |= !near(p0[i], p2[i], 1e-3f);
    }
    CHECK(same);
    CHECK(differs);
}

// ---------------------------------------------------------------------------
// Decals
// ---------------------------------------------------------------------------

TEST_CASE("decal projector planes and UVs") {
    const DecalProjector p = decal_make_projector(Vec3(10.0f, 20.0f, 0.0f), Vec3(0.0f, 0.0f, 1.0f), 16.0f, 8.0f, 0.0f);
    CHECK(near(p.normal, Vec3(0.0f, 0.0f, 1.0f)));
    CHECK(dot(p.right, p.normal) == doctest::Approx(0.0f));
    CHECK(dot(p.up, p.normal) == doctest::Approx(0.0f));
    CHECK(dot(p.right, p.up) == doctest::Approx(0.0f));
    // Inside points are on the positive side of all six planes.
    for (const Plane& pl : p.planes) CHECK(pl.distance(Vec3(10.0f, 20.0f, 0.0f)) >= 0.0f);
    CHECK(p.bounds.contains(Vec3(10.0f + 15.0f, 20.0f - 15.0f, 7.0f)));
    CHECK_FALSE(p.bounds.contains(Vec3(10.0f, 20.0f, 9.0f)));
    // The centre maps to the middle of the texture, the corners to 0/1.
    const Vec2 c = decal_uv(p, Vec3(10.0f, 20.0f, 0.0f));
    CHECK(c.x == doctest::Approx(0.5f));
    CHECK(c.y == doctest::Approx(0.5f));
    const Vec2 r = decal_uv(p, Vec3(10.0f, 20.0f, 0.0f) + p.right * 16.0f + p.up * 16.0f);
    CHECK(r.x == doctest::Approx(1.0f));
    CHECK(r.y == doctest::Approx(0.0f));
    // Rotation turns the axes about the normal.
    const DecalProjector q = decal_make_projector(Vec3(0.0f, 0.0f, 0.0f), Vec3(0.0f, 0.0f, 1.0f), 16.0f, 8.0f, 90.0f);
    CHECK(std::fabs(dot(q.right, p.right)) < 1e-4f);
}

TEST_CASE("decal clipping on synthetic faces") {
    // Floor decal, 32 x 32, depth +-8 around z = 0.
    const DecalProjector p = decal_make_projector(Vec3(0.0f, 0.0f, 0.0f), Vec3(0.0f, 0.0f, 1.0f), 16.0f, 8.0f, 0.0f);
    Vec3 out[kMaxDecalPolygonVertices];

    // A big floor triangle covering the box: clipped to the 32 x 32 square.
    const Vec3 big[3] = {Vec3(-500.0f, -500.0f, 0.0f), Vec3(500.0f, -500.0f, 0.0f), Vec3(0.0f, 500.0f, 0.0f)};
    u32 n = decal_clip_polygon(p, big, 3, out, kMaxDecalPolygonVertices);
    REQUIRE(n >= 4);
    for (u32 i = 0; i < n; ++i) {
        CHECK(std::fabs(dot(out[i], p.right)) <= 16.0f + 1e-3f);
        CHECK(std::fabs(dot(out[i], p.up)) <= 16.0f + 1e-3f);
        CHECK(out[i].z == doctest::Approx(0.0f));
    }
    // Area of the clipped polygon equals the decal square (shoelace in decal axes).
    f32 area = 0.0f;
    for (u32 i = 0; i < n; ++i) {
        const Vec3 a = out[i], b = out[(i + 1) % n];
        area += dot(a, p.right) * dot(b, p.up) - dot(b, p.right) * dot(a, p.up);
    }
    CHECK(std::fabs(area) * 0.5f == doctest::Approx(32.0f * 32.0f).epsilon(1e-3));

    // A small triangle fully inside is unchanged.
    const Vec3 small[3] = {Vec3(-4.0f, -4.0f, 1.0f), Vec3(4.0f, -4.0f, 1.0f), Vec3(0.0f, 4.0f, 1.0f)};
    n = decal_clip_polygon(p, small, 3, out, kMaxDecalPolygonVertices);
    REQUIRE(n == 3);
    for (u32 i = 0; i < 3; ++i) CHECK(near(out[i], small[i]));

    // Outside the box (beside it, or beyond the projection depth): nothing.
    const Vec3 beside[3] = {Vec3(40.0f, 0.0f, 0.0f), Vec3(60.0f, 0.0f, 0.0f), Vec3(50.0f, 10.0f, 0.0f)};
    CHECK(decal_clip_polygon(p, beside, 3, out, kMaxDecalPolygonVertices) == 0);
    const Vec3 below[3] = {Vec3(-4.0f, -4.0f, -20.0f), Vec3(4.0f, -4.0f, -20.0f), Vec3(0.0f, 4.0f, -20.0f)};
    CHECK(decal_clip_polygon(p, below, 3, out, kMaxDecalPolygonVertices) == 0);

    // A wall polygon crossing the box (a corner where floor meets wall at
    // x = 8): the part inside the depth range survives.
    const Vec3 wall[4] = {Vec3(8.0f, -50.0f, -50.0f), Vec3(8.0f, 50.0f, -50.0f), Vec3(8.0f, 50.0f, 50.0f),
                          Vec3(8.0f, -50.0f, 50.0f)};
    n = decal_clip_polygon(p, wall, 4, out, kMaxDecalPolygonVertices);
    REQUIRE(n >= 3);
    for (u32 i = 0; i < n; ++i) {
        CHECK(out[i].x == doctest::Approx(8.0f));
        CHECK(std::fabs(out[i].z) <= 8.0f + 1e-3f);
        CHECK(std::fabs(out[i].y) <= 16.0f + 1e-3f);
    }
    // The output budget is respected.
    CHECK(decal_clip_polygon(p, big, 3, out, 3) <= 3);
}

// ---------------------------------------------------------------------------
// Glows and shadows
// ---------------------------------------------------------------------------

TEST_CASE("glow readability floor and occlusion fade") {
    // 90 degree horizontal FOV at 16:9: tan(half fovy) = 0.5625.
    const f32 tan_half_fovy = 0.5625f;
    // A 32-unit glow 3000 units away at 720p stays at least 2 pixels (6.11).
    CHECK(glow_pixel_size(32.0f, 3000.0f, tan_half_fovy, 720, 2.0f) >= 2.0f);
    CHECK(glow_pixel_size(1.0f, 3000.0f, tan_half_fovy, 720, 2.0f) == doctest::Approx(2.0f));
    // The floor scales with the resolution (2 px at 720p = 3 px at 1080p).
    CHECK(glow_pixel_size(1.0f, 3000.0f, tan_half_fovy, 1080, 2.0f) == doctest::Approx(3.0f));
    // Near glows use their real projected size.
    const f32 near_px = glow_pixel_size(32.0f, 100.0f, tan_half_fovy, 720, 2.0f);
    CHECK(near_px == doctest::Approx(32.0f / (2.0f * 100.0f * tan_half_fovy / 720.0f)));
    CHECK(glow_pixel_size(32.0f, 100.0f, tan_half_fovy, 0, 2.0f) == 0.0f);

    // Occlusion fades over 0.1 s in each direction.
    f32 v = 1.0f;
    v = glow_fade_step(v, 0.0f, 0.05f);
    CHECK(v == doctest::Approx(0.5f));
    v = glow_fade_step(v, 0.0f, 0.05f);
    CHECK(v == doctest::Approx(0.0f));
    v = glow_fade_step(v, 0.0f, 0.05f);
    CHECK(v == 0.0f);
    v = glow_fade_step(v, 1.0f, 0.025f);
    CHECK(v == doctest::Approx(0.25f));
    v = glow_fade_step(v, 1.0f, 1.0f);
    CHECK(v == 1.0f);
    CHECK(glow_fade_step(0.3f, 1.0f, 0.0f) == 0.3f);
    CHECK(kGlowFadeSeconds == doctest::Approx(0.1f));

    CHECK(glow_make_id(1, 2) != 0);
    CHECK(glow_make_id(1, 2) == glow_make_id(1, 2));
    CHECK(glow_make_id(1, 2) != glow_make_id(2, 1));
    CHECK(glow_make_id(0, 0) != 0);
}

TEST_CASE("blob and planar shadow helpers") {
    CHECK(shadow_blob_alpha(0.0f) == doctest::Approx(kShadowAlpha));
    CHECK(shadow_blob_alpha(kShadowMaxHeight * 0.5f) == doctest::Approx(kShadowAlpha * 0.5f));
    CHECK(shadow_blob_alpha(kShadowMaxHeight) == 0.0f);
    CHECK(shadow_blob_alpha(1.0e6f) == 0.0f);
    CHECK(shadow_blob_alpha(-5.0f) == doctest::Approx(kShadowAlpha));
    CHECK(shadow_blob_alpha(std::nanf("")) == doctest::Approx(kShadowAlpha));

    const Vec3 up(0.0f, 0.0f, 1.0f);
    // A steep light is used as is.
    const Vec3 steep = normalize(Vec3(0.3f, 0.0f, 1.0f));
    CHECK(near(shadow_planar_direction(steep, up), steep));
    // A grazing light is raised to 30 degrees above the plane, keeping its heading.
    const Vec3 graze = shadow_planar_direction(normalize(Vec3(1.0f, 0.0f, 0.05f)), up);
    CHECK(length(graze) == doctest::Approx(1.0f));
    CHECK(dot(graze, up) == doctest::Approx(0.5f));
    CHECK(graze.x > 0.0f);
    CHECK(graze.y == doctest::Approx(0.0f));
    // A light from below the plane is also raised.
    const Vec3 below = shadow_planar_direction(Vec3(0.0f, 1.0f, -1.0f), up);
    CHECK(dot(below, up) == doctest::Approx(0.5f));
    // Straight up stays straight up; a degenerate direction falls back to the normal.
    CHECK(near(shadow_planar_direction(up, up), up));
    CHECK(near(shadow_planar_direction(Vec3(0.0f, 0.0f, 0.0f), up), up));
}
