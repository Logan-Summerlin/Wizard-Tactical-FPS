// Cross-compiler determinism: a fixed world and query set must produce
// bit-identical results with GCC, Clang and MSVC (client prediction runs the
// same traces as the server, PROJECT_PLAN 7.1 / ADR-0006). The expected hash
// was produced by GCC 13 and verified with Clang 18 (x86-64, SSE, no FMA).
// If an intentional change to the collision code alters results, update it
// together with the pmove goldens.
#include <doctest.h>

#include <cstdio>
#include <cstring>

#include "collision_test_util.h"
#include "engine/core/hash.h"

using namespace grim;
using namespace coltest;

namespace {

struct ResultHasher {
    u64 h = 0x9E3779B97F4A7C15ull;
    void add(const void* p, usize n) { h = hash_bytes(p, n, h); }
    void add(f32 v) { add(&v, sizeof(v)); }
    void add(Vec3 v) {
        add(v.x);
        add(v.y);
        add(v.z);
    }
    void add(const TraceResult& tr) {
        add(tr.fraction);
        add(tr.end_pos);
        add(tr.normal);
        add(tr.plane_dist);
        const i32 ints[5] = {static_cast<i32>(tr.contents), tr.model, tr.brush, tr.start_solid ? 1 : 0,
                             tr.all_solid ? 1 : 0};
        add(ints, sizeof(ints));
    }
};

}  // namespace

TEST_CASE("determinism: fixed world and queries hash to a known value") {
    Rng rng(0xC0111DE);
    CollisionBuilder b;
    build_random_world(b, rng, 150, 400.0f);
    b.add_stairs(Vec3(-64, -500, 0), RampDir::PosY, 10, 16, 12, 128);
    const u32 door = b.begin_model(Vec3(0, 0, 0));
    b.add_box(Vec3(0, -4, 0), Vec3(96, 4, 112));
    b.end_model();
    CollisionWorld w;
    REQUIRE(w.build(b.data()).ok());
    w.set_model_transform(door, Vec3(10, 20, 0), 33.0f);

    ResultHasher hasher;
    // The builder output itself (planes, bounds) is part of the contract.
    hasher.add(b.planes().data(), b.planes().size() * sizeof(gbsp::Plane));
    hasher.add(b.brushes().data(), b.brushes().size() * sizeof(gbsp::Brush));
    const u64 data_hash = hasher.h;
    for (int i = 0; i < 4000; ++i) {
        const Vec3 s = random_point(rng, 450, -20, 250);
        const Vec3 e = (i % 3 == 0) ? s : random_point(rng, 450, -20, 250);
        const Vec3 mins = (i % 2) ? kPlayerMins : Vec3();
        const Vec3 maxs = (i % 2) ? kPlayerMaxs : Vec3();
        hasher.add(w.trace(s, e, mins, maxs, gbsp::kMaskPlayerSolid));
        const u32 c = w.point_contents(s) ^ (w.box_contents(s + kPlayerMins, s + kPlayerMaxs) << 16);
        hasher.add(&c, sizeof(c));
    }
    char text[96];
    std::snprintf(text, sizeof(text), "collision determinism hash: data %016llx results %016llx",
                  static_cast<unsigned long long>(data_hash), static_cast<unsigned long long>(hasher.h));
    MESSAGE(text);
    CHECK(data_hash == 0x2cccd378afd07322ull);
    CHECK(hasher.h == 0x6151c9e5e5683b7dull);
}
