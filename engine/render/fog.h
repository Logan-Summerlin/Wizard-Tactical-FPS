// World fog (PROJECT_PLAN 6.8): read from the map's entities at load and
// evaluated per pixel in shaders/world.glsl and shaders/liquid.glsl.
//
//   * linear distance fog: worldspawn keys fog_color ("r g b", 0..255, or
//     0..1 when every component is <= 1), fog_start, fog_end; the same keys
//     on info_map_params (the FGD's map parameters entity) are used when
//     worldspawn has none. fog = clamp((dist - start) / (end - start), 0, 1).
//   * env_fog_plane (point entity): a horizontal fog slab whose top is the
//     entity's origin z and whose thickness is fog_height (default 48);
//     fog_density per unit (default 0.01), fog_color, radius (0 = the whole
//     map, else a disc around the entity with a 10% soft edge). Analytic:
//     opacity = 1 - exp(-density * length of the view ray inside the slab).
//   * env_fog_volume (brush entity "*N"): exponential fog inside the
//     model's bounding box: opacity = min(fog_max, 1 - exp(-fog_density *
//     length of the view ray inside the box)), fog_color.
// At most kMaxFogPlanes planes and kMaxFogVolumes volumes are used (the
// first ones in entity order). Not done yet: per-area fog switching and
// convex (non-box) fog volumes; the sky is never fogged.
#pragma once

#include <string_view>

#include "engine/core/fixed_array.h"
#include "engine/core/math.h"
#include "engine/core/types.h"

namespace grim {

class BspMap;
class EntityList;

inline constexpr u32 kMaxFogPlanes = 4;
inline constexpr u32 kMaxFogVolumes = 4;

struct FogPlane {
    Vec2 center;
    f32 top = 0.0f;
    f32 bottom = 0.0f;
    f32 density = 0.01f;
    f32 radius = 0.0f;       // 0 = whole map
    f32 max_opacity = 1.0f;
    Vec3 color = Vec3(90.0f / 255.0f, 95.0f / 255.0f, 110.0f / 255.0f);
};

struct FogVolume {
    Bounds bounds;
    f32 density = 0.002f;
    f32 max_opacity = 0.85f;
    Vec3 color = Vec3(64.0f / 255.0f, 64.0f / 255.0f, 80.0f / 255.0f);
    u32 model = 0;
};

struct WorldFog {
    bool linear = false;
    Vec3 color;
    f32 start = 0.0f;
    f32 end = 0.0f;
    f32 max_opacity = 1.0f;
    FixedArray<FogPlane, kMaxFogPlanes> planes;
    FixedArray<FogVolume, kMaxFogVolumes> volumes;
};

// Fills `out` from the entities (and the map's model bounds for volumes;
// `map` may be null, then volumes are skipped).
void fog_parse(const EntityList& entities, const BspMap* map, WorldFog* out);

// Parses a colour value: "r g b" in 0..255 (or 0..1 when all <= 1).
bool fog_parse_color(std::string_view text, Vec3* out);

// The fog part shared by world_fs_frame and liquid_fs_params (std140, from
// `eye` to `fog_vol_c`); fog_pack fills it for one frame.
struct FogShaderBlock {
    f32 eye[4];
    f32 fog_color[4];
    f32 fog_range[4];
    f32 fog_plane[kMaxFogPlanes][4];
    f32 fog_plane_p[kMaxFogPlanes][4];
    f32 fog_plane_c[kMaxFogPlanes][4];
    f32 fog_vol_min[kMaxFogVolumes][4];
    f32 fog_vol_max[kMaxFogVolumes][4];
    f32 fog_vol_c[kMaxFogVolumes][4];
};
static_assert(sizeof(FogShaderBlock) == 27 * 16, "FogShaderBlock layout");

// `enabled` false turns every fog off (r_fog 0).
void fog_pack(const WorldFog& fog, Vec3 eye, bool enabled, FogShaderBlock* out);

}  // namespace grim
