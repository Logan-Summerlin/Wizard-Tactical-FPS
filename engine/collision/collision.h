// ---- engine/collision: brush collision for player movement, projectiles, ----
// hitscan and movers. Overview The returned box never ends inside a participating brush when it did not start inside
// one, and after a blocked move it rests about kDistEpsilon off the blocking surface (closer only if it started closer;
// it never moves closer than where it started).
#pragma once

#include <type_traits>
#include <utility>

#include "engine/core/array.h"
#include "engine/core/math.h"
#include "engine/core/memory.h"
#include "engine/core/result.h"
#include "engine/core/types.h"
#include "engine/formats/gbsp.h"

namespace grim {

// Distance (units) a blocked box is kept off surfaces: Quake's DIST_EPSILON.
inline constexpr f32 kDistEpsilon = 1.0f / 32.0f;

// Read-only view of the collision lumps of a loaded map (or of a CollisionBuilder). Brushes are in map space;
// Model::first_brush/num_brushes select each model's brushes.
struct CollisionData {
    Span<const gbsp::Plane> planes;
    Span<const gbsp::Brush> brushes;
    Span<const gbsp::BrushSide> sides;
    Span<const gbsp::Model> models;
};

struct TraceResult {
    f32 fraction = 1.0f;       // 0..1 along start -> end where the box stopped
    Vec3 end_pos;              // start + (end - start) * fraction (== end when nothing was hit)
    Vec3 normal;               // world-space normal of the hit plane (zero when no hit / all_solid)
    f32 plane_dist = 0.0f;     // dot(normal, p) == plane_dist for points p on the hit brush face
    u32 contents = 0;          // contents of the hit brush; if nothing was hit but start_solid,
                               // the OR of the contents of the brushes the start is inside
    i32 model = -1;            // -1 none, 0 world, N brush model "*N"
    i32 brush = -1;            // index into CollisionData::brushes (the .gbsp Brushes lump), -1 none
    bool start_solid = false;  // the start position is inside a participating brush
    bool all_solid = false;    // the whole move is inside one brush (fraction 0)

    bool hit() const { return fraction < 1.0f; }
};

// Oriented box for hitbox ray tests. `axes` must be orthonormal (columns of
// the box's rotation); `half_extents` are measured along them.
struct Obb {
    Vec3 center;
    Vec3 axes[3] = {Vec3(1.0f, 0.0f, 0.0f), Vec3(0.0f, 1.0f, 0.0f), Vec3(0.0f, 0.0f, 1.0f)};
    Vec3 half_extents;
};

// Swept box [start + mins, start + maxs] -> end against one static AABB, with exactly the same epsilon/touching rules
// as CollisionWorld::trace (the AABB is clipped as a six-plane brush). For player/minion hulls.
TraceResult trace_box_vs_aabb(Vec3 start, Vec3 end, Vec3 mins, Vec3 maxs, Vec3 box_mins, Vec3 box_maxs,
                              u32 contents = gbsp::kContentsSolid);

// Ray origin + dir * t, t in [0, max_dist], against an AABB (exact slab test, no epsilon, boundary inclusive). With a
// unit `dir`, t is a distance. On a hit writes the entry parameter and the outward face normal.
bool ray_vs_aabb(Vec3 origin, Vec3 dir, f32 max_dist, Vec3 mins, Vec3 maxs, f32* t_hit, Vec3* normal);
// Same against an oriented box; the normal is returned in world space.
bool ray_vs_obb(Vec3 origin, Vec3 dir, f32 max_dist, const Obb& box, f32* t_hit, Vec3* normal);

struct CollisionStats {
    u32 models = 0;
    u32 brushes = 0;             // runtime brushes (non-empty contents, valid volume)
    u32 planes = 0;              // runtime planes, bevels included
    u32 bevel_planes = 0;        // of which bevels (from the data or added)
    u32 edge_bevels_added = 0;   // non-axial bevels added by build()
    u32 axial_bevels_added = 0;  // axial bevels missing from the data and added by build()
    u32 nodes = 0;               // BVH nodes over all models
    u32 max_depth = 0;           // deepest BVH leaf
    u32 dropped_brushes = 0;     // empty contents, no volume or too many sides
    usize memory_bytes = 0;      // runtime arrays
    f64 build_ms = 0.0;
};

class CollisionWorld {
public:
    using ModelVisitFn = void (*)(u32 model, void* user);

    CollisionWorld() = default;
    ~CollisionWorld();
    // Not copyable or movable: the col_stats command keeps a pointer.
    CollisionWorld(const CollisionWorld&) = delete;
    CollisionWorld& operator=(const CollisionWorld&) = delete;

    // Validates `data` (every index and count is bounds-checked; corrupt data returns ErrorCode::Corrupt/LimitExceeded
    // and leaves the world empty), computes each brush's exact polytope (bounds from its vertices; brushes with no
    // volume are dropped), adds any missing axial bevels and the edge bevels that make box sweeps exact, and builds one
    // BVH per model.
    Status build(const CollisionData& data, MemTag tag = MemTag::Map);
    void clear();
    bool built() const { return built_; }

    // ---- Movers ----
    // Translation of brush model `model` relative to its compiled position.
    void set_model_origin(u32 model, Vec3 offset);
    // Yaw rotation (degrees, counter-clockwise seen from above) about the model's compiled rotation origin
    // (gbsp::Model::origin), applied before the translation.
    void set_model_transform(u32 model, Vec3 offset, f32 yaw_degrees);
    // Non-solid models are skipped by trace(), point_contents(),
    // box_contents() and models_touching_box() (trace_model() ignores it).
    void set_model_solid(u32 model, bool solid);

    // Changes whenever a query may give another answer than before: a model moved or changed its solidity.
    u64 change_serial() const { return change_serial_; }

    u32 model_count() const { return static_cast<u32>(models_.size()); }
    bool model_solid(u32 model) const;
    Vec3 model_offset(u32 model) const;
    // World-space bounds of the model at its current transform (empty for
    // an unknown model or one without brushes).
    Bounds model_world_bounds(u32 model) const;

    // ---- Queries (no allocation, thread-safe) ----
    // Sweeps the box [mins, maxs] (relative to the position) from start to end through every solid model except
    // `skip_model`. mins == maxs == 0 traces a ray; start == end tests a position.
    TraceResult trace(Vec3 start, Vec3 end, Vec3 mins, Vec3 maxs, u32 content_mask, i32 skip_model = -1) const;
    // Same against one model only (also when it is non-solid). An unknown
    // model returns a miss.
    TraceResult trace_model(u32 model, Vec3 start, Vec3 end, Vec3 mins, Vec3 maxs, u32 content_mask) const;

    // OR of the contents of every brush containing p (boundary inclusive).
    u32 point_contents(Vec3 p, u32 mask = ~0u) const;
    // OR of the contents of every brush overlapping the box (touching counts).
    u32 box_contents(Vec3 mins, Vec3 maxs, u32 mask = ~0u) const;
    // Calls fn for every solid brush model (index >= 1; query the world with box_contents) that has a brush matching
    // `content_mask` overlapping `box` (touching counts). Returns the number of models reported.
    u32 models_touching_box(const Bounds& box, u32 content_mask, ModelVisitFn fn, void* user) const;
    template <typename Fn>
    u32 models_touching_box(const Bounds& box, u32 content_mask, Fn&& fn) const {
        using F = std::remove_reference_t<Fn>;
        return models_touching_box(
            box, content_mask, [](u32 model, void* user) { (*static_cast<F*>(user))(model); },
            const_cast<void*>(static_cast<const void*>(&fn)));
    }

    CollisionStats stats() const;

    // Internal runtime structures (public only so the implementation files
    // can share helpers; not part of the API).
    struct RtBrush {
        Vec3 mins;        // exact bounds of the brush polytope (map space)
        u32 first_plane;  // into planes_
        Vec3 maxs;
        u32 contents;
        u16 num_planes;  // bevels included
        u16 pad = 0;
        i32 source_index;  // index in CollisionData::brushes
    };
    struct RtNode {
        Vec3 mins;     // bounds of every brush below
        u32 contents;  // OR of every brush below
        Vec3 maxs;
        u32 data;  // leaf: (count << kLeafShift) | first brush; inner: left child (right = left + 1)
    };
    struct RtModel {
        Bounds local_bounds;   // map space (compiled position)
        Bounds world_bounds;   // at the current transform
        Vec3 rotation_origin;  // gbsp::Model::origin
        Vec3 offset;           // translation
        f32 yaw = 0.0f;        // degrees
        f32 cos_yaw = 1.0f;
        f32 sin_yaw = 0.0f;
        u32 root = kNoNode;   // into nodes_
        u32 first_brush = 0;  // into brushes_
        u32 num_brushes = 0;
        u32 contents = 0;
        bool solid = true;
        bool rotated = false;
        bool moved = false;  // offset != 0 or rotated
    };
    static constexpr u32 kNoNode = 0xFFFFFFFFu;
    static constexpr u32 kLeafShift = 28;
    static constexpr u32 kIndexMask = (1u << kLeafShift) - 1u;
    struct TraceAccum;  // per-query state (collision_trace.cpp)
    struct Segment;
    struct BuildState;  // scratch arrays, statistics and counters of one build() (collision_world.cpp)

private:
    // The steps of build(): one model, one of its brushes, the model's BVH.
    Status build_model(const CollisionData& data, usize mi, BuildState& state);
    Status build_brush(const CollisionData& data, u32 bi, RtModel& rt, BuildState& state);
    void build_model_bvh(RtModel& rt, BuildState& state);
    void update_model_transform(RtModel& m);
    void trace_one_model(u32 model_index, const Segment& world_seg, u32 mask, TraceAccum& acc) const;
    template <bool IsRay>
    void trace_bvh(const RtModel& m, u32 model_index, const Segment& seg, u32 mask, TraceAccum& acc) const;
    u32 point_contents_model(const RtModel& m, Vec3 p, u32 mask) const;
    // Returns the OR of overlapping brush contents; stops at the first
    // overlap when stop_at_first.
    u32 box_contents_model(const RtModel& m, Vec3 center, Vec3 extents, u32 mask, bool stop_at_first) const;
    void finish_trace(const Segment& world_seg, const TraceAccum& acc, TraceResult* out) const;

    Array<Vec4> planes_;      // (normal.xyz, dist) per brush plane, contiguous per brush
    Array<u8> plane_flags_;   // gbsp::BrushSideFlags per plane
    Array<RtBrush> brushes_;  // reordered: contiguous per model, then per BVH leaf
    Array<RtNode> nodes_;
    Array<RtModel> models_;
    u64 change_serial_ = 0;
    CollisionStats stats_;
    bool built_ = false;
};

}  // namespace grim
