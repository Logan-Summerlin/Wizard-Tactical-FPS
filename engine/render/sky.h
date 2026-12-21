// Sky (PROJECT_PLAN 6.8): the BSP's sky faces drawn with a cube map looked
// up by view direction (shaders/sky.glsl), at the far plane, in the Sky stage
// after the opaque world, so they only fill pixels nothing else covered.
//
// Cube map name: worldspawn (or info_map_params) "skyname" -> textures/sky/
// <name>; else the sky material's `skybox` statement (materials.gdf); else
// textures/sky/<sky material name>. sky_load() takes a 6-face .gtex from
// texc if present, else <name>_ft/_bk/_lf/_rt/_up/_dn.png (or .tga), and
// builds its own cube image in the README's GL / D3D11 face layout (see
// sky_math.h and sky.cpp) with a full mip chain and seamless filtering.
// Without a cube map the sky faces are not drawn (the clear colour shows).
//
// r_sky_size (presets: 256 on Classic and Low, 0 = full on Medium and High)
// caps the face size: a bigger sky is halved at load (box filter in linear
// light) until it fits, so a 512x512 sky costs 1.6 MB of GPU memory instead
// of 8.4 MB on the low presets. It applies at the next sky_load (map load).
#pragma once

#include <sokol_gfx.h>

#include <string_view>

#include "engine/core/array.h"
#include "engine/core/cvar.h"
#include "engine/core/types.h"

namespace grim {

struct RenderView;

extern Cvar r_sky_size;  // 0 = full size, else the largest face size (ARCHIVE)

bool sky_init();  // shader + pipeline (after render_init)
void sky_shutdown();

// Loads the cube map at `path` ("textures/sky/sky_dusk"). Returns false (and
// logs) when it does not exist.
bool sky_load(std::string_view path);
void sky_unload();
bool sky_loaded();
// Face size of the loaded cube (after r_sky_size), 0 when none.
i32 sky_face_size();
// "textures/sky/<name>" of the loaded sky ("" when none).
std::string_view sky_name();

// Draws `index_count` indices starting at element `first_index` of the
// bound index buffer `ib` (+ byte offset) over the world vertex buffer.
void sky_draw(const RenderView& view, sg_buffer vb, sg_buffer ib, i32 ib_offset, u32 first_index, u32 index_count);
// Pure helpers (tested without a window):
// The face size a `size` sky is loaded at under r_sky_size `max_size`
// (<= 0: no limit): halved until it is no larger, never below 1.
i32 sky_face_size_for(i32 size, i32 max_size);
// Halves a square RGBA8 face (sRGB colour, averaged in linear light, see
// mip_downsample) until it is `target` texels wide; target must be size / 2^k.
bool sky_downscale_face(const u8* rgba, i32 size, i32 target, Array<u8>* out);

// r_skytest: draws the sky on a cube around the eye (every direction where
// nothing else was drawn), to check the face convention and the seams.
void sky_draw_test_box(const RenderView& view);

}  // namespace grim
