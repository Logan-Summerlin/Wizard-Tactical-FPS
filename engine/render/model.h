// Model renderer (PROJECT_PLAN 6.6, 6.9): characters, minions, props and
// the first-person viewmodel.
//
//   ModelHandle h = model_get("characters/blockout");   // models/characters/blockout.gmdl
//   const Model* m = model_data(h);                      // skeleton + clips (engine/anim)
//   ... per frame:
//   Pose pose; sample_anim(*m, clip, t, true, pose);
//   Mat4 ms[kMaxBones]; compute_model_space(*m, pose, ms);
//   SkinMatrix skin[kMaxBones]; compute_skin_matrices(*m, ms, skin);
//   ModelInstance inst;
//   inst.model = h;
//   inst.transform = model_transform(origin, Angles(0, yaw, 0));
//   inst.skin = skin; inst.skin_count = m->bone_count();
//   inst.team_color = Vec4(0.6f, 0.08f, 0.1f, 1.0f);    // a team colour chosen by the game
//   inst.flags = MODEL_MIN_LIGHT;                         // a character: never darker than the floor
//   inst.rim_color = Vec3(1.0f, 0.22f, 0.24f);            // and an edge in this colour
//   render_add_model(inst);                              // copied; drawn this frame
//   ...
//   model_release(h);                                    // refcounted cache
//
// Cache: model_get loads models/<name>.gmdl through Model::load_file (VFS),
// uploads the quantised vertices (raw gmdl::Vertex, decoded in the vertex
// shader) and rebased 32-bit indices, loads each mesh's textures by
// material name ("models/blockout" -> textures/models/blockout plus the
// multipurpose map textures/models/blockout_mp when it exists) and frees the
// CPU copy of the geometry. Skeleton, clips, hit boxes and attachments stay
// in the Model (model_data) for the game. Missing or corrupt files log once
// and yield a placeholder (a small box) so a bad name never crashes.
//
// Stages (render.h): opaque models kRenderStageModels (400), instances
// flagged MODEL_PROP kRenderStageProps (300, instanced, light grid per
// instance), alpha-faded models (alpha < 1) kRenderStageTranslucent (700),
// planar shadows 450, MODEL_VIEWMODEL instances kRenderStageViewmodel (900)
// with render_viewmodel_projection(view, viewmodel_fov).
//
// Lighting: one light-grid sample per instance (BspMap::sample_light_grid at
// the light origin: MODEL_LIGHT_ORIGIN's `light_origin`, else the centre of
// the world bounds; the viewmodel uses the eye), wrapped Lambert with wrap
// factor 0.5 (model.glsl), plus the N strongest dynamic lights of the frame
// (lights.h) by attenuation at the instance's world bounds (N =
// render_scene_model_dlights(): 2/4/6/8 by preset). Per-vertex on
// Classic/Low, per-pixel on Medium/High; High adds a specular highlight
// masked by the multipurpose R channel (no environment cubemap in v1).
//
// Readability (characters): MODEL_MIN_LIGHT keeps the light of an instance at
// or above r_character_light_floor, and a non-zero `rim_color` adds a fresnel
// edge of that colour (strength r_character_rim, exponent
// r_character_rim_exponent). The game decides which instances get them.
//
// LOD (model_select_lod): the model's thresholds (.gqc screen heights) times
// r_model_lod_scale pick a LOD, then r_model_lod_bias steps coarser (the Low
// preset: 1, so LOD 0 and its outline shell are never drawn there).
//
// Main-thread only. render_add_model must be called between
// render_begin_frame and render_end_frame.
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

// Loads (or returns the cached) model; increments its reference count.
// `name` may be "characters/blockout", "models/characters/blockout",
// "models/props/barrel.gltf" (prop_static keys) or with ".gmdl"; all map to
// models/<name>.gmdl. Main thread, load time (allocates, uploads).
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
    // Skinned models: bone_count() matrices from compute_skin_matrices (the
    // renderer copies them into the frame). nullptr = bind pose. Ignored for
    // rigid models.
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

// Queues one instance for this frame. Returns false for an invalid handle,
// non-finite transforms or a full frame (kMaxModelInstancesPerFrame,
// kMaxSkinnedInstancesPerFrame).
bool render_add_model(const ModelInstance& instance);

// ---------------------------------------------------------------------------
// Pure helpers (shared with the tests)
// ---------------------------------------------------------------------------

// Fraction of the viewport height covered by bounds of height `height`
// whose centre is `distance` units from the eye.
f32 model_screen_fraction(f32 height, f32 distance, f32 tan_half_fovy);
// LOD for a screen fraction: Model::select_lod(fraction * 2^-bias /
// threshold_scale) + steps, clamped to the model's LODs. A positive bias, a
// threshold_scale above 1 (r_model_lod_scale: every threshold multiplied) or
// positive steps (r_model_lod_bias) select coarser LODs sooner.
u32 model_select_lod(const Model& model, f32 screen_fraction, f32 bias, f32 threshold_scale = 1.0f, i32 steps = 0);

// Rim light exponent at `distance` units from the eye: `exponent` up to 400
// units, then exponent * 400 / distance, never under 1 (or under `exponent`
// when that is smaller): a far character's edge stays a few pixels wide.
f32 model_rim_exponent(f32 exponent, f32 distance);

// Picks up to `max_lights` dynamic lights for an instance with world bounds
// `bounds`: lights flagged kDLightNoModels are skipped; for the viewmodel
// only lights flagged kDLightViewmodel or whose radius reaches `eye` count.
// Strength = dlight_attenuation at the point of the bounds closest to the
// light, times the colour's luminance; the strongest win (ties: lower
// index). Writes indices into `out` sorted by decreasing strength and
// returns how many.
// `reaches` (optional): whether nothing solid lies between a light at `from`
// and the point `to`. With it a light counts only when it reaches the point
// of the bounds closest to it or their centre (the viewmodel: the eye), so a
// light behind a wall does not light the model. A light that does not reach
// its own position (inside something solid) is not tested.
u32 model_pick_dlights(const DynamicLight* lights, u32 count, const Bounds& bounds, u32 max_lights, bool viewmodel,
                       Vec3 eye, u32* out, bool (*reaches)(Vec3 from, Vec3 to) = nullptr);

// First-person helper: maps a world-space point of the viewmodel (e.g. the
// staff tip attachment, placed with the viewmodel's transform at the eye) to
// the world-space point that the MAIN view projects to the same pixel at the
// same view depth. The viewmodel is drawn with its own FOV
// (render_viewmodel_projection), so tracers, beams and projectiles that must
// leave the staff tip on screen start at this point.
struct RenderView;
Vec3 model_viewmodel_to_world(const RenderView& view, Vec3 viewmodel_point, f32 viewmodel_fov_x_deg);

// CPU reference of the vertex shader's skinning (model.glsl): dequantised
// position blended over the vertex's two bone matrices with weights/255.
// `skin` holds model.bone_count() matrices (nullptr = identity).
Vec3 model_skin_vertex(const Model& model, const gmdl::Vertex& v, const SkinMatrix* skin);

}  // namespace grim
