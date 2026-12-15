// Deterministic collision worlds for the benchmarks. The "city" is the same
// ~2000-brush world as tests/unit/collision/bench_test.cpp (copied here
// because the unit-test helpers include doctest): floor tiles, crates, wall
// segments, yawed walls, ramps, stairs, octahedra, cut boxes, clip and water
// volumes and 16 door models. Random draws are sequenced (one per
// statement), so the world is identical on every compiler.
#pragma once

#include <cmath>
#include <vector>

#include "engine/collision/collision.h"
#include "engine/collision/collision_builder.h"
#include "engine/core/math.h"
#include "engine/core/rng.h"

namespace bench_worlds {

namespace gbsp = grim::gbsp;
using grim::CollisionBuilder;
using grim::f32;
using grim::i32;
using grim::Plane;
using grim::RampDir;
using grim::Rng;
using grim::Span;
using grim::Vec2;
using grim::Vec3;

inline Vec3 random_point(Rng& rng, f32 extent, f32 zmin, f32 zmax) {
    const f32 x = rng.range_f32(-extent, extent);
    const f32 y = rng.range_f32(-extent, extent);
    const f32 z = rng.range_f32(zmin, zmax);
    return Vec3{x, y, z};
}

inline i32 add_octahedron(CollisionBuilder& b, Vec3 c, f32 radius) {
    std::vector<Plane> planes;
    const f32 inv = 1.0f / std::sqrt(3.0f);
    for (int sx = -1; sx <= 1; sx += 2) {
        for (int sy = -1; sy <= 1; sy += 2) {
            for (int sz = -1; sz <= 1; sz += 2) {
                const Vec3 n(static_cast<f32>(sx) * inv, static_cast<f32>(sy) * inv, static_cast<f32>(sz) * inv);
                planes.push_back(Plane(n, dot(n, c) + radius * inv));
            }
        }
    }
    return b.add_convex(Span<const Plane>(planes.data(), planes.size()));
}

inline i32 add_random_convex(CollisionBuilder& b, Rng& rng, Vec3 c, f32 size) {
    std::vector<Plane> planes;
    const Vec3 h{rng.range_f32(0.3f, 1.0f) * size, rng.range_f32(0.3f, 1.0f) * size, rng.range_f32(0.3f, 1.0f) * size};
    planes.push_back(Plane(Vec3(1, 0, 0), c.x + h.x));
    planes.push_back(Plane(Vec3(-1, 0, 0), -c.x + h.x));
    planes.push_back(Plane(Vec3(0, 1, 0), c.y + h.y));
    planes.push_back(Plane(Vec3(0, -1, 0), -c.y + h.y));
    planes.push_back(Plane(Vec3(0, 0, 1), c.z + h.z));
    planes.push_back(Plane(Vec3(0, 0, -1), -c.z + h.z));
    const int cuts = rng.range_i32(1, 4);
    for (int i = 0; i < cuts; ++i) {
        const Vec3 n = normalize(Vec3{rng.range_f32(-1, 1), rng.range_f32(-1, 1), rng.range_f32(-1, 1)});
        if (length_sq(n) < 0.5f) continue;
        const f32 support = std::fabs(n.x) * h.x + std::fabs(n.y) * h.y + std::fabs(n.z) * h.z;
        planes.push_back(Plane(n, dot(n, c) + support * rng.range_f32(0.5f, 0.95f)));
    }
    return b.add_convex(Span<const Plane>(planes.data(), planes.size()));
}

// A 4096 x 4096 "city" of ~1980 world brushes plus 16 door models.
inline void build_city(CollisionBuilder& b, Rng& rng) {
    for (int x = 0; x < 8; ++x) {
        for (int y = 0; y < 8; ++y) {
            const f32 x0 = -2048.0f + static_cast<f32>(x) * 512.0f;
            const f32 y0 = -2048.0f + static_cast<f32>(y) * 512.0f;
            b.add_box(Vec3(x0, y0, -32), Vec3(x0 + 512, y0 + 512, 0));
        }
    }
    int brushes = 64;
    while (brushes < 1980) {
        const Vec3 c = random_point(rng, 1900, 0, 64);
        switch (rng.range_i32(0, 9)) {
            case 0:
            case 1:
            case 2: {
                const Vec3 h{rng.range_f32(8, 128), rng.range_f32(8, 128), rng.range_f32(16, 128)};
                b.add_box(Vec3(c.x - h.x, c.y - h.y, 0), Vec3(c.x + h.x, c.y + h.y, 2 * h.z));
                ++brushes;
                break;
            }
            case 3: {
                const f32 len = rng.range_f32(16, 160);
                const f32 yaw = rng.range_f32(0, 180);
                b.add_yawed_box(Vec3(c.x, c.y, 64), Vec3(len, 8, 64), yaw);
                ++brushes;
                break;
            }
            case 4: {
                const Vec2 footprint{rng.range_f32(64, 256), rng.range_f32(64, 128)};
                const RampDir dir = static_cast<RampDir>(rng.range_i32(0, 3));
                const f32 angle = rng.range_f32(10, 50);
                b.add_ramp(Vec3(c.x, c.y, 0), footprint, dir, angle);
                ++brushes;
                break;
            }
            case 5:
                b.add_stairs(Vec3(c.x, c.y, 0), static_cast<RampDir>(rng.range_i32(0, 3)), 6, 16, 16, 96);
                brushes += 6;
                break;
            case 6: {
                const f32 r = rng.range_f32(16, 64);
                add_octahedron(b, Vec3(c.x, c.y, 32), r);
                ++brushes;
                break;
            }
            case 7:
                b.add_box(Vec3(c.x, c.y, 0), Vec3(c.x + 64, c.y + 64, 256), gbsp::kContentsPlayerClip);
                ++brushes;
                break;
            case 8:
                b.add_box(Vec3(c.x, c.y, 0), Vec3(c.x + 256, c.y + 256, 48), gbsp::kContentsWater);
                ++brushes;
                break;
            default: {
                const f32 s = rng.range_f32(16, 64);
                add_random_convex(b, rng, Vec3(c.x, c.y, 48), s);
                ++brushes;
                break;
            }
        }
    }
    for (int i = 0; i < 16; ++i) {
        const Vec3 c = random_point(rng, 1800, 0, 0);
        b.begin_model(c);
        b.add_box(c, c + Vec3(8, 96, 128));
        b.end_model();
    }
}

}  // namespace bench_worlds
