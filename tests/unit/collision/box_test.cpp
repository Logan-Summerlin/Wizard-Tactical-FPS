// The box test of the traces with all axes at once gives the same bits as the scalar one. Simulation depends on it: a
// demo recorded on one compiler must play on another.
#include <doctest.h>

#include <bit>
#include <cmath>
#include <limits>

#include "engine/collision/collision_internal.h"
#include "engine/core/rng.h"

using namespace grim;
using namespace grim::collision_detail;

#if defined(__SSE2__) || defined(_M_X64)

namespace {

bool same_answer(const SweptBox& s, Vec3 lo, Vec3 hi, f32 limit) {
    f32 a = -1.0f, b = -1.0f;
    const bool hit = segment_vs_bounds_scalar(s, lo, hi, limit, &a);
    if (segment_vs_bounds(s, load_vec3(lo), load_vec3(hi), limit, &b) != hit) return false;
    return std::bit_cast<u32>(a) == std::bit_cast<u32>(b);
}

}  // namespace

TEST_CASE("box test: a million random segments, bit by bit") {
    Rng rng(20240611);
    const auto point = [&](f32 size) {
        // Whole numbers are where maps have their walls: many exact touches.
        Vec3 p(rng.range_f32(-size, size), rng.range_f32(-size, size), rng.range_f32(-size, size));
        for (usize k = 0; k < 3; ++k) {
            if (rng.range_f32(0.0f, 1.0f) < 0.5f) p[k] = std::trunc(p[k] / 16.0f) * 16.0f;
        }
        return p;
    };
    u32 different = 0, hits = 0;
    for (u32 i = 0; i < 1000000; ++i) {
        SweptBox s;
        const Vec3 start = point(512.0f);
        Vec3 end = start + point(i % 3 ? 64.0f : 1024.0f);
        if (i % 4 == 0) end[i / 4 % 3] = start[i / 4 % 3];  // along a plane
        init_swept_box(&s, start, end, i % 2 ? Vec3(16.0f, 16.0f, 36.0f) : Vec3());
        const Vec3 a = point(512.0f), b = a + point(768.0f);
        const Vec3 lo = min(a, b), hi = max(a, b);
        const f32 limit = rng.range_f32(0.0f, 1.0f);
        different += same_answer(s, lo, hi, limit) ? 0u : 1u;
        f32 t = 0.0f;
        hits += segment_vs_bounds_scalar(s, lo, hi, limit, &t) ? 1u : 0u;
    }
    CHECK(different == 0);
    CHECK(hits > 10000);
}

TEST_CASE("box test: zeros of either sign, infinities and NaN") {
    const f32 inf = std::numeric_limits<f32>::infinity(), nan = std::numeric_limits<f32>::quiet_NaN();
    const f32 values[] = {0.0f, -0.0f, 1.0f, -1.0f, 1e30f, inf, -inf, nan};
    u32 different = 0;
    for (const f32 x : values) {
        for (const f32 y : values) {
            for (const f32 d : values) {
                for (const f32 z : values) {
                    SweptBox s{};
                    s.start = Vec3(x, z, y);
                    s.inv_delta = Vec3(d, 1.0f, d);
                    different += same_answer(s, Vec3(y, x, z), Vec3(z, y, x), 1.0f) ? 0u : 1u;
                }
            }
        }
    }
    CHECK(different == 0);
}

#endif
