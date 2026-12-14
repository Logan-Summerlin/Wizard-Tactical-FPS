// Fuzz target: .gbsp map loader (engine/bsp/bsp_map.h) and what a server or
// client does next with a map that loaded: entity lump parsing
// (engine/bsp/entity_list.h) and the collision world build
// (engine/collision/collision.h).
//
// Input: a .gbsp image. On a successful load, queries run at points derived
// deterministically from the map's own bounds (a PCG stream seeded by the
// input size): leaf lookup, contents, leafs_in_bounds (must contain the
// point's own leaf), PVS rows (cache and matrix modes), cluster visibility,
// face lightmap layers, model bounds/brushes and light grid sampling.
// Collision: build, then traces, point/box contents and model queries.
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "engine/bsp/bsp_map.h"
#include "engine/bsp/entity_list.h"
#include "engine/collision/collision.h"
#include "engine/core/rng.h"
#include "tests/fuzz/fuzz_common.h"

namespace {

using namespace grim;

void check(bool ok) {
    if (!ok) std::abort();
}

bool finite(Vec3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

Vec3 random_point(Rng& rng, const Bounds& b) {
    if (b.empty() || !finite(b.mins) || !finite(b.maxs)) {
        return Vec3(rng.range_f32(-4096, 4096), rng.range_f32(-4096, 4096), rng.range_f32(-4096, 4096));
    }
    // Slightly beyond the bounds so outside points are covered too.
    const Vec3 pad(16.0f, 16.0f, 16.0f);
    const Vec3 lo = b.mins - pad;
    const Vec3 hi = b.maxs + pad;
    return Vec3(rng.range_f32(lo.x, hi.x), rng.range_f32(lo.y, hi.y), rng.range_f32(lo.z, hi.z));
}

struct LeafSearch {
    i32 wanted;
    bool found;
};

void map_queries(const BspMap& map, Rng& rng) {
    const u32 leaf_count = static_cast<u32>(map.leafs().size());
    const Bounds world = map.model_count() ? map.world_bounds() : Bounds();
    i32 leaf_buf[64];
    for (int i = 0; i < 64; ++i) {
        const Vec3 p = random_point(rng, world);
        const i32 leaf = map.leaf_for_point(p);
        check(leaf >= -1 && (leaf < 0 || static_cast<u32>(leaf) < leaf_count));
        const i32 cluster = map.cluster_for_point(p);
        check(cluster >= -1 && (cluster < 0 || static_cast<u32>(cluster) < map.num_clusters() || !map.has_vis()));
        grim_fuzz::consume(map.leaf_contents_for_point(p));
        if (finite(p) && leaf >= 0) {
            // A degenerate box at the point must report the point's own leaf.
            LeafSearch s{leaf, false};
            map.leafs_in_bounds(
                Bounds(p, p),
                [](i32 l, void* u) {
                    LeafSearch& st = *static_cast<LeafSearch*>(u);
                    if (l == st.wanted) st.found = true;
                },
                &s);
            check(s.found);
        }
        const Vec3 half(rng.range_f32(0, 256), rng.range_f32(0, 256), rng.range_f32(0, 64));
        const Bounds box = Bounds::from_center_extents(p, half);
        const u32 total = map.leafs_in_bounds(box, Span<i32>(leaf_buf, 64));
        for (u32 k = 0; k < (total < 64 ? total : 64); ++k)
            check(leaf_buf[k] >= 0 && static_cast<u32>(leaf_buf[k]) < leaf_count);
        grim_fuzz::consume(map.bounds_visible_from(cluster, box));
        const LightSample ls = map.sample_light_grid(p);
        grim_fuzz::consume(ls.ambient.x + ls.directed.y + ls.direction.z);
    }

    // PVS rows: every cluster for small maps, a sample otherwise; -1 and an
    // out-of-range index get the all-visible row.
    const u32 clusters = map.num_clusters();
    const u32 rows = clusters < 256 ? clusters : 256;
    for (u32 k = 0; k < rows + 2; ++k) {
        const i32 c = k == rows ? -1
                                : (k == rows + 1 ? static_cast<i32>(clusters)
                                                 : static_cast<i32>(clusters < 256 ? k : rng.next_below(clusters)));
        const u8* row = map.pvs_row(c);
        check(row != nullptr);
        u32 bits = 0;
        for (u32 b = 0; b < map.pvs_row_bytes(); ++b) bits += static_cast<u32>(std::popcount(row[b]));
        grim_fuzz::consume(bits);
        grim_fuzz::consume(map.visible_cluster_count(c));
        grim_fuzz::consume(map.cluster_visible(c, static_cast<i32>(rng.next_below(clusters + 1)) - 1));
    }

    // Faces and their lightmap layers.
    const auto faces = map.faces();
    const auto lm = map.lightmap_data();
    const u32 face_count = faces.size() < 512 ? static_cast<u32>(faces.size()) : 512u;
    for (u32 f = 0; f < face_count; ++f) {
        const u32 layers = BspMap::face_layer_count(faces[f]);
        for (u32 l = 0; l <= layers && l < 5; ++l) {
            const auto layer = map.face_lightmap_layer(f, l);
            if (!layer.empty())
                check(layer.data() >= lm.data() && layer.data() + layer.size() <= lm.data() + lm.size());
        }
        grim_fuzz::consume(map.material_flag(faces[f].material, 1u));
    }
    for (u32 m = 0; m < map.model_count() + 1; ++m) {
        grim_fuzz::consume(map.model_bounds(m).mins.x);
        grim_fuzz::consume(map.model_origin(m).y);
        for (const gbsp::Brush& b : map.model_brushes(m)) grim_fuzz::consume(b.num_sides);
    }
}

void entity_queries(const EntityList& ents) {
    for (u32 e = 0; e < ents.count() && e < 1024; ++e) {
        for (u32 p = 0; p < ents.pair_count(e); ++p) {
            grim_fuzz::consume(ents.key(e, p).size());
            grim_fuzz::consume(ents.value_at(e, p).size());
        }
        grim_fuzz::consume(ents.classname(e).size());
        grim_fuzz::consume(ents.origin(e).x);
        grim_fuzz::consume(ents.value_angles(e).yaw);
        grim_fuzz::consume(ents.value_f32(e, "light"));
        grim_fuzz::consume(ents.value_i32(e, "spawnflags"));
        grim_fuzz::consume(ents.model_index(e));
    }
    grim_fuzz::consume(ents.find_first("worldspawn"));
}

void collision_queries(const BspMap& map, Rng& rng) {
    CollisionData cd;
    cd.planes = map.planes();
    cd.brushes = map.brushes();
    cd.sides = map.brush_sides();
    cd.models = map.models();
    CollisionWorld world;
    if (!world.build(cd, MemTag::Temp)) return;
    const Bounds wb = map.model_count() ? map.world_bounds() : Bounds();
    for (u32 m = 1; m < world.model_count() && m < 8; ++m) world.set_model_transform(m, Vec3(8, 0, 0), 90.0f);
    for (int i = 0; i < 32; ++i) {
        const Vec3 a = random_point(rng, wb);
        const Vec3 b = random_point(rng, wb);
        const Vec3 mins = i & 1 ? Vec3(-16, -16, -24) : Vec3();
        const Vec3 maxs = i & 1 ? Vec3(16, 16, 32) : Vec3();
        const TraceResult tr = world.trace(a, b, mins, maxs, ~0u);
        check(tr.fraction >= 0.0f && tr.fraction <= 1.0f);
        check(tr.model >= -1 && (tr.model < 0 || static_cast<u32>(tr.model) < world.model_count()));
        grim_fuzz::consume(world.point_contents(a));
        grim_fuzz::consume(world.box_contents(a + mins, a + maxs));
        grim_fuzz::consume(world.models_touching_box(Bounds(a + mins, a + maxs), ~0u, [](u32) {}));
        if (world.model_count() > 1) {
            const TraceResult tm = world.trace_model(1, a, b, mins, maxs, ~0u);
            check(tm.fraction >= 0.0f && tm.fraction <= 1.0f);
        }
    }
    grim_fuzz::consume(world.stats().brushes);
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int* argc, char*** argv) {
    (void)argc;
    (void)argv;
    grim_fuzz::init_logging();
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    BspMap map;
    if (!map.load(Span<const u8>(data, size), MemTag::Temp)) {
        check(!map.loaded());
        return 0;
    }
    check(map.loaded());
    Rng rng(static_cast<u64>(size), 7);
    map_queries(map, rng);

    EntityList ents;
    if (ents.parse(map.entities_text(), MemTag::Temp)) entity_queries(ents);

    collision_queries(map, rng);

    // Move: the moved-to map answers the same as before.
    BspMap moved(std::move(map));
    // NOLINTNEXTLINE(bugprone-use-after-move, clang-analyzer-cplusplus.Move): checks the moved-from state (not loaded)
    check(moved.loaded() && !map.loaded());
    grim_fuzz::consume(moved.leaf_for_point(Vec3()));
    return 0;
}
