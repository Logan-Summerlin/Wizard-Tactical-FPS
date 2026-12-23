// Materials of the loaded world: every .gbsp material is resolved once at world_load() through
// content/defs/materials.gdf and the name rules (engine/render/material_defs.h), and its textures are loaded through
// the texture cache (texture_load tries .gtex, then .png/.tga, then the render core's placeholder checker).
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

// Parses defs/materials.gdf (and defs/surfaces.gdf for the surface table) through the VFS, resolves every material of
// `map` and loads the textures. Missing definition files are not an error (name rules apply).
Status materials_load(const BspMap& map);
// Releases the textures of the current world.
void materials_unload();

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

}  // namespace grim
