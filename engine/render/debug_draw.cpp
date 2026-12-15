// World-space debug lines (see debug_draw.h).
#include "engine/render/debug_draw.h"

#include <cmath>
#include <cstddef>
#include <cstring>

#include "engine/core/log.h"
#include "engine/render/buffer.h"
#include "engine/render/render.h"
#include "engine/render/render_internal.h"
#include "engine/render/view.h"
#include "engine/render/shaders_gen/debug.glsl.h"

namespace grim {
namespace {

struct DebugVertex {
    f32 x, y, z;
    u8 r, g, b, a;
};
static_assert(sizeof(DebugVertex) == 16, "DebugVertex layout");

struct DebugState {
    bool initialized = false;
    sg_shader shader{};
    sg_pipeline pipelines[2] = {};   // [0] depth-tested, [1] no depth
    StreamBuffer streams[2];
    u32 lines[2] = {};
    u64 frame[2] = {~0ull, ~0ull};   // render frame the line counts belong to
    u32 last_total = 0;
    RenderStageId stage = 0;
};

DebugState& dd() {
    static DebugState s;
    return s;
}

void stage_debug3d(const RenderFrame& frame, void* user) {
    GRIM_UNUSED(user);
    DebugState& s = dd();
    u32 total = 0;
    for (int m = 0; m < 2; ++m) {
        if (s.frame[m] != frame.index) s.lines[m] = 0;  // stale count from a frame without this stage
        total += s.lines[m];
    }
    s.last_total = total;
    if (!frame.view || total == 0) return;
    const RenderView& view = *frame.view;
    debug_vs_params_t vs{};
    std::memcpy(vs.view_proj, view.view_proj.m, sizeof(vs.view_proj));
    debug_fs_params_t fs{};
    fs.params[0] = render_inv_gamma();
    if (view.pixels.width > 0 && view.pixels.height > 0) {
        sg_apply_viewport(view.pixels.x, view.pixels.y, view.pixels.width, view.pixels.height, true);
        sg_apply_scissor_rect(view.pixels.x, view.pixels.y, view.pixels.width, view.pixels.height, true);
    }
    for (int m = 0; m < 2; ++m) {
        if (s.lines[m] == 0) continue;
        const sg_buffer vb = s.streams[m].flush();
        if (vb.id == SG_INVALID_ID) continue;
        sg_apply_pipeline(s.pipelines[m]);
        sg_bindings bind{};
        bind.vertex_buffers[0] = vb;
        sg_apply_bindings(&bind);
        sg_apply_uniforms(UB_debug_vs_params, sg_range{&vs, sizeof(vs)});
        sg_apply_uniforms(UB_debug_fs_params, sg_range{&fs, sizeof(fs)});
        sg_draw(0, static_cast<int>(s.lines[m] * 2), 1);
    }
}

}  // namespace

namespace render_detail {

bool debug_draw_init() {
    DebugState& s = dd();
    if (s.initialized) return true;
    s.shader = sg_make_shader(debug_shader_desc(sg_query_backend()));
    if (sg_query_shader_state(s.shader) != SG_RESOURCESTATE_VALID) {
        log_error("render: cannot create the debug line shader");
        return false;
    }
    for (int m = 0; m < 2; ++m) {
        sg_pipeline_desc d{};
        d.shader = s.shader;
        d.layout.attrs[ATTR_debug_position].format = SG_VERTEXFORMAT_FLOAT3;
        d.layout.attrs[ATTR_debug_position].offset = offsetof(DebugVertex, x);
        d.layout.attrs[ATTR_debug_color0].format = SG_VERTEXFORMAT_UBYTE4N;
        d.layout.attrs[ATTR_debug_color0].offset = offsetof(DebugVertex, r);
        d.layout.buffers[0].stride = sizeof(DebugVertex);
        d.primitive_type = SG_PRIMITIVETYPE_LINES;
        d.depth.compare = m == 0 ? SG_COMPAREFUNC_LESS_EQUAL : SG_COMPAREFUNC_ALWAYS;
        d.depth.write_enabled = false;
        sg_blend_state& b = d.colors[0].blend;
        b.enabled = true;
        b.src_factor_rgb = SG_BLENDFACTOR_SRC_ALPHA;
        b.dst_factor_rgb = SG_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        b.src_factor_alpha = SG_BLENDFACTOR_ONE;
        b.dst_factor_alpha = SG_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        d.label = m == 0 ? "debug.lines" : "debug.lines_nodepth";
        s.pipelines[m] = sg_make_pipeline(&d);
        if (sg_query_pipeline_state(s.pipelines[m]) != SG_RESOURCESTATE_VALID) {
            log_error("render: cannot create the debug line pipeline");
            return false;
        }
        static const char* const kLabels[2] = {"debug.vb", "debug.vb_nodepth"};
        if (!s.streams[m].init(BufferKind::Vertex, kDebugDrawMaxLines * 2 * sizeof(DebugVertex), kLabels[m],
                               MemTag::RenderBuffers)) {
            return false;
        }
    }
    s.stage = render_register_stage("debug3d", kRenderStageDebug3D, stage_debug3d, nullptr);
    s.initialized = true;
    return true;
}

void debug_draw_shutdown() {
    DebugState& s = dd();
    if (s.stage) render_unregister_stage(s.stage);
    for (StreamBuffer& b : s.streams) b.shutdown();
    for (sg_pipeline& p : s.pipelines) {
        if (p.id != SG_INVALID_ID) sg_destroy_pipeline(p);
        p = sg_pipeline{};
    }
    if (s.shader.id != SG_INVALID_ID) sg_destroy_shader(s.shader);
    s.shader = sg_shader{};
    s.lines[0] = s.lines[1] = 0;
    s.frame[0] = s.frame[1] = ~0ull;
    s.last_total = 0;
    s.stage = 0;
    s.initialized = false;
}

}  // namespace render_detail

void debug_line(Vec3 a, Vec3 b, Rgba8 color, u32 flags) {
    DebugState& s = dd();
    if (!s.initialized) return;
    const int m = (flags & DEBUG_NO_DEPTH) ? 1 : 0;
    const u64 frame = render_frame_index();
    if (s.frame[m] != frame) {
        s.frame[m] = frame;
        s.lines[m] = 0;
    }
    const StreamAlloc alloc = s.streams[m].alloc(2 * sizeof(DebugVertex), 4);
    if (!alloc.ptr) return;
    DebugVertex* v = static_cast<DebugVertex*>(alloc.ptr);
    v[0] = DebugVertex{a.x, a.y, a.z, color.r, color.g, color.b, color.a};
    v[1] = DebugVertex{b.x, b.y, b.z, color.r, color.g, color.b, color.a};
    ++s.lines[m];
}

void debug_box(const Bounds& b, Rgba8 color, u32 flags) {
    const Vec3 c[8] = {
        Vec3(b.mins.x, b.mins.y, b.mins.z), Vec3(b.maxs.x, b.mins.y, b.mins.z), Vec3(b.maxs.x, b.maxs.y, b.mins.z),
        Vec3(b.mins.x, b.maxs.y, b.mins.z), Vec3(b.mins.x, b.mins.y, b.maxs.z), Vec3(b.maxs.x, b.mins.y, b.maxs.z),
        Vec3(b.maxs.x, b.maxs.y, b.maxs.z), Vec3(b.mins.x, b.maxs.y, b.maxs.z),
    };
    for (int i = 0; i < 4; ++i) {
        debug_line(c[i], c[(i + 1) % 4], color, flags);
        debug_line(c[4 + i], c[4 + (i + 1) % 4], color, flags);
        debug_line(c[i], c[4 + i], color, flags);
    }
}

void debug_cross(Vec3 p, f32 size, Rgba8 color, u32 flags) {
    debug_line(p - Vec3(size, 0, 0), p + Vec3(size, 0, 0), color, flags);
    debug_line(p - Vec3(0, size, 0), p + Vec3(0, size, 0), color, flags);
    debug_line(p - Vec3(0, 0, size), p + Vec3(0, 0, size), color, flags);
}

void debug_axes(Vec3 origin, f32 size, u32 flags) {
    debug_line(origin, origin + Vec3(size, 0, 0), rgba8(255, 60, 60), flags);
    debug_line(origin, origin + Vec3(0, size, 0), rgba8(60, 255, 60), flags);
    debug_line(origin, origin + Vec3(0, 0, size), rgba8(80, 120, 255), flags);
}

void debug_grid(Vec3 center, f32 half_extent, f32 step, Rgba8 color, u32 flags) {
    if (!(step > 0.0f) || !(half_extent > 0.0f)) return;
    const i32 n = static_cast<i32>(half_extent / step);
    if (n > 512) return;
    for (i32 i = -n; i <= n; ++i) {
        const f32 o = static_cast<f32>(i) * step;
        debug_line(center + Vec3(o, -half_extent, 0), center + Vec3(o, half_extent, 0), color, flags);
        debug_line(center + Vec3(-half_extent, o, 0), center + Vec3(half_extent, o, 0), color, flags);
    }
}

void debug_circle(Vec3 center, Vec3 axis, f32 radius, Rgba8 color, u32 segments, u32 flags) {
    if (segments < 3) segments = 3;
    if (segments > 256) segments = 256;
    const Vec3 n = normalize(axis);
    const Vec3 helper = std::fabs(n.z) < 0.9f ? Vec3(0, 0, 1) : Vec3(1, 0, 0);
    const Vec3 u = normalize(cross(n, helper));
    const Vec3 v = cross(n, u);
    Vec3 prev = center + u * radius;
    for (u32 i = 1; i <= segments; ++i) {
        const f32 a = static_cast<f32>(i) / static_cast<f32>(segments) * 2.0f * kPi;
        const Vec3 p = center + (u * std::cos(a) + v * std::sin(a)) * radius;
        debug_line(prev, p, color, flags);
        prev = p;
    }
}

u32 debug_draw_line_count() { return dd().last_total; }

}  // namespace grim
