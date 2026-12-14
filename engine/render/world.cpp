// World renderer v1: loading, stages and pipelines (see world.h).
#include "engine/render/world.h"

#include <bit>
#include <cstddef>
#include <cstring>

#include "engine/bsp/bsp_map.h"
#include "engine/bsp/entity_list.h"
#include "engine/core/array.h"
#include "engine/core/cmd.h"
#include "engine/core/log.h"
#include "engine/core/memory.h"
#include "engine/core/profile.h"
#include "engine/core/string_util.h"
#include "engine/core/time.h"
#include "engine/formats/gbsp.h"
#include "engine/render/buffer.h"
#include "engine/render/draw2d.h"
#include "engine/render/fog.h"
#include "engine/render/font.h"
#include "engine/render/lightmap.h"
#include "engine/render/lights.h"
#include "engine/render/material.h"
#include "engine/render/presets.h"
#include "engine/render/render.h"
#include "engine/render/sky.h"
#include "engine/render/texture.h"
#include "engine/render/view.h"
#include "engine/render/world_vis.h"
#include "engine/render/shaders_gen/liquid.glsl.h"
#include "engine/render/shaders_gen/world.glsl.h"

namespace grim {

Cvar r_drawworld("r_drawworld", "1", CVAR_CHEAT, "Draw the world and brush entities (0 hides them)", 0.0f, 1.0f);
Cvar r_novis("r_novis", "0", CVAR_CHEAT, "Ignore the PVS (frustum culling only)", 0.0f, 1.0f);
Cvar r_lockpvs("r_lockpvs", "0", CVAR_CHEAT, "Freeze the visible world surface set for inspection", 0.0f, 1.0f);
Cvar r_fullbright("r_fullbright", "0", CVAR_CHEAT, "Ignore lightmaps (every surface at full brightness)", 0.0f, 1.0f);
Cvar r_lightmap("r_lightmap", "0", CVAR_CHEAT, "Show lighting only (white albedo, no detail)", 0.0f, 1.0f);
Cvar r_dlights("r_dlights", "1", CVAR_ARCHIVE, "Dynamic lights on world surfaces (0 disables)", 0.0f, 1.0f);
Cvar r_wateralpha("r_wateralpha", "0.6", CVAR_ARCHIVE,
                  "Liquid opacity (scales each liquid's materials.gdf alpha, which is defined at 0.6)", 0.0f, 1.0f);
Cvar r_fog("r_fog", "1", CVAR_CHEAT, "Map fog (distance fog, fog planes, fog volumes)", 0.0f, 1.0f);
static Cvar r_skytest("r_skytest", "0", CVAR_CHEAT | CVAR_DEVELOPER,
                      "Draw the sky cube map in every direction nothing else covers (check faces and seams; try "
                      "r_drawworld 0)",
                      0.0f, 1.0f);

namespace {

constexpr f32 kLiquidWarpAmplitude = 0.0625f;  // UV units (1/16 of a texture repeat)
constexpr f32 kDefaultLiquidAlpha = 0.6f;       // r_wateralpha default = materials.gdf reference

struct WorldState {
    bool initialized = false;
    sg_shader shader_world{};
    sg_shader shader_alpha{};
    sg_shader shader_liquid{};
    sg_pipeline pip_opaque{};
    sg_pipeline pip_alpha{};
    sg_pipeline pip_liquid{};
    RenderStageId stages[8] = {};

    // Loaded map.
    const BspMap* map = nullptr;
    EntityList entities;
    WorldFog fog;
    GpuBuffer vb;
    StreamBuffer ib;
    WorldVis vis;
    Array<u32> material_flags{MemTag::Map};
    Array<u32> scratch_indices{MemTag::Map};  // vis output before the stream copy

    // Per frame.
    bool frame_ready = false;
    u64 frame_index = ~0ull;
    sg_buffer ib_buffer{};
    i32 ib_offset = 0;
    DynamicLight lights[kMaxDynamicLights];
    u32 light_count = 0;
    WorldStats stats;       // being built
    WorldStats last_stats;  // last completed frame
    // Uniform cache of the current pipeline application.
    world_fs_batch_t last_batch{};
    bool batch_valid = false;
    f32 last_uv[2] = {0.0f, 0.0f};
    bool uv_valid = false;
};

WorldState& ws() {
    static WorldState s;
    return s;
}


// ---------------------------------------------------------------------------
// Pipelines
// ---------------------------------------------------------------------------

void set_world_layout(sg_pipeline_desc* d, int a_pos, int a_uv, int a_lm, int a_normal) {
    d->layout.buffers[0].stride = sizeof(gbsp::Vertex);
    d->layout.attrs[a_pos].format = SG_VERTEXFORMAT_FLOAT3;
    d->layout.attrs[a_pos].offset = static_cast<int>(offsetof(gbsp::Vertex, pos));
    d->layout.attrs[a_uv].format = SG_VERTEXFORMAT_FLOAT2;
    d->layout.attrs[a_uv].offset = static_cast<int>(offsetof(gbsp::Vertex, uv));
    d->layout.attrs[a_lm].format = SG_VERTEXFORMAT_FLOAT2;
    d->layout.attrs[a_lm].offset = static_cast<int>(offsetof(gbsp::Vertex, lm_uv));
    if (a_normal >= 0) {
        d->layout.attrs[a_normal].format = SG_VERTEXFORMAT_FLOAT3;
        d->layout.attrs[a_normal].offset = static_cast<int>(offsetof(gbsp::Vertex, normal));
    }
    d->index_type = SG_INDEXTYPE_UINT32;
    d->primitive_type = SG_PRIMITIVETYPE_TRIANGLES;
    d->depth.compare = SG_COMPAREFUNC_LESS_EQUAL;
}

bool make_pipelines() {
    WorldState& s = ws();
    s.shader_world = sg_make_shader(world_shader_desc(sg_query_backend()));
    s.shader_alpha = sg_make_shader(world_alpha_shader_desc(sg_query_backend()));
    s.shader_liquid = sg_make_shader(liquid_shader_desc(sg_query_backend()));
    if (sg_query_shader_state(s.shader_world) != SG_RESOURCESTATE_VALID ||
        sg_query_shader_state(s.shader_alpha) != SG_RESOURCESTATE_VALID ||
        sg_query_shader_state(s.shader_liquid) != SG_RESOURCESTATE_VALID) {
        log_error("render: cannot create the world shaders");
        return false;
    }
    {
        sg_pipeline_desc d{};
        d.shader = s.shader_world;
        set_world_layout(&d, ATTR_world_position, ATTR_world_texcoord0, ATTR_world_texcoord1, ATTR_world_normal);
        d.cull_mode = SG_CULLMODE_BACK;
        d.face_winding = SG_FACEWINDING_CCW;
        d.depth.write_enabled = true;
        d.label = "world.opaque";
        s.pip_opaque = sg_make_pipeline(&d);
    }
    {
        sg_pipeline_desc d{};
        d.shader = s.shader_alpha;
        set_world_layout(&d, ATTR_world_alpha_position, ATTR_world_alpha_texcoord0, ATTR_world_alpha_texcoord1,
                         ATTR_world_alpha_normal);
        d.cull_mode = SG_CULLMODE_BACK;
        d.face_winding = SG_FACEWINDING_CCW;
        d.depth.write_enabled = true;
        d.alpha_to_coverage_enabled = render_sample_count() > 1;
        d.label = "world.alphatest";
        s.pip_alpha = sg_make_pipeline(&d);
    }
    {
        sg_pipeline_desc d{};
        d.shader = s.shader_liquid;
        set_world_layout(&d, ATTR_liquid_position, ATTR_liquid_texcoord0, ATTR_liquid_texcoord1, -1);
        d.cull_mode = SG_CULLMODE_NONE;  // one-sided faces are culled on the CPU
        d.depth.write_enabled = false;
        sg_blend_state& b = d.colors[0].blend;
        b.enabled = true;
        b.src_factor_rgb = SG_BLENDFACTOR_SRC_ALPHA;
        b.dst_factor_rgb = SG_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        b.src_factor_alpha = SG_BLENDFACTOR_ONE;
        b.dst_factor_alpha = SG_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        d.label = "world.liquid";
        s.pip_liquid = sg_make_pipeline(&d);
    }
    if (sg_query_pipeline_state(s.pip_opaque) != SG_RESOURCESTATE_VALID ||
        sg_query_pipeline_state(s.pip_alpha) != SG_RESOURCESTATE_VALID ||
        sg_query_pipeline_state(s.pip_liquid) != SG_RESOURCESTATE_VALID) {
        log_error("render: cannot create the world pipelines");
        return false;
    }
    return true;
}

void destroy_pipelines() {
    WorldState& s = ws();
    for (sg_pipeline* p : {&s.pip_opaque, &s.pip_alpha, &s.pip_liquid}) {
        if (p->id != SG_INVALID_ID) sg_destroy_pipeline(*p);
        *p = sg_pipeline{};
    }
    for (sg_shader* sh : {&s.shader_world, &s.shader_alpha, &s.shader_liquid}) {
        if (sh->id != SG_INVALID_ID) sg_destroy_shader(*sh);
        *sh = sg_shader{};
    }
}

// ---------------------------------------------------------------------------
// Drawing helpers
// ---------------------------------------------------------------------------

bool frame_drawable(const RenderFrame& frame) {
    const WorldState& s = ws();
    return s.map && s.frame_ready && s.frame_index == frame.index && frame.view && r_drawworld.b();
}

void apply_view_rect(const RenderView& view) {
    if (view.pixels.width > 0 && view.pixels.height > 0) {
        sg_apply_viewport(view.pixels.x, view.pixels.y, view.pixels.width, view.pixels.height, true);
        sg_apply_scissor_rect(view.pixels.x, view.pixels.y, view.pixels.width, view.pixels.height, true);
    }
}

void fill_frame_uniforms(const RenderView& view, world_fs_frame_t* fs) {
    std::memset(fs, 0, sizeof(*fs));
    fs->shade[0] = render_inv_gamma();
    const bool fullbright = r_fullbright.b();
    fs->shade[1] = fullbright ? 0.0f : 1.0f;   // lightmap weight
    fs->shade[2] = fullbright ? 1.0f : 0.0f;   // constant light
    fs->shade[3] = r_lightmap.b() ? 1.0f : 0.0f;
    static_assert(offsetof(world_fs_frame_t, fog_vol_c) + sizeof(fs->fog_vol_c) - offsetof(world_fs_frame_t, eye) ==
                      sizeof(FogShaderBlock),
                  "world_fs_frame fog layout");
    FogShaderBlock fog;
    fog_pack(ws().fog, view.origin, r_fog.b(), &fog);
    std::memcpy(fs->eye, &fog, sizeof(fog));
}

// Starts drawing world batches with `pipeline`: viewport and the per-frame
// uniforms (every block must be applied after sg_apply_pipeline; the vertex
// and batch blocks follow with the first batch).
void begin_batches(const RenderView& view, sg_pipeline pipeline) {
    WorldState& s = ws();
    sg_apply_pipeline(pipeline);
    apply_view_rect(view);
    world_fs_frame_t frame_params;
    fill_frame_uniforms(view, &frame_params);
    sg_apply_uniforms(UB_world_fs_frame, SG_RANGE(frame_params));
    s.batch_valid = false;
    s.uv_valid = false;
}

void apply_vs(const RenderView& view, const Mat4& model, Vec2 uv_offset) {
    world_vs_params_t vs{};
    std::memcpy(vs.view_proj, view.view_proj.m, sizeof(vs.view_proj));
    std::memcpy(vs.model, model.m, sizeof(vs.model));
    vs.uv_offset[0] = uv_offset.x;
    vs.uv_offset[1] = uv_offset.y;
    sg_apply_uniforms(UB_world_vs_params, SG_RANGE(vs));
    WorldState& s = ws();
    s.last_uv[0] = uv_offset.x;
    s.last_uv[1] = uv_offset.y;
    s.uv_valid = true;
}

void draw_batch(const RenderFrame& frame, const WorldBatch& b, const Mat4& model) {
    WorldState& s = ws();
    if (b.index_count == 0) return;
    const WorldMaterial* m = material_get(b.material);
    if (!m) return;
    const RenderView& view = *frame.view;

    // Vertex uniforms: model matrix + scroll offset (re-applied only when the offset changes).
    const Vec2 uv = material_uv_offset(b.material, frame.time);
    if (!s.uv_valid || uv.x != s.last_uv[0] || uv.y != s.last_uv[1]) apply_vs(view, model, uv);

    const bool fullbright_mat = (m->desc.flags & gbsp::kMatFullbright) != 0 || b.page < 0;
    const bool detail = r_detail.b() && !r_lightmap.b() && m->detail.valid() && m->desc.detail_scale > 0.0f;
    sg_bindings bind{};
    bind.vertex_buffers[0] = s.vb.buffer;
    bind.index_buffer = s.ib_buffer;
    bind.index_buffer_offset = s.ib_offset;
    bind.views[VIEW_world_albedo] = texture_view(material_albedo(b.material, frame.time));
    const TextureHandle lm = lightmap_page_texture(b.page);
    bind.views[VIEW_world_lightmap] = texture_view(lm.valid() ? lm : texture_white());
    bind.views[VIEW_world_detail] = texture_view(detail ? m->detail : texture_white());
    bind.samplers[SMP_world_smp] = render_sampler(SamplerKind::World);
    bind.samplers[SMP_world_lm_smp] = render_sampler(SamplerKind::Lightmap);
    sg_apply_bindings(&bind);

    world_fs_batch_t batch;
    std::memset(&batch, 0, sizeof(batch));
    batch.mat[0] = detail ? 1.0f : 0.0f;
    batch.mat[1] = detail ? m->desc.detail_scale : 1.0f;
    batch.mat[2] = fullbright_mat ? 1.0f : 0.0f;
    u32 n = 0;
    for (u32 bits = b.light_mask; bits && n < kWorldMaxLightsPerBatch; bits &= bits - 1) {
        const u32 i = static_cast<u32>(std::countr_zero(bits));
        if (i >= s.light_count) break;
        const DynamicLight& l = s.lights[i];
        batch.dl_pos[n][0] = l.origin.x;
        batch.dl_pos[n][1] = l.origin.y;
        batch.dl_pos[n][2] = l.origin.z;
        batch.dl_pos[n][3] = l.radius;
        batch.dl_color[n][0] = l.color.x;
        batch.dl_color[n][1] = l.color.y;
        batch.dl_color[n][2] = l.color.z;
        ++n;
    }
    batch.mat[3] = static_cast<f32>(n);
    // Bytewise change detection: a false "changed" (padding, -0.0 vs 0.0) only costs a redundant upload.
    // NOLINTNEXTLINE(bugprone-suspicious-memory-comparison): conservative by design, see above
    if (!s.batch_valid || std::memcmp(&batch, &s.last_batch, sizeof(batch)) != 0) {
        sg_apply_uniforms(UB_world_fs_batch, SG_RANGE(batch));
        s.last_batch = batch;
        s.batch_valid = true;
    } else {
        ++s.stats.uniform_skips;
    }
    render_draw(static_cast<i32>(b.first_index), static_cast<i32>(b.index_count));
    ++s.stats.batches;
    s.stats.triangles += b.index_count / 3;
}

// ---------------------------------------------------------------------------
// Stages
// ---------------------------------------------------------------------------

void stage_lightstyles(const RenderFrame& frame, void* user) {
    GRIM_UNUSED(frame);
    GRIM_UNUSED(user);
    if (!ws().map) return;
    lightmaps_update(false);
}

void stage_visibility(const RenderFrame& frame, void* user) {
    GRIM_UNUSED(user);
    WorldState& s = ws();
    s.frame_ready = false;
    s.stats = WorldStats{};
    if (!s.map || !frame.view) return;
    const u64 t0 = time_nanoseconds();
    const RenderView& view = *frame.view;

    // Snapshot the frame's dynamic lights (the batch uniforms index them).
    s.light_count = 0;
    if (r_dlights.b() && r_dlights_max.i() > 0) {
        const u32 n = render_dlight_count();
        const DynamicLight* src = render_dlights();
        for (u32 i = 0; i < n && s.light_count < kMaxDynamicLights; ++i) s.lights[s.light_count++] = src[i];
    }
    WorldVisInput in;
    in.eye = view.origin;
    in.frustum = view.frustum;
    in.novis = r_novis.b();
    in.lock = r_lockpvs.b();
    in.lights = s.lights;
    in.light_count = s.light_count;
    in.max_lights_per_batch = static_cast<u32>(r_dlights_max.i() > 0 ? r_dlights_max.i() : 0);
    const u32 count = s.vis.update(in, s.scratch_indices.data(), static_cast<u32>(s.scratch_indices.size()));

    s.ib_buffer = sg_buffer{};
    s.ib_offset = 0;
    if (count > 0) {
        const StreamAlloc a = s.ib.alloc(static_cast<usize>(count) * sizeof(u32), 4);
        if (!a.ptr) {
            log_warn("world: index stream full (%u indices)", count);
            return;
        }
        std::memcpy(a.ptr, s.scratch_indices.data(), static_cast<usize>(count) * sizeof(u32));
        s.ib_buffer = s.ib.flush();
        s.ib_offset = static_cast<i32>(a.offset);
        if (s.ib_buffer.id == SG_INVALID_ID) return;
    }
    s.frame_ready = true;
    s.frame_index = frame.index;

    const WorldVisStats& vs = s.vis.stats();
    WorldStats& st = s.stats;
    st.camera_leaf = vs.camera_leaf;
    st.camera_cluster = vs.camera_cluster;
    st.camera_contents = vs.camera_contents;
    st.draw_all = vs.draw_all;
    st.pvs_leafs = vs.pvs_leafs;
    st.visible_leafs = vs.visible_leafs;
    st.surfaces = vs.visible_faces + vs.model_faces;
    st.opaque_batches = vs.opaque_batches;
    st.alpha_batches = vs.alpha_batches;
    st.sky_faces = vs.sky_faces;
    st.liquid_faces = vs.liquid_faces;
    st.brush_models = vs.models_drawn;
    st.dlights = vs.lights_world;
    st.index_bytes = count * static_cast<u32>(sizeof(u32));
    st.vis_ms = static_cast<f64>(time_nanoseconds() - t0) * 1e-6;
    render_stats().surfaces += st.surfaces;
}

void stage_opaque(const RenderFrame& frame, void* user) {
    GRIM_UNUSED(user);
    WorldState& s = ws();
    if (!frame_drawable(frame)) return;
    const Span<const WorldBatch> batches = s.vis.opaque_batches();
    if (batches.empty()) return;
    const Mat4 identity = Mat4::identity();
    begin_batches(*frame.view, s.pip_opaque);
    for (const WorldBatch& b : batches) draw_batch(frame, b, identity);
}

void stage_alphatest(const RenderFrame& frame, void* user) {
    GRIM_UNUSED(user);
    WorldState& s = ws();
    if (!frame_drawable(frame)) return;
    const Span<const WorldBatch> batches = s.vis.alpha_batches();
    if (batches.empty()) return;
    const Mat4 identity = Mat4::identity();
    begin_batches(*frame.view, s.pip_alpha);
    for (const WorldBatch& b : batches) draw_batch(frame, b, identity);
}

void stage_brush(const RenderFrame& frame, void* user) {
    GRIM_UNUSED(user);
    WorldState& s = ws();
    if (!frame_drawable(frame)) return;
    const Span<const WorldModelDraw> models = s.vis.models();
    if (models.empty()) return;
    const Span<const WorldBatch> batches = s.vis.model_batches();
    // Opaque batches of every model first, then the alpha-tested ones.
    for (int pass = 0; pass < 2; ++pass) {
        const WorldFaceKind kind = pass == 0 ? WorldFaceKind::Opaque : WorldFaceKind::AlphaTest;
        bool begun = false;
        for (const WorldModelDraw& md : models) {
            const Mat4& model = s.vis.model_matrix(md.model);
            bool model_applied = false;
            for (u32 i = 0; i < md.batch_count; ++i) {
                const WorldBatch& b = batches[md.first_batch + i];
                if (s.vis.slot_kind(b.slot) != kind) continue;
                if (!begun) {
                    begin_batches(*frame.view, pass == 0 ? s.pip_opaque : s.pip_alpha);
                    begun = true;
                }
                if (!model_applied) {
                    apply_vs(*frame.view, model, material_uv_offset(b.material, frame.time));
                    model_applied = true;
                }
                draw_batch(frame, b, model);
            }
        }
    }
}

void stage_sky(const RenderFrame& frame, void* user) {
    GRIM_UNUSED(user);
    WorldState& s = ws();
    if (r_skytest.b() && s.map && frame.view) {
        apply_view_rect(*frame.view);
        sky_draw_test_box(*frame.view);
        return;
    }
    if (!frame_drawable(frame) || s.vis.sky_index_count() == 0) return;
    apply_view_rect(*frame.view);
    sky_draw(*frame.view, s.vb.buffer, s.ib_buffer, s.ib_offset, s.vis.sky_first_index(), s.vis.sky_index_count());
    if (sky_loaded()) {
        ++s.stats.batches;
        s.stats.triangles += s.vis.sky_index_count() / 3;
    }
}

void stage_liquid(const RenderFrame& frame, void* user) {
    GRIM_UNUSED(user);
    WorldState& s = ws();
    if (!frame_drawable(frame)) return;
    const Span<const WorldLiquidDraw> liquids = s.vis.liquids();
    if (liquids.empty()) return;
    const RenderView& view = *frame.view;
    sg_apply_pipeline(s.pip_liquid);
    apply_view_rect(view);
    liquid_fs_params_t fs;
    std::memset(&fs, 0, sizeof(fs));
    static_assert(offsetof(liquid_fs_params_t, fog_vol_c) + sizeof(fs.fog_vol_c) - offsetof(liquid_fs_params_t, eye) ==
                      sizeof(FogShaderBlock),
                  "liquid_fs_params fog layout");
    FogShaderBlock fog;
    fog_pack(s.fog, view.origin, r_fog.b(), &fog);
    std::memcpy(fs.eye, &fog, sizeof(fog));
    const auto faces = s.map->faces();
    u32 last_model = ~0u;
    for (const WorldLiquidDraw& ld : liquids) {
        if (ld.index_count == 0) continue;
        const gbsp::Face& face = faces[ld.face];
        const WorldMaterial* m = material_get(face.material);
        if (!m) continue;
        if (ld.model != last_model) {
            liquid_vs_params_t vs{};
            std::memcpy(vs.view_proj, view.view_proj.m, sizeof(vs.view_proj));
            std::memcpy(vs.model, s.vis.model_matrix(ld.model).m, sizeof(vs.model));
            sg_apply_uniforms(UB_liquid_vs_params, SG_RANGE(vs));
            last_model = ld.model;
        }
        sg_bindings bind{};
        bind.vertex_buffers[0] = s.vb.buffer;
        bind.index_buffer = s.ib_buffer;
        bind.index_buffer_offset = s.ib_offset;
        bind.views[VIEW_liquid_albedo] = texture_view(material_albedo(face.material, frame.time));
        const TextureHandle lm = lightmap_page_texture(face.lm_page);
        bind.views[VIEW_liquid_lightmap] = texture_view(lm.valid() ? lm : texture_white());
        bind.samplers[SMP_liquid_smp] = render_sampler(SamplerKind::World);
        bind.samplers[SMP_liquid_lm_smp] = render_sampler(SamplerKind::Lightmap);
        sg_apply_bindings(&bind);

        // Lighting: the face's lightmap when it has one; otherwise a fixed
        // ambient level taken from the light grid at the face centre (so a
        // pool in a dark cellar is not glowing), 1.0 without a grid.
        const bool use_lm = lm.valid() && !r_fullbright.b() && !(m->desc.flags & gbsp::kMatFullbright);
        f32 ambient = 1.0f;
        if (!use_lm && !r_fullbright.b() && s.map->has_light_grid()) {
            const Vec3 c((face.mins[0] + face.maxs[0]) * 0.5f, (face.mins[1] + face.maxs[1]) * 0.5f,
                         (face.mins[2] + face.maxs[2]) * 0.5f);
            const LightSample ls = s.map->sample_light_grid(c + Vec3(0.0f, 0.0f, 8.0f));
            const Vec3 l = ls.ambient + ls.directed * (ls.direction.z > 0.0f ? ls.direction.z : 0.0f);
            const f32 lum = 0.2126f * l.x + 0.7152f * l.y + 0.0722f * l.z;
            ambient = clamp(lum, 0.12f, 2.0f);
        }
        fs.shade[0] = render_inv_gamma();
        fs.shade[1] = use_lm ? 1.0f : 0.0f;
        fs.shade[2] = use_lm ? 0.0f : ambient;
        fs.shade[3] = clamp((m->desc.alpha >= 0.0f ? m->desc.alpha : kDefaultLiquidAlpha) * r_wateralpha.f() /
                                kDefaultLiquidAlpha,
                            0.0f, 1.0f);
        fs.warp[0] = static_cast<f32>(frame.time - static_cast<f64>(static_cast<i64>(frame.time / 1000.0)) * 1000.0);
        fs.warp[1] = kLiquidWarpAmplitude;
        fs.warp[2] = m->desc.warp ? 1.0f : 0.0f;
        fs.warp[3] = r_lightmap.b() ? 1.0f : 0.0f;
        sg_apply_uniforms(UB_liquid_fs_params, SG_RANGE(fs));
        render_draw(static_cast<i32>(ld.first_index), static_cast<i32>(ld.index_count));
        ++s.stats.batches;
        s.stats.triangles += ld.index_count / 3;
    }
}

// Latches the finished frame's statistics (runs after every world stage).
void latch_stats() {
    WorldState& s = ws();
    const LightmapStats& ls = lightmap_stats();
    s.stats.lightstyle_ms = ls.last_update_ms;
    s.stats.lightstyle_max_ms = ls.max_update_ms;
    s.stats.lightstyle_avg_ms = ls.work_frames ? ls.total_update_ms / static_cast<f64>(ls.work_frames) : 0.0;
    s.stats.lightstyle_faces = ls.last_faces;
    s.last_stats = s.stats;
}

void stage_speeds(const RenderFrame& frame, void* user) {
    GRIM_UNUSED(user);
    WorldState& s = ws();
    latch_stats();
    if (r_speeds.i() <= 0 || !s.map) return;
    const WorldStats& st = s.last_stats;
    const LightmapStats& ls = lightmap_stats();
    char lines[8][112];
    u32 n = 0;
    str_format(lines[n++], sizeof(lines[0]), "world %s  leaf %d cluster %d%s  contents 0x%x", s.map->name().data(),
               st.camera_leaf, st.camera_cluster, st.draw_all ? " (novis)" : "", st.camera_contents);
    str_format(lines[n++], sizeof(lines[0]), "leafs %u/%u (pvs %u)  surfs %u  tris %u", st.visible_leafs,
               static_cast<u32>(s.map->leafs().size()), st.pvs_leafs, st.surfaces, st.triangles);
    str_format(lines[n++], sizeof(lines[0]), "batches %u (opaque %u alpha %u)  sky %u  liquid %u  brush %u",
               st.batches, st.opaque_batches, st.alpha_batches, st.sky_faces, st.liquid_faces, st.brush_models);
    str_format(lines[n++], sizeof(lines[0]), "dlights %u/%u  ubo skips %u  index %.1f KB  vis %.3f ms", st.dlights,
               render_dlight_count(), st.uniform_skips, st.index_bytes / 1024.0, st.vis_ms);
    str_format(lines[n++], sizeof(lines[0]), "lightstyles: %u faces %u luxels  last %.3f (cpu %.3f)  avg %.3f  max %.3f ms",
               st.lightstyle_faces, ls.last_luxels, st.lightstyle_ms, ls.last_composite_ms, st.lightstyle_avg_ms,
               st.lightstyle_max_ms);
    str_format(lines[n++], sizeof(lines[0]), "lightmaps %u static + %u dynamic, %.2f MB", ls.static_pages,
               ls.dynamic_pages, static_cast<f64>(ls.gpu_bytes) / (1024.0 * 1024.0));
    const f32 scale = frame.height >= 1000 ? 2.0f : 1.0f;
    const FontHandle font = font_builtin();
    const f32 lh = font_line_height(font, scale);
    f32 width = 0.0f;
    for (u32 i = 0; i < n; ++i) {
        const f32 w = font_text_width(font, lines[i], scale, TEXT_NONE);
        if (w > width) width = w;
    }
    draw2d_set_canvas_native();
    const f32 pad = 4.0f * scale;
    const f32 x = pad * 2.0f;
    const f32 y = static_cast<f32>(frame.height) - lh * static_cast<f32>(n) - pad * 3.0f;
    draw2d_rect(x - pad, y - pad * 0.5f, width + pad * 2.0f, lh * static_cast<f32>(n) + pad, rgba8(0, 0, 0, 170));
    for (u32 i = 0; i < n; ++i) {
        draw2d_text(font, x, y + lh * static_cast<f32>(i), lines[i], i == 0 ? rgba8(140, 220, 255) : rgba8(220, 230, 220),
                    scale, TEXT_NONE);
    }
}

// Sky name for the loaded map: worldspawn / info_map_params "skyname", else
// the sky material's skybox statement, else textures/sky/<material name>.
void choose_sky(const BspMap& map, const EntityList& ents, FixedString<128>* out) {
    out->clear();
    for (const char* cls : {"worldspawn", "info_map_params"}) {
        const i32 e = ents.find_first(cls);
        if (e < 0) continue;
        const std::string_view name = ents.value(static_cast<u32>(e), "skyname");
        if (!name.empty()) {
            out->assign("textures/sky/");
            out->append(name);
            return;
        }
    }
    const auto mats = map.materials();
    for (u32 i = 0; i < mats.size(); ++i) {
        const WorldMaterial* m = material_get(i);
        if (!m || !(m->desc.flags & gbsp::kMatSky)) continue;
        if (!m->desc.skybox.empty()) {
            *out = m->desc.skybox;
            return;
        }
        usize len = 0;
        while (len < sizeof(mats[i].name) && mats[i].name[len]) ++len;
        out->assign("textures/sky/");
        out->append(std::string_view(mats[i].name, len));
        return;
    }
}

}  // namespace

// ---------------------------------------------------------------------------
// Lifetime
// ---------------------------------------------------------------------------

bool world_init() {
    WorldState& s = ws();
    if (s.initialized) return true;
    if (!render_initialized()) {
        log_error("world_init: the renderer is not initialised");
        return false;
    }
    presets_init();
    if (!make_pipelines() || !sky_init()) {
        destroy_pipelines();
        sky_shutdown();
        return false;
    }
    s.stages[0] = render_register_stage("world.lightstyles", kRenderStageUploads, stage_lightstyles, nullptr,
                                        RenderPhase::PrePass);
    s.stages[1] = render_register_stage("world.visibility", kRenderStageUploads + 1, stage_visibility, nullptr,
                                        RenderPhase::PrePass);
    s.stages[2] = render_register_stage("world.opaque", kRenderStageWorldOpaque, stage_opaque, nullptr);
    s.stages[3] = render_register_stage("world.brush", kRenderStageBrushEntities, stage_brush, nullptr);
    s.stages[4] = render_register_stage("world.sky", kRenderStageSky, stage_sky, nullptr);
    s.stages[5] = render_register_stage("world.alphatest", kRenderStageAlphaTest, stage_alphatest, nullptr);
    s.stages[6] = render_register_stage("world.liquid", kRenderStageTranslucent, stage_liquid, nullptr);
    s.stages[7] = render_register_stage("world.speeds", kRenderStageDebugOverlay + 10, stage_speeds, nullptr);
    s.initialized = true;
    return true;
}

void world_shutdown() {
    WorldState& s = ws();
    if (!s.initialized) return;
    world_unload();
    for (RenderStageId& id : s.stages) {
        if (id) render_unregister_stage(id);
        id = 0;
    }
    destroy_pipelines();
    sky_shutdown();
    s.initialized = false;
}

bool world_initialized() { return ws().initialized; }

Status world_load(const BspMap& map) {
    WorldState& s = ws();
    if (!s.initialized && !world_init()) return make_error(ErrorCode::InvalidArgument, "world: renderer not initialised");
    world_unload();
    if (!map.loaded()) return make_error(ErrorCode::InvalidArgument, "world: map not loaded");
    const u64 t0 = time_nanoseconds();

    if (Status st = s.entities.parse(map.entities_text(), MemTag::Map); !st) {
        log_warn("world: %s (entities ignored)", st.error().message);
        s.entities.clear();
    }
    if (Status st = render_lightstyles_load("defs/lightstyles.gdf"); !st) {
        log_warn("world: %s (default light styles)", st.error().message);
    }
    if (Status st = materials_load(map); !st) {
        world_unload();
        return st;
    }
    s.material_flags.resize(map.materials().size());
    for (u32 i = 0; i < s.material_flags.size(); ++i) s.material_flags[i] = material_flags(i);

    if (Status st = lightmaps_load(map); !st) {
        world_unload();
        return st;
    }
    if (Status st = s.vis.init(map, s.material_flags.span(), MemTag::Map); !st) {
        world_unload();
        return st;
    }
    // One static vertex buffer for every face of every model.
    const auto verts = map.vertices();
    if (!verts.empty()) {
        s.vb = gpu_buffer_create(BufferKind::Vertex, verts.data(), verts.size_bytes(), "world.vb");
        if (!s.vb.valid()) {
            world_unload();
            return make_error(ErrorCode::OutOfMemory, "world: cannot create the vertex buffer");
        }
    }
    const u32 max_indices = s.vis.max_indices();
    if (max_indices > 0) {
        s.scratch_indices.resize(max_indices);
        if (!s.ib.init(BufferKind::Index, static_cast<usize>(max_indices) * sizeof(u32), "world.ib")) {
            world_unload();
            return make_error(ErrorCode::OutOfMemory, "world: cannot create the index stream");
        }
    }
    fog_parse(s.entities, &map, &s.fog);
    for (u32 i = 0; i < s.fog.volumes.size(); ++i) s.vis.set_model_visible(s.fog.volumes[i].model, false);
    FixedString<128> sky;
    choose_sky(map, s.entities, &sky);
    if (!sky.empty()) sky_load(sky.view());
    s.map = &map;
    s.frame_ready = false;
    s.stats = WorldStats{};
    s.last_stats = WorldStats{};

    const LightmapStats& ls = lightmap_stats();
    log_info("world: %.*s loaded in %.1f ms: %zu faces, %zu vertices (%.2f MB), %u slots, lightmaps %u+%u pages "
             "(%.2f MB), %u dynamic faces, fog %s, sky %s",
             static_cast<int>(map.name().size()), map.name().data(),
             static_cast<f64>(time_nanoseconds() - t0) * 1e-6, map.faces().size(), verts.size(),
             static_cast<f64>(verts.size_bytes()) / (1024.0 * 1024.0), s.vis.slot_count(), ls.static_pages,
             ls.dynamic_pages, static_cast<f64>(ls.gpu_bytes) / (1024.0 * 1024.0), ls.dynamic_faces,
             s.fog.linear ? "linear" : "none", sky_loaded() ? sky_name().data() : "none");
    return {};
}

void world_unload() {
    WorldState& s = ws();
    sky_unload();
    s.vis.shutdown();
    lightmaps_unload();
    materials_unload();
    if (s.ib.initialized()) s.ib.shutdown();
    gpu_buffer_destroy(&s.vb);
    s.scratch_indices.reset();
    s.material_flags.reset();
    s.entities.clear();
    s.fog = WorldFog{};
    s.map = nullptr;
    s.frame_ready = false;
    s.light_count = 0;
}

bool world_loaded() { return ws().map != nullptr; }
const BspMap* world_map() { return ws().map; }
const EntityList* world_entities() { return ws().map ? &ws().entities : nullptr; }

void world_set_model_transform(u32 model, Vec3 offset, f32 yaw_deg) { ws().vis.set_model_transform(model, offset, yaw_deg); }
void world_set_model_visible(u32 model, bool visible) { ws().vis.set_model_visible(model, visible); }
bool world_model_visible(u32 model) { return ws().vis.model_visible(model); }
Mat4 world_model_matrix(u32 model) { return ws().vis.model_matrix(model); }

u32 world_camera_contents() {
    const WorldState& s = ws();
    return s.map ? s.vis.stats().camera_contents : static_cast<u32>(gbsp::kContentsSolid);
}

i32 world_camera_leaf() { return ws().map ? ws().vis.stats().camera_leaf : -1; }
bool world_leaf_visible(i32 leaf) { return ws().map && ws().vis.leaf_visible(leaf); }

bool world_bounds_potentially_visible(const Bounds& bounds) {
    const WorldState& s = ws();
    if (!s.map) return true;
    const WorldVisStats& st = s.vis.stats();
    if (st.draw_all || st.camera_cluster < 0) return true;
    return s.map->bounds_visible_from(st.camera_cluster, bounds);
}

const WorldFog& world_fog() { return ws().fog; }
const WorldStats& world_stats() { return ws().last_stats; }

namespace {

// One machine-readable line with the last frame's culling counters (render
// tests compare PVS against r_novis 1, tests/render/README.md). Keys are
// stable: add new ones at the end.
void cmd_world_stats(const CmdArgs& args) {
    GRIM_UNUSED(args);
    if (!world_loaded()) {
        log_info("world_stats: no map loaded");
        return;
    }
    const WorldStats& st = world_stats();
    log_info(
        "world_stats: leaf %d cluster %d draw_all %d pvs_leafs %u visible_leafs %u surfaces %u triangles %u "
        "batches %u sky_faces %u liquid_faces %u brush_models %u dlights %u",
        st.camera_leaf, st.camera_cluster, st.draw_all ? 1 : 0, st.pvs_leafs, st.visible_leafs, st.surfaces,
        st.triangles, st.batches, st.sky_faces, st.liquid_faces, st.brush_models, st.dlights);
}

ConCommand g_world_stats_cmd("world_stats", cmd_world_stats,
                             "Prints the world culling statistics of the last frame (leafs, surfaces, triangles)");

}  // namespace

}  // namespace grim
