// Model renderer: cache, GPU upload, per-frame instances, lighting, LOD,
// props instancing and the viewmodel (see model.h).
#include "engine/render/model.h"

#include <cmath>
#include <cstddef>
#include <cstring>

#include "engine/core/array.h"
#include "engine/core/log.h"
#include "engine/core/memory.h"
#include "engine/core/profile.h"
#include "engine/core/string_util.h"
#include "engine/render/buffer.h"
#include "engine/render/model_internal.h"
#include "engine/render/render.h"
#include "engine/render/scene.h"
#include "engine/render/scene_internal.h"
#include "engine/render/shaders_gen/model.glsl.h"
#include "engine/render/texture.h"
#include "engine/render/view.h"

namespace grim {
namespace {

using model_detail::MeshRange;

// Team colours are authored as light grey (~196) in the albedo; scaling the
// tint by 255/196 makes the masked region read as the team colour itself.
constexpr f32 kTeamAlbedoScale = 255.0f / 196.0f;
constexpr f32 kSelfIllumScale = 1.25f;
constexpr f32 kSpecularStrength = 0.6f;
constexpr f32 kSpecularExponent = 24.0f;
// Beyond this distance the rim exponent shrinks with 1 / distance (never
// under kRimMinExponent), so the edge covers about as many pixels far away
// as near: a rim that reads at 350 units still reads at 900.
constexpr f32 kRimFullDistance = 400.0f;
constexpr f32 kRimMinExponent = 1.0f;

struct MeshGpu {
    MeshRange range;
    TextureHandle albedo;
    TextureHandle mp;
};

struct ModelEntry {
    char name[96] = {};
    u32 refcount = 0;
    u32 generation = 0;
    bool used = false;
    bool placeholder = false;
    Model model;
    GpuBuffer vb;
    GpuBuffer ib;
    bool index32 = false;
    Array<MeshGpu> meshes{MemTag::Models};
    Array<MeshRange> ranges{MemTag::Models};  // same order as meshes (shadow casters)
    u32 lod_count = 0;
    u32 lod_first[gmdl::kMaxLods] = {};
    u32 lod_meshes[gmdl::kMaxLods] = {};
    u32 lod_tris[gmdl::kMaxLods] = {};
    Vec4 pos_scale;
    Vec4 pos_offset;
    Vec4 uv_xform;
};

enum ProgramIndex : u32 { kProgSkinVl, kProgSkinPl, kProgInstVl, kProgInstPl, kProgCount };
enum PipeVariant : u32 { kVarOpaque, kVarOpaqueMirror, kVarBlend, kVarBlendMirror, kVarCount };

struct InstanceRec {
    u32 entry;
    u32 flags;
    Mat4 transform;
    Vec4 team;
    Vec3 rim;  // rim light colour (0 = none)
    Vec3 light_origin;
    f32 alpha;
    f32 lod_bias;
    i32 force_lod;
    u32 skin_offset;  // into the frame skin pool (rows), ~0 = identity
    // prepared
    bool visible;
    bool mirrored;
    u32 lod;
    Bounds world_bounds;
    LightSample light;
    u32 dlight_count;
    u32 dlights[kMaxModelDlights];
};

struct ModelState {
    bool initialized = false;
    ModelEntry* entries = nullptr;  // kMaxModelCacheEntries
    u32 next_generation = 1;
    sg_shader shaders[kProgCount] = {};
    sg_pipeline pipelines[kProgCount][kVarCount] = {};
    StreamBuffer instance_stream;
    // Frame data
    InstanceRec* instances = nullptr;  // kMaxModelInstancesPerFrame
    u32 instance_count = 0;
    Vec4* skin_rows = nullptr;  // kMaxSkinnedInstancesPerFrame * 144
    u32 skinned_count = 0;
    u64 frame = ~0ull;
    u64 prepared_frame = ~0ull;
    model_detail::ShadowCaster* casters = nullptr;  // kMaxModelInstancesPerFrame
    u32 caster_count = 0;
    Vec4 identity_rows[kMaxBones * 3];
    RenderStageId stage_props = 0;
    RenderStageId stage_models = 0;
    RenderStageId stage_translucent = 0;
    RenderStageId stage_viewmodel = 0;
    bool logged_full = false;
};

ModelState& ms() {
    static ModelState s;
    return s;
}

// ---------------------------------------------------------------------------
// Names and the placeholder model
// ---------------------------------------------------------------------------

// "models/props/barrel.gltf" / "props/barrel" / "props/barrel.gmdl" -> "props/barrel".
void normalize_name(std::string_view in, char* out, usize cap) {
    while (!in.empty() && (in.front() == '/' || in.front() == '\\')) in.remove_prefix(1);
    if (str_starts_with(in, "models/")) in.remove_prefix(7);
    for (std::string_view ext :
         {std::string_view(".gmdl"), std::string_view(".gltf"), std::string_view(".glb"), std::string_view(".gqc")}) {
        if (in.size() > ext.size() && str_iequal(in.substr(in.size() - ext.size()), ext)) {
            in.remove_suffix(ext.size());
            break;
        }
    }
    str_copy(out, cap, in);
    for (usize i = 0; out[i]; ++i) {
        if (out[i] == '\\') out[i] = '/';
        if (out[i] >= 'A' && out[i] <= 'Z') out[i] = static_cast<char>(out[i] - 'A' + 'a');
    }
}

// A 16-unit rigid cube with one mesh, built as a .gmdl image so it takes the
// same validated load path as real models.
void build_placeholder_gmdl(Array<u8>& out) {
    gmdl::Header h{};
    h.magic = gmdl::kMagic;
    h.version = gmdl::kVersion;
    h.num_vertices = 24;
    h.num_indices = 36;
    h.index_size = 2;
    h.num_meshes = 1;
    h.num_lods = 1;
    const u32 ofs_v = static_cast<u32>(align_up(sizeof(gmdl::Header), 16));
    const u32 ofs_i = static_cast<u32>(align_up(ofs_v + sizeof(gmdl::Vertex) * 24, 16));
    const u32 ofs_m = static_cast<u32>(align_up(ofs_i + 2 * 36, 16));
    const u32 ofs_l = static_cast<u32>(align_up(ofs_m + sizeof(gmdl::Mesh), 16));
    const u32 end = static_cast<u32>(align_up(ofs_l + sizeof(gmdl::Lod), 16));
    h.ofs_vertices = ofs_v;
    h.ofs_indices = ofs_i;
    h.ofs_meshes = ofs_m;
    h.ofs_lods = ofs_l;
    h.ofs_bones = h.ofs_anims = h.ofs_anim_data = h.ofs_hitboxes = h.ofs_attachments = h.ofs_events = end;
    for (int i = 0; i < 3; ++i) {
        h.bounds_min[i] = i == 2 ? 0.0f : -8.0f;
        h.bounds_max[i] = i == 2 ? 16.0f : 8.0f;
        h.pos_scale[i] = 16.0f;
        h.pos_offset[i] = i == 2 ? 0.0f : -8.0f;
    }
    h.uv_scale[0] = h.uv_scale[1] = 1.0f;
    out.clear();
    out.resize(end);
    std::memset(out.data(), 0, end);
    std::memcpy(out.data(), &h, sizeof(h));
    gmdl::Vertex* v = reinterpret_cast<gmdl::Vertex*>(out.data() + ofs_v);
    u16* idx = reinterpret_cast<u16*>(out.data() + ofs_i);
    // Six faces: normal axis, sign; corners in CCW order seen from outside.
    static const i32 kFaces[6][4][3] = {
        {{1, 0, 0}, {1, 1, 0}, {1, 1, 1}, {1, 0, 1}},  // +X
        {{0, 1, 0}, {0, 0, 0}, {0, 0, 1}, {0, 1, 1}},  // -X
        {{1, 1, 0}, {0, 1, 0}, {0, 1, 1}, {1, 1, 1}},  // +Y
        {{0, 0, 0}, {1, 0, 0}, {1, 0, 1}, {0, 0, 1}},  // -Y
        {{0, 0, 1}, {1, 0, 1}, {1, 1, 1}, {0, 1, 1}},  // +Z
        {{0, 1, 0}, {1, 1, 0}, {1, 0, 0}, {0, 0, 0}},  // -Z
    };
    static const i16 kOct[6][2] = {{32767, 0}, {-32767, 0}, {0, 32767}, {0, -32767}, {0, 0}, {32767, 32767}};
    for (u32 f = 0; f < 6; ++f) {
        for (u32 c = 0; c < 4; ++c) {
            gmdl::Vertex& vx = v[f * 4 + c];
            for (int a = 0; a < 3; ++a) vx.pos[a] = kFaces[f][c][a] ? 65535 : 0;
            vx.normal_oct[0] = kOct[f][0];
            vx.normal_oct[1] = kOct[f][1];
            vx.uv[0] = (c == 1 || c == 2) ? 65535 : 0;
            vx.uv[1] = (c >= 2) ? 0 : 65535;
            vx.weights[0] = 255;
        }
        const u16 b = static_cast<u16>(f * 4);
        const u16 tri[6] = {b, static_cast<u16>(b + 1), static_cast<u16>(b + 2),
                            b, static_cast<u16>(b + 2), static_cast<u16>(b + 3)};
        std::memcpy(idx + f * 6, tri, sizeof(tri));
    }
    gmdl::Mesh mesh{};
    mesh.num_indices = 36;
    mesh.num_vertices = 24;
    str_copy(mesh.material, sizeof(mesh.material), "placeholder");
    std::memcpy(out.data() + ofs_m, &mesh, sizeof(mesh));
    gmdl::Lod lod{};
    lod.num_meshes = 1;
    std::memcpy(out.data() + ofs_l, &lod, sizeof(lod));
}

// ---------------------------------------------------------------------------
// Upload
// ---------------------------------------------------------------------------

void load_material(const char* material, MeshGpu* mesh) {
    if (!material[0] || str_equal(material, "placeholder") || str_equal(material, "default")) {
        // No texture: texture_view() of an invalid handle is the checker.
        mesh->albedo = TextureHandle{};
        mesh->mp = TextureHandle{};
        return;
    }
    char path[160];
    if (str_starts_with(material, "textures/")) {
        str_copy(path, sizeof(path), material);
    } else {
        str_format(path, sizeof(path), "textures/%s", material);
    }
    mesh->albedo = texture_load(path, TEX_NONE, MemTag::Models);
    char mp_path[176];
    str_format(mp_path, sizeof(mp_path), "%s_mp", path);
    // The multipurpose map is optional (most placeholder art has none).
    mesh->mp = texture_load(mp_path, TEX_OPTIONAL | TEX_LINEAR_DATA, MemTag::Models);
}

bool upload_entry(ModelEntry& e) {
    const Model& m = e.model;
    if (!m.has_geometry() || m.vertex_count() == 0 || m.index_count() == 0) return false;
    // Vertices are uploaded raw (decoded in the vertex shader).
    e.vb = gpu_buffer_create(BufferKind::Vertex, m.vertices().data(), m.vertices().size_bytes(), "model.vb",
                             MemTag::Models);
    // Indices are rebased (mesh base_vertex added) so draws need no base vertex.
    // Always 32-bit: one pipeline set serves every model (index memory is small).
    e.index32 = true;
    const u32 n = m.index_count();
    Array<u8> idx(MemTag::Temp);
    idx.resize(static_cast<usize>(n) * (e.index32 ? 4u : 2u));
    for (u32 mi = 0; mi < m.mesh_count(); ++mi) {
        const gmdl::Mesh& mesh = m.mesh(mi);
        for (u32 i = 0; i < mesh.num_indices; ++i) {
            const u32 k = mesh.first_index + i;
            const u32 v = m.index(k) + mesh.base_vertex;
            if (e.index32) {
                std::memcpy(idx.data() + static_cast<usize>(k) * 4, &v, 4);
            } else {
                const u16 v16 = static_cast<u16>(v);
                std::memcpy(idx.data() + static_cast<usize>(k) * 2, &v16, 2);
            }
        }
    }
    e.ib = gpu_buffer_create(BufferKind::Index, idx.data(), idx.size_bytes(), "model.ib", MemTag::Models);
    if (!e.vb.valid() || !e.ib.valid()) return false;
    e.meshes.resize(m.mesh_count());
    e.ranges.resize(m.mesh_count());
    for (u32 mi = 0; mi < m.mesh_count(); ++mi) {
        const gmdl::Mesh& mesh = m.mesh(mi);
        MeshGpu& g = e.meshes[mi];
        g.range.first_index = mesh.first_index;
        g.range.index_count = mesh.num_indices;
        e.ranges[mi] = g.range;
        load_material(mesh.material, &g);
    }
    e.lod_count = m.lod_count() < gmdl::kMaxLods ? m.lod_count() : gmdl::kMaxLods;
    for (u32 l = 0; l < e.lod_count; ++l) {
        e.lod_first[l] = m.lod(l).first_mesh;
        e.lod_meshes[l] = m.lod(l).num_meshes;
        u32 tris = 0;
        for (u32 k = 0; k < e.lod_meshes[l]; ++k) tris += m.mesh(e.lod_first[l] + k).num_indices / 3;
        e.lod_tris[l] = tris;
    }
    const ModelQuantization q = m.quantization();
    e.pos_scale = Vec4(q.pos_scale, 0.0f);
    e.pos_offset = Vec4(q.pos_offset, 0.0f);
    e.uv_xform = Vec4(q.uv_scale.x, q.uv_scale.y, q.uv_offset.x, q.uv_offset.y);
    return true;
}

void destroy_entry(ModelEntry& e) {
    for (MeshGpu& g : e.meshes) {
        if (g.albedo.valid()) texture_release(g.albedo);
        if (g.mp.valid()) texture_release(g.mp);
    }
    e.meshes.reset();
    e.ranges.reset();
    gpu_buffer_destroy(&e.vb);
    gpu_buffer_destroy(&e.ib);
    e.model.reset();
    e.used = false;
    e.refcount = 0;
    e.generation = 0;
    e.name[0] = 0;
}

ModelEntry* entry_of(ModelHandle h) {
    ModelState& s = ms();
    if (!s.entries || !h.valid() || h.index >= kMaxModelCacheEntries) return nullptr;
    ModelEntry& e = s.entries[h.index];
    return (e.used && e.generation == h.generation) ? &e : nullptr;
}

// ---------------------------------------------------------------------------
// Frame preparation
// ---------------------------------------------------------------------------

void reset_frame_if_needed() {
    ModelState& s = ms();
    const u64 f = render_frame_index();
    if (s.frame != f) {
        s.frame = f;
        s.instance_count = 0;
        s.skinned_count = 0;
        s.caster_count = 0;
    }
}

void world_rows(const Mat4& m, Vec4 rows[3]) {
    for (int r = 0; r < 3; ++r) rows[r] = Vec4(m.at(r, 0), m.at(r, 1), m.at(r, 2), m.at(r, 3));
}

f32 det3(const Mat4& m) { return determinant(m.upper3x3()); }

void prepare(const RenderFrame& frame) {
    ModelState& s = ms();
    if (s.prepared_frame == frame.index) return;
    s.prepared_frame = frame.index;
    s.caster_count = 0;
    if (s.frame != frame.index || !frame.view) {
        s.instance_count = 0;
        return;
    }
    const RenderView& view = *frame.view;
    const f32 tan_half = std::tan(view.fov_y_deg * 0.5f * kDegToRad);
    const u32 max_dl = render_scene_model_dlights();
    const DynamicLight* lights = render_dlights();
    const u32 light_count = render_dlight_count();
    const ShadowMode shadow_mode = render_scene_shadow_mode();
    SceneStats& st = scene_detail::stats();
    for (u32 i = 0; i < s.instance_count; ++i) {
        InstanceRec& r = s.instances[i];
        ModelEntry& e = s.entries[r.entry];
        r.world_bounds = transform_bounds(r.transform, e.model.bounds());
        r.mirrored = det3(r.transform) < 0.0f;
        const bool vm = (r.flags & MODEL_VIEWMODEL) != 0;
        r.visible = vm || (r.flags & MODEL_NO_CULL) || view.frustum.test_bounds(r.world_bounds);
        if (!r.visible) {
            ++st.culled;
            continue;
        }
        // LOD by projected height.
        if (r.force_lod >= 0) {
            r.lod = static_cast<u32>(r.force_lod);
        } else if (vm || e.lod_count <= 1) {
            r.lod = 0;
        } else {
            const Vec3 c = r.world_bounds.center();
            const f32 dist = length(c - view.origin);
            const f32 frac = model_screen_fraction(r.world_bounds.size().z, dist, tan_half);
            r.lod = model_select_lod(e.model, frac, r.lod_bias, r_model_lod_scale.f(), r_model_lod_bias.i());
        }
        if (e.lod_count == 0) r.lod = 0;
        else if (r.lod >= e.lod_count) r.lod = e.lod_count - 1;
        // Light.
        Vec3 lp = r.world_bounds.center();
        if (r.flags & MODEL_LIGHT_ORIGIN) lp = r.light_origin;
        else if (vm) lp = view.origin;
        r.light = render_scene_light_at(lp);
        r.dlight_count = 0;
        if (!(r.flags & (MODEL_NO_DLIGHTS | MODEL_FULLBRIGHT)) && max_dl > 0 && light_count > 0) {
            r.dlight_count = model_pick_dlights(lights, light_count, r.world_bounds, max_dl, vm, view.origin, r.dlights,
                                                render_scene_visible);
        }
        // Shadow caster.
        if (shadow_mode != ShadowMode::Off && !vm && !(r.flags & (MODEL_NO_SHADOW | MODEL_PROP)) && r.alpha > 0.0f &&
            e.lod_count > 0) {
            model_detail::ShadowCaster& c = s.casters[s.caster_count++];
            c.vertex_buffer = e.vb.buffer;
            c.index_buffer = e.ib.buffer;
            c.index32 = e.index32;
            // One LOD coarser than the drawn one: a projected shadow shows no detail, and LOD 0
            // of a character carries the outline shell, which would double its cost (D-36).
            const u32 shadow_lod = r.lod + 1 < e.lod_count ? r.lod + 1 : r.lod;
            c.meshes = e.ranges.data() + e.lod_first[shadow_lod];
            c.mesh_count = e.lod_meshes[shadow_lod];
            world_rows(r.transform, c.world);
            c.pos_scale = e.pos_scale;
            c.pos_offset = e.pos_offset;
            c.bones = r.skin_offset != ~0u ? s.skin_rows + r.skin_offset : s.identity_rows;
            c.origin = r.transform.translation_part();
            const Vec3 ext = r.world_bounds.extents();
            c.radius = max(ext.x, ext.y);
            c.light_dir = r.light.direction;
            c.mirrored = r.mirrored;
        }
    }
}

// ---------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------

// Uniform slot of the dynamic-light block: the vertex stage in per-vertex
// programs, the fragment stage in per-pixel ones. sokol-shdc currently gives
// both slot 2, so `pl ? fs : vs` would be an identical-branch conditional.
int dlight_uniform_slot(bool per_pixel) {
    constexpr int kSlots[2] = {UB_model_vs_dlights, UB_model_fs_dlights};
    return kSlots[per_pixel ? 1 : 0];
}

void fill_dlights(const InstanceRec& r, Vec3 eye, model_vs_dlights_t* out) {
    std::memset(out, 0, sizeof(*out));
    const DynamicLight* lights = render_dlights();
    const u32 n = render_dlight_count();
    u32 k = 0;
    for (u32 i = 0; i < r.dlight_count && k < 8; ++i) {
        if (r.dlights[i] >= n) continue;
        const DynamicLight& l = lights[r.dlights[i]];
        out->dl_pos[k][0] = l.origin.x;
        out->dl_pos[k][1] = l.origin.y;
        out->dl_pos[k][2] = l.origin.z;
        out->dl_pos[k][3] = l.radius;
        out->dl_color[k][0] = l.color.x;
        out->dl_color[k][1] = l.color.y;
        out->dl_color[k][2] = l.color.z;
        ++k;
    }
    out->dl_info[0] = static_cast<f32>(k);
    out->eye_pos[0] = eye.x;
    out->eye_pos[1] = eye.y;
    out->eye_pos[2] = eye.z;
    out->eye_pos[3] = model_rim_exponent(r_character_rim_exponent.f(), length(r.world_bounds.center() - eye));
}

void fill_fs_params(const InstanceRec& r, ModelLighting lighting, model_fs_params_t* fs) {
    std::memset(fs, 0, sizeof(*fs));
    if (r.team.w > 0.0f) {
        fs->team[0] = r.team.x * kTeamAlbedoScale;
        fs->team[1] = r.team.y * kTeamAlbedoScale;
        fs->team[2] = r.team.z * kTeamAlbedoScale;
        fs->team[3] = 1.0f;
    }
    fs->params[0] = render_inv_gamma();
    fs->params[1] = clamp(r.alpha, 0.0f, 1.0f);
    fs->params[2] = (r.flags & MODEL_FULLBRIGHT) ? 1.0f : 0.0f;
    fs->params[3] = kSelfIllumScale;
    if (lighting == ModelLighting::PerPixelSpecular) {
        fs->spec[0] = kSpecularStrength;
        fs->spec[1] = kSpecularExponent;
    }
    const f32 rim = r_character_rim.f();
    fs->look[0] = r.rim.x * rim;
    fs->look[1] = r.rim.y * rim;
    fs->look[2] = r.rim.z * rim;
    fs->look[3] = (r.flags & MODEL_MIN_LIGHT) ? r_character_light_floor.f() : 0.0f;
}

void bind_mesh(const ModelEntry& e, const MeshGpu& g, sg_buffer inst_buffer, u32 inst_offset) {
    sg_bindings b{};
    b.vertex_buffers[0] = e.vb.buffer;
    if (inst_buffer.id != SG_INVALID_ID) {
        b.vertex_buffers[1] = inst_buffer;
        b.vertex_buffer_offsets[1] = static_cast<int>(inst_offset);
    }
    b.index_buffer = e.ib.buffer;
    b.views[VIEW_model_albedo] = texture_view(g.albedo);
    b.views[VIEW_model_mp] = texture_view(g.mp.valid() ? g.mp : texture_black());
    b.samplers[SMP_model_smp] = render_sampler(SamplerKind::World);
    sg_apply_bindings(&b);
}

enum class DrawPass : u8 { Opaque, Translucent, Viewmodel };

// Draws one skinned/rigid instance with the given view-projection.
void draw_instance(const InstanceRec& r, const Mat4& view_proj, Vec3 eye, DrawPass pass, ModelLighting lighting,
                   u32* current_pipe) {
    ModelState& s = ms();
    const ModelEntry& e = s.entries[r.entry];
    if (e.lod_count == 0) return;
    const bool pl = lighting != ModelLighting::PerVertex;
    const u32 prog = pl ? kProgSkinPl : kProgSkinVl;
    u32 var = pass == DrawPass::Translucent ? kVarBlend : kVarOpaque;
    if (r.mirrored) var += 1;
    const u32 pipe = prog * kVarCount + var;
    if (*current_pipe != pipe) {
        sg_apply_pipeline(s.pipelines[prog][var]);
        *current_pipe = pipe;
    }
    model_vs_params_t vs{};
    std::memcpy(vs.view_proj, view_proj.m, sizeof(vs.view_proj));
    Vec4 rows[3];
    world_rows(r.transform, rows);
    std::memcpy(vs.world, rows, sizeof(vs.world));
    std::memcpy(vs.pos_scale, &e.pos_scale, sizeof(vs.pos_scale));
    std::memcpy(vs.pos_offset, &e.pos_offset, sizeof(vs.pos_offset));
    std::memcpy(vs.uv_xform, &e.uv_xform, sizeof(vs.uv_xform));
    const bool fullbright = (r.flags & MODEL_FULLBRIGHT) != 0;
    const Vec3 amb = fullbright ? Vec3(1.0f) : r.light.ambient;
    const Vec3 dir = fullbright ? Vec3() : r.light.directed;
    vs.ambient[0] = amb.x;
    vs.ambient[1] = amb.y;
    vs.ambient[2] = amb.z;
    vs.directed[0] = dir.x;
    vs.directed[1] = dir.y;
    vs.directed[2] = dir.z;
    vs.light_dir[0] = r.light.direction.x;
    vs.light_dir[1] = r.light.direction.y;
    vs.light_dir[2] = r.light.direction.z;
    sg_apply_uniforms(UB_model_vs_params, sg_range{&vs, sizeof(vs)});
    const Vec4* bones = r.skin_offset != ~0u ? s.skin_rows + r.skin_offset : s.identity_rows;
    sg_apply_uniforms(UB_model_vs_bones, sg_range{bones, sizeof(model_vs_bones_t)});
    model_vs_dlights_t dl;
    fill_dlights(r, eye, &dl);
    static_assert(sizeof(model_vs_dlights_t) == sizeof(model_fs_dlights_t), "dlight blocks share a layout");
    sg_apply_uniforms(dlight_uniform_slot(pl), sg_range{&dl, sizeof(dl)});
    model_fs_params_t fs;
    fill_fs_params(r, lighting, &fs);
    sg_apply_uniforms(UB_model_fs_params, sg_range{&fs, sizeof(fs)});
    SceneStats& st = scene_detail::stats();
    for (u32 k = 0; k < e.lod_meshes[r.lod]; ++k) {
        const MeshGpu& g = e.meshes[e.lod_first[r.lod] + k];
        if (g.range.index_count == 0) continue;
        bind_mesh(e, g, sg_buffer{}, 0);
        render_draw(static_cast<i32>(g.range.first_index), static_cast<i32>(g.range.index_count));
        ++st.model_draws;
    }
    st.model_tris += e.lod_tris[r.lod];
    ++st.models;
}

void apply_viewport(const RenderView& view) {
    if (view.pixels.width > 0 && view.pixels.height > 0) {
        sg_apply_viewport(view.pixels.x, view.pixels.y, view.pixels.width, view.pixels.height, true);
        sg_apply_scissor_rect(view.pixels.x, view.pixels.y, view.pixels.width, view.pixels.height, true);
    }
}

// CPU time of the opaque model stage per frame (culling, LOD, lighting, dynamic light picking,
// uniform upload and submission).
ProfileCounter g_counter_models("render.models");

void stage_models(const RenderFrame& frame, void* user) {
    GRIM_UNUSED(user);
    ModelState& s = ms();
    if (!frame.view || !r_drawmodels.b()) return;
    GRIM_PROFILE_COUNTER(g_counter_models);
    prepare(frame);
    const RenderView& view = *frame.view;
    apply_viewport(view);
    const ModelLighting lighting = render_scene_model_lighting();
    Mat4 hack_vp;
    bool hack_ready = false;
    u32 pipe = ~0u;
    for (u32 i = 0; i < s.instance_count; ++i) {
        const InstanceRec& r = s.instances[i];
        if (!r.visible || (r.flags & (MODEL_VIEWMODEL | MODEL_PROP)) || r.alpha < 1.0f) continue;
        if (r.flags & MODEL_DEPTH_HACK) {
            if (!hack_ready) {
                hack_vp = render_compress_depth(view.proj, kViewmodelDepthFraction, view.depth_zero_to_one) * view.view;
                hack_ready = true;
            }
            draw_instance(r, hack_vp, view.origin, DrawPass::Opaque, lighting, &pipe);
        } else {
            draw_instance(r, view.view_proj, view.origin, DrawPass::Opaque, lighting, &pipe);
        }
    }
}

void stage_translucent(const RenderFrame& frame, void* user) {
    GRIM_UNUSED(user);
    ModelState& s = ms();
    if (!frame.view || !r_drawmodels.b()) return;
    prepare(frame);
    const RenderView& view = *frame.view;
    // Back to front (insertion sort over the few translucent instances).
    u32 order[64];
    f32 dist[64];
    u32 n = 0;
    for (u32 i = 0; i < s.instance_count && n < 64; ++i) {
        const InstanceRec& r = s.instances[i];
        if (!r.visible || (r.flags & MODEL_VIEWMODEL) || !(r.alpha < 1.0f) || r.alpha <= 0.0f) continue;
        const f32 d = length_sq(r.world_bounds.center() - view.origin);
        u32 k = n++;
        while (k > 0 && dist[k - 1] < d) {
            order[k] = order[k - 1];
            dist[k] = dist[k - 1];
            --k;
        }
        order[k] = i;
        dist[k] = d;
    }
    if (n == 0) return;
    apply_viewport(view);
    const ModelLighting lighting = render_scene_model_lighting();
    u32 pipe = ~0u;
    for (u32 k = 0; k < n; ++k) {
        draw_instance(s.instances[order[k]], view.view_proj, view.origin, DrawPass::Translucent, lighting, &pipe);
    }
}

void stage_viewmodel(const RenderFrame& frame, void* user) {
    GRIM_UNUSED(user);
    ModelState& s = ms();
    if (!frame.view || !r_drawmodels.b()) return;
    prepare(frame);
    const RenderView& view = *frame.view;
    bool any = false;
    for (u32 i = 0; i < s.instance_count && !any; ++i) any = (s.instances[i].flags & MODEL_VIEWMODEL) != 0;
    if (!any) return;
    apply_viewport(view);
    const Mat4 vp = render_viewmodel_projection(view, viewmodel_fov.f()) * view.view;
    const ModelLighting lighting = render_scene_model_lighting();
    u32 pipe = ~0u;
    for (u32 i = 0; i < s.instance_count; ++i) {
        const InstanceRec& r = s.instances[i];
        if (!(r.flags & MODEL_VIEWMODEL)) continue;
        draw_instance(r, vp, view.origin, r.alpha < 1.0f ? DrawPass::Translucent : DrawPass::Viewmodel, lighting,
                      &pipe);
    }
}

// Instanced props: grouped by (model, LOD, mirrored); one draw per mesh and group.
struct PropInstanceData {
    f32 world[3][4];
    f32 ambient[4];
    f32 directed[4];
    f32 dir[4];
};
static_assert(sizeof(PropInstanceData) == 96, "prop instance layout");

void stage_props(const RenderFrame& frame, void* user) {
    GRIM_UNUSED(user);
    ModelState& s = ms();
    if (!frame.view || !r_drawmodels.b()) return;
    prepare(frame);
    const RenderView& view = *frame.view;
    // Collect visible opaque props.
    u32 count = 0;
    for (u32 i = 0; i < s.instance_count; ++i) {
        const InstanceRec& r = s.instances[i];
        if (r.visible && (r.flags & MODEL_PROP) && !(r.flags & MODEL_VIEWMODEL) && r.alpha >= 1.0f) ++count;
    }
    if (count == 0) return;
    const StreamAlloc a = s.instance_stream.alloc(sizeof(PropInstanceData) * count, 16);
    if (!a.ptr) return;
    PropInstanceData* data = static_cast<PropInstanceData*>(a.ptr);
    // Group: write instances group by group (selection sort over keys; prop
    // counts are small and this avoids any allocation).
    struct Group {
        u32 entry, lod;
        bool mirrored;
        u32 first, count;
        Bounds bounds;
    };
    Group groups[128];
    u32 group_count = 0;
    u32 written = 0;
    u8 done_flags[kMaxModelInstancesPerFrame / 8 + 1] = {};
    for (u32 i = 0; i < s.instance_count && written < count; ++i) {
        const InstanceRec& r0 = s.instances[i];
        if (!(r0.visible && (r0.flags & MODEL_PROP) && !(r0.flags & MODEL_VIEWMODEL) && r0.alpha >= 1.0f)) continue;
        if (done_flags[i >> 3] & (1u << (i & 7))) continue;
        if (group_count >= GRIM_ARRAY_COUNT(groups)) break;
        Group& g = groups[group_count++];
        g.entry = r0.entry;
        g.lod = r0.lod;
        g.mirrored = r0.mirrored;
        g.first = written;
        g.count = 0;
        g.bounds = Bounds();
        for (u32 j = i; j < s.instance_count; ++j) {
            const InstanceRec& r = s.instances[j];
            if (!(r.visible && (r.flags & MODEL_PROP) && !(r.flags & MODEL_VIEWMODEL) && r.alpha >= 1.0f)) continue;
            if (done_flags[j >> 3] & (1u << (j & 7))) continue;
            if (r.entry != g.entry || r.lod != g.lod || r.mirrored != g.mirrored) continue;
            done_flags[j >> 3] |= static_cast<u8>(1u << (j & 7));
            PropInstanceData& d = data[written++];
            Vec4 rows[3];
            world_rows(r.transform, rows);
            std::memcpy(d.world, rows, sizeof(d.world));
            const bool fb = (r.flags & MODEL_FULLBRIGHT) != 0;
            const Vec3 amb = fb ? Vec3(1.0f) : r.light.ambient;
            const Vec3 dir = fb ? Vec3() : r.light.directed;
            d.ambient[0] = amb.x;
            d.ambient[1] = amb.y;
            d.ambient[2] = amb.z;
            d.ambient[3] = 1.0f;
            d.directed[0] = dir.x;
            d.directed[1] = dir.y;
            d.directed[2] = dir.z;
            d.directed[3] = 0.0f;
            d.dir[0] = r.light.direction.x;
            d.dir[1] = r.light.direction.y;
            d.dir[2] = r.light.direction.z;
            d.dir[3] = 0.0f;
            g.bounds.add_bounds(r.world_bounds);
            ++g.count;
        }
    }
    const sg_buffer ibuf = s.instance_stream.flush();
    if (ibuf.id == SG_INVALID_ID) return;
    apply_viewport(view);
    const ModelLighting lighting = render_scene_model_lighting();
    const bool pl = lighting != ModelLighting::PerVertex;
    const u32 prog = pl ? kProgInstPl : kProgInstVl;
    const u32 max_dl = render_scene_model_dlights();
    SceneStats& st = scene_detail::stats();
    u32 current_var = ~0u;
    for (u32 gi = 0; gi < group_count; ++gi) {
        const Group& g = groups[gi];
        const ModelEntry& e = s.entries[g.entry];
        if (e.lod_count == 0 || g.count == 0) continue;
        const u32 var = g.mirrored ? kVarOpaqueMirror : kVarOpaque;
        if (var != current_var) {
            sg_apply_pipeline(s.pipelines[prog][var]);
            current_var = var;
        }
        model_inst_vs_params_t vs{};
        std::memcpy(vs.view_proj, view.view_proj.m, sizeof(vs.view_proj));
        std::memcpy(vs.pos_scale, &e.pos_scale, sizeof(vs.pos_scale));
        std::memcpy(vs.pos_offset, &e.pos_offset, sizeof(vs.pos_offset));
        std::memcpy(vs.uv_xform, &e.uv_xform, sizeof(vs.uv_xform));
        sg_apply_uniforms(UB_model_inst_vs_params, sg_range{&vs, sizeof(vs)});
        // Lights picked for the whole group (attenuation is still per vertex/pixel).
        InstanceRec tmp{};
        tmp.dlight_count = 0;
        if (max_dl > 0 && render_dlight_count() > 0) {
            tmp.dlight_count = model_pick_dlights(render_dlights(), render_dlight_count(), g.bounds, max_dl, false,
                                                  view.origin, tmp.dlights, render_scene_visible);
        }
        model_vs_dlights_t dl;
        fill_dlights(tmp, view.origin, &dl);
        sg_apply_uniforms(dlight_uniform_slot(pl), sg_range{&dl, sizeof(dl)});
        tmp.alpha = 1.0f;
        tmp.flags = 0;
        tmp.team = Vec4();
        tmp.rim = Vec3();
        model_fs_params_t fs;
        fill_fs_params(tmp, lighting, &fs);
        sg_apply_uniforms(UB_model_fs_params, sg_range{&fs, sizeof(fs)});
        for (u32 k = 0; k < e.lod_meshes[g.lod]; ++k) {
            const MeshGpu& m = e.meshes[e.lod_first[g.lod] + k];
            if (m.range.index_count == 0) continue;
            bind_mesh(e, m, ibuf, a.offset + g.first * static_cast<u32>(sizeof(PropInstanceData)));
            render_draw(static_cast<i32>(m.range.first_index), static_cast<i32>(m.range.index_count),
                        static_cast<i32>(g.count));
            ++st.model_draws;
        }
        st.model_tris += e.lod_tris[g.lod] * g.count;
        st.props += g.count;
        st.models += g.count;
    }
}

// ---------------------------------------------------------------------------
// Pipelines
// ---------------------------------------------------------------------------

void set_vertex_layout(sg_pipeline_desc& d, u32 prog) {
    d.layout.buffers[0].stride = sizeof(gmdl::Vertex);
    const bool inst = prog == kProgInstVl || prog == kProgInstPl;
    // Attribute slots are identical across the programs (generated constants).
    static_assert(ATTR_model_skin_vl_position == ATTR_model_inst_vl_position, "attr slots");
    static_assert(ATTR_model_skin_pl_normal == ATTR_model_inst_pl_normal, "attr slots");
    d.layout.attrs[ATTR_model_skin_vl_position].format = SG_VERTEXFORMAT_USHORT4N;
    d.layout.attrs[ATTR_model_skin_vl_position].offset = offsetof(gmdl::Vertex, pos);
    d.layout.attrs[ATTR_model_skin_vl_normal].format = SG_VERTEXFORMAT_SHORT2N;
    d.layout.attrs[ATTR_model_skin_vl_normal].offset = offsetof(gmdl::Vertex, normal_oct);
    d.layout.attrs[ATTR_model_skin_vl_texcoord0].format = SG_VERTEXFORMAT_USHORT2N;
    d.layout.attrs[ATTR_model_skin_vl_texcoord0].offset = offsetof(gmdl::Vertex, uv);
    if (!inst) {
        d.layout.attrs[ATTR_model_skin_vl_skin].format = SG_VERTEXFORMAT_UBYTE4N;
        d.layout.attrs[ATTR_model_skin_vl_skin].offset = offsetof(gmdl::Vertex, bones);
        return;
    }
    d.layout.buffers[1].stride = sizeof(PropInstanceData);
    d.layout.buffers[1].step_func = SG_VERTEXSTEP_PER_INSTANCE;
    const int attrs[6] = {ATTR_model_inst_vl_inst_world0,   ATTR_model_inst_vl_inst_world1,
                          ATTR_model_inst_vl_inst_world2,   ATTR_model_inst_vl_inst_ambient,
                          ATTR_model_inst_vl_inst_directed, ATTR_model_inst_vl_inst_dir};
    static_assert(ATTR_model_inst_vl_inst_dir == ATTR_model_inst_pl_inst_dir, "attr slots");
    for (int k = 0; k < 6; ++k) {
        d.layout.attrs[attrs[k]].format = SG_VERTEXFORMAT_FLOAT4;
        d.layout.attrs[attrs[k]].offset = k * 16;
        d.layout.attrs[attrs[k]].buffer_index = 1;
    }
}

bool make_pipelines() {
    ModelState& s = ms();
    const sg_backend be = sg_query_backend();
    s.shaders[kProgSkinVl] = sg_make_shader(model_skin_vl_shader_desc(be));
    s.shaders[kProgSkinPl] = sg_make_shader(model_skin_pl_shader_desc(be));
    s.shaders[kProgInstVl] = sg_make_shader(model_inst_vl_shader_desc(be));
    s.shaders[kProgInstPl] = sg_make_shader(model_inst_pl_shader_desc(be));
    for (u32 p = 0; p < kProgCount; ++p) {
        if (sg_query_shader_state(s.shaders[p]) != SG_RESOURCESTATE_VALID) {
            log_error("models: cannot create shader %u", p);
            return false;
        }
    }
    static const char* const kLabels[kProgCount][kVarCount] = {
        {"model.skin_vl", "model.skin_vl_mirror", "model.skin_vl_blend", "model.skin_vl_blend_mirror"},
        {"model.skin_pl", "model.skin_pl_mirror", "model.skin_pl_blend", "model.skin_pl_blend_mirror"},
        {"model.inst_vl", "model.inst_vl_mirror", "", ""},
        {"model.inst_pl", "model.inst_pl_mirror", "", ""},
    };
    for (u32 p = 0; p < kProgCount; ++p) {
        const bool inst = p == kProgInstVl || p == kProgInstPl;
        for (u32 v = 0; v < kVarCount; ++v) {
            if (inst && v >= kVarBlend) continue;
            sg_pipeline_desc d{};
            d.shader = s.shaders[p];
            set_vertex_layout(d, p);
            d.index_type = SG_INDEXTYPE_UINT32;
            d.primitive_type = SG_PRIMITIVETYPE_TRIANGLES;
            d.face_winding = SG_FACEWINDING_CCW;
            d.cull_mode = (v == kVarOpaqueMirror || v == kVarBlendMirror) ? SG_CULLMODE_FRONT : SG_CULLMODE_BACK;
            d.depth.pixel_format = render_depth_format();
            d.depth.compare = SG_COMPAREFUNC_LESS_EQUAL;
            d.depth.write_enabled = true;
            if (v == kVarBlend || v == kVarBlendMirror) {
                sg_blend_state& b = d.colors[0].blend;
                b.enabled = true;
                b.src_factor_rgb = SG_BLENDFACTOR_SRC_ALPHA;
                b.dst_factor_rgb = SG_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
                b.src_factor_alpha = SG_BLENDFACTOR_ZERO;
                b.dst_factor_alpha = SG_BLENDFACTOR_ONE;
            }
            d.label = kLabels[p][v];
            s.pipelines[p][v] = sg_make_pipeline(&d);
            if (sg_query_pipeline_state(s.pipelines[p][v]) != SG_RESOURCESTATE_VALID) {
                log_error("models: cannot create pipeline %s", kLabels[p][v]);
                return false;
            }
        }
    }
    return true;
}

}  // namespace

// ---------------------------------------------------------------------------
// Cache API
// ---------------------------------------------------------------------------

ModelHandle model_get(std::string_view name) {
    ModelState& s = ms();
    if (!s.entries) {
        log_error("model_get('%.*s'): the model renderer is not initialised", static_cast<int>(name.size()),
                  name.data());
        return ModelHandle{};
    }
    char key[96];
    normalize_name(name, key, sizeof(key));
    if (!key[0]) return ModelHandle{};
    u32 free_slot = kMaxModelCacheEntries;
    for (u32 i = 0; i < kMaxModelCacheEntries; ++i) {
        ModelEntry& e = s.entries[i];
        if (e.used && str_equal(e.name, key)) {
            ++e.refcount;
            return ModelHandle{i, e.generation};
        }
        if (!e.used && free_slot == kMaxModelCacheEntries) free_slot = i;
    }
    if (free_slot == kMaxModelCacheEntries) {
        log_error("model_get('%s'): the model cache is full (%u)", key, kMaxModelCacheEntries);
        return ModelHandle{};
    }
    ModelEntry& e = s.entries[free_slot];
    str_copy(e.name, sizeof(e.name), key);
    char path[128];
    str_format(path, sizeof(path), "models/%s.gmdl", key);
    Status st = e.model.load_file(path, MemTag::Models);
    e.placeholder = false;
    if (!st || e.model.index_count() == 0) {
        if (!st) log_warn("models: %s; using a placeholder", st.error().message);
        else log_warn("models: %s has no geometry; using a placeholder", path);
        Array<u8> blob(MemTag::Temp);
        build_placeholder_gmdl(blob);
        st = e.model.load(blob.span(), MemTag::Models);
        e.placeholder = true;
        if (!st) {
            log_error("models: placeholder model rejected: %s", st.error().message);
            e.model.reset();
            e.name[0] = 0;
            return ModelHandle{};
        }
    }
    if (!upload_entry(e)) {
        log_error("models: cannot upload %s", path);
        destroy_entry(e);
        return ModelHandle{};
    }
    e.model.release_geometry();
    e.used = true;
    e.refcount = 1;
    e.generation = s.next_generation++;
    if (s.next_generation == 0) s.next_generation = 1;
    log_debug("models: loaded %s (%u meshes, %u LODs, %u bones%s)", path, e.model.mesh_count(), e.lod_count,
              e.model.bone_count(), e.placeholder ? ", placeholder" : "");
    return ModelHandle{free_slot, e.generation};
}

void model_release(ModelHandle handle) {
    ModelEntry* e = entry_of(handle);
    if (!e) return;
    if (e->refcount > 1) {
        --e->refcount;
        return;
    }
    // Drop this frame's instances of the model before destroying it.
    ModelState& s = ms();
    if (s.frame == render_frame_index()) {
        u32 w = 0;
        for (u32 i = 0; i < s.instance_count; ++i) {
            if (s.instances[i].entry != handle.index) s.instances[w++] = s.instances[i];
        }
        s.instance_count = w;
        s.prepared_frame = ~0ull;
    }
    destroy_entry(*e);
}

const Model* model_data(ModelHandle handle) {
    const ModelEntry* e = entry_of(handle);
    return e ? &e->model : nullptr;
}

const char* model_name(ModelHandle handle) {
    const ModelEntry* e = entry_of(handle);
    return e ? e->name : "";
}

bool model_is_placeholder(ModelHandle handle) {
    const ModelEntry* e = entry_of(handle);
    return e && e->placeholder;
}

Mat4 model_transform(Vec3 origin, const Angles& angles, f32 scale) {
    const Mat3 r = angles_to_mat3(angles);
    Mat4 m = Mat4::from_mat3(r, origin);
    if (scale != 1.0f) m = m * Mat4::scale(Vec3(scale));
    return m;
}

bool render_add_model(const ModelInstance& inst) {
    ModelState& s = ms();
    ModelEntry* e = entry_of(inst.model);
    if (!e) return false;
    for (f32 v : inst.transform.m) {
        if (!is_finite(v)) return false;
    }
    reset_frame_if_needed();
    if (s.instance_count >= kMaxModelInstancesPerFrame) {
        if (!s.logged_full) log_warn("models: more than %u instances in a frame", kMaxModelInstancesPerFrame);
        s.logged_full = true;
        return false;
    }
    u32 skin_offset = ~0u;
    if (e->model.skinned() && inst.skin && inst.skin_count > 0) {
        if (s.skinned_count >= kMaxSkinnedInstancesPerFrame) {
            if (!s.logged_full)
                log_warn("models: more than %u skinned instances in a frame", kMaxSkinnedInstancesPerFrame);
            s.logged_full = true;
            return false;
        }
        skin_offset = s.skinned_count * kMaxBones * 3;
        Vec4* rows = s.skin_rows + skin_offset;
        const u32 n = min(min(inst.skin_count, e->model.bone_count()), kMaxBones);
        std::memcpy(static_cast<void*>(rows), inst.skin, sizeof(SkinMatrix) * n);
        std::memcpy(rows + n * 3, s.identity_rows + n * 3, sizeof(Vec4) * 3 * (kMaxBones - n));
        ++s.skinned_count;
    }
    InstanceRec& r = s.instances[s.instance_count++];
    r.entry = inst.model.index;
    r.flags = inst.flags;
    r.transform = inst.transform;
    if (inst.flags & MODEL_MIRROR) r.transform = r.transform * Mat4::scale(Vec3(1.0f, -1.0f, 1.0f));
    r.team = inst.team_color;
    r.rim = is_finite(inst.rim_color) ? max(inst.rim_color, Vec3()) : Vec3();
    r.light_origin = inst.light_origin;
    r.alpha = is_finite(inst.alpha) ? inst.alpha : 1.0f;
    r.lod_bias = is_finite(inst.lod_bias) ? inst.lod_bias : 0.0f;
    r.force_lod = inst.force_lod;
    r.skin_offset = skin_offset;
    r.visible = false;
    r.mirrored = false;
    r.lod = 0;
    r.dlight_count = 0;
    s.prepared_frame = ~0ull;
    return true;
}

// ---------------------------------------------------------------------------
// Pure helpers
// ---------------------------------------------------------------------------

f32 model_screen_fraction(f32 height, f32 distance, f32 tan_half_fovy) {
    if (!(height > 0.0f)) return 0.0f;
    if (!(distance > 1.0f)) return 1.0e6f;
    const f32 t = tan_half_fovy > 1e-4f ? tan_half_fovy : 1e-4f;
    return height / (2.0f * distance * t);
}

u32 model_select_lod(const Model& model, f32 screen_fraction, f32 bias, f32 threshold_scale, i32 steps) {
    if (!is_finite(screen_fraction)) screen_fraction = 0.0f;
    if (!is_finite(bias)) bias = 0.0f;
    if (!(threshold_scale > 0.0f) || !is_finite(threshold_scale)) threshold_scale = 1.0f;
    bias = clamp(bias, -8.0f, 8.0f);
    // A threshold multiplied by the scale is the same as the fraction divided by it.
    const u32 lod = model.select_lod(screen_fraction * std::exp2(-bias) / threshold_scale);
    const u32 count = model.lod_count();
    if (count <= 1) return 0;
    const i32 stepped = static_cast<i32>(lod) + clamp(steps, -static_cast<i32>(count), static_cast<i32>(count));
    return static_cast<u32>(clamp(stepped, 0, static_cast<i32>(count) - 1));
}

f32 model_rim_exponent(f32 exponent, f32 distance) {
    if (!(distance > kRimFullDistance)) return exponent;
    const f32 scaled = exponent * kRimFullDistance / distance;
    return max(scaled, min(exponent, kRimMinExponent));
}

u32 model_pick_dlights(const DynamicLight* lights, u32 count, const Bounds& bounds, u32 max_lights, bool viewmodel,
                       Vec3 eye, u32* out, bool (*reaches)(Vec3 from, Vec3 to)) {
    if (!lights || !out || max_lights == 0 || bounds.empty()) return 0;
    if (max_lights > kMaxModelDlights) max_lights = kMaxModelDlights;
    f32 strength[kMaxModelDlights];
    u32 n = 0;
    for (u32 i = 0; i < count; ++i) {
        const DynamicLight& l = lights[i];
        if (l.flags & kDLightNoModels) continue;
        if (!(l.radius > 0.0f)) continue;
        if (viewmodel && !(l.flags & kDLightViewmodel) && dlight_attenuation(l, eye) <= 0.0f) continue;
        const Vec3 closest = clamp(l.origin, bounds.mins, bounds.maxs);
        const f32 att = dlight_attenuation(l, closest);
        if (!(att > 0.0f)) continue;
        const f32 lum = 0.299f * l.color.x + 0.587f * l.color.y + 0.114f * l.color.z;
        const f32 s = att * (lum > 0.0f ? lum : 0.0f);
        if (!(s > 0.0f)) continue;
        if (reaches && reaches(l.origin, l.origin) && !reaches(l.origin, viewmodel ? eye : closest) &&
            !reaches(l.origin, viewmodel ? eye : bounds.center())) {
            continue;  // behind a wall
        }
        // Insert sorted (strongest first); ties keep the lower index first.
        u32 k = n < max_lights ? n : max_lights;
        if (k == max_lights && !(s > strength[max_lights - 1])) continue;
        if (n < max_lights) ++n;
        while (k > 0 && strength[k - 1] < s) {
            if (k < max_lights) {
                strength[k] = strength[k - 1];
                out[k] = out[k - 1];
            }
            --k;
        }
        strength[k] = s;
        out[k] = i;
    }
    return n;
}

Vec3 model_viewmodel_to_world(const RenderView& view, Vec3 viewmodel_point, f32 viewmodel_fov_x_deg) {
    const Vec3 v = transform_point(view.view, viewmodel_point);  // view space: camera looks down -Z
    const f32 depth = -v.z;
    if (!(depth > 1e-3f)) return viewmodel_point;
    const f32 aspect = view.aspect > 0.0f ? view.aspect : 1.0f;
    const f32 tx_vm = std::tan(clamp(viewmodel_fov_x_deg, 1.0f, 179.0f) * 0.5f * kDegToRad);
    const f32 ty_vm = tx_vm / aspect;
    const f32 ty = std::tan(view.fov_y_deg * 0.5f * kDegToRad);
    const f32 tx = ty * aspect;
    const Vec3 mapped(v.x / tx_vm * tx, v.y / ty_vm * ty, v.z);
    return transform_point(inverse_affine(view.view), mapped);
}

Vec3 model_skin_vertex(const Model& model, const gmdl::Vertex& v, const SkinMatrix* skin) {
    const ModelQuantization q = model.quantization();
    constexpr f32 kInv65535 = 1.0f / 65535.0f;
    const Vec3 p(static_cast<f32>(v.pos[0]) * kInv65535 * q.pos_scale.x + q.pos_offset.x,
                 static_cast<f32>(v.pos[1]) * kInv65535 * q.pos_scale.y + q.pos_offset.y,
                 static_cast<f32>(v.pos[2]) * kInv65535 * q.pos_scale.z + q.pos_offset.z);
    if (!skin || !model.skinned()) return p;
    const u32 nb = model.bone_count();
    const u32 b0 = v.bones[0] < nb ? v.bones[0] : 0;
    const u32 b1 = v.bones[1] < nb ? v.bones[1] : 0;
    const f32 w0 = static_cast<f32>(v.weights[0]) * (1.0f / 255.0f);
    const f32 w1 = static_cast<f32>(v.weights[1]) * (1.0f / 255.0f);
    f32 rows[12];
    for (int k = 0; k < 12; ++k) rows[k] = skin[b0].m[k] * w0 + skin[b1].m[k] * w1;
    return Vec3(rows[0] * p.x + rows[1] * p.y + rows[2] * p.z + rows[3],
                rows[4] * p.x + rows[5] * p.y + rows[6] * p.z + rows[7],
                rows[8] * p.x + rows[9] * p.y + rows[10] * p.z + rows[11]);
}

// ---------------------------------------------------------------------------
// Internal hooks
// ---------------------------------------------------------------------------

namespace model_detail {

u32 shadow_casters(const RenderFrame& frame, const ShadowCaster** out) {
    ModelState& s = ms();
    if (!s.initialized || !frame.view) return 0;
    prepare(frame);
    *out = s.casters;
    return s.caster_count;
}

}  // namespace model_detail

namespace scene_detail {

bool models_init() {
    ModelState& s = ms();
    if (s.initialized) return true;
    s.entries = static_cast<ModelEntry*>(mem_alloc(sizeof(ModelEntry) * kMaxModelCacheEntries, 16, MemTag::Models));
    s.instances =
        static_cast<InstanceRec*>(mem_alloc(sizeof(InstanceRec) * kMaxModelInstancesPerFrame, 16, MemTag::Models));
    s.skin_rows =
        static_cast<Vec4*>(mem_alloc(sizeof(Vec4) * 3 * kMaxBones * kMaxSkinnedInstancesPerFrame, 16, MemTag::Models));
    s.casters = static_cast<model_detail::ShadowCaster*>(
        mem_alloc(sizeof(model_detail::ShadowCaster) * kMaxModelInstancesPerFrame, 16, MemTag::Models));
    if (!s.entries || !s.instances || !s.skin_rows || !s.casters) return false;
    for (u32 i = 0; i < kMaxModelCacheEntries; ++i) new (&s.entries[i]) ModelEntry();
    for (u32 b = 0; b < kMaxBones; ++b) {
        s.identity_rows[b * 3 + 0] = Vec4(1.0f, 0.0f, 0.0f, 0.0f);
        s.identity_rows[b * 3 + 1] = Vec4(0.0f, 1.0f, 0.0f, 0.0f);
        s.identity_rows[b * 3 + 2] = Vec4(0.0f, 0.0f, 1.0f, 0.0f);
    }
    if (!make_pipelines()) return false;
    if (!s.instance_stream.init(BufferKind::Vertex, sizeof(PropInstanceData) * kMaxModelInstancesPerFrame,
                                "model.instances", MemTag::Models)) {
        return false;
    }
    s.stage_props = render_register_stage("props", kRenderStageProps, stage_props, nullptr);
    s.stage_models = render_register_stage("models", kRenderStageModels, stage_models, nullptr);
    s.stage_translucent = render_register_stage("models_alpha", kRenderStageTranslucent, stage_translucent, nullptr);
    s.stage_viewmodel = render_register_stage("viewmodel", kRenderStageViewmodel, stage_viewmodel, nullptr);
    s.initialized = true;
    return true;
}

void models_shutdown() {
    ModelState& s = ms();
    if (s.stage_props) render_unregister_stage(s.stage_props);
    if (s.stage_models) render_unregister_stage(s.stage_models);
    if (s.stage_translucent) render_unregister_stage(s.stage_translucent);
    if (s.stage_viewmodel) render_unregister_stage(s.stage_viewmodel);
    s.stage_props = s.stage_models = s.stage_translucent = s.stage_viewmodel = 0;
    if (s.entries) {
        for (u32 i = 0; i < kMaxModelCacheEntries; ++i) {
            if (s.entries[i].used) destroy_entry(s.entries[i]);
            s.entries[i].~ModelEntry();
        }
    }
    s.instance_stream.shutdown();
    for (u32 p = 0; p < kProgCount; ++p) {
        for (u32 v = 0; v < kVarCount; ++v) {
            if (s.pipelines[p][v].id != SG_INVALID_ID) sg_destroy_pipeline(s.pipelines[p][v]);
            s.pipelines[p][v] = sg_pipeline{};
        }
        if (s.shaders[p].id != SG_INVALID_ID) sg_destroy_shader(s.shaders[p]);
        s.shaders[p] = sg_shader{};
    }
    mem_free(s.entries);
    mem_free(s.instances);
    mem_free(s.skin_rows);
    mem_free(s.casters);
    s.entries = nullptr;
    s.instances = nullptr;
    s.skin_rows = nullptr;
    s.casters = nullptr;
    s.instance_count = 0;
    s.initialized = false;
}

}  // namespace scene_detail

}  // namespace grim
