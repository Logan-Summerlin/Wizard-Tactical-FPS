// World-space debug lines, drawn with the frame's main view (render_set_view)
// in the kRenderStageDebug3D stage. For development visualisation only
// (collision hulls, hitboxes, traces, light radii, nav meshes): calls are
// cheap appends into a per-frame streaming buffer and are cleared every frame.
//
//   debug_line(a, b, rgba8(255, 0, 0));                  // depth-tested
//   debug_box(bounds, rgba8(0, 255, 0), DEBUG_NO_DEPTH); // always on top
//   debug_axes(origin, 32.0f);                           // X red, Y green, Z blue
//
// Record between render_begin_frame and the stage (or from a stage ordered
// before it). Nothing is drawn in a frame without a view.
#pragma once

#include "engine/core/math.h"
#include "engine/core/types.h"
#include "engine/render/draw2d.h"

namespace grim {

inline constexpr i32 kRenderStageDebug3D = 950;     // after the viewmodel, before screen effects
inline constexpr u32 kDebugDrawMaxLines = 16384;    // per depth mode per frame

enum DebugDrawFlags : u32 {
    DEBUG_NONE = 0,
    DEBUG_NO_DEPTH = 1u << 0,  // draw on top of everything (no depth test)
};

void debug_line(Vec3 a, Vec3 b, Rgba8 color, u32 flags = DEBUG_NONE);
void debug_box(const Bounds& bounds, Rgba8 color, u32 flags = DEBUG_NONE);
void debug_cross(Vec3 p, f32 size, Rgba8 color, u32 flags = DEBUG_NONE);
// Engine axes at `origin`: +X red (forward), +Y green (left), +Z blue (up).
void debug_axes(Vec3 origin, f32 size, u32 flags = DEBUG_NONE);
// Square grid in the XY plane at `center` (2 * half_extent wide, lines every `step`).
void debug_grid(Vec3 center, f32 half_extent, f32 step, Rgba8 color, u32 flags = DEBUG_NONE);
// Circle in the plane with normal `axis`.
void debug_circle(Vec3 center, Vec3 axis, f32 radius, Rgba8 color, u32 segments = 24, u32 flags = DEBUG_NONE);

// Lines recorded in the last completed frame (both modes).
u32 debug_draw_line_count();

namespace render_detail {
bool debug_draw_init();
void debug_draw_shutdown();
}  // namespace render_detail

}  // namespace grim
