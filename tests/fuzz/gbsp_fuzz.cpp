// Fuzz target: the .gbsp map loader (engine/bsp/bsp_map.h) and what a server or client does with a map that loaded: leaf,
// PVS, light grid and lightmap queries, entity parsing (engine/bsp/entity_list.h), the collision world and its traces
// (engine/collision/collision.h). Input: a .gbsp image.
#include "engine/bsp/bsp_map.h"

#include <algorithm>
#include <bit>

#include "engine/bsp/entity_list.h"
#include "engine/collision/collision.h"
#include "engine/core/rng.h"
#include "tests/fuzz/fuzz_common.h"

namespace {

using namespace grim;
using namespace grim_fuzz;

// A point in the world or slightly outside it.
Vec3 random_point(Rng& rng, const BspMap& map) {
    const Bounds b = map.model_count() ? map.world_bounds() : Bounds();
    Vec3 lo(-4096, -4096, -4096);
    Vec3 hi(4096, 4096, 4096);
    if (!b.empty() && finite(b.mins) && finite(b.maxs)) {
        lo = b.mins - Vec3(16, 16, 16);
        hi = b.maxs + Vec3(16, 16, 16);
    }
    return Vec3(rng.range_f32(lo.x, hi.x), rng.range_f32(lo.y, hi.y), rng.range_f32(lo.z, hi.z));
}

void point_queries(const BspMap& map, Rng& rng) {
    const i32 leaf_count = static_cast<i32>(map.leafs().size());
    const Vec3 p = random_point(rng, map);
    const i32 leaf = map.leaf_for_point(p);
    check(leaf >= -1 && leaf < leaf_count);
    const i32 cluster = map.cluster_for_point(p);
    check(cluster >= -1 && (cluster < static_cast<i32>(map.num_clusters()) || !map.has_vis()));
    consume(map.leaf_contents_for_point(p));

    i32 leafs[64];
    const auto collect = [&](const Bounds& box) {
        const u32 total = std::min(map.leafs_in_bounds(box, Span<i32>(leafs, 64)), 64u);
        for (u32 k = 0; k < total; ++k) check(leafs[k] >= 0 && leafs[k] < leaf_count);
        return total;
    };
    if (finite(p) && leaf >= 0) {  // a degenerate box at the point must report the point's own leaf
        const u32 total = collect(Bounds(p, p));
        check(total == 64 || std::find(leafs, leafs + total, leaf) != leafs + total);
    }
    const Vec3 half(rng.range_f32(0, 256), rng.range_f32(0, 256), rng.range_f32(0, 64));
    const Bounds box = Bounds::from_center_extents(p, half);
    collect(box);
    consume(map.bounds_visible_from(cluster, box));
    const LightSample ls = map.sample_light_grid(p);
    consume(ls.ambient.x + ls.directed.y + ls.direction.z);
}

// PVS rows: every cluster of small maps, a sample otherwise; -1 and an out-of-range index get the all-visible row.
void vis_queries(const BspMap& map, Rng& rng) {
    const u32 clusters = map.num_clusters();
    const auto query = [&](i32 c) {
        const u8* row = map.pvs_row(c);
        check(row != nullptr);
        for (u32 b = 0; b < (clusters + 7) / 8; ++b) consume(row[b]);
        consume(map.visible_cluster_count(c));
        consume(map.cluster_visible(c, static_cast<i32>(rng.next_below(clusters + 1)) - 1));
    };
    for (u32 k = 0; k < std::min(clusters, 256u); ++k) {
        query(static_cast<i32>(clusters < 256 ? k : rng.next_below(clusters)));
    }
    query(-1);
    query(static_cast<i32>(clusters));
}

void face_queries(const BspMap& map) {
    const auto faces = map.faces();
    const auto lm = map.lightmap_data();
    for (u32 f = 0; f < std::min(static_cast<u32>(faces.size()), 512u); ++f) {
        const u32 layers = BspMap::face_layer_count(faces[f]);
        for (u32 l = 0; l <= layers && l < 5; ++l) {
            const auto layer = map.face_lightmap_layer(f, l);
            check(layer.empty() || (layer.data() >= lm.data() && layer.data() + layer.size() <= lm.data() + lm.size()));
        }
    }
    for (u32 m = 0; m < map.model_count() + 1; ++m) {
        consume(map.model_bounds(m).mins.x + map.model_origin(m).y);
        for (const gbsp::Brush& b : map.model_brushes(m)) consume(b.num_sides);
    }
}

void entity_queries(const BspMap& map) {
    EntityList ents;
    if (!ents.parse(map.entities_text(), MemTag::Temp)) return;
    for (u32 e = 0; e < std::min(ents.count(), 1024u); ++e) {
        consume(ents.classname(e).size());
        consume(ents.origin(e).x + ents.value_angles(e).yaw + ents.value_f32(e, "light"));
        consume(ents.value_i32(e, "spawnflags"));
        consume(ents.model_index(e));
    }
}

void collision_queries(const BspMap& map, Rng& rng) {
    CollisionData cd;
    cd.planes = map.planes();
    cd.brushes = map.brushes();
    cd.sides = map.brush_sides();
    cd.models = map.models();
    CollisionWorld world;
    if (!world.build(cd, MemTag::Temp)) return;
    const i32 models = static_cast<i32>(world.model_count());
    for (i32 m = 1; m < std::min(models, 8); ++m) world.set_model_transform(static_cast<u32>(m), Vec3(8, 0, 0), 90.0f);
    for (int i = 0; i < 32; ++i) {
        const Vec3 a = random_point(rng, map);
        const Vec3 b = random_point(rng, map);
        const Vec3 mins = i & 1 ? Vec3(-16, -16, -24) : Vec3();
        const Vec3 maxs = i & 1 ? Vec3(16, 16, 32) : Vec3();
        const TraceResult tr = world.trace(a, b, mins, maxs, ~0u);
        check(tr.fraction >= 0.0f && tr.fraction <= 1.0f && tr.model >= -1 && tr.model < models);
        consume(world.point_contents(a));
        consume(world.box_contents(a + mins, a + maxs));
        consume(world.models_touching_box(Bounds(a + mins, a + maxs), ~0u, [](u32) {}));
        if (models > 1) {
            const TraceResult tm = world.trace_model(1, a, b, mins, maxs, ~0u);
            check(tm.fraction >= 0.0f && tm.fraction <= 1.0f);
        }
    }
}

}  // namespace

extern "C" int LLVMFuzzerInitialize(int*, char***) { return init_logging(); }

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    BspMap map;
    const bool ok = static_cast<bool>(map.load(Span<const u8>(data, size), MemTag::Temp));
    check(map.loaded() == ok);
    if (!ok) return 0;
    Rng rng(static_cast<u64>(size), 7);
    for (int i = 0; i < 64; ++i) point_queries(map, rng);
    vis_queries(map, rng);
    face_queries(map);
    entity_queries(map);
    collision_queries(map, rng);

    BspMap moved(std::move(map));
    // NOLINTNEXTLINE(bugprone-use-after-move, clang-analyzer-cplusplus.Move): checks the moved-from state (not loaded)
    check(moved.loaded() && !map.loaded());
    consume(moved.leaf_for_point(Vec3()));
    return 0;
}
