// Camera views (see view.h).
#include "engine/render/view.h"

#include <cmath>

namespace grim {

f32 render_fov_x(f32 fov_desired_deg, f32 aspect) {
    if (!(fov_desired_deg >= 1.0f)) fov_desired_deg = 1.0f;  // also catches NaN
    if (fov_desired_deg > 179.0f) fov_desired_deg = 179.0f;
    if (!(aspect > 0.0f)) aspect = 4.0f / 3.0f;
    const f32 fov_x = hor_plus_fov(fov_desired_deg * kDegToRad, aspect) * kRadToDeg;
    return fov_x > kRenderMaxFovX ? kRenderMaxFovX : fov_x;
}

f32 render_fov_y_from_x(f32 fov_x_deg, f32 aspect) {
    if (!(aspect > 0.0f)) aspect = 1.0f;
    const f32 half_x = fov_x_deg * 0.5f * kDegToRad;
    return 2.0f * std::atan(std::tan(half_x) / aspect) * kRadToDeg;
}

void render_view_compute(RenderView* view, i32 drawable_width, i32 drawable_height, bool depth_zero_to_one) {
    if (!view) return;
    RenderViewport vp = view->viewport;
    if (vp.width <= 0 || vp.height <= 0) {
        vp.x = 0;
        vp.y = 0;
        vp.width = drawable_width;
        vp.height = drawable_height;
    }
    if (vp.width < 0) vp.width = 0;
    if (vp.height < 0) vp.height = 0;
    view->pixels = vp;
    view->aspect = (vp.width > 0 && vp.height > 0) ? static_cast<f32>(vp.width) / static_cast<f32>(vp.height) : 1.0f;
    view->depth_zero_to_one = depth_zero_to_one;

    f32 fov_x = view->fov_x_deg;
    if (!(fov_x >= 1.0f)) fov_x = 1.0f;
    if (fov_x > 179.0f) fov_x = 179.0f;
    f32 znear = view->znear > 0.01f ? view->znear : 0.01f;
    f32 zfar = view->zfar > znear * 2.0f ? view->zfar : znear * 2.0f;
    view->fov_y_deg = render_fov_y_from_x(fov_x, view->aspect);

    angle_vectors(view->angles, &view->forward, &view->right, &view->up);
    view->view = view_matrix(view->origin, view->angles);
    view->proj = perspective_hfov(fov_x * kDegToRad, view->aspect, znear, zfar, depth_zero_to_one);
    view->view_proj = view->proj * view->view;
    view->frustum = Frustum::from_matrix(view->view_proj, depth_zero_to_one);
}

Mat4 render_compress_depth(const Mat4& proj, f32 fraction, bool depth_zero_to_one) {
    // z_ndc' = a * z_ndc + b, done in clip space as z' = a * z + b * w (row 2
    // of the matrix becomes a * row2 + b * row3), so x, y and w are untouched.
    // D3D11: [0,1] -> [0, f]:          a = f, b = 0
    // GL:    [-1,1] -> [-1, -1 + 2f]:  a = f, b = f - 1
    const f32 a = fraction;
    const f32 b = depth_zero_to_one ? 0.0f : fraction - 1.0f;
    Mat4 r = proj;
    for (int c = 0; c < 4; ++c) {
        r.m[c * 4 + 2] = a * proj.m[c * 4 + 2] + b * proj.m[c * 4 + 3];
    }
    return r;
}

Mat4 render_viewmodel_projection(const RenderView& view, f32 viewmodel_fov_x_deg) {
    f32 fov_x = viewmodel_fov_x_deg;
    if (!(fov_x >= 1.0f)) fov_x = 1.0f;
    if (fov_x > 179.0f) fov_x = 179.0f;
    // A small near plane: the weapon sits a few inches in front of the eye.
    const f32 znear = 1.0f;
    const f32 zfar = 512.0f;
    const Mat4 proj = perspective_hfov(fov_x * kDegToRad, view.aspect, znear, zfar, view.depth_zero_to_one);
    return render_compress_depth(proj, kViewmodelDepthFraction, view.depth_zero_to_one);
}

bool render_project_point(const RenderView& view, Vec3 point, Vec2* out_pixels) {
    const Vec4 clip = view.view_proj * Vec4(point, 1.0f);
    if (clip.w <= 1e-6f) return false;
    const f32 inv_w = 1.0f / clip.w;
    const f32 nx = clip.x * inv_w;
    const f32 ny = clip.y * inv_w;
    if (out_pixels) {
        out_pixels->x = static_cast<f32>(view.pixels.x) + (nx * 0.5f + 0.5f) * static_cast<f32>(view.pixels.width);
        out_pixels->y = static_cast<f32>(view.pixels.y) + (0.5f - ny * 0.5f) * static_cast<f32>(view.pixels.height);
    }
    return true;
}

}  // namespace grim
