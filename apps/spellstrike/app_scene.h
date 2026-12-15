// Bootstrap test scene: a grid of textures from the VFS (textures/*.gtex /
// *.png), status text (FPS, renderer, resolution, memory) and a Classic-HUD
// sample on the integer-scaled 640x480 canvas. It exercises the texture
// loader, the 2D batcher, both font paths and r_speeds until the game
// client's real renderer takes over.
#pragma once

#include "engine/core/types.h"
#include "engine/render/font.h"

namespace app {

using grim::f32;
using grim::f64;
using grim::i32;
using grim::u32;

struct SceneFonts {
    grim::FontHandle ui;        // ShareTechMono (or built-in fallback)
    f32 ui_scale = 1.0f;
    grim::FontHandle classic;   // PressStart2P 8 px pixel font (or built-in)
};

void scene_init(const SceneFonts& fonts, u32 max_textures);
void scene_shutdown();
// Records the scene's 2D for this frame (call between render_begin_frame and
// render_end_frame). `frame_ms` is the smoothed frame time.
void scene_draw(i32 width, i32 height, f64 time, f64 frame_ms);

}  // namespace app
