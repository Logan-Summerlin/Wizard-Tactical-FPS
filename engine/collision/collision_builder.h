// CollisionBuilder: builds collision data programmatically, exactly in the .gbsp layout (planes, brushes, brush sides
// with flagged axial bevels, models), for unit tests and the built-in pmove golden-test worlds.
#pragma once

#include <vector>

#include "engine/collision/collision.h"
#include "engine/core/math.h"
#include "engine/core/types.h"
#include "engine/formats/gbsp.h"

namespace grim {

// Horizontal direction in which a ramp/wedge/staircase rises.
enum class RampDir : u8 { PosX, NegX, PosY, NegY };

class CollisionBuilder {
public:
    CollisionBuilder();
    void clear();

    // Each add_* returns the brush index within the current model, or -1 if
    // the shape is invalid (empty, inverted, non-finite, unbounded).

    // Axis-aligned box.
    i32 add_box(Vec3 mins, Vec3 maxs, u32 contents = gbsp::kContentsSolid);
    // Wedge over the footprint [min_corner.xy, min_corner.xy + footprint] with its bottom at min_corner.z; the sloped
    // top is `low_height` above the bottom at the low edge and `high_height` at the high edge (in the `rise`
    // direction).
    i32 add_wedge(Vec3 min_corner, Vec2 footprint, RampDir rise, f32 low_height, f32 high_height,
                  u32 contents = gbsp::kContentsSolid);
    // Wedge whose top makes `angle_deg` (0 < angle < 90) with the horizontal;
    // `base_height` is the thickness at the low edge.
    i32 add_ramp(Vec3 min_corner, Vec2 footprint, RampDir rise, f32 angle_deg, f32 base_height = 0.0f,
                 u32 contents = gbsp::kContentsSolid);
    // `step_count` solid steps rising in `rise`: step i is a box from min_corner.z up to (i + 1) * step_rise,
    // `step_run` deep, `width` wide. Returns the first step's index (the others follow consecutively, lowest first).
    i32 add_stairs(Vec3 min_corner, RampDir rise, u32 step_count, f32 step_run, f32 step_rise, f32 width,
                   u32 contents = gbsp::kContentsSolid);
    // Box rotated by `yaw_deg` about the vertical axis through `center`
    // (diagonal walls, pillars).
    i32 add_yawed_box(Vec3 center, Vec3 half_extents, f32 yaw_deg, u32 contents = gbsp::kContentsSolid);
    // Arbitrary convex brush: intersection of the back half-spaces of `planes` (normals need not be unit length).
    // Bounds come from the plane intersections.
    i32 add_convex(Span<const Plane> planes, u32 contents = gbsp::kContentsSolid);

    // Brush models. begin_model returns the new model's index (>= 1);
    // `rotation_origin` becomes gbsp::Model::origin. Models do not nest.
    u32 begin_model(Vec3 rotation_origin = Vec3());
    u32 end_model();
    bool in_model() const { return current_model_ != 0; }

    u32 model_count() const { return static_cast<u32>(models_.size()); }
    u32 brush_count() const;
    // Index in the emitted Brushes array of brush `local` of `model`.
    u32 global_brush_index(u32 model, u32 local) const;

    // Emits the gbsp arrays (planes deduplicated) and returns a view of
    // them, valid until the builder is modified or destroyed.
    const CollisionData& data();
    const std::vector<gbsp::Plane>& planes() {
        data();
        return planes_;
    }
    const std::vector<gbsp::Brush>& brushes() {
        data();
        return brushes_;
    }
    const std::vector<gbsp::BrushSide>& sides() {
        data();
        return sides_;
    }
    const std::vector<gbsp::Model>& models() {
        data();
        return models_out_;
    }

private:
    struct PendingPlane {
        Vec3 normal;
        f32 dist;
        u32 flags;
    };
    struct PendingBrush {
        std::vector<PendingPlane> planes;
        u32 contents = 0;
        Vec3 mins;
        Vec3 maxs;
    };
    struct PendingModel {
        Vec3 origin;
        std::vector<PendingBrush> brushes;
    };

    i32 add_brush(const PendingPlane* planes, u32 count, u32 contents);

    std::vector<PendingModel> models_;
    u32 current_model_ = 0;
    bool dirty_ = true;
    std::vector<gbsp::Plane> planes_;
    std::vector<gbsp::Brush> brushes_;
    std::vector<gbsp::BrushSide> sides_;
    std::vector<gbsp::Model> models_out_;
    CollisionData view_;
};

}  // namespace grim
