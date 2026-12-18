// World visibility and draw-list building (PROJECT_PLAN 6.3 step 1, 6.12).
// CPU only, no GPU state: engine/render/world.cpp feeds it the frame's camera
// and dynamic lights and draws the batches it produces; the unit tests
// (tests/client/render/world_vis_test.cpp) run it on synthetic maps.
//
// Per frame (WorldVis::update):
//   1. camera leaf -> cluster -> PVS row (BspMap::pvs_row). The leafs of the
//      visible clusters are listed once per cluster change (stamped with a
//      visframe counter, never cleared). Camera in solid / outside the world
//      (leaf 0, cluster -1) or `novis`: every leaf passes this step.
//   2. dynamic lights are assigned to the leafs their sphere touches
//      (BspMap::leafs_in_bounds), restricted to leafs whose cluster the
//      light's own cluster can see, so light does not leak into rooms behind
//      thick walls.
//   3. leafs are frustum-culled by their bounds; their faces are collected
//      once each (per-face frame stamp), world-model faces only (brush
//      entity faces never come from leafs), culled by plane side (faces are
//      CCW from the front; liquid faces without an opposite twin are drawn
//      from both sides) and by their bounds against the frustum.
//   4. opaque and alpha-tested faces are grouped by (material, lightmap
//      page) "slots" (sorted by kind, then material, then page) and their
//      u32 indices copied into the caller's index array: per used slot one
//      batch of the faces no dynamic light touches, then one batch per set
//      of lights for the faces lit this frame. Sky faces form one list,
//      liquid faces are sorted back to front.
//   5. a light touches a face when its sphere reaches the face's bounds from
//      the front and, with WorldVisInput::light_reaches, a line from the
//      light to the face is clear (six points of the part of the face
//      within the light's radius: the nearest, the centre and four
//      corners): light does not pass through a wall onto the floor behind
//      it. A lit batch draws with its faces' lights, at most
//      max_lights_per_batch: the strongest, strength = luminance(colour) x
//      the light's attenuation at the closest point of the face bounds.
//   6. brush entities (models >= 1): visible flag, frustum and PVS
//      (BspMap::bounds_visible_from) tests on their transformed bounds;
//      faces culled by plane side in model space; per model one batch per
//      slot run (faces are pre-sorted by slot at init); lights picked per
//      model by bounds.
//
// Index layout of one frame: [opaque batches][alpha-tested batches][sky]
// [liquids, back to front][brush entity batches]. update() never allocates
// and never writes more than `capacity` indices (max_indices() is enough for
// any frame: every drawable face at most once).
#pragma once

#include "engine/core/array.h"
#include "engine/core/math.h"
#include "engine/core/result.h"
#include "engine/core/types.h"
#include "engine/render/lights.h"

namespace grim {

class BspMap;

enum class WorldFaceKind : u8 { Skip = 0, Opaque, AlphaTest, Sky, Liquid };

inline constexpr u32 kWorldMaxLightsPerBatch = 8;
inline constexpr u32 kWorldNoSlot = 0xFFFFFFFFu;
// World faces the dynamic lights of one frame can light; faces past it draw unlit.
inline constexpr u32 kWorldMaxLitFaces = 4096;

struct WorldBatch {
    u32 slot = 0;
    u32 material = 0;
    i32 page = -1;        // lightmap page, -1 = none
    u32 first_index = 0;  // element offset into the frame's index array
    u32 index_count = 0;
    u32 face_count = 0;
    u32 light_mask = 0;  // selected lights: bit i = WorldVisInput::lights[i]
};

struct WorldModelDraw {
    u32 model = 0;
    u32 first_batch = 0;  // into model_batches()
    u32 batch_count = 0;
    u32 light_mask = 0;
};

struct WorldLiquidDraw {
    u32 face = 0;
    u32 model = 0;  // 0 = world
    u32 first_index = 0;
    u32 index_count = 0;
    f32 dist2 = 0.0f;  // squared eye distance of the face centre (sort key)
};

struct WorldVisInput {
    Vec3 eye;
    Frustum frustum;
    bool novis = false;  // r_novis: ignore the PVS
    bool lock = false;   // r_lockpvs: keep the previous visible face set
    const DynamicLight* lights = nullptr;
    u32 light_count = 0;           // at most kMaxDynamicLights are used
    u32 max_lights_per_batch = 4;  // r_dlights_max (clamped to kWorldMaxLightsPerBatch)
    // Whether nothing solid lies between a light at `from` and the point `to`. Null: no test
    // (a light reaches every face in its sphere). A light that does not reach its own
    // position (it is inside something solid) is not tested either.
    bool (*light_reaches)(Vec3 from, Vec3 to) = nullptr;
};

struct WorldVisStats {
    i32 camera_leaf = -1;
    i32 camera_cluster = -1;
    u32 camera_contents = 0;
    bool draw_all = false;    // PVS skipped (outside / solid / novis)
    u32 pvs_leafs = 0;        // leafs passing the PVS step
    u32 visible_leafs = 0;    // ... and the frustum
    u32 visible_faces = 0;    // world faces drawn (all kinds)
    u32 world_triangles = 0;  // triangles of world faces (all kinds)
    u32 opaque_batches = 0;
    u32 alpha_batches = 0;
    u32 sky_faces = 0;
    u32 liquid_faces = 0;
    u32 models_drawn = 0;
    u32 model_faces = 0;
    u32 model_triangles = 0;
    u32 model_batches = 0;
    u32 lights_world = 0;  // lights touching at least one visible face or model
    u32 lit_faces = 0;     // world faces drawn with a dynamic light
    u32 overflow = 0;      // faces dropped for lack of index space (should stay 0)
};

class WorldVis {
public:
    WorldVis() = default;
    ~WorldVis() { shutdown(); }
    WorldVis(const WorldVis&) = delete;
    WorldVis& operator=(const WorldVis&) = delete;

    // `material_flags` holds the final gbsp::MaterialFlags of every map
    // material (material_resolve): it decides each face's kind together
    // with the face flags. The map must outlive the WorldVis (or shutdown()).
    Status init(const BspMap& map, Span<const u32> material_flags, MemTag tag = MemTag::Map);
    void shutdown();
    bool initialized() const { return map_ != nullptr; }
    const BspMap* map() const { return map_; }

    // ---- brush entities ----------------------------------------------------
    // Translation relative to the compiled position and yaw (degrees, CCW
    // seen from above) about gbsp::Model::origin, like engine/collision.
    void set_model_transform(u32 model, Vec3 offset, f32 yaw_deg);
    void set_model_visible(u32 model, bool visible);
    // Model -> world matrix (identity for the world / unknown models).
    const Mat4& model_matrix(u32 model) const;
    // World-space bounds of the model at its current transform.
    Bounds model_world_bounds(u32 model) const;

    // ---- per frame ----------------------------------------------------------
    // Builds this frame's lists. Returns the number of indices written.
    u32 update(const WorldVisInput& in, u32* indices, u32 capacity);
    // Indices any frame can need (every drawable face once).
    u32 max_indices() const { return max_indices_; }

    Span<const WorldBatch> opaque_batches() const { return Span<const WorldBatch>(batches_.data(), opaque_count_); }
    Span<const WorldBatch> alpha_batches() const {
        return Span<const WorldBatch>(batches_.data() + opaque_count_, alpha_count_);
    }
    u32 sky_first_index() const { return sky_first_; }
    u32 sky_index_count() const { return sky_count_; }
    Span<const WorldLiquidDraw> liquids() const { return Span<const WorldLiquidDraw>(liquids_.data(), liquid_count_); }
    Span<const WorldModelDraw> models() const {
        return Span<const WorldModelDraw>(model_draws_.data(), model_draw_count_);
    }
    Span<const WorldBatch> model_batches() const {
        return Span<const WorldBatch>(model_batches_.data(), model_batch_count_);
    }
    // World faces drawn this frame (every kind), in collection order.
    Span<const u32> visible_faces() const { return Span<const u32>(visible_faces_.data(), visible_count_); }
    const WorldVisStats& stats() const { return stats_; }

    // ---- static data (tests, tools) -------------------------------------------
    WorldFaceKind face_kind(u32 face) const {
        return face < face_kind_.size() ? face_kind_[face] : WorldFaceKind::Skip;
    }
    u32 face_slot(u32 face) const { return face < face_slot_.size() ? face_slot_[face] : kWorldNoSlot; }
    u32 face_model(u32 face) const { return face < face_model_.size() ? face_model_[face] : 0u; }
    bool face_two_sided(u32 face) const { return face < two_sided_.size() && two_sided_[face] != 0; }
    u32 slot_count() const { return static_cast<u32>(slot_material_.size()); }
    u32 slot_material(u32 slot) const { return slot_material_[slot]; }
    i32 slot_page(u32 slot) const { return slot_page_[slot]; }
    WorldFaceKind slot_kind(u32 slot) const { return slot_kind_[slot]; }

private:
    // A world face drawn with dynamic lights this frame.
    struct LitFace {
        u64 key = 0;  // slot << 32 | lights: faces with the same key share a batch
        u32 face = 0;
        u32 offset = 0;  // where its indices go in the frame's index array
    };

    struct ModelState {
        Vec3 offset;
        f32 yaw = 0.0f;
        f32 cos_yaw = 1.0f;
        f32 sin_yaw = 0.0f;
        bool visible = true;
        Mat4 matrix;
    };

    // The steps of init(), in the order it runs them.
    Status classify_faces(const BspMap& map, Span<const u32> material_flags, MemTag tag, u32* liquid_faces);
    void mark_two_sided_liquids(const BspMap& map);
    void build_slots(const BspMap& map, MemTag tag);
    void alloc_frame_arrays(const BspMap& map, MemTag tag, u32 liquid_total);
    void build_model_faces(const BspMap& map, MemTag tag);

    // The steps of update() (the numbers in the comment at the top of this file).
    bool locate_camera(const WorldVisInput& in, i32* camera_cluster);
    void collect_pvs_leafs(i32 cluster, bool draw_all);
    void assign_lights(const WorldVisInput& in);
    void collect_faces(const WorldVisInput& in);
    void restamp_locked_faces();
    void count_visible_faces(const WorldVisInput& in);
    void test_face_lights(u32 face, u32 candidates, const WorldVisInput& in);
    u32 pick_lights(u32 mask, const f32* strength, u32 max_lights) const;
    void add_batch(u32 slot, u32 first_index, u32 index_count, u32 face_count, u32 light_mask);
    u32 add_lit_batch(const WorldVisInput& in, u32 first, u32 capacity, u32* cursor);
    void collect_models(const WorldVisInput& in, bool draw_all, i32 camera_cluster);
    u32 build_batches(const WorldVisInput& in, u32 capacity);
    void emit_batch_faces(u32* indices, u32 batch_end);
    void emit_sky(u32* indices, u32 capacity, u32* cursor);
    void emit_liquids(u32* indices, u32 capacity, u32* cursor);
    void emit_model_batches(u32* indices, u32 capacity, u32* cursor);
    u32 emit_face(u32 face, u32* indices, u32 capacity, u32* cursor);

    const BspMap* map_ = nullptr;
    u32 max_indices_ = 0;
    u32 frame_ = 0;

    // Per face (static).
    Array<WorldFaceKind> face_kind_;
    Array<u32> face_slot_;
    Array<u32> face_model_;
    Array<u8> two_sided_;
    // Per face (per frame).
    Array<u32> face_stamp_;
    Array<u32> face_candidates_;  // lights whose leafs reached the face
    Array<u32> face_lights_;      // lights touching the face

    // Slots (static).
    Array<u32> slot_material_;
    Array<i32> slot_page_;
    Array<WorldFaceKind> slot_kind_;
    // Slots (per frame).
    Array<u32> slot_stamp_;
    Array<u32> slot_indices_;
    Array<u32> slot_faces_;
    Array<u32> slot_cursor_;
    Array<u32> slot_light_mask_;
    Array<f32> slot_light_strength_;  // slot * kMaxDynamicLights + light
    Array<u32> touched_slots_;
    u32 touched_count_ = 0;

    // Leafs.
    Array<u32> pvs_leafs_;
    u32 pvs_leaf_count_ = 0;
    i32 pvs_cluster_ = -2;
    bool pvs_all_ = false;
    bool pvs_valid_ = false;
    Array<u32> leaf_light_stamp_;
    Array<u32> leaf_light_mask_;
    bool lock_valid_ = false;  // a visible set exists for r_lockpvs

    // Output.
    Array<u32> visible_faces_;
    u32 visible_count_ = 0;
    Array<WorldBatch> batches_;
    Array<LitFace> lit_faces_;  // per frame: the faces dynamic lights touch, sorted by key for the batches
    u32 lit_count_ = 0;
    u32 opaque_count_ = 0;
    u32 alpha_count_ = 0;
    u32 sky_first_ = 0;
    u32 sky_count_ = 0;
    Array<WorldLiquidDraw> liquids_;
    u32 liquid_count_ = 0;

    // Brush entities.
    Array<ModelState> model_state_;
    Array<u32> model_faces_;  // faces of models >= 1, sorted by (kind, slot) per model
    Array<u32> model_first_;  // per model: first entry in model_faces_
    Array<u32> model_count_;
    Array<WorldModelDraw> model_draws_;
    u32 model_draw_count_ = 0;
    Array<WorldBatch> model_batches_;
    u32 model_batch_count_ = 0;
    Array<u32> model_visible_faces_;  // per frame: front faces of drawn models (in model order)
    u32 model_visible_count_ = 0;

    u32 frame_lights_ = 0;       // lights considered this frame (bits)
    u32 sight_lights_ = 0;       // ... of them, those whose line to a face is tested
    u32 frame_used_lights_ = 0;  // lights touching something drawn this frame
    WorldVisStats stats_;
};

}  // namespace grim
