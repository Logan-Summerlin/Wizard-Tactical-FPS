// Camera views: view/projection matrices, frustum, Hor+ field of view and the
// viewmodel projection (PROJECT_PLAN 6.3 pass 10, 6.9).
//
//   RenderView v;
//   v.origin = eye;  v.angles = view_angles;
//   v.fov_x_deg = render_fov_x(fov_desired.f(), aspect);   // Hor+, capped 110
//   render_view_compute(&v, render_width(), render_height(), render_depth_zero_to_one());
//   render_set_view(v);      // stages read frame.view->view_proj, ->frustum, ...
//
// Engine space is +X forward, +Y left, +Z up (architecture.md §5); the view
// matrix maps it to right-handed GL-style view space (camera looks down -Z),
// and the projection uses the backend's depth range (GL -1..1, D3D11 0..1).
// All functions here are pure (no GPU state), so they are unit-tested.
#pragma once

#include "engine/core/math.h"
#include "engine/core/types.h"

namespace grim {

inline constexpr f32 kRenderMaxFovX = 110.0f;          // Hor+ cap (PROJECT_PLAN 6.9)
inline constexpr f32 kViewmodelDepthFraction = 0.05f;  // viewmodel uses the nearest 5% of the depth range

// Pixel rectangle, origin top-left. A zero width/height means "whole drawable".
struct RenderViewport {
    i32 x = 0;
    i32 y = 0;
    i32 width = 0;
    i32 height = 0;
};

struct RenderView {
    // --- inputs -------------------------------------------------------------
    Vec3 origin;
    Angles angles;
    f32 fov_x_deg = 90.0f;     // horizontal FOV at this view's aspect (see render_fov_x)
    f32 znear = 4.0f;          // inches
    f32 zfar = 16384.0f;
    RenderViewport viewport;   // pixels; zero size = whole drawable

    // --- outputs of render_view_compute ---------------------------------------
    RenderViewport pixels;     // resolved viewport (never zero-sized unless the drawable is)
    f32 aspect = 1.0f;         // width / height of `pixels`
    f32 fov_y_deg = 0.0f;
    bool depth_zero_to_one = false;
    Vec3 forward, right, up;   // engine-space basis (angle_vectors)
    Mat4 view;                 // engine space -> view space
    Mat4 proj;                 // view space -> clip space
    Mat4 view_proj;            // proj * view
    Frustum frustum;           // world-space planes from view_proj
};

// Hor+ horizontal FOV in degrees for `aspect` from a FOV defined at 4:3
// (fov_desired semantics, Appendix A), clamped to [1, 179] on input and to
// kRenderMaxFovX on output: 90 at 4:3 -> 90, at 16:9 -> ~106.26, at 21:9 -> 110.
f32 render_fov_x(f32 fov_desired_deg, f32 aspect);

// Vertical FOV (degrees) for a horizontal FOV at `aspect`.
f32 render_fov_y_from_x(f32 fov_x_deg, f32 aspect);

// Resolves the viewport against a drawable of width x height and fills the
// outputs (matrices, basis, frustum).
void render_view_compute(RenderView* view, i32 drawable_width, i32 drawable_height, bool depth_zero_to_one);

// Projection for the first-person viewmodel: its own horizontal FOV (the
// viewmodel_fov cvar, not Hor+-scaled beyond the view's aspect) and a depth
// range compressed into the nearest kViewmodelDepthFraction of the buffer,
// so the weapon is drawn in front of all world geometry and never clips into
// walls. Use with `view.view` (same camera) as proj * view.
Mat4 render_viewmodel_projection(const RenderView& view, f32 viewmodel_fov_x_deg);

// Compresses the depth output of a projection into [0, fraction] of the
// backend depth range (D3D11 0..fraction, GL -1..-1+2*fraction) without
// changing x, y or w. Exposed for 3D-sky style depth tricks and tests.
Mat4 render_compress_depth(const Mat4& proj, f32 fraction, bool depth_zero_to_one);

// Engine-space point -> pixel coordinates (top-left origin) of the view's
// viewport. Returns false when the point is behind the camera.
bool render_project_point(const RenderView& view, Vec3 point, Vec2* out_pixels);

}  // namespace grim
