// Materials of the loaded world (PROJECT_PLAN 6.5): every .gbsp material is
// resolved once at world_load() through content/defs/materials.gdf and the
// name rules (engine/render/material_defs.h), and its textures are loaded
// through the texture cache (texture_load tries .gtex, then .png/.tga, then
// the render core's placeholder checker).
//
//   * albedo: textures/<file> ('*' dropped from liquid file names, '{' kept)
//   * animated '+0'..'+9' sequences: every existing frame +0<name>..+9<name>
//     is loaded; material_albedo(i, t) cycles them at 10 frames per second,
//     starting at the material's own frame (Quake rule)
//   * scrolling UVs: material_uv_offset(i, t) = fract(scroll * t)
//   * detail textures (Medium preset and up): loaded as linear data,
//     sampled as .r * 2 (mid-grey 128 is neutral)
//   * surface types: interned names (surfaces.gdf order first, then any new
//     name a material uses), queried per material index by other modules
//     (footsteps, impacts, decals, penetration).
//
// Main thread. Load-time functions allocate; the per-frame queries do not.
#pragma once

#include <string_view>

#include "engine/core/math.h"
#include "engine/core/result.h"
#include "engine/core/types.h"
#include "engine/render/material_defs.h"
#include "engine/render/texture.h"

namespace grim {

class BspMap;

inline constexpr u32 kMaxMaterialFrames = 10;
inline constexpr u32 kMaxSurfaceTypes = 64;
inline constexpr u32 kSurfaceInvalid = 0xFFFFFFFFu;

struct WorldMaterial {
    MaterialResolved desc;
    TextureHandle frames[kMaxMaterialFrames];  // [0] = the albedo (always valid after load, maybe the placeholder)
    u32 frame_count = 0;                       // >= 1 when loaded
    u32 frame_base = 0;                        // index of the material's own frame in `frames`
    TextureHandle detail;                      // invalid = no detail texture
    u32 surface = 0;                           // surface type id
    bool albedo_missing = false;               // the placeholder is shown
};

// Parses defs/materials.gdf (and defs/surfaces.gdf for the surface table)
// through the VFS, resolves every material of `map` and loads the textures.
// Missing definition files are not an error (name rules apply).
Status materials_load(const BspMap& map);
// Releases the textures of the current world.
void materials_unload();

u32 material_count();
// nullptr for an index out of range.
const WorldMaterial* material_get(u32 index);
// Final gbsp::MaterialFlags of a material (0 out of range).
u32 material_flags(u32 index);
// Albedo for the current time (animated sequences advance at 10 fps).
TextureHandle material_albedo(u32 index, f64 time);
// Texture UV offset of a scrolling material (zero otherwise).
Vec2 material_uv_offset(u32 index, f64 time);

// Surface type of a material (kSurfaceInvalid out of range).
u32 material_surface(u32 index);
std::string_view material_surface_name(u32 surface);
// Id of a surface name, kSurfaceInvalid when unknown.
u32 material_surface_find(std::string_view name);
u32 material_surface_count();

// The library parsed by the last materials_load (for tools and tests).
const MaterialLibrary& material_library();

}  // namespace grim
