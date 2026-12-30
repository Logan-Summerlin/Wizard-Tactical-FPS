// Blob and planar shadows (see shadow.h).
#include "engine/render/shadow.h"

#include <cmath>
#include <cstddef>
#include <cstring>

#include "engine/core/array.h"
#include "engine/core/log.h"
#include "engine/formats/gmdl.h"
#include "engine/render/model_internal.h"
#include "engine/render/render.h"
#include "engine/render/scene.h"
#include "engine/render/scene_internal.h"
#include "engine/render/sprite_batch.h"
#include "engine/render/texture.h"
#include "engine/render/view.h"
#include "shaders/shadow.glsl.h"

namespace grim {
namespace {

constexpr f32 kPlanarLift = 0.6f;  // units above the ground plane
constexpr f32 kBlobScale = 1.15f;  // blob radius relative to the horizontal bounds radius

struct Blob {
    Vec3 center;
    Vec3 normal;
    f32 radius;
    f32 alpha;
};

struct ShadowState {
    bool initialized = false;
    sg_shader shader{};
    sg_pipeline pipeline{};
    TextureHandle blob_texture;
    Blob blobs[kMaxShadowsPerFrame];
    u32 blob_count = 0;
    u64 blob_frame = ~0ull;
    RenderStageId stage = 0;
};

ShadowState& shs() {
    static ShadowState s;
    return s;
}

struct Ground {
    Vec3 point;
    Vec3 normal;
    f32 height;
};

// Ground under `origin` (straight down), or false when nothing within range.
bool find_ground(Vec3 origin, Ground* out) {
    if (!render_scene_collision()) {
        out->point = origin;
        out->normal = Vec3(0.0f, 0.0f, 1.0f);
        out->height = 0.0f;
        return true;
    }
    const Vec3 start = origin + Vec3(0.0f, 0.0f, 4.0f);
    const SceneTrace tr = render_scene_trace(start, origin - Vec3(0.0f, 0.0f, kShadowMaxHeight));
    if (!tr.hit || tr.fraction <= 0.0f) return false;
    out->point = tr.end_pos;
    out->normal = normalize_or(tr.normal, Vec3(0.0f, 0.0f, 1.0f));
    out->height = origin.z - tr.end_pos.z;
    if (out->height < 0.0f) out->height = 0.0f;
    return out->normal.z > 0.3f;  // no shadows on walls or ceilings
}

// How far a planar shadow may lie along `dir` on the ground at `g`, at most `wanted`: up to the first wall, and only
// over floor. Flattened onto an endless plane it would come out on the other side of the wall its owner hides behind.
f32 shadow_reach(const Ground& g, Vec3 dir, f32 wanted) {
    constexpr f32 kOverFloor = 8.0f;    // the trace passes over kerbs
    constexpr f32 kFloorBelow = 24.0f;  // and follows gentle slopes
    constexpr u32 kFloorChecks = 4;
    const Vec3 start = g.point + g.normal * kOverFloor;
    const SceneTrace wall = render_scene_trace(start, start + dir * wanted);
    const f32 reach = wall.hit ? length(wall.end_pos - start) : wanted;
    for (u32 i = 1; i <= kFloorChecks; ++i) {
        const f32 at = reach * static_cast<f32>(i) / static_cast<f32>(kFloorChecks) - 1.0f;
        const Vec3 over = start + dir * max(at, 0.0f);
        if (!render_scene_trace(over, over - g.normal * kFloorBelow).hit) {
            return reach * static_cast<f32>(i - 1) / static_cast<f32>(kFloorChecks);
        }
    }
    return reach;
}

// Where the light of a planar shadow comes from, raised so that the shadow stays where shadow_reach allows it.
Vec3 planar_light(const model_detail::ShadowCaster& c, const Ground& g) {
    const Vec3 l = shadow_planar_direction(c.light_dir, g.normal);
    const f32 up = dot(l, g.normal);
    const Vec3 along = l - g.normal * up;
    const f32 slant = length(along);
    if (slant < 1e-3f || !render_scene_collision()) return l;
    const f32 height = g.height + c.height;
    return shadow_shorten(l, g.normal, height, shadow_reach(g, along * (-1.0f / slant), height * slant / up));
}

void stage_shadows(const RenderFrame& frame, void* user) {
    GRIM_UNUSED(user);
    ShadowState& s = shs();
    s.blob_count = 0;
    s.blob_frame = frame.index;
    if (!frame.view || !r_drawmodels.b()) return;
    const ShadowMode mode = render_scene_shadow_mode();
    if (mode == ShadowMode::Off) return;
    const model_detail::ShadowCaster* casters = nullptr;
    const u32 n = model_detail::shadow_casters(frame, &casters);
    if (n == 0) return;
    const RenderView& view = *frame.view;
    SceneStats& st = scene_detail::stats();
    bool applied = false;
    for (u32 i = 0; i < n; ++i) {
        const model_detail::ShadowCaster& c = casters[i];
        Ground g;
        if (!find_ground(c.origin, &g)) continue;
        const f32 alpha = shadow_blob_alpha(g.height);
        if (!(alpha > 0.0f)) continue;
        if (mode == ShadowMode::Blob) {
            if (s.blob_count < kMaxShadowsPerFrame) {
                s.blobs[s.blob_count++] = Blob{g.point, g.normal, c.radius * kBlobScale, alpha};
                ++st.shadows;
            }
            continue;
        }
        // Planar: flatten the model onto the ground plane.
        if (!applied) {
            if (view.pixels.width > 0 && view.pixels.height > 0) {
                sg_apply_viewport(view.pixels.x, view.pixels.y, view.pixels.width, view.pixels.height, true);
                sg_apply_scissor_rect(view.pixels.x, view.pixels.y, view.pixels.width, view.pixels.height, true);
            }
            sg_apply_pipeline(s.pipeline);
            applied = true;
        }
        shadow_vs_params_t vs{};
        std::memcpy(vs.view_proj, view.view_proj.m, sizeof(vs.view_proj));
        std::memcpy(vs.world, c.world, sizeof(vs.world));
        std::memcpy(vs.pos_scale, &c.pos_scale, sizeof(vs.pos_scale));
        std::memcpy(vs.pos_offset, &c.pos_offset, sizeof(vs.pos_offset));
        vs.plane[0] = g.normal.x;
        vs.plane[1] = g.normal.y;
        vs.plane[2] = g.normal.z;
        vs.plane[3] = dot(g.normal, g.point);
        const Vec3 l = planar_light(c, g);
        vs.light_dir[0] = l.x;
        vs.light_dir[1] = l.y;
        vs.light_dir[2] = l.z;
        vs.light_dir[3] = kPlanarLift;
        sg_apply_uniforms(UB_shadow_vs_params, sg_range{&vs, sizeof(vs)});
        sg_apply_uniforms(UB_shadow_vs_bones, sg_range{c.bones, sizeof(shadow_vs_bones_t)});
        shadow_fs_params_t fs{};
        fs.color[3] = alpha;
        sg_apply_uniforms(UB_shadow_fs_params, sg_range{&fs, sizeof(fs)});
        sg_bindings b{};
        b.vertex_buffers[0] = c.vertex_buffer;
        b.index_buffer = c.index_buffer;
        sg_apply_bindings(&b);
        for (u32 m = 0; m < c.mesh_count; ++m) {
            if (c.meshes[m].index_count == 0) continue;
            render_draw(static_cast<i32>(c.meshes[m].first_index), static_cast<i32>(c.meshes[m].index_count));
        }
        ++st.shadows;
    }
}

bool make_blob_texture() {
    constexpr i32 kSize = 64;
    u8 pixels[kSize * kSize * 4];
    for (i32 y = 0; y < kSize; ++y) {
        for (i32 x = 0; x < kSize; ++x) {
            const f32 dx = (static_cast<f32>(x) + 0.5f) / (kSize * 0.5f) - 1.0f;
            const f32 dy = (static_cast<f32>(y) + 0.5f) / (kSize * 0.5f) - 1.0f;
            const f32 r = std::sqrt(dx * dx + dy * dy);
            // Soft disc: full inside 35% of the radius, smooth fall-off to the edge.
            f32 t = saturate((1.0f - r) / 0.65f);
            t = t * t * (3.0f - 2.0f * t);
            u8* p = pixels + (y * kSize + x) * 4;
            p[0] = p[1] = p[2] = 0;
            p[3] = static_cast<u8>(t * 255.0f + 0.5f);
        }
    }
    TextureCreateDesc d;
    d.name = "fx/blob_shadow";
    d.width = kSize;
    d.height = kSize;
    d.format = TexturePixelFormat::RGBA8;
    d.data = pixels;
    d.data_size = sizeof(pixels);
    d.generate_mips = true;
    d.srgb_mips = false;
    d.tag = MemTag::Effects;
    shs().blob_texture = texture_create(d);
    return shs().blob_texture.valid();
}

}  // namespace

f32 shadow_blob_alpha(f32 height) {
    if (!(height >= 0.0f)) height = 0.0f;
    if (height >= kShadowMaxHeight) return 0.0f;
    return kShadowAlpha * (1.0f - height / kShadowMaxHeight);
}

Vec3 shadow_planar_direction(Vec3 light_dir, Vec3 n) {
    n = normalize_or(n, Vec3(0.0f, 0.0f, 1.0f));
    Vec3 l = normalize_or(light_dir, n);
    const f32 d = dot(l, n);
    if (d >= 0.5f) return l;
    Vec3 t = l - n * d;
    if (length_sq(t) < 1e-8f) return n;
    t = normalize(t);
    return normalize(t * 0.8660254f + n * 0.5f);
}

Vec3 shadow_shorten(Vec3 l, Vec3 n, f32 height, f32 reach) {
    const f32 up = dot(l, n);
    const Vec3 along = l - n * up;
    const f32 slant = length(along);
    if (slant < 1e-6f || height * slant <= reach * up) return l;
    return normalize(n * height + along * (max(reach, 0.0f) / slant));
}

namespace fx_batch {

void build_blob_shadows(const Camera& cam) {
    ShadowState& s = shs();
    if (s.blob_frame != cam.frame || s.blob_count == 0) return;
    const TextureHandle tex = s.blob_texture;
    for (u32 i = 0; i < s.blob_count; ++i) {
        const Blob& b = s.blobs[i];
        Vertex* v = add_quad(Layer::Ground, Blend::Alpha, tex, 0.0f);
        if (!v) return;
        const Vec3 ref = std::fabs(b.normal.z) < 0.9f ? Vec3(0.0f, 0.0f, 1.0f) : Vec3(1.0f, 0.0f, 0.0f);
        const Vec3 r = normalize(cross(ref, b.normal)) * b.radius;
        const Vec3 u = cross(b.normal, normalize(r)) * b.radius;
        const Vec3 c = b.center + b.normal * 0.5f;
        const Vec4 col(1.0f, 1.0f, 1.0f, b.alpha / kShadowAlpha * 0.85f);
        set_vertex(v[0], c - r + u, 0.0f, 0.0f, col);
        set_vertex(v[1], c + r + u, 1.0f, 0.0f, col);
        set_vertex(v[2], c + r - u, 1.0f, 1.0f, col);
        set_vertex(v[3], c - r - u, 0.0f, 1.0f, col);
    }
}

}  // namespace fx_batch

namespace scene_detail {

bool shadows_init() {
    ShadowState& s = shs();
    if (s.initialized) return true;
    if (!make_blob_texture()) return false;
    s.shader = sg_make_shader(shadow_shader_desc(sg_query_backend()));
    if (sg_query_shader_state(s.shader) != SG_RESOURCESTATE_VALID) {
        log_error("shadows: cannot create the planar shadow shader");
        return false;
    }
    sg_pipeline_desc d{};
    d.shader = s.shader;
    d.layout.buffers[0].stride = sizeof(gmdl::Vertex);
    d.layout.attrs[ATTR_shadow_position].format = SG_VERTEXFORMAT_USHORT4N;
    d.layout.attrs[ATTR_shadow_position].offset = offsetof(gmdl::Vertex, pos);
    d.layout.attrs[ATTR_shadow_skin].format = SG_VERTEXFORMAT_UBYTE4N;
    d.layout.attrs[ATTR_shadow_skin].offset = offsetof(gmdl::Vertex, bones);
    d.index_type = SG_INDEXTYPE_UINT16;
    d.primitive_type = SG_PRIMITIVETYPE_TRIANGLES;
    d.cull_mode = SG_CULLMODE_NONE;
    d.depth.pixel_format = render_depth_format();
    d.depth.compare = SG_COMPAREFUNC_LESS_EQUAL;
    d.depth.write_enabled = false;
    d.depth.bias = -1.0f;
    d.depth.bias_slope_scale = -1.0f;
    d.stencil.enabled = true;
    d.stencil.read_mask = 0xFF;
    d.stencil.write_mask = 0xFF;
    d.stencil.ref = 0;
    sg_stencil_face_state f{};
    f.compare = SG_COMPAREFUNC_EQUAL;
    f.fail_op = SG_STENCILOP_KEEP;
    f.depth_fail_op = SG_STENCILOP_KEEP;
    f.pass_op = SG_STENCILOP_INCR_CLAMP;
    d.stencil.front = f;
    d.stencil.back = f;
    sg_blend_state& b = d.colors[0].blend;
    b.enabled = true;
    b.src_factor_rgb = SG_BLENDFACTOR_ONE;
    b.dst_factor_rgb = SG_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    b.src_factor_alpha = SG_BLENDFACTOR_ZERO;
    b.dst_factor_alpha = SG_BLENDFACTOR_ONE;
    d.label = "shadow.planar";
    s.pipeline = sg_make_pipeline(&d);
    if (sg_query_pipeline_state(s.pipeline) != SG_RESOURCESTATE_VALID) {
        log_error("shadows: cannot create the planar shadow pipeline");
        return false;
    }
    s.stage = render_register_stage("shadows", kRenderStageModels + 50, stage_shadows, nullptr);
    s.initialized = true;
    return true;
}

void shadows_shutdown() {
    ShadowState& s = shs();
    if (s.stage) render_unregister_stage(s.stage);
    s.stage = 0;
    if (s.pipeline.id != SG_INVALID_ID) sg_destroy_pipeline(s.pipeline);
    if (s.shader.id != SG_INVALID_ID) sg_destroy_shader(s.shader);
    s.pipeline = sg_pipeline{};
    s.shader = sg_shader{};
    if (s.blob_texture.valid()) texture_release(s.blob_texture);
    s.blob_texture = TextureHandle{};
    s.blob_count = 0;
    s.initialized = false;
}

}  // namespace scene_detail

}  // namespace grim
