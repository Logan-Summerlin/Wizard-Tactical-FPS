// Model renderer: characters, minions, props and the first-person viewmodel.
#pragma once

#include <string_view>

#include "engine/anim/anim.h"
#include "engine/anim/model.h"
#include "engine/core/math.h"
#include "engine/core/types.h"
#include "engine/render/lights.h"

namespace grim {

struct ModelHandle {
    u32 index = 0;
    u32 generation = 0;  // 0 = invalid
    constexpr bool valid() const { return generation != 0; }
    constexpr explicit operator bool() const { return generation != 0; }
    constexpr bool operator==(const ModelHandle&) const = default;
};

inline constexpr u32 kMaxModelCacheEntries = 256;
inline constexpr u32 kMaxModelInstancesPerFrame = 1024;
inline constexpr u32 kMaxSkinnedInstancesPerFrame = 256;

// Loads (or returns the cached) model; increments its reference count. Main thread, load time (allocates, uploads).
ModelHandle model_get(std::string_view name);
// Decrements the reference count; the model and its GPU data are destroyed
// at zero (not while a frame that references it is being built).
void model_release(ModelHandle handle);
// The loaded engine/anim Model (skeleton, clips, hit boxes, attachments,
// bounds; geometry released after upload), or nullptr.
const Model* model_data(ModelHandle handle);
const char* model_name(ModelHandle handle);
// True when the file was missing or corrupt and the placeholder is used.
bool model_is_placeholder(ModelHandle handle);

enum ModelFlags : u32 {
    MODEL_NONE = 0,
    MODEL_VIEWMODEL = 1u << 0,  // first-person: kRenderStageViewmodel, viewmodel projection, eye lighting
    MODEL_NO_SHADOW = 1u << 1,
    MODEL_NO_DLIGHTS = 1u << 2,
    MODEL_FULLBRIGHT = 1u << 3,    // ignore all lighting (light = 1)
    MODEL_DEPTH_HACK = 1u << 4,    // depth compressed into the nearest range (never hidden by walls)
    MODEL_PROP = 1u << 5,          // static prop: kRenderStageProps, instanced, never shadowed
    MODEL_MIRROR = 1u << 6,        // mirror the model's left/right axis (+Y), winding fixed
                                   // (cl_righthand 0 / left-handed viewmodels)
    MODEL_LIGHT_ORIGIN = 1u << 7,  // sample the light grid at `light_origin`
    MODEL_NO_CULL = 1u << 8,       // skip frustum culling
    MODEL_MIN_LIGHT = 1u << 9,     // light never under r_character_light_floor (characters, minions)
};

struct ModelInstance {
    ModelHandle model;
    Mat4 transform = Mat4::identity();  // object -> world (see model_transform)
    // Skinned models: bone_count() matrices from compute_skin_matrices (the renderer copies them into the frame).
    // nullptr = bind pose. Ignored for rigid models.
    const SkinMatrix* skin = nullptr;
    u32 skin_count = 0;
    Vec4 team_color = Vec4(0.0f, 0.0f, 0.0f, 0.0f);  // rgb team colour; a = 1 applies it (B mask)
    Vec3 rim_color;                                  // fresnel edge colour (x r_character_rim); 0 = none
    Vec3 light_origin;                               // with MODEL_LIGHT_ORIGIN
    f32 alpha = 1.0f;                                // < 1: drawn translucent (fades, corpses)
    u32 flags = MODEL_NONE;
    f32 lod_bias = 0.0f;  // exponent: the screen fraction is scaled by 2^-lod_bias (positive = coarser sooner)
    i32 force_lod = -1;   // >= 0 forces a LOD (clamped)
};

// translation(origin) * rotation(angles: Quake pitch/yaw/roll, engine axes) * scale.
Mat4 model_transform(Vec3 origin, const Angles& angles, f32 scale = 1.0f);

// Queues one instance for this frame. Returns false for an invalid handle, non-finite transforms or a full frame
// (kMaxModelInstancesPerFrame, kMaxSkinnedInstancesPerFrame).
bool render_add_model(const ModelInstance& instance);

// ---- Pure helpers (shared with the tests) ----

// Fraction of the viewport height covered by bounds of height `height`
// whose centre is `distance` units from the eye.
f32 model_screen_fraction(f32 height, f32 distance, f32 tan_half_fovy);
// LOD for a screen fraction: Model::select_lod(fraction * 2^-bias / threshold_scale) + steps, clamped to the model's
// LODs.
u32 model_select_lod(const Model& model, f32 screen_fraction, f32 bias, f32 threshold_scale = 1.0f, i32 steps = 0);

// Rim light exponent at `distance` units from the eye: `exponent` up to 400 units, then exponent * 400 / distance,
// never under 1 (or under `exponent` when that is smaller): a far character's edge stays a few pixels wide.
f32 model_rim_exponent(f32 exponent, f32 distance);

// Picks up to `max_lights` dynamic lights for an instance with world bounds `bounds`: lights flagged kDLightNoModels
// are skipped; for the viewmodel only lights flagged kDLightViewmodel or whose radius reaches `eye` count.
u32 model_pick_dlights(const DynamicLight* lights, u32 count, const Bounds& bounds, u32 max_lights, bool viewmodel,
                       Vec3 eye, u32* out, bool (*reaches)(Vec3 from, Vec3 to) = nullptr);

// First-person helper: maps a world-space point of the viewmodel (e.g. the staff tip attachment, placed with the
// viewmodel's transform at the eye) to the world-space point that the MAIN view projects to the same pixel at the same
// view depth.
struct RenderView;
Vec3 model_viewmodel_to_world(const RenderView& view, Vec3 viewmodel_point, f32 viewmodel_fov_x_deg);

// CPU reference of the vertex shader's skinning (model.glsl): dequantised position blended over the vertex's two bone
// matrices with weights/255. `skin` holds model.bone_count() matrices (nullptr = identity).
Vec3 model_skin_vertex(const Model& model, const gmdl::Vertex& v, const SkinMatrix* skin);

}  // namespace grim
