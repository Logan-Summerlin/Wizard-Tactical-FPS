// Effect primitives on the CPU: the particle pool, beam points, decal projection and clipping, glow sizes and fades,
// blob and planar shadows.
#include <doctest.h>

#include <cmath>
#include <vector>

#include "engine/core/memory.h"
#include "engine/render/beam.h"
#include "engine/render/decal.h"
#include "engine/render/glow.h"
#include "engine/render/particle.h"
#include "engine/render/shadow.h"

using namespace grim;
using doctest::Approx;

namespace {

const Vec3 kUp(0.0f, 0.0f, 1.0f);

bool near(Vec3 a, Vec3 b, f32 eps = 1e-3f) { return length(a - b) <= eps; }

ParticleSpawn spark(f32 life, u8 flags = 0) {
    ParticleSpawn p;
    p.origin = Vec3(1.0f, 2.0f, 100.0f);
    p.life = life;
    p.flags = flags;
    return p;
}

ParticleView particle(u32 index) {
    ParticleView v;
    REQUIRE(particle_get(index, &v));
    return v;
}

// An empty pool before and after a test.
struct Pool {
    Pool() {
        REQUIRE(particles_init_pool());
        particles_clear_all();
    }
    ~Pool() { particles_clear_all(); }
    Pool(const Pool&) = delete;
    Pool& operator=(const Pool&) = delete;
    static u32 alive() { return particle_pool_stats().alive; }
};

}  // namespace

TEST_CASE("particles: a full pool drops cosmetic spawns; gameplay ones replace the cosmetic closest to death") {
    const Pool pool;
    CHECK(particle_pool_stats().capacity == kMaxParticles);
    for (u32 i = 0; i < kMaxParticles; ++i) REQUIRE(particle_spawn(spark(1.0f + static_cast<f32>(i) * 0.001f)));
    CHECK_FALSE(particle_spawn(spark(1.0f)));
    CHECK((particle_pool_stats().dropped == 1 && pool.alive() == kMaxParticles));

    particles_update(0.25f);
    CHECK(particle_spawn(spark(2.0f, PARTICLE_GAMEPLAY)));
    CHECK((particle_pool_stats().reclaimed == 1 && pool.alive() == kMaxParticles));
    u32 gameplay = 0;
    bool oldest_left = false;
    for (u32 i = 0; i < kMaxParticles; ++i) {
        gameplay += (particle(i).flags & PARTICLE_GAMEPLAY) != 0 ? 1u : 0u;
        oldest_left = oldest_left || particle(i).life == 1.0f;
    }
    CHECK((gameplay == 1 && !oldest_left));

    particles_clear_all();
    for (u32 i = 0; i < kMaxParticles; ++i) REQUIRE(particle_spawn(spark(2.0f, PARTICLE_GAMEPLAY)));
    CHECK_FALSE(particle_spawn(spark(2.0f, PARTICLE_GAMEPLAY)));
    CHECK(particle_pool_stats().dropped == 1);
}

TEST_CASE("particles: lifetime, gravity, drag and invalid input") {
    const Pool pool;
    ParticleSpawn falling = spark(0.5f);
    falling.origin = Vec3();
    falling.velocity = Vec3(100.0f, 0.0f, 0.0f);
    falling.gravity = 1.0f;
    ParticleSpawn dragged = falling;
    dragged.life = 2.0f;
    dragged.gravity = 0.0f;
    dragged.drag = 1.0f;
    REQUIRE(particle_spawn(falling));
    REQUIRE(particle_spawn(dragged));
    CHECK_FALSE(particle_spawn(spark(0.0f)));
    falling.origin.x = std::nanf("");
    CHECK_FALSE(particle_spawn(falling));

    particles_update(0.1f);
    CHECK(particle(0).age == Approx(0.1f));
    CHECK(particle(0).position.x == Approx(10.0f));
    CHECK(particle(0).velocity.z == Approx(-kParticleGravity * 0.1f));
    CHECK(particle(1).velocity.x == Approx(100.0f / 1.1f));
    CHECK(particle(1).velocity.z == 0.0f);
    for (int i = 0; i < 5; ++i) particles_update(0.1f);  // the short-lived one dies; the pool stays dense
    CHECK((pool.alive() == 1 && particle(0).life == 2.0f));
    particles_update(5.0f);  // clamped to 0.25 s
    CHECK(pool.alive() == 1);
    for (int i = 0; i < 8; ++i) particles_update(0.25f);
    CHECK(pool.alive() == 0);

    mem_begin_frame();
    for (int frame = 0; frame < 10; ++frame) {
        for (u32 i = 0; i < 600; ++i) particle_spawn(spark(0.3f));
        particles_update(0.05f);
    }
    CHECK(mem_frame_alloc_count() == 0);
}

TEST_CASE("beams: exact endpoints, noise bounded by a tapering envelope") {
    const Vec3 a(0.0f, 0.0f, 0.0f), b(512.0f, 128.0f, 64.0f);
    Vec3 pts[kMaxBeamSegments + 1];
    for (const f32 noise : {8.0f, 0.0f}) {
        REQUIRE(beam_generate_points(a, b, 12, noise, 1234u, pts, kMaxBeamSegments + 1) == 13);
        CHECK((near(pts[0], a, 0.0f) && near(pts[12], b, 0.0f)));
        f32 largest = 0.0f;
        for (u32 i = 0; i <= 12; ++i) {
            // The offset is perpendicular (the point stays at its own fraction), at most `noise` on each of two axes.
            const f32 t = static_cast<f32>(i) / 12.0f;
            const Vec3 offset = pts[i] - (a + (b - a) * t);
            CHECK(std::fabs(dot(offset, normalize(b - a))) <= 1e-2f);
            CHECK(length(offset) <= noise * std::sqrt(2.0f) * std::fmin(1.0f, 4.0f * std::fmin(t, 1.0f - t)) + 1e-3f);
            largest = std::fmax(largest, length(offset));
        }
        CHECK((largest > 0.5f) == (noise > 0.0f));
    }
    // The segment count clamps to the output buffer and to kMaxBeamSegments.
    CHECK(beam_generate_points(a, b, 100, 4.0f, 1u, pts, 8) == 8);
    CHECK(near(pts[7], b, 0.0f));
    CHECK(beam_generate_points(a, b, 1000, 4.0f, 1u, pts, kMaxBeamSegments + 1) == kMaxBeamSegments + 1);
    CHECK(beam_generate_points(a, b, 4, 4.0f, 1u, pts, 1) == 0);
}

TEST_CASE("beams: the noise seed changes 20 times a second") {
    const u32 seed = beam_noise_seed(7u, 0.101f, 20.0f);
    CHECK(beam_noise_seed(7u, 0.149f, 20.0f) == seed);                          // the same 50 ms window
    CHECK(beam_noise_seed(7u, 0.151f, 20.0f) != seed);                          // the next one
    CHECK(beam_noise_seed(8u, 0.101f, 20.0f) != seed);                          // another beam
    CHECK(beam_noise_seed(7u, 0.0f, 0.0f) == beam_noise_seed(7u, 5.0f, 0.0f));  // rate 0: static
    Vec3 p0[13], p1[13];
    beam_generate_points(Vec3(), Vec3(256.0f, 0.0f, 0.0f), 12, 6.0f, seed, p0, 13);
    beam_generate_points(Vec3(), Vec3(256.0f, 0.0f, 0.0f), 12, 6.0f, beam_noise_seed(7u, 0.151f, 20.0f), p1, 13);
    CHECK_FALSE(near(p0[6], p1[6]));
}

TEST_CASE("decals: projector planes and UVs") {
    const Vec3 o(10.0f, 20.0f, 0.0f);
    const DecalProjector p = decal_make_projector(o, kUp, 16.0f, 8.0f, 0.0f);
    CHECK(near(p.normal, kUp));
    CHECK((near(cross(p.right, p.up), p.normal) || near(cross(p.up, p.right), p.normal)));  // orthonormal
    for (const Plane& plane : p.planes) CHECK(plane.distance(o) >= 0.0f);
    CHECK(p.bounds.contains(o + Vec3(15.0f, -15.0f, 7.0f)));
    CHECK_FALSE(p.bounds.contains(o + Vec3(0.0f, 0.0f, 9.0f)));
    const Vec2 centre = decal_uv(p, o);
    const Vec2 corner = decal_uv(p, o + p.right * 16.0f + p.up * 16.0f);
    CHECK((centre.x == Approx(0.5f) && centre.y == Approx(0.5f)));
    CHECK((corner.x == Approx(1.0f) && corner.y == Approx(0.0f)));
    CHECK(std::fabs(dot(decal_make_projector(o, kUp, 16.0f, 8.0f, 90.0f).right, p.right)) < 1e-4f);
}

TEST_CASE("decals: clipping to the projector box") {
    // A floor decal: 32 x 32, depth +-8 around z = 0.
    const DecalProjector p = decal_make_projector(Vec3(), kUp, 16.0f, 8.0f, 0.0f);
    const auto clip = [&](const std::vector<Vec3>& polygon) {
        Vec3 out[kMaxDecalPolygonVertices];
        const u32 n =
            decal_clip_polygon(p, polygon.data(), static_cast<u32>(polygon.size()), out, kMaxDecalPolygonVertices);
        for (u32 i = 0; i < n; ++i) {
            CHECK(std::fabs(dot(out[i], p.right)) <= 16.0f + 1e-3f);
            CHECK(std::fabs(dot(out[i], p.up)) <= 16.0f + 1e-3f);
            CHECK(std::fabs(out[i].z) <= 8.0f + 1e-3f);
        }
        return std::vector<Vec3>(out, out + n);
    };
    const auto area = [](const std::vector<Vec3>& v) {
        Vec3 sum;
        for (usize i = 0; i < v.size(); ++i) sum += cross(v[i], v[(i + 1) % v.size()]);
        return length(sum) * 0.5f;
    };
    // A floor triangle around the box leaves the square; a small one stays as it is.
    const std::vector<Vec3> big = {{-500.0f, -500.0f, 0.0f}, {500.0f, -500.0f, 0.0f}, {0.0f, 500.0f, 0.0f}};
    CHECK(area(clip(big)) == Approx(32.0f * 32.0f).epsilon(1e-3));
    const std::vector<Vec3> small = {{-4.0f, -4.0f, 1.0f}, {4.0f, -4.0f, 1.0f}, {0.0f, 4.0f, 1.0f}};
    REQUIRE(clip(small).size() == 3);
    for (usize i = 0; i < 3; ++i) CHECK(near(clip(small)[i], small[i]));
    // Beside the box, or beyond its depth: nothing. A wall through it at x = 8: the part inside the depth.
    CHECK(clip({{40.0f, 0.0f, 0.0f}, {60.0f, 0.0f, 0.0f}, {50.0f, 10.0f, 0.0f}}).empty());
    CHECK(clip({{-4.0f, -4.0f, -20.0f}, {4.0f, -4.0f, -20.0f}, {0.0f, 4.0f, -20.0f}}).empty());
    CHECK(area(clip({{8.0f, -50.0f, -50.0f}, {8.0f, 50.0f, -50.0f}, {8.0f, 50.0f, 50.0f}, {8.0f, -50.0f, 50.0f}})) ==
          Approx(32.0f * 16.0f).epsilon(1e-3));
    Vec3 out[3];
    CHECK(decal_clip_polygon(p, big.data(), 3, out, 3) <= 3);  // the output budget
}

TEST_CASE("glows: readable size and occlusion fade") {
    // At least `floor` pixels at 720p, scaled with the resolution; near glows use their projected size.
    const f32 t = 0.5625f;  // tan(half fovy): 90 degrees at 16:9
    CHECK(glow_pixel_size(1.0f, 3000.0f, t, 720, 2.0f) == Approx(2.0f));
    CHECK(glow_pixel_size(1.0f, 3000.0f, t, 1080, 2.0f) == Approx(3.0f));
    CHECK(glow_pixel_size(32.0f, 100.0f, t, 720, 2.0f) == Approx(32.0f * 720.0f / (2.0f * 100.0f * t)));
    CHECK(glow_pixel_size(32.0f, 100.0f, t, 0, 2.0f) == 0.0f);

    CHECK(kGlowFadeSeconds == Approx(0.1f));
    CHECK(glow_fade_step(1.0f, 0.0f, 0.05f) == Approx(0.5f));
    CHECK(glow_fade_step(0.5f, 0.0f, 0.06f) == 0.0f);
    CHECK(glow_fade_step(0.0f, 1.0f, 0.025f) == Approx(0.25f));
    CHECK(glow_fade_step(0.25f, 1.0f, 1.0f) == 1.0f);
    CHECK(glow_fade_step(0.3f, 1.0f, 0.0f) == 0.3f);

    CHECK((glow_make_id(0, 0) != 0 && glow_make_id(1, 2) != 0 && glow_make_id(1, 2) != glow_make_id(2, 1)));
}

TEST_CASE("shadows: blob fade and planar direction") {
    struct Case {
        f32 height, alpha;
    };
    for (const Case& c : {Case{0.0f, 1.0f}, Case{kShadowMaxHeight * 0.5f, 0.5f}, Case{kShadowMaxHeight, 0.0f},
                          Case{1.0e6f, 0.0f}, Case{-5.0f, 1.0f}, Case{std::nanf(""), 1.0f}}) {
        CHECK(shadow_blob_alpha(c.height) == Approx(kShadowAlpha * c.alpha));
    }
    // A steep light is used as is; a grazing one, or one from below, is raised to 30 degrees above the plane.
    const Vec3 steep = normalize(Vec3(0.3f, 0.0f, 1.0f));
    CHECK(near(shadow_planar_direction(steep, kUp), steep));
    const Vec3 raised(std::sqrt(0.75f), 0.0f, 0.5f);
    CHECK(near(shadow_planar_direction(normalize(Vec3(1.0f, 0.0f, 0.05f)), kUp), raised));
    CHECK(near(shadow_planar_direction(Vec3(1.0f, 0.0f, -1.0f), kUp), raised));
    CHECK(near(shadow_planar_direction(kUp, kUp), kUp));
    CHECK(near(shadow_planar_direction(Vec3(), kUp), kUp));  // degenerate: the normal

    // A 72 u body under a 45 degree light throws 72 u far; shortened, its top lands exactly at the wall.
    const Vec3 l = normalize(Vec3(1.0f, 0.0f, 1.0f));
    CHECK(near(shadow_shorten(l, kUp, 72.0f, 72.5f), l));
    for (const f32 reach : {36.0f, 10.0f, 0.0f}) {
        CAPTURE(reach);
        const Vec3 s = shadow_shorten(l, kUp, 72.0f, reach);
        CHECK(length(s) == Approx(1.0f));
        CHECK(72.0f * s.x / s.z == Approx(reach));
        CHECK(s.y == 0.0f);
    }
}
