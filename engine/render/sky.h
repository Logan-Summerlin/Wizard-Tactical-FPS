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
#pragma once

#include <sokol_gfx.h>

#include <string_view>

#include "engine/core/types.h"

namespace grim {

struct RenderView;

bool sky_init();      // shader + pipeline (after render_init)
void sky_shutdown();

// Loads the cube map at `path` ("textures/sky/sky_dusk"). Returns false (and
// logs) when it does not exist.
bool sky_load(std::string_view path);
void sky_unload();
bool sky_loaded();
// "textures/sky/<name>" of the loaded sky ("" when none).
std::string_view sky_name();
// GPU bytes of the loaded cube (all faces and mips; tracked as RenderTextures).
usize sky_gpu_bytes();

// Draws `index_count` indices starting at element `first_index` of the
// bound index buffer `ib` (+ byte offset) over the world vertex buffer.
void sky_draw(const RenderView& view, sg_buffer vb, sg_buffer ib, i32 ib_offset, u32 first_index, u32 index_count);
// r_skytest: draws the sky on a cube around the eye (every direction where
// nothing else was drawn), to check the face convention and the seams.
void sky_draw_test_box(const RenderView& view);

}  // namespace grim
