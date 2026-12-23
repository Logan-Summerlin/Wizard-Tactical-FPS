// Graphics presets (PROJECT_PLAN 6.10): `r_preset classic|low|medium|high`
// (or `auto`, which currently selects medium) sets the table's cvars when it
// changes; individual cvars may be changed afterwards (they are archived on
// their own, r_preset itself is not, so a restart keeps the individual
// values and default.cfg's `r_preset auto` does not clobber them).
//
//   cvar               classic    low        medium     high
//   r_texture_filter   nearest    bilinear   trilinear  trilinear
//   r_anisotropy       1          1          1          16
//   r_lightmap_filter  0          1          1          1
//   r_detail           0          0          1          1
//   r_dlights_max      2          4          6          8
//   r_msaa             0          0          2          4      (restart)
//
// Rows for cvars that later modules own are applied only when such a cvar
// is registered (cvar_find), so the table is the single source of the
// preset values:
//   r_max_texture_size 128 / 256 / 512 / 0 (full)
//   r_sky_size         256 / 256 / 0 / 0 (sky faces halved at load to fit)
//   r_model_lod_bias   1 / 1 / 0 / 0     (Classic and Low never draw LOD 0)
//   r_model_lighting   0 / 0 / 1 / 2     (per-vertex, per-pixel, + specular)
//   r_env_reflections  0 / 0 / 1 / 1
//   r_normal_maps      0 / 0 / 0 / 1
//   r_shadows          0 / 0 / 1 / 1     (blob / planar)
//   r_particle_density 0.5 / 0.5 / 1 / 1
//   r_soft_particles   0 / 0 / 1 / 1
//   r_glow             0 / 0 / 0 / 1
//   r_palette_mode     1 / 0 / 0 / 0
#pragma once

#include <string_view>

#include "engine/core/cvar.h"
#include "engine/core/types.h"

namespace grim {

enum class GraphicsPreset : u8 { Classic = 0, Low, Medium, High, Count };

extern Cvar r_preset;       // classic | low | medium | high | auto (not archived)
extern Cvar r_detail;       // 0/1 detail textures (Medium and up), ARCHIVE
extern Cvar r_dlights_max;  // 0..8 dynamic lights per surface batch, ARCHIVE

// Makes sure the preset cvars and their change hook are linked in (the
// world renderer calls it from world_init()).
void presets_init();

// Parses a preset name ("classic", "low", "medium", "high", "auto" or
// 0..3); false for anything else.
bool preset_from_name(std::string_view name, GraphicsPreset* out);
const char* preset_name(GraphicsPreset preset);
// Applies a preset's table now (what changing r_preset does).
void preset_apply(GraphicsPreset preset);
// The preset whose table the registered cvars match now (a settings menu
// shows it; r_preset itself is not archived); false when they match none
// (individual values were changed).
bool preset_matching(GraphicsPreset* out);

}  // namespace grim
