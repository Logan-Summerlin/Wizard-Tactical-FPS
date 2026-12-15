// 2D batcher (see draw2d.h).
#include "engine/render/draw2d.h"

#include <cmath>
#include <cstddef>
#include <cstring>

#include "engine/core/fixed_array.h"
#include "engine/core/log.h"
#include "engine/render/buffer.h"
#include "engine/render/render.h"
#include "engine/render/render_internal.h"
#include "engine/render/shaders_gen/ui.glsl.h"

namespace grim {
namespace {

constexpr u32 kMaxFlushes = 4;
constexpr u32 kMaxScissors = 256;

struct Draw2DVertex {
    f32 x, y;
    f32 u, v;
    u8 r, g, b, a;
    u8 mode, pad0, pad1, pad2;
};
static_assert(sizeof(Draw2DVertex) == 24, "Draw2DVertex layout");

// Per-vertex texture interpretation (see shaders/ui.glsl).
enum : u8 { kModeRgba = 0, kModeAlpha = 1, kModeSolid = 2 };

struct ScissorRect {
    i32 x, y, w, h;  // pixels; w < 0 = no scissor
};

struct Batch {
    sg_view view;
    SamplerKind sampler;
    Blend2D blend;
    u16 scissor;
    u32 first_quad;
    u32 quad_count;
};

struct Draw2DState {
    bool initialized = false;
    sg_shader shader{};
    sg_pipeline pipelines[3] = {};  // by Blend2D
    GpuBuffer indices;
    StreamBuffer streams[kMaxFlushes];
    u32 stream_index = 0;           // stream used by the current segment
    u32 quads = 0;                  // quads in the current segment
    FixedArray<Batch, kDraw2DMaxBatches> batches;
    FixedArray<ScissorRect, kMaxScissors> scissors;
    // state
    i32 width = 0;
    i32 height = 0;
    f32 scale_x = 1.0f, scale_y = 1.0f;
    f32 offset_x = 0.0f, offset_y = 0.0f;
    f32 canvas_w = 0.0f, canvas_h = 0.0f;
    Blend2D blend = Blend2D::Alpha;
    u16 scissor = 0;  // index into scissors (0 = none)
    Draw2DStats stats;
    Draw2DStats last_stats;
    bool warned_full = false;
};

Draw2DState& ds() {
    static Draw2DState s;
    return s;
}

// Starts a new batch when the state differs from the last one.
Batch* batch_for(sg_view view, SamplerKind sampler, bool solid) {
    Draw2DState& s = ds();
    if (!s.batches.empty()) {
        Batch& last = s.batches.back();
        if (last.blend == s.blend && last.scissor == s.scissor &&
            (solid || (last.view.id == view.id && last.sampler == sampler))) {
            return &last;
        }
    }
    Batch b{};
    b.view = view;
    b.sampler = sampler;
    b.blend = s.blend;
    b.scissor = s.scissor;
    b.first_quad = s.quads;
    b.quad_count = 0;
    return s.batches.emplace_back(b);
}

// Reserves vertices for one quad in the current stream. nullptr when full.
Draw2DVertex* alloc_quad(sg_view view, SamplerKind sampler, bool solid) {
    Draw2DState& s = ds();
    if (!s.initialized) return nullptr;
    if (s.quads >= kDraw2DMaxQuads || s.batches.full()) {
        ++s.stats.dropped_quads;
        if (!s.warned_full) {
            s.warned_full = true;
            log_warn("render: 2D batch full (%u quads, %zu batches); flush more often", s.quads, s.batches.size());
        }
        return nullptr;
    }
    StreamBuffer& stream = s.streams[s.stream_index];
    if (!stream.initialized()) {
        // Extra streams are created on first use (only when someone flushes
        // 2D more than once per frame).
        static const char* const kLabels[kMaxFlushes] = {"draw2d.vb0", "draw2d.vb1", "draw2d.vb2", "draw2d.vb3"};
        if (!stream.init(BufferKind::Vertex, kDraw2DMaxQuads * 4 * sizeof(Draw2DVertex), kLabels[s.stream_index],
                         MemTag::UI)) {
            return nullptr;
        }
    }
    Batch* b = batch_for(view, sampler, solid);
    if (!b) return nullptr;
    const StreamAlloc a = stream.alloc(4 * sizeof(Draw2DVertex), 4);
    if (!a.ptr) return nullptr;
    // Quads are allocated contiguously from offset 0, so quad index = offset / 96.
    GRIM_ASSERT(a.offset == s.quads * 4 * sizeof(Draw2DVertex));
    ++b->quad_count;
    ++s.quads;
    ++s.stats.quads;
    return static_cast<Draw2DVertex*>(a.ptr);
}

// Single-channel textures (R8, BC4) hold coverage/intensity in .r: draw them
// as white * vertex colour with alpha = r, the same on the GPU-BC and
// CPU-decoded paths.
u8 mode_for(const TextureInfo* info) {
    if (info && (info->format == SG_PIXELFORMAT_R8 || info->format == SG_PIXELFORMAT_BC4_R)) return kModeAlpha;
    return kModeRgba;
}

inline void set_vertex(Draw2DVertex& v, f32 x, f32 y, f32 u, f32 t, Rgba8 c, u8 mode) {
    const Draw2DState& s = ds();
    v.x = x * s.scale_x + s.offset_x;
    v.y = y * s.scale_y + s.offset_y;
    v.u = u;
    v.v = t;
    v.r = c.r;
    v.g = c.g;
    v.b = c.b;
    v.a = c.a;
    v.mode = mode;
    v.pad0 = v.pad1 = v.pad2 = 0;
}

// Quad already in pixel space (text glyphs, snapped).
inline void set_vertex_pixels(Draw2DVertex& v, f32 px, f32 py, f32 u, f32 t, Rgba8 c, u8 mode) {
    v.x = px;
    v.y = py;
    v.u = u;
    v.v = t;
    v.r = c.r;
    v.g = c.g;
    v.b = c.b;
    v.a = c.a;
    v.mode = mode;
    v.pad0 = v.pad1 = v.pad2 = 0;
}

void solid_quad(f32 x, f32 y, f32 w, f32 h, Rgba8 top, Rgba8 bottom) {
    if (w <= 0.0f || h <= 0.0f) return;
    Draw2DVertex* v = alloc_quad(texture_view(texture_white()), SamplerKind::NearestClamp, true);
    if (!v) return;
    set_vertex(v[0], x, y, 0, 0, top, kModeSolid);
    set_vertex(v[1], x + w, y, 0, 0, top, kModeSolid);
    set_vertex(v[2], x + w, y + h, 0, 0, bottom, kModeSolid);
    set_vertex(v[3], x, y + h, 0, 0, bottom, kModeSolid);
}

bool make_pipelines() {
    Draw2DState& s = ds();
    s.shader = sg_make_shader(ui_shader_desc(sg_query_backend()));
    if (sg_query_shader_state(s.shader) != SG_RESOURCESTATE_VALID) {
        log_error("render: cannot create the UI shader");
        return false;
    }
    for (int i = 0; i < 3; ++i) {
        sg_pipeline_desc d{};
        d.shader = s.shader;
        d.layout.buffers[0].stride = sizeof(Draw2DVertex);
        d.layout.attrs[ATTR_ui_position].format = SG_VERTEXFORMAT_FLOAT2;
        d.layout.attrs[ATTR_ui_position].offset = offsetof(Draw2DVertex, x);
        d.layout.attrs[ATTR_ui_texcoord0].format = SG_VERTEXFORMAT_FLOAT2;
        d.layout.attrs[ATTR_ui_texcoord0].offset = offsetof(Draw2DVertex, u);
        d.layout.attrs[ATTR_ui_color0].format = SG_VERTEXFORMAT_UBYTE4N;
        d.layout.attrs[ATTR_ui_color0].offset = offsetof(Draw2DVertex, r);
        d.layout.attrs[ATTR_ui_params0].format = SG_VERTEXFORMAT_UBYTE4N;
        d.layout.attrs[ATTR_ui_params0].offset = offsetof(Draw2DVertex, mode);
        d.index_type = SG_INDEXTYPE_UINT16;
        d.primitive_type = SG_PRIMITIVETYPE_TRIANGLES;
        d.cull_mode = SG_CULLMODE_NONE;
        d.depth.compare = SG_COMPAREFUNC_ALWAYS;
        d.depth.write_enabled = false;
        sg_blend_state& b = d.colors[0].blend;
        switch (static_cast<Blend2D>(i)) {
            case Blend2D::Alpha:
                d.label = "draw2d.alpha";
                b.enabled = true;
                b.src_factor_rgb = SG_BLENDFACTOR_SRC_ALPHA;
                b.dst_factor_rgb = SG_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
                b.src_factor_alpha = SG_BLENDFACTOR_ONE;
                b.dst_factor_alpha = SG_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
                break;
            case Blend2D::Additive:
                d.label = "draw2d.additive";
                b.enabled = true;
                b.src_factor_rgb = SG_BLENDFACTOR_SRC_ALPHA;
                b.dst_factor_rgb = SG_BLENDFACTOR_ONE;
                b.src_factor_alpha = SG_BLENDFACTOR_ZERO;
                b.dst_factor_alpha = SG_BLENDFACTOR_ONE;
                break;
            case Blend2D::Opaque:
                d.label = "draw2d.opaque";
                b.enabled = false;
                break;
        }
        s.pipelines[i] = sg_make_pipeline(&d);
        if (sg_query_pipeline_state(s.pipelines[i]) != SG_RESOURCESTATE_VALID) {
            log_error("render: cannot create 2D pipeline %d", i);
            return false;
        }
    }
    return true;
}

}  // namespace

// ---------------------------------------------------------------------------
// Lifetime
// ---------------------------------------------------------------------------

namespace render_detail {

bool draw2d_init() {
    Draw2DState& s = ds();
    if (s.initialized) return true;
    if (!make_pipelines()) return false;
    // Static quad index buffer: 0 1 2, 0 2 3 for every quad.
    Array<u16> idx(MemTag::Temp);
    idx.resize(static_cast<usize>(kDraw2DMaxQuads) * 6);
    for (u32 q = 0; q < kDraw2DMaxQuads; ++q) {
        const u16 base = static_cast<u16>(q * 4);
        u16* p = idx.data() + q * 6;
        p[0] = base;
        p[1] = static_cast<u16>(base + 1);
        p[2] = static_cast<u16>(base + 2);
        p[3] = base;
        p[4] = static_cast<u16>(base + 2);
        p[5] = static_cast<u16>(base + 3);
    }
    s.indices = gpu_buffer_create(BufferKind::Index, idx.data(), idx.size_bytes(), "draw2d.ib", MemTag::UI);
    if (!s.indices.valid()) return false;
    if (!s.streams[0].init(BufferKind::Vertex, kDraw2DMaxQuads * 4 * sizeof(Draw2DVertex), "draw2d.vb0", MemTag::UI)) {
        return false;
    }
    s.scissors.clear();
    s.scissors.push_back(ScissorRect{0, 0, -1, -1});
    s.initialized = true;
    return true;
}

void draw2d_shutdown() {
    Draw2DState& s = ds();
    for (StreamBuffer& st : s.streams) st.shutdown();
    gpu_buffer_destroy(&s.indices);
    for (sg_pipeline& p : s.pipelines) {
        if (p.id != SG_INVALID_ID) sg_destroy_pipeline(p);
        p = sg_pipeline{};
    }
    if (s.shader.id != SG_INVALID_ID) sg_destroy_shader(s.shader);
    s.shader = sg_shader{};
    s.batches.clear();
    s.initialized = false;
}

void draw2d_begin_frame(i32 width, i32 height) {
    Draw2DState& s = ds();
    s.last_stats = s.stats;
    s.stats = Draw2DStats{};
    s.width = width;
    s.height = height;
    s.stream_index = 0;
    s.quads = 0;
    s.batches.clear();
    s.scissors.clear();
    s.scissors.push_back(ScissorRect{0, 0, -1, -1});
    s.scissor = 0;
    s.blend = Blend2D::Alpha;
    s.warned_full = false;
    draw2d_set_canvas_native();
}

}  // namespace render_detail

// ---------------------------------------------------------------------------
// State
// ---------------------------------------------------------------------------

Rgba8 rgba8f(f32 r, f32 g, f32 b, f32 a) {
    auto c = [](f32 v) -> u8 {
        if (!(v > 0.0f)) return 0;
        if (v >= 1.0f) return 255;
        return static_cast<u8>(v * 255.0f + 0.5f);
    };
    return Rgba8{c(r), c(g), c(b), c(a)};
}

void draw2d_set_canvas_native() {
    Draw2DState& s = ds();
    s.scale_x = s.scale_y = 1.0f;
    s.offset_x = s.offset_y = 0.0f;
    s.canvas_w = static_cast<f32>(s.width);
    s.canvas_h = static_cast<f32>(s.height);
}

void draw2d_set_canvas(i32 virtual_width, i32 virtual_height, Draw2DMode mode) {
    Draw2DState& s = ds();
    if (mode == Draw2DMode::Native || virtual_width <= 0 || virtual_height <= 0 || s.width <= 0 || s.height <= 0) {
        draw2d_set_canvas_native();
        return;
    }
    const f32 sw = static_cast<f32>(s.width);
    const f32 sh = static_cast<f32>(s.height);
    const f32 vw = static_cast<f32>(virtual_width);
    const f32 vh = static_cast<f32>(virtual_height);
    switch (mode) {
        case Draw2DMode::IntegerScaled:
        case Draw2DMode::IntegerCentered: {
            const i32 kx = s.width / virtual_width;
            const i32 ky = s.height / virtual_height;
            i32 k = kx < ky ? kx : ky;
            if (k < 1) k = 1;
            const f32 fk = static_cast<f32>(k);
            s.scale_x = s.scale_y = fk;
            if (mode == Draw2DMode::IntegerScaled) {
                s.offset_x = s.offset_y = 0.0f;
                s.canvas_w = sw / fk;
                s.canvas_h = sh / fk;
            } else {
                s.offset_x = std::floor((sw - vw * fk) * 0.5f);
                s.offset_y = std::floor((sh - vh * fk) * 0.5f);
                s.canvas_w = vw;
                s.canvas_h = vh;
            }
            break;
        }
        case Draw2DMode::Stretched:
            s.scale_x = sw / vw;
            s.scale_y = sh / vh;
            s.offset_x = s.offset_y = 0.0f;
            s.canvas_w = vw;
            s.canvas_h = vh;
            break;
        case Draw2DMode::Native:
            break;
    }
}

Vec2 draw2d_canvas_size() { return Vec2(ds().canvas_w, ds().canvas_h); }
f32 draw2d_canvas_scale() { return ds().scale_x; }

void draw2d_set_blend(Blend2D blend) { ds().blend = blend; }

void draw2d_set_scissor(f32 x, f32 y, f32 w, f32 h) {
    Draw2DState& s = ds();
    ScissorRect r;
    r.x = static_cast<i32>(std::floor(x * s.scale_x + s.offset_x));
    r.y = static_cast<i32>(std::floor(y * s.scale_y + s.offset_y));
    r.w = static_cast<i32>(std::ceil(w * s.scale_x));
    r.h = static_cast<i32>(std::ceil(h * s.scale_y));
    if (r.w < 0) r.w = 0;
    if (r.h < 0) r.h = 0;
    if (s.scissors.full()) return;  // keep the previous clip
    s.scissors.push_back(r);
    s.scissor = static_cast<u16>(s.scissors.size() - 1);
}

void draw2d_clear_scissor() { ds().scissor = 0; }

// ---------------------------------------------------------------------------
// Primitives
// ---------------------------------------------------------------------------

void draw2d_rect(f32 x, f32 y, f32 w, f32 h, Rgba8 color) { solid_quad(x, y, w, h, color, color); }

void draw2d_rect_gradient(f32 x, f32 y, f32 w, f32 h, Rgba8 top, Rgba8 bottom) { solid_quad(x, y, w, h, top, bottom); }

void draw2d_rect_outline(f32 x, f32 y, f32 w, f32 h, f32 t, Rgba8 color) {
    if (w <= 0.0f || h <= 0.0f || t <= 0.0f) return;
    if (t * 2.0f >= w || t * 2.0f >= h) {
        draw2d_rect(x, y, w, h, color);
        return;
    }
    draw2d_rect(x, y, w, t, color);
    draw2d_rect(x, y + h - t, w, t, color);
    draw2d_rect(x, y + t, t, h - 2.0f * t, color);
    draw2d_rect(x + w - t, y + t, t, h - 2.0f * t, color);
}

void draw2d_line(f32 x0, f32 y0, f32 x1, f32 y1, f32 thickness, Rgba8 color) {
    const f32 dx = x1 - x0;
    const f32 dy = y1 - y0;
    const f32 len = std::sqrt(dx * dx + dy * dy);
    if (len <= 1e-6f || thickness <= 0.0f) return;
    const f32 nx = -dy / len * thickness * 0.5f;
    const f32 ny = dx / len * thickness * 0.5f;
    Draw2DVertex* v = alloc_quad(texture_view(texture_white()), SamplerKind::NearestClamp, true);
    if (!v) return;
    set_vertex(v[0], x0 + nx, y0 + ny, 0, 0, color, kModeSolid);
    set_vertex(v[1], x1 + nx, y1 + ny, 0, 0, color, kModeSolid);
    set_vertex(v[2], x1 - nx, y1 - ny, 0, 0, color, kModeSolid);
    set_vertex(v[3], x0 - nx, y0 - ny, 0, 0, color, kModeSolid);
}

void draw2d_image(TextureHandle texture, f32 x, f32 y, f32 w, f32 h, Rgba8 color, f32 u0, f32 v0, f32 u1, f32 v1,
                  SamplerKind sampler) {
    if (w <= 0.0f || h <= 0.0f) return;
    const TextureInfo* info = texture_info(texture);
    if (info && info->face_count != 1) {
        // The UI shader samples 2D textures only; show the checker instead.
        texture = texture_placeholder();
        info = texture_info(texture);
    }
    const u8 mode = mode_for(info);
    Draw2DVertex* v = alloc_quad(texture_view(texture), sampler, false);
    if (!v) return;
    set_vertex(v[0], x, y, u0, v0, color, mode);
    set_vertex(v[1], x + w, y, u1, v0, color, mode);
    set_vertex(v[2], x + w, y + h, u1, v1, color, mode);
    set_vertex(v[3], x, y + h, u0, v1, color, mode);
}

void draw2d_quad(TextureHandle texture, const Vec2 positions[4], const Vec2 uvs[4], const Rgba8 colors[4],
                 SamplerKind sampler) {
    if (!positions || !uvs || !colors) return;
    const TextureInfo* info = texture_info(texture);
    if (info && info->face_count != 1) {
        texture = texture_placeholder();
        info = texture_info(texture);
    }
    const u8 mode = mode_for(info);
    Draw2DVertex* v = alloc_quad(texture_view(texture), sampler, false);
    if (!v) return;
    for (int i = 0; i < 4; ++i) set_vertex(v[i], positions[i].x, positions[i].y, uvs[i].x, uvs[i].y, colors[i], mode);
}

namespace {

f32 draw_text_pass(FontHandle font, f32 x, f32 y, std::string_view text, Rgba8 color, f32 scale, u32 flags,
                   bool keep_color) {
    Draw2DState& s = ds();
    const FontMetrics& m = font_metrics(font);
    const sg_view view = texture_view(font_texture(font));
    const SamplerKind sampler = font_is_pixel(font) ? SamplerKind::NearestClamp : SamplerKind::LinearClamp;
    const f32 inv_w = 1.0f / static_cast<f32>(font_atlas_width(font));
    const f32 inv_h = 1.0f / static_cast<f32>(font_atlas_height(font));
    // Work in pixels so glyphs land on whole pixels (crisp text).
    const f32 px_scale_x = scale * s.scale_x;
    const f32 px_scale_y = scale * s.scale_y;
    f32 pen_x = x * s.scale_x + s.offset_x;
    const f32 baseline = std::round(y * s.scale_y + s.offset_y + m.ascent * px_scale_y);
    Rgba8 current = color;
    usize pos = 0;
    while (pos < text.size()) {
        if ((flags & TEXT_COLOR_CODES) && text[pos] == '^' && pos + 1 < text.size()) {
            const char next = text[pos + 1];
            if (next >= '0' && next <= '9') {
                if (!keep_color) {
                    u8 rgba[4];
                    text_color_code(next, rgba);
                    current = Rgba8{rgba[0], rgba[1], rgba[2], color.a};
                }
                pos += 2;
                continue;
            }
            if (next == '^') ++pos;
        }
        const u32 cp = utf8_decode(text, &pos);
        const FontGlyph& g = font_glyph(font, cp);
        if (g.w > 0 && g.h > 0) {
            Draw2DVertex* v = alloc_quad(view, sampler, false);
            if (!v) break;
            const f32 x0 = std::round(pen_x + g.xoff * px_scale_x);
            const f32 y0 = baseline + std::round(g.yoff * px_scale_y);
            const f32 x1 = x0 + g.w * px_scale_x;
            const f32 y1 = y0 + g.h * px_scale_y;
            const f32 u0 = g.x * inv_w;
            const f32 v0 = g.y * inv_h;
            const f32 u1 = (g.x + g.w) * inv_w;
            const f32 v1 = (g.y + g.h) * inv_h;
            set_vertex_pixels(v[0], x0, y0, u0, v0, current, kModeAlpha);
            set_vertex_pixels(v[1], x1, y0, u1, v0, current, kModeAlpha);
            set_vertex_pixels(v[2], x1, y1, u1, v1, current, kModeAlpha);
            set_vertex_pixels(v[3], x0, y1, u0, v1, current, kModeAlpha);
        }
        pen_x += g.advance * px_scale_x;
    }
    return (pen_x - s.offset_x) / s.scale_x;
}

}  // namespace

f32 draw2d_text(FontHandle font, f32 x, f32 y, std::string_view text, Rgba8 color, f32 scale, u32 flags) {
    if (text.empty() || !(scale > 0.0f)) return x;
    if (flags & TEXT_SHADOW) {
        const f32 off = scale >= 2.0f ? std::floor(scale * 0.5f) : 1.0f;
        draw_text_pass(font, x + off, y + off, text, Rgba8{0, 0, 0, static_cast<u8>(color.a * 3 / 4)}, scale, flags, true);
    }
    return draw_text_pass(font, x, y, text, color, scale, flags, false);
}

// ---------------------------------------------------------------------------
// Flush
// ---------------------------------------------------------------------------

void draw2d_flush() {
    Draw2DState& s = ds();
    if (!s.initialized || s.quads == 0) return;
    if (sg_query_pass_state() != SG_PASSSTATE_RENDER) {
        log_warn("render: draw2d_flush outside a render pass");
        return;
    }
    StreamBuffer& stream = s.streams[s.stream_index];
    const sg_buffer vb = stream.flush();
    if (vb.id == SG_INVALID_ID) return;

    ui_vs_params_t vs{};
    const Mat4 proj = ortho(0.0f, static_cast<f32>(s.width), static_cast<f32>(s.height), 0.0f, -1.0f, 1.0f,
                            render_depth_zero_to_one());
    std::memcpy(vs.mvp, proj.m, sizeof(vs.mvp));
    ui_fs_params_t fs{};
    fs.params[0] = render_inv_gamma();

    i32 current_pipeline = -1;
    u32 current_view = SG_INVALID_ID;
    SamplerKind current_sampler = SamplerKind::Count;
    u16 current_scissor = 0xFFFF;
    for (const Batch& b : s.batches) {
        if (b.quad_count == 0) continue;
        const i32 pipe = static_cast<i32>(b.blend);
        if (pipe != current_pipeline) {
            sg_apply_pipeline(s.pipelines[pipe]);
            sg_apply_uniforms(UB_ui_vs_params, sg_range{&vs, sizeof(vs)});
            sg_apply_uniforms(UB_ui_fs_params, sg_range{&fs, sizeof(fs)});
            current_pipeline = pipe;
            current_view = SG_INVALID_ID;  // bindings do not survive a pipeline change
        }
        if (b.view.id != current_view || b.sampler != current_sampler) {
            sg_bindings bind{};
            bind.vertex_buffers[0] = vb;
            bind.index_buffer = s.indices.buffer;
            bind.views[VIEW_ui_tex] = b.view.id != SG_INVALID_ID ? b.view : texture_view(texture_white());
            bind.samplers[SMP_ui_smp] = render_sampler(b.sampler);
            sg_apply_bindings(&bind);
            current_view = b.view.id;
            current_sampler = b.sampler;
        }
        if (b.scissor != current_scissor) {
            const ScissorRect& r = s.scissors[b.scissor];
            if (r.w < 0) {
                sg_apply_scissor_rect(0, 0, s.width, s.height, true);
            } else {
                sg_apply_scissor_rect(r.x, r.y, r.w, r.h, true);
            }
            current_scissor = b.scissor;
        }
        render_draw(static_cast<i32>(b.first_quad * 6), static_cast<i32>(b.quad_count * 6));
        ++s.stats.batches;
    }
    if (current_scissor != 0 && current_scissor != 0xFFFF) sg_apply_scissor_rect(0, 0, s.width, s.height, true);
    ++s.stats.flushes;

    // Next segment records into the next stream (write-transient buffers
    // cannot be written again after being bound in this frame).
    s.batches.clear();
    s.quads = 0;
    if (s.stream_index + 1 < kMaxFlushes) {
        ++s.stream_index;
    } else {
        // Out of streams: further 2D this frame is dropped (alloc fails).
        s.quads = kDraw2DMaxQuads;
    }
}

Draw2DStats draw2d_stats() { return ds().last_stats; }

}  // namespace grim
