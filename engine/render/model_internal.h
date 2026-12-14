// Internal interface between model.cpp and shadow.cpp: the shadow casters of
// the frame being rendered (prepared once per frame by model.cpp).
#pragma once

#include <sokol_gfx.h>

#include "engine/core/math.h"
#include "engine/core/types.h"

namespace grim {
struct RenderFrame;
}

namespace grim::model_detail {

struct MeshRange {
    u32 first_index = 0;   // into the model's (rebased) index buffer
    u32 index_count = 0;
};

struct ShadowCaster {
    sg_buffer vertex_buffer{};
    sg_buffer index_buffer{};
    bool index32 = false;
    const MeshRange* meshes = nullptr;   // meshes of the selected LOD
    u32 mesh_count = 0;
    Vec4 world[3];                       // object -> world rows
    Vec4 pos_scale;
    Vec4 pos_offset;
    const Vec4* bones = nullptr;         // 144 rows (48 bones x 3)
    Vec3 origin;                         // instance origin (translation)
    f32 radius = 16.0f;                  // horizontal radius of the world bounds
    Vec3 light_dir;                      // light grid direction (toward the light)
    bool mirrored = false;
};

// Prepares the frame's instances if needed (culling, LOD, lighting) and
// returns the visible shadow casters (not props, not viewmodel, not
// MODEL_NO_SHADOW, alpha > 0). The array is valid until the frame ends.
u32 shadow_casters(const RenderFrame& frame, const ShadowCaster** out);

}  // namespace grim::model_detail
