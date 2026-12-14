// Effects quad batcher (see sprite_batch.h): CPU quad recording, sorting,
// one StreamBuffer upload per stage and the sprite-shader pipelines.
#include "engine/render/sprite_batch.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>

#include "engine/core/array.h"
#include "engine/core/log.h"
#include "engine/core/memory.h"
#include "engine/render/buffer.h"
#include "engine/render/render.h"
#include "engine/render/scene.h"
#include "engine/render/view.h"
#include "engine/render/shaders_gen/sprite.glsl.h"

namespace grim::fx_batch {
namespace {

enum PipelineIndex : u32 {
    kPipeAlpha,          // depth tested, no depth write
    kPipeAdditive,
    kPipeAlphaTest,      // depth tested and written
    kPipeAlphaNoDepth,
    kPipeAdditiveNoDepth,
    kPipeGround,         // alpha, depth tested, polygon offset
    kPipeCount
};

struct QuadRec {
    u64 key;
};

struct TexEntry {
    TextureHandle texture;
    bool repeat;
};

// One recorded stage (ground or main).
struct Build {
    Vertex* vertices = nullptr;   // kMaxQuads * 4
    QuadRec* recs = nullptr;      // kMaxQuads
    u32 count = 0;
    TexEntry textures[kMaxTexturesPerFrame];
    u32 texture_count = 0;
    bool overflow_logged = false;
};

struct Range {
    u32 first_quad = 0;
    u32 count = 0;
};

struct BatchState {
    bool initialized = false;
    sg_shader shader{};
    sg_pipeline pipelines[kPipeCount] = {};
    GpuBuffer indices;
    StreamBuffer stream_ground;
    StreamBuffer stream_main;
    Build build;
    Vertex* sorted = nullptr;     // kMaxQuads * 4 staging for the sorted copy
    bool building = false;
    Layer current_stage_first = Layer::Ground;
    // Main-stage results reused by the viewmodel stage.
    u64 main_frame = ~0ull;
    sg_buffer main_buffer{};
    u32 main_offset = 0;
    // Viewmodel layer draws recorded by the main stage.
    struct Draw {
        u32 first_quad;
        u32 quads;
        u8 tex;
        u8 blend;
    };
    Draw vm_draws[256];
    u32 vm_draw_count = 0;
    TexEntry vm_textures[kMaxTexturesPerFrame];
    u32 quads_frame = 0;
    u32 batches_frame = 0;
    u64 stats_frame = ~0ull;
    RenderStageId stage_ground = 0;
    RenderStageId stage_main = 0;
    RenderStageId stage_vm = 0;
};

BatchState& bs() {
    static BatchState s;
    return s;
}

void touch_stats() {
    BatchState& s = bs();
    if (s.stats_frame != render_frame_index()) {
        s.stats_frame = render_frame_index();
        s.quads_frame = 0;
        s.batches_frame = 0;
    }
}

Camera make_camera(const RenderFrame& frame) {
    const RenderView& v = *frame.view;
    Camera c;
    c.origin = v.origin;
    c.forward = v.forward;
    c.right = v.right;
    c.up = v.up;
    c.tan_half_fovy = std::tan(v.fov_y_deg * 0.5f * kDegToRad);
    const f32 aspect = v.aspect > 0.0f ? v.aspect : 1.0f;
    c.tan_half_fovy_vm = std::tan(clamp(viewmodel_fov.f(), 1.0f, 179.0f) * 0.5f * kDegToRad) / aspect;
    c.viewport_height = v.pixels.height > 0 ? v.pixels.height : frame.height;
    c.time = frame.time;
    c.dt = frame.dt;
    c.frame = frame.index;
    c.frustum = v.frustum;
    return c;
}

void begin_build() {
    BatchState& s = bs();
    s.build.count = 0;
    s.build.texture_count = 0;
    s.building = true;
}

u32 texture_slot(TextureHandle t, bool repeat) {
    Build& b = bs().build;
    for (u32 i = b.texture_count; i-- > 0;) {
        if (b.textures[i].texture == t && b.textures[i].repeat == repeat) return i;
    }
    if (b.texture_count >= kMaxTexturesPerFrame) return 0xFFFFFFFFu;
    b.textures[b.texture_count] = TexEntry{t, repeat};
    return b.texture_count++;
}

// Sort key: layer | blend | depth (alpha layer only, far first) | texture | quad index.
u64 make_key(Layer layer, Blend blend, f32 sort_depth, u32 tex, u32 quad) {
    u64 depth_bits = 0;
    if (layer == Layer::Alpha) {
        f32 d = sort_depth;
        if (!(d >= 0.0f)) d = 0.0f;
        if (d > 65535.0f) d = 65535.0f;
        const u64 q = static_cast<u64>(d * 256.0f);  // 1/256 unit steps up to 2^24
        depth_bits = 0xFFFFFFull - (q > 0xFFFFFFull ? 0xFFFFFFull : q);
    }
    return (static_cast<u64>(layer) << 60) | (static_cast<u64>(blend) << 58) | (depth_bits << 34) |
           (static_cast<u64>(tex & 0xFFu) << 26) | static_cast<u64>(quad & 0x3FFFFFFu);
}

Layer key_layer(u64 key) { return static_cast<Layer>((key >> 60) & 0xFu); }
Blend key_blend(u64 key) { return static_cast<Blend>((key >> 58) & 0x3u); }
u32 key_tex(u64 key) { return static_cast<u32>((key >> 26) & 0xFFu); }
u32 key_quad(u64 key) { return static_cast<u32>(key & 0x3FFFFFFu); }

u32 pipeline_for(Layer layer, Blend blend) {
    if (layer == Layer::Ground) return kPipeGround;
    if (layer == Layer::Glow) return blend == Blend::Alpha ? kPipeAlphaNoDepth : kPipeAdditiveNoDepth;
    switch (blend) {
        case Blend::Alpha: return kPipeAlpha;
        case Blend::Additive: return kPipeAdditive;
        case Blend::AlphaTest: return kPipeAlphaTest;
        case Blend::Count: break;
    }
    return kPipeAlpha;
}

void apply_uniforms(const Mat4& view_proj, Blend blend) {
    sprite_vs_params_t vs{};
    std::memcpy(vs.view_proj, view_proj.m, sizeof(vs.view_proj));
    sprite_fs_params_t fs{};
    fs.params[0] = render_inv_gamma();
    fs.params[1] = blend == Blend::AlphaTest ? 0.5f : 0.0f;
    fs.params[2] = blend == Blend::Additive ? 1.0f : 0.0f;
    sg_apply_uniforms(UB_sprite_vs_params, sg_range{&vs, sizeof(vs)});
    sg_apply_uniforms(UB_sprite_fs_params, sg_range{&fs, sizeof(fs)});
}

void bind(sg_buffer vb, u32 offset, const TexEntry& t) {
    sg_bindings b{};
    b.vertex_buffers[0] = vb;
    b.vertex_buffer_offsets[0] = static_cast<int>(offset);
    b.index_buffer = bs().indices.buffer;
    b.views[VIEW_sprite_tex] = texture_view(t.texture);
    b.samplers[SMP_sprite_smp] = render_sampler(t.repeat ? SamplerKind::World : SamplerKind::WorldClamp);
    sg_apply_bindings(&b);
}

// Sorts the recorded quads, uploads them into `stream` and draws every layer
// except `skip_layer`. Returns false when nothing was uploaded.
bool sort_and_upload(StreamBuffer& stream, sg_buffer* out_vb, u32* out_offset) {
    BatchState& s = bs();
    Build& b = s.build;
    s.building = false;
    if (b.count == 0) return false;
    std::sort(b.recs, b.recs + b.count, [](const QuadRec& x, const QuadRec& y) { return x.key < y.key; });
    for (u32 i = 0; i < b.count; ++i) {
        std::memcpy(s.sorted + i * 4, b.vertices + key_quad(b.recs[i].key) * 4, sizeof(Vertex) * 4);
    }
    const StreamAlloc a = stream.alloc(sizeof(Vertex) * 4 * b.count, 16);
    if (!a.ptr) return false;
    std::memcpy(a.ptr, s.sorted, sizeof(Vertex) * 4 * b.count);
    const sg_buffer vb = stream.flush();
    if (vb.id == SG_INVALID_ID) return false;
    *out_vb = vb;
    *out_offset = a.offset;
    touch_stats();
    s.quads_frame += b.count;
    return true;
}

// Draws the sorted quads [first, end) of layers in [lo, hi] grouped by key.
void draw_sorted(sg_buffer vb, u32 offset, const RenderView& view, const Mat4& view_proj, Layer lo, Layer hi) {
    BatchState& s = bs();
    Build& b = s.build;
    if (view.pixels.width > 0 && view.pixels.height > 0) {
        sg_apply_viewport(view.pixels.x, view.pixels.y, view.pixels.width, view.pixels.height, true);
        sg_apply_scissor_rect(view.pixels.x, view.pixels.y, view.pixels.width, view.pixels.height, true);
    }
    u32 current_pipe = 0xFFFFFFFFu;
    u32 i = 0;
    while (i < b.count) {
        const u64 key = b.recs[i].key;
        const Layer layer = key_layer(key);
        const Blend blend = key_blend(key);
        const u32 tex = key_tex(key);
        u32 j = i + 1;
        while (j < b.count && key_layer(b.recs[j].key) == layer && key_blend(b.recs[j].key) == blend &&
               key_tex(b.recs[j].key) == tex) {
            ++j;
        }
        if (layer >= lo && layer <= hi) {
            const u32 pipe = pipeline_for(layer, blend);
            if (pipe != current_pipe) {
                sg_apply_pipeline(s.pipelines[pipe]);
                apply_uniforms(view_proj, blend);
                current_pipe = pipe;
            }
            bind(vb, offset, b.textures[tex]);
            render_draw(static_cast<i32>(i * 6), static_cast<i32>((j - i) * 6));
            ++s.batches_frame;
        } else if (layer == Layer::Viewmodel && s.vm_draw_count < GRIM_ARRAY_COUNT(s.vm_draws)) {
            s.vm_draws[s.vm_draw_count++] = BatchState::Draw{i, j - i, static_cast<u8>(tex), static_cast<u8>(blend)};
        }
        i = j;
    }
}

void stage_ground(const RenderFrame& frame, void* user) {
    GRIM_UNUSED(user);
    if (!frame.view) return;
    const Camera cam = make_camera(frame);
    begin_build();
    build_decals(cam);
    build_blob_shadows(cam);
    sg_buffer vb{};
    u32 offset = 0;
    if (!sort_and_upload(bs().stream_ground, &vb, &offset)) return;
    draw_sorted(vb, offset, *frame.view, frame.view->view_proj, Layer::Ground, Layer::Ground);
}

void stage_main(const RenderFrame& frame, void* user) {
    GRIM_UNUSED(user);
    BatchState& s = bs();
    s.vm_draw_count = 0;
    s.main_frame = ~0ull;
    if (!frame.view) return;
    const Camera cam = make_camera(frame);
    begin_build();
    if (r_draweffects.b()) {
        build_beams(cam);
        build_trails(cam);
        build_particles(cam);
        build_sprites(cam);
        build_glows(cam);
    }
    sg_buffer vb{};
    u32 offset = 0;
    if (!sort_and_upload(s.stream_main, &vb, &offset)) return;
    draw_sorted(vb, offset, *frame.view, frame.view->view_proj, Layer::Beams, Layer::Glow);
    s.main_frame = frame.index;
    s.main_buffer = vb;
    s.main_offset = offset;
    std::memcpy(s.vm_textures, s.build.textures, sizeof(TexEntry) * s.build.texture_count);
    SceneStats& st = scene_detail::stats();
    st.quads = s.quads_frame;
    st.batches = s.batches_frame;
}

void stage_viewmodel(const RenderFrame& frame, void* user) {
    GRIM_UNUSED(user);
    BatchState& s = bs();
    if (!frame.view || s.main_frame != frame.index || s.vm_draw_count == 0) return;
    const RenderView& view = *frame.view;
    const Mat4 view_proj = render_viewmodel_projection(view, viewmodel_fov.f()) * view.view;
    if (view.pixels.width > 0 && view.pixels.height > 0) {
        sg_apply_viewport(view.pixels.x, view.pixels.y, view.pixels.width, view.pixels.height, true);
        sg_apply_scissor_rect(view.pixels.x, view.pixels.y, view.pixels.width, view.pixels.height, true);
    }
    u32 current_pipe = 0xFFFFFFFFu;
    for (u32 i = 0; i < s.vm_draw_count; ++i) {
        const BatchState::Draw& d = s.vm_draws[i];
        const Blend blend = static_cast<Blend>(d.blend);
        const u32 pipe = pipeline_for(Layer::Viewmodel, blend);
        if (pipe != current_pipe) {
            sg_apply_pipeline(s.pipelines[pipe]);
            apply_uniforms(view_proj, blend);
            current_pipe = pipe;
        }
        bind(s.main_buffer, s.main_offset, s.vm_textures[d.tex]);
        render_draw(static_cast<i32>(d.first_quad * 6), static_cast<i32>(d.quads * 6));
        ++s.batches_frame;
    }
    s.vm_draw_count = 0;
}

bool make_pipelines() {
    BatchState& s = bs();
    s.shader = sg_make_shader(sprite_shader_desc(sg_query_backend()));
    if (sg_query_shader_state(s.shader) != SG_RESOURCESTATE_VALID) {
        log_error("fx: cannot create the sprite shader");
        return false;
    }
    static const char* const kLabels[kPipeCount] = {"fx.alpha",        "fx.additive",          "fx.alphatest",
                                                    "fx.alpha_nodepth", "fx.additive_nodepth", "fx.ground"};
    for (u32 i = 0; i < kPipeCount; ++i) {
        sg_pipeline_desc d{};
        d.shader = s.shader;
        d.layout.buffers[0].stride = sizeof(Vertex);
        d.layout.attrs[ATTR_sprite_position].format = SG_VERTEXFORMAT_FLOAT3;
        d.layout.attrs[ATTR_sprite_position].offset = offsetof(Vertex, x);
        d.layout.attrs[ATTR_sprite_texcoord0].format = SG_VERTEXFORMAT_FLOAT2;
        d.layout.attrs[ATTR_sprite_texcoord0].offset = offsetof(Vertex, u);
        d.layout.attrs[ATTR_sprite_color0].format = SG_VERTEXFORMAT_UBYTE4N;
        d.layout.attrs[ATTR_sprite_color0].offset = offsetof(Vertex, r);
        d.index_type = SG_INDEXTYPE_UINT16;
        d.primitive_type = SG_PRIMITIVETYPE_TRIANGLES;
        d.cull_mode = SG_CULLMODE_NONE;
        d.depth.pixel_format = render_depth_format();
        d.depth.compare = SG_COMPAREFUNC_LESS_EQUAL;
        d.depth.write_enabled = false;
        sg_blend_state& b = d.colors[0].blend;
        b.enabled = true;
        b.src_factor_rgb = SG_BLENDFACTOR_ONE;
        b.dst_factor_rgb = SG_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        b.src_factor_alpha = SG_BLENDFACTOR_ZERO;
        b.dst_factor_alpha = SG_BLENDFACTOR_ONE;
        switch (i) {
            case kPipeAdditive:
            case kPipeAdditiveNoDepth: b.dst_factor_rgb = SG_BLENDFACTOR_ONE; break;
            case kPipeAlphaTest:
                b.enabled = false;
                d.depth.write_enabled = true;
                break;
            case kPipeGround:
                d.depth.bias = -2.0f;
                d.depth.bias_slope_scale = -2.0f;
                break;
            default: break;
        }
        if (i == kPipeAlphaNoDepth || i == kPipeAdditiveNoDepth) d.depth.compare = SG_COMPAREFUNC_ALWAYS;
        d.label = kLabels[i];
        s.pipelines[i] = sg_make_pipeline(&d);
        if (sg_query_pipeline_state(s.pipelines[i]) != SG_RESOURCESTATE_VALID) {
            log_error("fx: cannot create pipeline %s", kLabels[i]);
            return false;
        }
    }
    return true;
}

}  // namespace

// ---------------------------------------------------------------------------
// Recording
// ---------------------------------------------------------------------------

static Vertex* add_quad_impl(Layer layer, Blend blend, TextureHandle texture, f32 sort_depth, bool repeat) {
    BatchState& s = bs();
    Build& b = s.build;
    if (!s.building || !b.vertices) return nullptr;
    if (b.count >= kMaxQuads) {
        if (!b.overflow_logged) {
            log_warn("fx: more than %u effect quads in one stage; dropping the rest", kMaxQuads);
            b.overflow_logged = true;
        }
        return nullptr;
    }
    const u32 tex = texture_slot(texture, repeat);
    if (tex == 0xFFFFFFFFu) return nullptr;
    const u32 q = b.count++;
    b.recs[q].key = make_key(layer, blend, sort_depth, tex, q);
    return b.vertices + q * 4;
}

Vertex* add_quad(Layer layer, Blend blend, TextureHandle texture, f32 sort_depth) {
    return add_quad_impl(layer, blend, texture, sort_depth, false);
}

Vertex* add_quad_repeat(Layer layer, Blend blend, TextureHandle texture, f32 sort_depth) {
    return add_quad_impl(layer, blend, texture, sort_depth, true);
}

void add_billboard(Layer layer, Blend blend, TextureHandle texture, f32 sort_depth, const Camera& cam, Vec3 center,
                   f32 half_w, f32 half_h, f32 rotation, Vec2 uv0, Vec2 uv1, Vec4 color) {
    Vertex* v = add_quad(layer, blend, texture, sort_depth);
    if (!v) return;
    Vec3 r = cam.right;
    Vec3 u = cam.up;
    if (rotation != 0.0f) {
        const f32 c = std::cos(rotation);
        const f32 sn = std::sin(rotation);
        const Vec3 r2 = r * c + u * sn;
        const Vec3 u2 = u * c - r * sn;
        r = r2;
        u = u2;
    }
    r *= half_w;
    u *= half_h;
    set_vertex(v[0], center - r + u, uv0.x, uv0.y, color);
    set_vertex(v[1], center + r + u, uv1.x, uv0.y, color);
    set_vertex(v[2], center + r - u, uv1.x, uv1.y, color);
    set_vertex(v[3], center - r - u, uv0.x, uv1.y, color);
}

void add_axial(Layer layer, Blend blend, TextureHandle texture, f32 sort_depth, const Camera& cam, Vec3 center,
               Vec3 axis, f32 half_len, f32 half_width, Vec2 uv0, Vec2 uv1, Vec4 color) {
    Vertex* v = add_quad(layer, blend, texture, sort_depth);
    if (!v) return;
    Vec3 side = cross(axis, center - cam.origin);
    if (length_sq(side) < 1e-8f) side = cross(axis, cam.up);
    side = normalize_or(side, cam.right) * half_width;
    const Vec3 a = axis * half_len;
    set_vertex(v[0], center - a + side, uv0.x, uv0.y, color);
    set_vertex(v[1], center + a + side, uv1.x, uv0.y, color);
    set_vertex(v[2], center + a - side, uv1.x, uv1.y, color);
    set_vertex(v[3], center - a - side, uv0.x, uv1.y, color);
}

void add_ribbon(Layer layer, Blend blend, TextureHandle texture, f32 sort_depth, const Camera& cam, const Vec3* points,
                const f32* half_widths, const Vec4* colors, Vec4 color, u32 count, f32 u0, f32 u_per_unit,
                f32 min_pixels) {
    if (count < 2 || !points || !half_widths) return;
    const bool vm = layer == Layer::Viewmodel;
    Vec3 prev_l, prev_r;
    f32 prev_u = u0;
    Vec4 prev_c = colors ? colors[0] : color;
    for (u32 i = 0; i < count; ++i) {
        const Vec3 p = points[i];
        const Vec3 a = points[i > 0 ? i - 1 : 0];
        const Vec3 b = points[i + 1 < count ? i + 1 : count - 1];
        Vec3 tangent = b - a;
        if (length_sq(tangent) < 1e-8f) tangent = cam.forward;
        Vec3 side = cross(tangent, p - cam.origin);
        if (length_sq(side) < 1e-8f) side = cross(tangent, cam.up);
        side = normalize_or(side, cam.right);
        f32 hw = half_widths[i];
        if (min_pixels > 0.0f) {
            const f32 z = cam.depth(p);
            const f32 min_hw = 0.5f * min_pixels * (vm ? cam.px720_vm(z) : cam.px720(z));
            if (hw < min_hw) hw = min_hw;
        }
        const Vec3 l = p + side * hw;
        const Vec3 r = p - side * hw;
        const f32 u = i == 0 ? u0 : prev_u + length(p - points[i - 1]) * u_per_unit;
        const Vec4 c = colors ? colors[i] : color;
        if (i > 0) {
            Vertex* v = add_quad_repeat(layer, blend, texture, sort_depth);
            if (!v) return;
            set_vertex(v[0], prev_l, prev_u, 0.0f, prev_c);
            set_vertex(v[1], l, u, 0.0f, c);
            set_vertex(v[2], r, u, 1.0f, c);
            set_vertex(v[3], prev_r, prev_u, 1.0f, prev_c);
        }
        prev_l = l;
        prev_r = r;
        prev_u = u;
        prev_c = c;
    }
}

u32 quads_this_frame() {
    touch_stats();
    return bs().quads_frame;
}

u32 batches_this_frame() {
    touch_stats();
    return bs().batches_frame;
}

// ---------------------------------------------------------------------------
// Lifetime
// ---------------------------------------------------------------------------

namespace detail {

bool init() {
    BatchState& s = bs();
    if (s.initialized) return true;
    s.build.vertices = static_cast<Vertex*>(mem_alloc(sizeof(Vertex) * 4 * kMaxQuads, 16, MemTag::Effects));
    s.build.recs = static_cast<QuadRec*>(mem_alloc(sizeof(QuadRec) * kMaxQuads, 16, MemTag::Effects));
    s.sorted = static_cast<Vertex*>(mem_alloc(sizeof(Vertex) * 4 * kMaxQuads, 16, MemTag::Effects));
    if (!s.build.vertices || !s.build.recs || !s.sorted) return false;
    if (!make_pipelines()) return false;
    {
        Array<u16> idx(MemTag::Temp);
        idx.resize(static_cast<usize>(kMaxQuads) * 6);
        for (u32 q = 0; q < kMaxQuads; ++q) {
            const u16 base = static_cast<u16>(q * 4);
            u16* p = idx.data() + q * 6;
            p[0] = base;
            p[1] = static_cast<u16>(base + 1);
            p[2] = static_cast<u16>(base + 2);
            p[3] = base;
            p[4] = static_cast<u16>(base + 2);
            p[5] = static_cast<u16>(base + 3);
        }
        s.indices = gpu_buffer_create(BufferKind::Index, idx.data(), idx.size_bytes(), "fx.ib", MemTag::Effects);
        if (!s.indices.valid()) return false;
    }
    // Ground: decals (<= 256 x 32 triangles) and blob shadows.
    if (!s.stream_ground.init(BufferKind::Vertex, 8192 * 4 * sizeof(Vertex), "fx.ground_vb", MemTag::Effects)) return false;
    if (!s.stream_main.init(BufferKind::Vertex, kMaxQuads * 4 * sizeof(Vertex), "fx.vb", MemTag::Effects)) return false;
    s.stage_ground = render_register_stage("fx_ground", kStageGround, stage_ground, nullptr);
    s.stage_main = render_register_stage("effects", kRenderStageEffects, stage_main, nullptr);
    s.stage_vm = render_register_stage("fx_viewmodel", kStageViewmodelFx, stage_viewmodel, nullptr);
    s.initialized = true;
    return true;
}

void shutdown() {
    BatchState& s = bs();
    if (s.stage_ground) render_unregister_stage(s.stage_ground);
    if (s.stage_main) render_unregister_stage(s.stage_main);
    if (s.stage_vm) render_unregister_stage(s.stage_vm);
    s.stage_ground = s.stage_main = s.stage_vm = 0;
    s.stream_ground.shutdown();
    s.stream_main.shutdown();
    gpu_buffer_destroy(&s.indices);
    for (sg_pipeline& p : s.pipelines) {
        if (p.id != SG_INVALID_ID) sg_destroy_pipeline(p);
        p = sg_pipeline{};
    }
    if (s.shader.id != SG_INVALID_ID) sg_destroy_shader(s.shader);
    s.shader = sg_shader{};
    mem_free(s.build.vertices);
    mem_free(s.build.recs);
    mem_free(s.sorted);
    s.build.vertices = nullptr;
    s.build.recs = nullptr;
    s.sorted = nullptr;
    s.initialized = false;
}

}  // namespace detail

}  // namespace grim::fx_batch
