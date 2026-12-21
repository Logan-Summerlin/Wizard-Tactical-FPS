// Sky stage drawing (see sky.h and shaders/sky.glsl).
//
// The cube is built here rather than through texture_load(TEX_CUBEMAP):
// texture_load uploads the six images unrotated in engine order, which does
// not match the hardware's cube face adjacency, so bilinear filtering across
// a face edge (GL_TEXTURE_CUBE_MAP_SEAMLESS / D3D11) would blend wrong texels
// and a clamped lookup leaves a visible 2-3 pixel line along every edge.
// tools/content_gen/README.md's GL / D3D11 recipe avoids both: upload the API
// faces +X -X +Y -Y +Z -Z as ft, bk, up rotated 90 degrees clockwise, dn
// rotated 90 degrees clockwise, lf, rt, and sample with g = (d.x, d.z, d.y).
// Then the hardware's own face selection, orientation and seamless filtering
// reproduce the README convention exactly (sky_math.h; tests in
// world_sky_test.cpp).
#include "engine/render/sky.h"

#include <cstring>

#include "engine/core/array.h"
#include "engine/core/cvar.h"
#include "engine/core/fixed_string.h"
#include "engine/core/log.h"
#include "engine/core/memory.h"
#include "engine/core/string_util.h"
#include "engine/formats/gbsp.h"
#include "engine/formats/gtex.h"
#include "engine/fs/fs.h"
#include "engine/render/buffer.h"
#include "engine/render/render.h"
#include "engine/render/render_internal.h"
#include "engine/render/shaders_gen/sky.glsl.h"
#include "engine/render/sky_math.h"
#include "engine/render/texture.h"
#include "engine/render/texture_codec.h"
#include "engine/render/view.h"

namespace grim {

Cvar r_sky_size("r_sky_size", "0", CVAR_ARCHIVE,
                "Largest sky face size in texels; bigger skies are halved at load (0 = full; presets 256/256/0/0)",
                0.0f, 4096.0f);

namespace {

struct SkyState {
    bool initialized = false;
    sg_shader shader{};
    sg_pipeline pipeline{};
    sg_pipeline pipeline_box{};  // r_skytest: unculled cube around the eye
    sg_sampler sampler{};        // trilinear, clamp (seamless across faces)
    GpuBuffer box_vb;
    GpuBuffer box_ib;
    // The cube (API face layout of the README recipe).
    sg_image image{};
    sg_view view{};
    i32 size = 0;
    i32 mips = 0;
    usize gpu_bytes = 0;
    FixedString<128> name;
};

SkyState& sk() {
    static SkyState s;
    return s;
}

// Six RGBA8 faces in README order ft bk lf rt up dn.
struct SkyFaceImages {
    Array<u8> rgba[kSkyFaceCount];
    i32 size = 0;
};

// texc --cubemap stores the six faces already oriented for a hardware lookup
// with the ENGINE direction (r = d; docs/design/content-tools.md), in API
// order +X -X +Y -Y +Z -Z. This module builds its cube from README-order
// source faces (ft bk lf rt up dn, image right/top per the README table), so
// a .gtex cube is converted back to source faces: for every source texel we
// compute its direction d with the README convention, then read the texel the
// GL/D3D cube rules select for r = d (OpenGL 4.6 table 8.19). Texel centres
// map onto texel centres, so this is an exact permutation.
void gtex_faces_to_source(SkyFaceImages* faces) {
    const i32 n = faces->size;
    if (n <= 0) return;
    // README F/R/T per source face (engine axes).
    static const Vec3 kF[kSkyFaceCount] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    static const Vec3 kR[kSkyFaceCount] = {{0, -1, 0}, {0, 1, 0}, {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}};
    static const Vec3 kT[kSkyFaceCount] = {{0, 0, 1}, {0, 0, 1}, {0, 0, 1}, {0, 0, 1}, {1, 0, 0}, {1, 0, 0}};
    Array<u8> src[kSkyFaceCount];
    for (u32 f = 0; f < kSkyFaceCount; ++f) src[f] = static_cast<Array<u8>&&>(faces->rgba[f]);
    const usize un = static_cast<usize>(n);
    const usize bytes = un * un * 4u;
    for (u32 f = 0; f < kSkyFaceCount; ++f) {
        faces->rgba[f] = Array<u8>(MemTag::Temp);
        faces->rgba[f].resize(bytes);
        u8* dst = faces->rgba[f].data();
        for (i32 y = 0; y < n; ++y) {
            for (i32 x = 0; x < n; ++x) {
                const f32 a = 2.0f * (static_cast<f32>(x) + 0.5f) / static_cast<f32>(n) - 1.0f;  // dot(d, R)
                const f32 b = 1.0f - 2.0f * (static_cast<f32>(y) + 0.5f) / static_cast<f32>(n);  // dot(d, T)
                const Vec3 d = kF[f] + kR[f] * a + kT[f] * b;
                // GL table 8.19 with r = d; the major axis is face f's axis.
                f32 sc = 0.0f, tc = 0.0f;
                switch (f) {
                    case 0:
                        sc = -d.z;
                        tc = -d.y;
                        break;  // +X
                    case 1:
                        sc = d.z;
                        tc = -d.y;
                        break;  // -X
                    case 2:
                        sc = d.x;
                        tc = d.z;
                        break;  // +Y
                    case 3:
                        sc = d.x;
                        tc = -d.z;
                        break;  // -Y
                    case 4:
                        sc = d.x;
                        tc = -d.y;
                        break;  // +Z
                    default:
                        sc = -d.x;
                        tc = -d.y;
                        break;  // -Z
                }
                i32 col = static_cast<i32>((sc + 1.0f) * 0.5f * static_cast<f32>(n));
                i32 row = static_cast<i32>((tc + 1.0f) * 0.5f * static_cast<f32>(n));
                col = col < 0 ? 0 : (col >= n ? n - 1 : col);
                row = row < 0 ? 0 : (row >= n ? n - 1 : row);
                const u8* s4 = src[f].data() + (static_cast<usize>(row) * un + static_cast<usize>(col)) * 4u;
                u8* d4 = dst + (static_cast<usize>(y) * un + static_cast<usize>(x)) * 4u;
                d4[0] = s4[0];
                d4[1] = s4[1];
                d4[2] = s4[2];
                d4[3] = s4[3];
            }
        }
    }
}

bool load_faces_gtex(std::string_view path, SkyFaceImages* out) {
    char file[kFsMaxPath];
    str_format(file, sizeof(file), "%.*s.gtex", static_cast<int>(path.size()), path.data());
    if (!fs_exists(file)) return false;
    auto blob = fs_read(file, MemTag::Temp);
    if (!blob) {
        log_warn("world: sky %s: %s", file, blob.error().message);
        return false;
    }
    GtexImage img;
    if (Status st = gtex_parse(blob.value().data(), blob.value().size(), file, &img); !st) {
        log_warn("world: sky %s: %s", file, st.error().message);
        return false;
    }
    if (img.face_count != 6 || img.width != img.height) {
        log_warn("world: sky %s is not a cube map", file);
        return false;
    }
    const i32 n = img.width;
    const usize bytes = static_cast<usize>(n) * static_cast<usize>(n) * 4u;
    for (u32 f = 0; f < kSkyFaceCount; ++f) {
        out->rgba[f] = Array<u8>(MemTag::Temp);
        out->rgba[f].resize(bytes);
        u8* dst = out->rgba[f].data();
        const u8* src = img.data[f][0];
        const usize src_size = img.size[f][0];
        switch (img.format) {
            case gtex::kFormatRGBA8:
                if (src_size < bytes) return false;
                std::memcpy(dst, src, bytes);
                break;
            case gtex::kFormatR8:
                if (src_size < bytes / 4) return false;
                for (usize i = 0; i < bytes / 4; ++i) {
                    dst[i * 4 + 0] = dst[i * 4 + 1] = dst[i * 4 + 2] = src[i];
                    dst[i * 4 + 3] = 255;
                }
                break;
            case gtex::kFormatBC1:
            case gtex::kFormatBC3:
                if (!bc_decode_image(img.format, src, src_size, n, n, dst, bytes)) return false;
                break;
            default: log_warn("world: sky %s: unsupported format %s", file, gtex_format_name(img.format)); return false;
        }
    }
    out->size = n;
    gtex_faces_to_source(out);
    return true;
}

bool load_faces_png(std::string_view path, SkyFaceImages* out) {
    static const char* const kSuffix[kSkyFaceCount] = {"_ft", "_bk", "_lf", "_rt", "_up", "_dn"};
    for (u32 f = 0; f < kSkyFaceCount; ++f) {
        char file[kFsMaxPath];
        bool found = false;
        for (const char* ext : {".png", ".tga"}) {
            str_format(file, sizeof(file), "%.*s%s%s", static_cast<int>(path.size()), path.data(), kSuffix[f], ext);
            if (fs_exists(file)) {
                found = true;
                break;
            }
        }
        if (!found) return false;
        auto blob = fs_read(file, MemTag::Temp);
        if (!blob) {
            log_warn("world: sky %s: %s", file, blob.error().message);
            return false;
        }
        DecodedImage img;
        if (Status st = image_decode_rgba8(blob.value().data(), blob.value().size(), file, MemTag::Temp, &img); !st) {
            log_warn("world: sky %s: %s", file, st.error().message);
            return false;
        }
        if (img.width != img.height || (f > 0 && img.width != out->size)) {
            log_warn("world: sky %.*s: faces must be square and the same size", static_cast<int>(path.size()),
                     path.data());
            return false;
        }
        out->size = img.width;
        out->rgba[f] = static_cast<Array<u8>&&>(img.pixels);
    }
    return true;
}

// r_sky_size: halves every face (box filter in linear light) until it fits.
bool limit_face_size(SkyFaceImages* faces) {
    const i32 target = sky_face_size_for(faces->size, r_sky_size.i());
    if (target == faces->size) return true;
    for (Array<u8>& face : faces->rgba) {
        Array<u8> small(MemTag::Temp);
        if (!sky_downscale_face(face.data(), faces->size, target, &small)) return false;
        face = static_cast<Array<u8>&&>(small);
    }
    faces->size = target;
    return true;
}

bool create_cube(const SkyFaceImages& faces, const char* label) {
    SkyState& s = sk();
    const i32 n = faces.size;
    const i32 limit = render_caps().max_cube_size > 0 ? render_caps().max_cube_size : 2048;
    if (n <= 0 || n > limit) {
        log_warn("world: sky %s: face size %d outside 1..%d", label, n, limit);
        return false;
    }
    // API order +X -X +Y -Y +Z -Z <- ft, bk, up (cw), dn (cw), lf, rt.
    const usize face_bytes = static_cast<usize>(n) * static_cast<usize>(n) * 4u;
    Array<u8> api[6];
    for (u32 i = 0; i < 6; ++i) {
        api[i] = Array<u8>(MemTag::Temp);
        api[i].resize(face_bytes);
        const u8* src = faces.rgba[sky_api_face_source(i)].data();
        if (sky_api_face_rotated(i)) {
            sky_rotate_face_cw(src, n, api[i].data());
        } else {
            std::memcpy(api[i].data(), src, face_bytes);
        }
    }
    // Mip chains (colour data: averaged in linear light), then sokol's
    // layout: for every mip, the six faces.
    Array<u8> chains[6];
    i32 mips = 1;
    for (u32 i = 0; i < 6; ++i) {
        chains[i] = Array<u8>(MemTag::Temp);
        if (!mip_build_chain(api[i].data(), n, n, 4, true, 0, MemTag::Temp, &chains[i], &mips)) return false;
    }
    Array<u8> packed(MemTag::Temp);
    packed.reserve(chains[0].size() * 6);
    usize offset = 0;
    for (i32 m = 0; m < mips; ++m) {
        const i32 ms = (n >> m) > 0 ? (n >> m) : 1;
        const usize bytes = static_cast<usize>(ms) * static_cast<usize>(ms) * 4u;
        for (const auto& chain : chains) packed.append(Span<const u8>(chain.data() + offset, bytes));
        offset += bytes;
    }
    sg_image_desc d{};
    d.type = SG_IMAGETYPE_CUBE;
    d.width = n;
    d.height = n;
    d.num_slices = 6;
    d.num_mipmaps = mips;
    d.pixel_format = SG_PIXELFORMAT_RGBA8;
    d.data = sg_range{packed.data(), packed.size()};
    d.label = "world.sky";
    s.image = sg_make_image(&d);
    if (sg_query_image_state(s.image) != SG_RESOURCESTATE_VALID) {
        sg_destroy_image(s.image);
        s.image = sg_image{};
        log_warn("world: sky %s: cannot create the cube image", label);
        return false;
    }
    sg_view_desc vd{};
    vd.texture.image = s.image;
    vd.label = "world.sky";
    s.view = sg_make_view(&vd);
    if (sg_query_view_state(s.view) != SG_RESOURCESTATE_VALID) {
        sg_destroy_view(s.view);
        sg_destroy_image(s.image);
        s.view = sg_view{};
        s.image = sg_image{};
        return false;
    }
    s.size = n;
    s.mips = mips;
    s.gpu_bytes = packed.size();
    mem_track_external(MemTag::RenderTextures, static_cast<i64>(s.gpu_bytes));
    render_detail::stats_add_uploaded(packed.size());
    return true;
}

void draw_sky(const RenderView& view, sg_pipeline pipeline, sg_buffer vb, sg_buffer ib, i32 ib_offset, u32 first_index,
              u32 index_count, bool box) {
    SkyState& s = sk();
    sg_apply_pipeline(pipeline);
    sg_bindings b{};
    b.vertex_buffers[0] = vb;
    b.index_buffer = ib;
    b.index_buffer_offset = ib_offset;
    b.views[VIEW_sky_cube] = s.view;
    b.samplers[SMP_sky_smp] = s.sampler;
    sg_apply_bindings(&b);
    sky_vs_params_t vs{};
    std::memcpy(vs.view_proj, view.view_proj.m, sizeof(vs.view_proj));
    vs.eye[0] = view.origin.x;
    vs.eye[1] = view.origin.y;
    vs.eye[2] = view.origin.z;
    if (box) {
        // A cube of half size 1000 around the eye (inside the far plane).
        vs.box[0] = view.origin.x;
        vs.box[1] = view.origin.y;
        vs.box[2] = view.origin.z;
        vs.box[3] = 1000.0f;
    } else {
        vs.box[3] = 1.0f;
    }
    sg_apply_uniforms(UB_sky_vs_params, SG_RANGE(vs));
    sky_fs_params_t fs{};
    fs.params[0] = render_inv_gamma();
    fs.params[1] = 1.0f;  // brightness
    fs.params[2] = static_cast<f32>(s.size);
    sg_apply_uniforms(UB_sky_fs_params, SG_RANGE(fs));
    render_draw(static_cast<i32>(first_index), static_cast<i32>(index_count));
}

}  // namespace

bool sky_init() {
    SkyState& s = sk();
    if (s.initialized) return true;
    s.shader = sg_make_shader(sky_shader_desc(sg_query_backend()));
    if (sg_query_shader_state(s.shader) != SG_RESOURCESTATE_VALID) {
        log_error("render: cannot create the sky shader");
        return false;
    }
    sg_pipeline_desc d{};
    d.shader = s.shader;
    d.layout.buffers[0].stride = sizeof(gbsp::Vertex);
    d.layout.attrs[ATTR_sky_position].format = SG_VERTEXFORMAT_FLOAT3;
    d.layout.attrs[ATTR_sky_position].offset = 0;
    d.index_type = SG_INDEXTYPE_UINT32;
    d.primitive_type = SG_PRIMITIVETYPE_TRIANGLES;
    d.cull_mode = SG_CULLMODE_BACK;
    d.face_winding = SG_FACEWINDING_CCW;
    d.depth.compare = SG_COMPAREFUNC_LESS_EQUAL;
    d.depth.write_enabled = false;
    d.label = "world.sky";
    s.pipeline = sg_make_pipeline(&d);
    d.cull_mode = SG_CULLMODE_NONE;
    d.label = "world.sky_box";
    s.pipeline_box = sg_make_pipeline(&d);
    sg_sampler_desc sd{};
    sd.min_filter = SG_FILTER_LINEAR;
    sd.mag_filter = SG_FILTER_LINEAR;
    sd.mipmap_filter = SG_FILTER_LINEAR;
    sd.wrap_u = SG_WRAP_CLAMP_TO_EDGE;
    sd.wrap_v = SG_WRAP_CLAMP_TO_EDGE;
    sd.wrap_w = SG_WRAP_CLAMP_TO_EDGE;
    sd.label = "world.sky";
    s.sampler = sg_make_sampler(&sd);
    if (sg_query_pipeline_state(s.pipeline) != SG_RESOURCESTATE_VALID ||
        sg_query_pipeline_state(s.pipeline_box) != SG_RESOURCESTATE_VALID ||
        sg_query_sampler_state(s.sampler) != SG_RESOURCESTATE_VALID) {
        log_error("render: cannot create the sky pipeline");
        s.initialized = true;  // let sky_shutdown release what exists
        sky_shutdown();
        return false;
    }
    // r_skytest cube: 8 corners in the world vertex layout, 36 indices.
    gbsp::Vertex corners[8] = {};
    for (int i = 0; i < 8; ++i) {
        corners[i].pos[0] = (i & 1) ? 1.0f : -1.0f;
        corners[i].pos[1] = (i & 2) ? 1.0f : -1.0f;
        corners[i].pos[2] = (i & 4) ? 1.0f : -1.0f;
    }
    static const u32 kBoxIndices[36] = {0, 1, 3, 0, 3, 2, 4, 6, 7, 4, 7, 5, 0, 4, 5, 0, 5, 1,
                                        2, 3, 7, 2, 7, 6, 0, 2, 6, 0, 6, 4, 1, 5, 7, 1, 7, 3};
    s.box_vb = gpu_buffer_create(BufferKind::Vertex, corners, sizeof(corners), "world.sky_box.vb");
    s.box_ib = gpu_buffer_create(BufferKind::Index, kBoxIndices, sizeof(kBoxIndices), "world.sky_box.ib");
    s.initialized = true;
    return true;
}

void sky_shutdown() {
    SkyState& s = sk();
    sky_unload();
    if (s.pipeline.id != SG_INVALID_ID) sg_destroy_pipeline(s.pipeline);
    if (s.pipeline_box.id != SG_INVALID_ID) sg_destroy_pipeline(s.pipeline_box);
    if (s.sampler.id != SG_INVALID_ID) sg_destroy_sampler(s.sampler);
    if (s.shader.id != SG_INVALID_ID) sg_destroy_shader(s.shader);
    gpu_buffer_destroy(&s.box_vb);
    gpu_buffer_destroy(&s.box_ib);
    s.pipeline = sg_pipeline{};
    s.pipeline_box = sg_pipeline{};
    s.sampler = sg_sampler{};
    s.shader = sg_shader{};
    s.initialized = false;
}

bool sky_load(std::string_view path) {
    SkyState& s = sk();
    sky_unload();
    if (path.empty() || !s.initialized) return false;
    SkyFaceImages faces;
    const bool ok = (load_faces_gtex(path, &faces) || load_faces_png(path, &faces)) && limit_face_size(&faces);
    s.name.assign(path);
    if (!ok || !create_cube(faces, s.name.c_str())) {
        log_warn("world: sky cube map '%.*s' not found (textures/sky/<name>.gtex or <name>_ft..dn.png)",
                 static_cast<int>(path.size()), path.data());
        s.name.clear();
        return false;
    }
    log_info("world: sky %s (%dx%d faces, %d mips)", s.name.c_str(), s.size, s.size, s.mips);
    return true;
}

void sky_unload() {
    SkyState& s = sk();
    if (s.view.id != SG_INVALID_ID) sg_destroy_view(s.view);
    if (s.image.id != SG_INVALID_ID) {
        sg_destroy_image(s.image);
        mem_track_external(MemTag::RenderTextures, -static_cast<i64>(s.gpu_bytes));
    }
    s.view = sg_view{};
    s.image = sg_image{};
    s.size = s.mips = 0;
    s.gpu_bytes = 0;
    s.name.clear();
}

bool sky_loaded() { return sk().image.id != SG_INVALID_ID; }
i32 sky_face_size() { return sk().size; }

i32 sky_face_size_for(i32 size, i32 max_size) {
    if (max_size <= 0) return size;
    while (size > max_size && size > 1) size /= 2;
    return size;
}

bool sky_downscale_face(const u8* rgba, i32 size, i32 target, Array<u8>* out) {
    if (!rgba || !out || size <= 0 || target <= 0 || target > size) return false;
    Array<u8> cur(MemTag::Temp);
    cur.resize(static_cast<usize>(size) * static_cast<usize>(size) * 4u);
    std::memcpy(cur.data(), rgba, cur.size());
    i32 n = size;
    while (n > target) {
        const i32 half = n / 2 > 0 ? n / 2 : 1;
        Array<u8> next(MemTag::Temp);
        next.resize(static_cast<usize>(half) * static_cast<usize>(half) * 4u);
        mip_downsample(cur.data(), n, n, 4, true, next.data());
        cur = static_cast<Array<u8>&&>(next);
        n = half;
    }
    if (n != target) return false;  // target is not size / 2^k
    *out = static_cast<Array<u8>&&>(cur);
    return true;
}
std::string_view sky_name() { return sk().name.view(); }

void sky_draw(const RenderView& view, sg_buffer vb, sg_buffer ib, i32 ib_offset, u32 first_index, u32 index_count) {
    SkyState& s = sk();
    if (!s.initialized || !sky_loaded() || index_count == 0) return;
    draw_sky(view, s.pipeline, vb, ib, ib_offset, first_index, index_count, false);
}

void sky_draw_test_box(const RenderView& view) {
    SkyState& s = sk();
    if (!s.initialized || !sky_loaded() || !s.box_vb.valid() || !s.box_ib.valid()) return;
    draw_sky(view, s.pipeline_box, s.box_vb.buffer, s.box_ib.buffer, 0, 0, 36, true);
}

}  // namespace grim
