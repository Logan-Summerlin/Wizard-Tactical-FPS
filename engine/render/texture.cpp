// Texture cache, GPU texture creation, dynamic texture uploads and samplers
// (see texture.h).
#include "engine/render/texture.h"

#include <cstdint>
#include <cstring>

#include "engine/core/containers.h"
#include "engine/core/hash.h"
#include "engine/core/log.h"
#include "engine/core/string_util.h"
#include "engine/fs/fs.h"
#include "engine/render/render.h"
#include "engine/render/render_internal.h"
#include "engine/render/texture_codec.h"

namespace grim {

Cvar r_texture_filter("r_texture_filter", "trilinear", CVAR_ARCHIVE,
                      "World texture filtering: nearest, bilinear or trilinear (0/1/2)");
Cvar r_anisotropy("r_anisotropy", "1", CVAR_ARCHIVE, "Anisotropic filtering 1..16 (with trilinear filtering)", 1.0f,
                  16.0f);
Cvar r_lightmap_filter("r_lightmap_filter", "1", CVAR_ARCHIVE,
                       "Lightmap filtering: 0 nearest (chunky luxels), 1 bilinear", 0.0f, 1.0f);
static Cvar r_force_bc_decode("r_force_bc_decode", "0", CVAR_DEVELOPER,
                              "Decode BC textures on the CPU even when the GPU supports them (testing)", 0.0f, 1.0f);

namespace {

constexpr u32 kMaxTextures = 4096;
constexpr usize kMaxNameLength = 128;
constexpr usize kMaxPendingCopies = 256;

struct TextureRecord {
    char name[kMaxNameLength] = {};
    u64 name_hash = 0;
    TextureInfo info;
    sg_image image{};
    sg_view view{};
    bool builtin = false;
    bool cached = false;
    // Dev hot reload (fs watches on <name>.gtex and the source image).
    FsWatchId watches[2] = {0, 0};
    // Dynamic textures: staging buffer for texture_update().
    sg_buffer staging{};
    usize staging_size = 0;
    usize staging_used = 0;
    u64 staging_frame = ~0ull;
};

struct PendingCopy {
    Handle texture;
    sg_copy_buffer_to_image_desc desc;
};

struct TextureState {
    bool initialized = false;
    HandleMap<TextureRecord> textures;
    HashMap<u64, Handle> by_name{MemTag::Core};
    HashMap<u64, u8> reported_missing{MemTag::Core};
    Handle white, black, placeholder;
    sg_sampler samplers[static_cast<usize>(SamplerKind::Count)] = {};
    u32 sampler_generation = 0;
    u32 filter_modified = ~0u;
    u32 aniso_modified = ~0u;
    u32 lightmap_modified = ~0u;
    FixedArray<PendingCopy, kMaxPendingCopies> pending;
    u64 flushed_frame = ~0ull;  // render frame whose uploads were already flushed
    usize total_bytes = 0;
    u32 reload_count = 0;
};

TextureState& ts() {
    static TextureState s;
    return s;
}

TextureHandle to_public(Handle h) { return TextureHandle{h.index, h.generation}; }
Handle to_internal(TextureHandle h) { return Handle{h.index, h.generation}; }

TextureRecord* record(TextureHandle h) { return ts().textures.get(to_internal(h)); }

// --- names -----------------------------------------------------------------

// Normalised cache key: VFS-normalised path without a known extension.
bool make_key(std::string_view name, char* out, usize cap) {
    char norm[kFsMaxPath];
    if (!normalize_path(name, norm, sizeof(norm))) return false;
    usize len = std::strlen(norm);
    static const char* const kExts[] = {".gtex", ".png", ".tga"};
    for (const char* ext : kExts) {
        const usize el = std::strlen(ext);
        if (len > el && std::memcmp(norm + len - el, ext, el) == 0) {
            len -= el;
            norm[len] = '\0';
            break;
        }
    }
    if (len == 0 || len + 1 > cap) return false;
    std::memcpy(out, norm, len + 1);
    return true;
}

// --- formats ----------------------------------------------------------------

sg_pixel_format sg_format_for(u8 gtex_format) {
    switch (gtex_format) {
        case gtex::kFormatRGBA8: return SG_PIXELFORMAT_RGBA8;
        case gtex::kFormatR8: return SG_PIXELFORMAT_R8;
        case gtex::kFormatBC1: return SG_PIXELFORMAT_BC1_RGBA;
        case gtex::kFormatBC3: return SG_PIXELFORMAT_BC3_RGBA;
        case gtex::kFormatBC4: return SG_PIXELFORMAT_BC4_R;
        default: return SG_PIXELFORMAT_NONE;
    }
}

usize gpu_bytes_for(sg_pixel_format fmt, i32 w, i32 h, i32 mips, i32 faces) {
    usize total = 0;
    for (i32 m = 0; m < mips; ++m) {
        const i32 mw = (w >> m) > 0 ? (w >> m) : 1;
        const i32 mh = (h >> m) > 0 ? (h >> m) : 1;
        total += static_cast<usize>(sg_query_surface_pitch(fmt, mw, mh, 1));
    }
    return total * static_cast<usize>(faces);
}

// --- GPU texture creation -----------------------------------------------------

struct GpuTextureDesc {
    const char* name = "";
    sg_pixel_format format = SG_PIXELFORMAT_RGBA8;
    i32 width = 0;
    i32 height = 0;
    i32 mips = 1;
    i32 faces = 1;
    const void* data = nullptr;  // mip-major, faces contiguous per mip (sokol order)
    usize size = 0;
    bool dynamic = false;  // copy_dst usage, no initial data
    u32 flags = 0;
    u32 gtex_flags = 0;
    bool has_alpha = false;
    MemTag tag = MemTag::RenderTextures;
    bool builtin = false;
};

Handle create_gpu_texture(const GpuTextureDesc& d) {
    TextureState& s = ts();
    if (s.textures.full()) {
        log_error("render: texture table full (%u), cannot create '%s'", kMaxTextures, d.name);
        return Handle{};
    }
    sg_image_desc desc{};
    desc.type = d.faces == 6 ? SG_IMAGETYPE_CUBE : SG_IMAGETYPE_2D;
    desc.width = d.width;
    desc.height = d.height;
    desc.num_slices = d.faces == 6 ? 6 : 1;
    desc.num_mipmaps = d.mips;
    desc.pixel_format = d.format;
    desc.label = d.name;
    if (d.dynamic) {
        desc.usage.copy_dst = true;
    } else {
        desc.data = sg_range{d.data, d.size};
    }
    const sg_image image = sg_make_image(&desc);
    if (sg_query_image_state(image) != SG_RESOURCESTATE_VALID) {
        log_error("render: cannot create texture '%s' (%dx%d, %d mips)", d.name, d.width, d.height, d.mips);
        sg_destroy_image(image);
        return Handle{};
    }
    sg_view_desc vdesc{};
    vdesc.texture.image = image;
    vdesc.label = d.name;
    const sg_view view = sg_make_view(&vdesc);
    if (sg_query_view_state(view) != SG_RESOURCESTATE_VALID) {
        log_error("render: cannot create the texture view of '%s'", d.name);
        sg_destroy_view(view);
        sg_destroy_image(image);
        return Handle{};
    }

    Handle h = s.textures.emplace();
    TextureRecord* r = s.textures.get(h);
    str_copy(r->name, sizeof(r->name), d.name ? d.name : "");
    r->image = image;
    r->view = view;
    r->builtin = d.builtin;
    r->info.name = r->name;
    r->info.width = d.width;
    r->info.height = d.height;
    r->info.mip_count = d.mips;
    r->info.face_count = d.faces;
    r->info.format = d.format;
    r->info.flags = d.flags;
    r->info.gtex_flags = d.gtex_flags;
    r->info.gpu_bytes = gpu_bytes_for(d.format, d.width, d.height, d.mips, d.faces);
    r->info.tag = d.tag;
    r->info.dynamic = d.dynamic;
    r->info.has_alpha = d.has_alpha;
    r->info.refcount = 1;
    mem_track_external(d.tag, static_cast<i64>(r->info.gpu_bytes));
    s.total_bytes += r->info.gpu_bytes;
    if (!d.dynamic) render_detail::stats_add_uploaded(d.size);
    return h;
}

void destroy_record(Handle h) {
    TextureState& s = ts();
    TextureRecord* r = s.textures.get(h);
    if (!r) return;
    if (r->cached) s.by_name.remove(r->name_hash);
    for (usize i = 0; i < s.pending.size();) {
        if (s.pending[i].texture == h) {
            s.pending.erase(i);
        } else {
            ++i;
        }
    }
    for (FsWatchId& w : r->watches) {
        if (w) fs_unwatch(w);
        w = 0;
    }
    mem_track_external(r->info.tag, -static_cast<i64>(r->info.gpu_bytes));
    s.total_bytes -= r->info.gpu_bytes;
    if (r->staging.id != SG_INVALID_ID) {
        mem_track_external(MemTag::RenderBuffers, -static_cast<i64>(r->staging_size));
        sg_destroy_buffer(r->staging);
    }
    sg_destroy_view(r->view);
    sg_destroy_image(r->image);
    s.textures.remove(h);
}

// --- loading ------------------------------------------------------------------

// Loads a .gtex blob into a GPU texture. Returns an invalid handle on error
// (already logged).
Handle load_gtex(const char* key, const Blob& blob, u32 flags, MemTag tag) {
    char label[kMaxNameLength + 8];
    str_format(label, sizeof(label), "%s.gtex", key);
    GtexImage img;
    if (Status st = gtex_parse(blob.data(), blob.size(), label, &img); !st) {
        log_warn("render: %s", st.error().message);
        return Handle{};
    }
    const bool want_cube = (flags & TEX_CUBEMAP) != 0;
    if (want_cube != (img.face_count == 6)) {
        log_warn("render: %s: expected a %s", label, want_cube ? "cube map" : "2D texture");
        return Handle{};
    }
    const RenderCaps& caps = render_caps();
    const i32 limit = img.face_count == 6 ? caps.max_cube_size : caps.max_texture_size;
    // Skip top mips that exceed the device limit (when the file has them).
    i32 first_mip = 0;
    while (limit > 0 && first_mip + 1 < img.mip_count &&
           ((img.width >> first_mip) > limit || (img.height >> first_mip) > limit)) {
        ++first_mip;
    }
    const i32 w0 = (img.width >> first_mip) > 0 ? (img.width >> first_mip) : 1;
    const i32 h0 = (img.height >> first_mip) > 0 ? (img.height >> first_mip) : 1;
    if (limit > 0 && (w0 > limit || h0 > limit)) {
        log_warn("render: %s: %dx%d exceeds the device limit %d", label, w0, h0, limit);
        return Handle{};
    }
    const i32 mips = img.mip_count - first_mip;

    const bool bc = gtex_format_is_bc(img.format);
    const bool decode = bc && (!caps.bc_textures || r_force_bc_decode.b());
    u8 upload_format = img.format;
    if (decode) upload_format = img.format == gtex::kFormatBC4 ? gtex::kFormatR8 : gtex::kFormatRGBA8;

    // Assemble sokol's layout: for each mip, all faces contiguous.
    usize total = 0;
    for (i32 m = first_mip; m < img.mip_count; ++m) {
        const i32 mw = (img.width >> m) > 0 ? (img.width >> m) : 1;
        const i32 mh = (img.height >> m) > 0 ? (img.height >> m) : 1;
        total += gtex_mip_bytes(upload_format, mw, mh) * static_cast<usize>(img.face_count);
    }
    Blob staging = Blob::allocate(total, MemTag::Temp);
    if (!staging.valid() && total > 0) {
        log_error("render: %s: out of memory (%zu bytes)", label, total);
        return Handle{};
    }
    usize offset = 0;
    for (i32 m = first_mip; m < img.mip_count; ++m) {
        const i32 mw = (img.width >> m) > 0 ? (img.width >> m) : 1;
        const i32 mh = (img.height >> m) > 0 ? (img.height >> m) : 1;
        const usize mip_bytes = gtex_mip_bytes(upload_format, mw, mh);
        for (i32 f = 0; f < img.face_count; ++f) {
            u8* dst = staging.data() + offset;
            if (decode) {
                if (!bc_decode_image(img.format, img.data[f][m], img.size[f][m], mw, mh, dst, mip_bytes)) {
                    log_warn("render: %s: BC decode failed (face %d, mip %d)", label, f, m);
                    return Handle{};
                }
            } else {
                std::memcpy(dst, img.data[f][m], mip_bytes);
            }
            offset += mip_bytes;
        }
    }
    GpuTextureDesc d;
    d.name = key;
    d.format = sg_format_for(upload_format);
    d.width = w0;
    d.height = h0;
    d.mips = mips;
    d.faces = img.face_count;
    d.data = staging.data();
    d.size = total;
    d.flags = flags;
    d.gtex_flags = img.header.flags;
    d.has_alpha = img.format == gtex::kFormatBC3 || (img.header.flags & gtex::kFlagAlphaTest) != 0 ||
                  img.format == gtex::kFormatRGBA8;
    d.tag = tag;
    if (decode)
        log_debug("render: %s decoded on the CPU (%s -> %s)", label, gtex_format_name(img.format),
                  gtex_format_name(upload_format));
    return create_gpu_texture(d);
}

// Reads <base><ext> and decodes it to RGBA8. NotFound when absent.
Status read_image(const char* base, const char* ext, DecodedImage* out) {
    char path[kFsMaxPath];
    str_format(path, sizeof(path), "%s%s", base, ext);
    Result<Blob> blob = fs_read(path, MemTag::Temp);
    if (!blob) return blob.error();
    return image_decode_rgba8(blob->data(), blob->size(), path, MemTag::Temp, out);
}

// Reads <name>.png or <name>.tga.
Status read_source_image(const char* name, DecodedImage* out) {
    Status st = read_image(name, ".png", out);
    if (st || st.code() != ErrorCode::NotFound) return st;
    return read_image(name, ".tga", out);
}

Handle load_source_2d(const char* key, u32 flags, MemTag tag, bool* found) {
    DecodedImage img;
    Status st = read_source_image(key, &img);
    if (!st) {
        *found = st.code() != ErrorCode::NotFound;
        if (*found) log_warn("render: %s", st.error().message);
        return Handle{};
    }
    *found = true;
    const RenderCaps& caps = render_caps();
    if (caps.max_texture_size > 0 && (img.width > caps.max_texture_size || img.height > caps.max_texture_size)) {
        log_warn("render: %s: %dx%d exceeds the device limit %d", key, img.width, img.height, caps.max_texture_size);
        return Handle{};
    }
    Array<u8> chain(MemTag::Temp);
    i32 mips = 1;
    const u8* data = img.pixels.data();
    usize size = img.pixels.size();
    if (!(flags & TEX_NO_MIPS)) {
        if (!mip_build_chain(img.pixels.data(), img.width, img.height, 4, !(flags & TEX_LINEAR_DATA), 0, MemTag::Temp,
                             &chain, &mips)) {
            return Handle{};
        }
        data = chain.data();
        size = chain.size();
    }
    GpuTextureDesc d;
    d.name = key;
    d.format = SG_PIXELFORMAT_RGBA8;
    d.width = img.width;
    d.height = img.height;
    d.mips = mips;
    d.data = data;
    d.size = size;
    d.flags = flags;
    d.has_alpha = img.has_alpha;
    d.tag = tag;
    return create_gpu_texture(d);
}

// Cube map from <key>_ft/_bk/_lf/_rt/_up/_dn.png (engine face order).
Handle load_source_cube(const char* key, u32 flags, MemTag tag, bool* found) {
    static const char* const kSuffix[6] = {"_ft", "_bk", "_lf", "_rt", "_up", "_dn"};
    DecodedImage faces[6];
    *found = false;
    for (int f = 0; f < 6; ++f) {
        char base[kFsMaxPath];
        str_format(base, sizeof(base), "%s%s", key, kSuffix[f]);
        Status st = read_source_image(base, &faces[f]);
        if (!st) {
            if (st.code() != ErrorCode::NotFound || f > 0) {
                *found = true;
                log_warn("render: cube map %s: %s", key, st.error().message);
            }
            return Handle{};
        }
        *found = true;
        if (faces[f].width != faces[f].height || faces[f].width != faces[0].width) {
            log_warn("render: cube map %s: faces must be square and the same size", key);
            return Handle{};
        }
    }
    const i32 size = faces[0].width;
    if (render_caps().max_cube_size > 0 && size > render_caps().max_cube_size) {
        log_warn("render: cube map %s: %d exceeds the device limit", key, size);
        return Handle{};
    }
    // Source faces (README order and orientation) -> API faces oriented for an
    // engine-direction lookup, the same layout texc writes into .gtex cubes.
    {
        DecodedImage api[6];
        const u8* src[6];
        u8* dst[6];
        for (int f = 0; f < 6; ++f) {
            api[f].pixels = Array<u8>(MemTag::Temp);
            api[f].pixels.resize(faces[f].pixels.size());
            api[f].width = size;
            api[f].height = size;
            src[f] = faces[f].pixels.data();
            dst[f] = api[f].pixels.data();
        }
        cube_faces_source_to_api(src, dst, size, 4);
        for (int f = 0; f < 6; ++f) faces[f] = static_cast<DecodedImage&&>(api[f]);
    }
    i32 mips = 1;
    Array<u8> chains[6];
    for (int f = 0; f < 6; ++f) {
        chains[f] = Array<u8>(MemTag::Temp);
        if (flags & TEX_NO_MIPS) {
            chains[f].copy_from(faces[f].pixels.span());
        } else if (!mip_build_chain(faces[f].pixels.data(), size, size, 4, !(flags & TEX_LINEAR_DATA), 0, MemTag::Temp,
                                    &chains[f], &mips)) {
            return Handle{};
        }
    }
    // Interleave: for each mip, the six faces.
    Array<u8> packed(MemTag::Temp);
    packed.reserve(chains[0].size() * 6);
    usize face_offset = 0;
    for (i32 m = 0; m < mips; ++m) {
        const i32 ms = (size >> m) > 0 ? (size >> m) : 1;
        const usize bytes = static_cast<usize>(ms) * static_cast<usize>(ms) * 4;
        for (int f = 0; f < 6; ++f) packed.append(Span<const u8>(chains[f].data() + face_offset, bytes));
        face_offset += bytes;
    }
    GpuTextureDesc d;
    d.name = key;
    d.format = SG_PIXELFORMAT_RGBA8;
    d.width = size;
    d.height = size;
    d.mips = mips;
    d.faces = 6;
    d.data = packed.data();
    d.size = packed.size();
    d.flags = flags;
    d.tag = tag;
    return create_gpu_texture(d);
}

// Loads <key> from .gtex, then from source images. `found` reports whether
// any candidate file existed (errors other than "missing" are logged).
Handle load_from_files(const char* key, u32 flags, MemTag tag, bool* found) {
    TextureState& s = ts();
    Handle h;
    *found = false;
    char path[kFsMaxPath];
    str_format(path, sizeof(path), "%s.gtex", key);
    Result<Blob> blob = fs_read(path, MemTag::Temp);
    if (blob) {
        *found = true;
        h = load_gtex(key, *blob, flags, tag);
    } else if (blob.code() != ErrorCode::NotFound) {
        *found = true;
        log_warn("render: %s", blob.error().message);
    }
    if (!s.textures.valid(h)) {
        bool source_found = false;
        h = (flags & TEX_CUBEMAP) ? load_source_cube(key, flags, tag, &source_found)
                                  : load_source_2d(key, flags, tag, &source_found);
        *found = *found || source_found;
    }
    return h;
}

void* pack_handle(Handle h) {
    return reinterpret_cast<void*>(static_cast<uintptr_t>(h.index) | (static_cast<uintptr_t>(h.generation) << 32));
}

Handle unpack_handle(void* p) {
    const uintptr_t v = reinterpret_cast<uintptr_t>(p);
    return Handle{static_cast<u32>(v & 0xFFFFFFFFu), static_cast<u32>(v >> 32)};
}

// fs watch callback (dev mode): rebuilds the texture from the files that now
// serve its name and swaps the GPU objects in place, so handles stay valid.
void on_texture_file_changed(const char* path, void* user) {
    TextureState& s = ts();
    const Handle h = unpack_handle(user);
    TextureRecord* r = s.textures.get(h);
    if (!r) return;
    bool found = false;
    const Handle fresh = load_from_files(r->name, r->info.flags, r->info.tag, &found);
    TextureRecord* n = s.textures.get(fresh);
    r = s.textures.get(h);  // the table does not move, but stay defensive
    if (!n || !r) {
        log_warn("render: hot reload of %s failed (%s); keeping the old texture", r ? r->name : "?", path);
        return;
    }
    // Swap GPU objects and their size info; destroying `fresh` then frees
    // the old ones (and their memory accounting).
    const TextureInfo old_info = r->info;
    const sg_image old_image = r->image;
    const sg_view old_view = r->view;
    r->image = n->image;
    r->view = n->view;
    r->info.width = n->info.width;
    r->info.height = n->info.height;
    r->info.mip_count = n->info.mip_count;
    r->info.face_count = n->info.face_count;
    r->info.format = n->info.format;
    r->info.gtex_flags = n->info.gtex_flags;
    r->info.gpu_bytes = n->info.gpu_bytes;
    r->info.has_alpha = n->info.has_alpha;
    n->image = old_image;
    n->view = old_view;
    n->info.gpu_bytes = old_info.gpu_bytes;
    n->info.tag = old_info.tag;
    destroy_record(fresh);
    ++s.reload_count;
    log_info("render: reloaded %s (%dx%d) after a change to %s", r->name, r->info.width, r->info.height, path);
}

void watch_texture(Handle h) {
    if (!fs_dev_mode()) return;
    TextureRecord* r = ts().textures.get(h);
    if (!r || r->builtin || r->info.dynamic) return;
    char path[kFsMaxPath];
    str_format(path, sizeof(path), "%s.gtex", r->name);
    r->watches[0] = fs_watch(path, on_texture_file_changed, pack_handle(h));
    str_format(path, sizeof(path), (r->info.flags & TEX_CUBEMAP) ? "%s_ft.png" : "%s.png", r->name);
    r->watches[1] = fs_watch(path, on_texture_file_changed, pack_handle(h));
}

// --- samplers -----------------------------------------------------------------

i32 parse_filter_mode() {
    const std::string_view v = trim(r_texture_filter.view());
    if (str_iequal(v, "nearest") || v == "0" || str_iequal(v, "point")) return 0;
    if (str_iequal(v, "bilinear") || v == "1" || str_iequal(v, "linear")) return 1;
    if (str_iequal(v, "trilinear") || v == "2") return 2;
    static u32 warned_for = ~0u;
    if (warned_for != r_texture_filter.modified_count()) {
        warned_for = r_texture_filter.modified_count();
        log_warn("r_texture_filter: unknown value '%s' (nearest, bilinear, trilinear); using trilinear",
                 r_texture_filter.str());
    }
    return 2;
}

sg_sampler make_sampler(sg_filter min_mag, sg_filter mip, sg_wrap wrap, u32 aniso, const char* label) {
    sg_sampler_desc d{};
    d.min_filter = min_mag;
    d.mag_filter = min_mag;
    d.mipmap_filter = mip;
    d.wrap_u = wrap;
    d.wrap_v = wrap;
    d.wrap_w = wrap;
    d.max_anisotropy = aniso;
    d.label = label;
    return sg_make_sampler(&d);
}

void create_samplers() {
    TextureState& s = ts();
    for (sg_sampler& smp : s.samplers) {
        if (smp.id != SG_INVALID_ID) sg_destroy_sampler(smp);
        smp = sg_sampler{};
    }
    const i32 mode = parse_filter_mode();
    sg_filter world_minmag = mode == 0 ? SG_FILTER_NEAREST : SG_FILTER_LINEAR;
    sg_filter world_mip = mode == 2 ? SG_FILTER_LINEAR : SG_FILTER_NEAREST;
    u32 aniso = 1;
    if (mode == 2) {
        const i32 a = r_anisotropy.i();
        aniso = static_cast<u32>(a < 1 ? 1 : (a > 16 ? 16 : a));
    }
    const sg_filter lm = r_lightmap_filter.i() == 0 ? SG_FILTER_NEAREST : SG_FILTER_LINEAR;
    auto at = [&](SamplerKind k) -> sg_sampler& { return s.samplers[static_cast<usize>(k)]; };
    at(SamplerKind::World) = make_sampler(world_minmag, world_mip, SG_WRAP_REPEAT, aniso, "smp.world");
    at(SamplerKind::WorldClamp) =
        make_sampler(world_minmag, world_mip, SG_WRAP_CLAMP_TO_EDGE, aniso, "smp.world_clamp");
    at(SamplerKind::Lightmap) = make_sampler(lm, SG_FILTER_NEAREST, SG_WRAP_CLAMP_TO_EDGE, 1, "smp.lightmap");
    at(SamplerKind::LinearClamp) =
        make_sampler(SG_FILTER_LINEAR, SG_FILTER_LINEAR, SG_WRAP_CLAMP_TO_EDGE, 1, "smp.linear_clamp");
    at(SamplerKind::NearestClamp) =
        make_sampler(SG_FILTER_NEAREST, SG_FILTER_NEAREST, SG_WRAP_CLAMP_TO_EDGE, 1, "smp.nearest_clamp");
    at(SamplerKind::LinearRepeat) =
        make_sampler(SG_FILTER_LINEAR, SG_FILTER_LINEAR, SG_WRAP_REPEAT, 1, "smp.linear_repeat");
    at(SamplerKind::NearestRepeat) =
        make_sampler(SG_FILTER_NEAREST, SG_FILTER_NEAREST, SG_WRAP_REPEAT, 1, "smp.nearest_repeat");
    s.filter_modified = r_texture_filter.modified_count();
    s.aniso_modified = r_anisotropy.modified_count();
    s.lightmap_modified = r_lightmap_filter.modified_count();
    ++s.sampler_generation;
    static const char* const kModes[] = {"nearest", "bilinear", "trilinear"};
    log_debug("render: samplers: %s, anisotropy %u, lightmaps %s", kModes[mode], aniso,
              lm == SG_FILTER_NEAREST ? "nearest" : "bilinear");
}

Handle make_builtin(const char* name, i32 w, i32 h, const u8* rgba, i32 mips_from_chain) {
    Array<u8> chain(MemTag::Temp);
    i32 mips = 1;
    const u8* data = rgba;
    usize size = static_cast<usize>(w) * static_cast<usize>(h) * 4;
    if (mips_from_chain && mip_build_chain(rgba, w, h, 4, true, 0, MemTag::Temp, &chain, &mips)) {
        data = chain.data();
        size = chain.size();
    }
    GpuTextureDesc d;
    d.name = name;
    d.width = w;
    d.height = h;
    d.mips = mips;
    d.data = data;
    d.size = size;
    d.builtin = true;
    d.tag = MemTag::RenderTextures;
    return create_gpu_texture(d);
}

void cache_insert(Handle h, const char* key) {
    TextureState& s = ts();
    TextureRecord* r = s.textures.get(h);
    if (!r) return;
    r->name_hash = hash_string(key);
    if (s.by_name.insert(r->name_hash, h)) r->cached = true;
}

}  // namespace

// ---------------------------------------------------------------------------
// Subsystem lifetime
// ---------------------------------------------------------------------------

namespace render_detail {

bool textures_init() {
    TextureState& s = ts();
    if (s.initialized) return true;
    if (!s.textures.init(kMaxTextures, MemTag::Core)) return false;
    s.by_name.reserve(512);
    create_samplers();
    const u8 white[4] = {255, 255, 255, 255};
    const u8 black[4] = {0, 0, 0, 255};
    s.white = make_builtin("*white", 1, 1, white, 0);
    s.black = make_builtin("*black", 1, 1, black, 0);
    u8 checker[64 * 64 * 4];
    texture_make_checker(checker, 64, 64, 8);
    s.placeholder = make_builtin("*placeholder", 64, 64, checker, 1);
    if (TextureRecord* r = s.textures.get(s.placeholder)) r->info.placeholder = true;
    if (!s.textures.valid(s.white) || !s.textures.valid(s.black) || !s.textures.valid(s.placeholder)) {
        log_error("render: cannot create the built-in textures");
        return false;
    }
    s.initialized = true;
    return true;
}

void textures_shutdown() {
    TextureState& s = ts();
    if (!s.initialized && s.textures.capacity() == 0) return;
    // Destroy everything, including leaked (still referenced) textures.
    u32 leaked = 0;
    s.textures.for_each([&](Handle h, TextureRecord& r) {
        if (!r.builtin && r.info.refcount > 0) ++leaked;
        destroy_record(h);
    });
    if (leaked) log_debug("render: %u textures still referenced at shutdown", leaked);
    for (sg_sampler& smp : s.samplers) {
        if (smp.id != SG_INVALID_ID) sg_destroy_sampler(smp);
        smp = sg_sampler{};
    }
    s.by_name.clear();
    s.reported_missing.clear();
    s.pending.clear();
    s.textures.shutdown();
    s.total_bytes = 0;
    s.initialized = false;
}

void textures_begin_frame() {
    TextureState& s = ts();
    if (!s.initialized) return;
    if (s.filter_modified != r_texture_filter.modified_count() || s.aniso_modified != r_anisotropy.modified_count() ||
        s.lightmap_modified != r_lightmap_filter.modified_count()) {
        create_samplers();
    }
}

void textures_flush_uploads() {
    TextureState& s = ts();
    if (!s.initialized) return;
    for (const PendingCopy& c : s.pending) {
        if (!s.textures.valid(c.texture)) continue;
        sg_copy_buffer_to_image(&c.desc);
    }
    s.pending.clear();
    s.flushed_frame = render_frame_index();
}

}  // namespace render_detail

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

TextureHandle texture_load(std::string_view name, u32 flags, MemTag tag) {
    TextureState& s = ts();
    if (!s.initialized) {
        log_error("render: texture_load before render_init");
        return TextureHandle{};
    }
    char key[kMaxNameLength];
    if (!make_key(name, key, sizeof(key))) {
        log_warn("render: invalid texture name '%.*s'", static_cast<int>(name.size()), name.data());
        return (flags & (TEX_NO_PLACEHOLDER | TEX_OPTIONAL)) ? TextureHandle{} : to_public(s.placeholder);
    }
    const u64 key_hash = hash_string(key);
    const bool use_cache = !(flags & TEX_NO_CACHE);
    if (use_cache) {
        if (Handle* found = s.by_name.find(key_hash)) {
            TextureRecord* r = s.textures.get(*found);
            if (r && std::strcmp(r->name, key) == 0) {
                ++r->info.refcount;
                return to_public(*found);
            }
        }
    }

    bool found = false;
    const Handle h = load_from_files(key, flags, tag, &found);
    if (!s.textures.valid(h)) {
        if (s.reported_missing.insert(key_hash, 1)) {
            if (!found && !(flags & TEX_OPTIONAL)) {
                log_warn("render: texture '%s' not found (.gtex/.png/.tga)%s", key,
                         (flags & TEX_NO_PLACEHOLDER) ? "" : "; using the checker");
            }
        }
        if (flags & (TEX_NO_PLACEHOLDER | TEX_OPTIONAL)) return TextureHandle{};
        return to_public(s.placeholder);
    }
    if (use_cache) cache_insert(h, key);
    watch_texture(h);
    if (TextureRecord* r = s.textures.get(h)) {
        log_debug("render: loaded %s (%dx%d, %d mips%s, %zu KiB)", key, r->info.width, r->info.height,
                  r->info.mip_count, r->info.face_count == 6 ? ", cube" : "", r->info.gpu_bytes / 1024);
    }
    return to_public(h);
}

TextureHandle texture_create(const TextureCreateDesc& desc) {
    TextureState& s = ts();
    if (!s.initialized) return TextureHandle{};
    if (desc.width <= 0 || desc.height <= 0 || desc.width > kTextureMaxSize || desc.height > kTextureMaxSize ||
        !desc.data) {
        log_error("render: texture_create: bad arguments (%dx%d)", desc.width, desc.height);
        return TextureHandle{};
    }
    const i32 channels = desc.format == TexturePixelFormat::R8 ? 1 : 4;
    const u8 gfmt = channels == 1 ? gtex::kFormatR8 : gtex::kFormatRGBA8;
    i32 mips = desc.mip_count > 0 ? desc.mip_count : 1;
    const i32 full = texture_full_mip_count(desc.width, desc.height);
    if (mips > full) mips = full;
    Array<u8> chain(MemTag::Temp);
    const void* data = desc.data;
    usize size = 0;
    if (desc.generate_mips) {
        if (desc.data_size < gtex_mip_bytes(gfmt, desc.width, desc.height)) {
            log_error("render: texture_create: not enough data");
            return TextureHandle{};
        }
        if (!mip_build_chain(static_cast<const u8*>(desc.data), desc.width, desc.height, channels, desc.srgb_mips, 0,
                             MemTag::Temp, &chain, &mips)) {
            return TextureHandle{};
        }
        data = chain.data();
        size = chain.size();
    } else {
        for (i32 m = 0; m < mips; ++m) {
            const i32 mw = (desc.width >> m) > 0 ? (desc.width >> m) : 1;
            const i32 mh = (desc.height >> m) > 0 ? (desc.height >> m) : 1;
            size += gtex_mip_bytes(gfmt, mw, mh);
        }
        if (desc.data_size < size) {
            log_error("render: texture_create: %zu bytes given, %zu needed", desc.data_size, size);
            return TextureHandle{};
        }
    }
    char key[kMaxNameLength] = "";
    if (desc.name && !make_key(desc.name, key, sizeof(key))) str_copy(key, sizeof(key), desc.name);
    GpuTextureDesc d;
    d.name = key;
    d.format = channels == 1 ? SG_PIXELFORMAT_R8 : SG_PIXELFORMAT_RGBA8;
    d.width = desc.width;
    d.height = desc.height;
    d.mips = mips;
    d.data = data;
    d.size = size;
    d.flags = desc.flags;
    d.tag = desc.tag;
    d.has_alpha = channels == 4;
    Handle h = create_gpu_texture(d);
    if (s.textures.valid(h) && desc.name && key[0] && !(desc.flags & TEX_NO_CACHE)) {
        // Replace an existing cache entry of the same name only if it is free.
        if (!s.by_name.find(hash_string(key))) cache_insert(h, key);
    }
    return to_public(h);
}

TextureHandle texture_create_dynamic(i32 width, i32 height, TexturePixelFormat format, const char* name, MemTag tag) {
    TextureState& s = ts();
    if (!s.initialized) return TextureHandle{};
    if (width <= 0 || height <= 0 || width > kTextureMaxSize || height > kTextureMaxSize) {
        log_error("render: texture_create_dynamic: bad size %dx%d", width, height);
        return TextureHandle{};
    }
    const i32 bpp = format == TexturePixelFormat::R8 ? 1 : 4;
    GpuTextureDesc d;
    d.name = name ? name : "dynamic";
    d.format = bpp == 1 ? SG_PIXELFORMAT_R8 : SG_PIXELFORMAT_RGBA8;
    d.width = width;
    d.height = height;
    d.dynamic = true;
    d.tag = tag;
    d.has_alpha = bpp == 4;
    Handle h = create_gpu_texture(d);
    TextureRecord* r = s.textures.get(h);
    if (!r) return TextureHandle{};
    // Staging: one full texture's worth of rows per frame (rows padded to 4 bytes).
    const usize row = (static_cast<usize>(width) * static_cast<usize>(bpp) + 3) & ~static_cast<usize>(3);
    r->staging_size = row * static_cast<usize>(height);
    sg_buffer_desc bd{};
    bd.size = r->staging_size;
    bd.usage.vertex_buffer = false;
    bd.usage.staging_buffer = true;
    bd.usage.write_transient = true;
    bd.usage.copy_src = true;
    bd.label = d.name;
    r->staging = sg_make_buffer(&bd);
    if (sg_query_buffer_state(r->staging) != SG_RESOURCESTATE_VALID) {
        log_error("render: cannot create the staging buffer of '%s'", d.name);
        r->staging = sg_buffer{};
        r->staging_size = 0;
        destroy_record(h);
        return TextureHandle{};
    }
    mem_track_external(MemTag::RenderBuffers, static_cast<i64>(r->staging_size));
    return to_public(h);
}

bool texture_update(TextureHandle texture, i32 x, i32 y, i32 width, i32 height, const void* pixels, i32 row_pitch) {
    TextureState& s = ts();
    TextureRecord* r = record(texture);
    if (!r || !r->info.dynamic || !pixels) return false;
    if (x < 0 || y < 0 || width <= 0 || height <= 0 || x + width > r->info.width || y + height > r->info.height) {
        log_warn("render: texture_update '%s': rectangle %d,%d %dx%d outside %dx%d", r->name, x, y, width, height,
                 r->info.width, r->info.height);
        return false;
    }
    const u64 frame = render_frame_index();
    if (s.flushed_frame == frame && render_in_frame()) {
        log_warn("render: texture_update '%s' after this frame's uploads were flushed (from a stage?); dropped",
                 r->name);
        return false;
    }
    if (r->staging_frame != frame) {
        r->staging_frame = frame;
        r->staging_used = 0;
    }
    const i32 bpp = r->info.format == SG_PIXELFORMAT_R8 ? 1 : 4;
    const usize tight = static_cast<usize>(width) * static_cast<usize>(bpp);
    const usize row = (tight + 3) & ~static_cast<usize>(3);
    const usize bytes = row * static_cast<usize>(height);
    if (r->staging_used + bytes > r->staging_size || s.pending.full()) {
        log_warn("render: texture_update '%s': staging full this frame (%zu + %zu > %zu bytes); dropped", r->name,
                 r->staging_used, bytes, r->staging_size);
        return false;
    }
    const usize pitch = row_pitch > 0 ? static_cast<usize>(row_pitch) : tight;
    // Write rows into the staging buffer (one transient write per row when
    // the source pitch differs from the padded staging pitch).
    if (pitch == row) {
        sg_write_buffer_desc wd{};
        wd.src.data = sg_range{pixels, bytes};
        wd.dst.buffer = r->staging;
        wd.dst.offset = r->staging_used;
        sg_write_buffer_transient(&wd);
    } else {
        // Repack rows into the thread's scratch arena (no heap use in the
        // frame), or write row by row when the rectangle is too large for it.
        ScratchScope scratch;
        u8* tmp = static_cast<u8*>(scratch.alloc(bytes, 16));
        if (tmp) {
            for (i32 yy = 0; yy < height; ++yy) {
                const usize r_index = static_cast<usize>(yy);
                std::memcpy(tmp + r_index * row, static_cast<const u8*>(pixels) + r_index * pitch, tight);
            }
            sg_write_buffer_desc wd{};
            wd.src.data = sg_range{tmp, bytes};
            wd.dst.buffer = r->staging;
            wd.dst.offset = r->staging_used;
            sg_write_buffer_transient(&wd);
        } else {
            for (i32 yy = 0; yy < height; ++yy) {
                sg_write_buffer_desc wd{};
                wd.src.data = sg_range{static_cast<const u8*>(pixels) + static_cast<usize>(yy) * pitch, tight};
                wd.dst.buffer = r->staging;
                wd.dst.offset = r->staging_used + static_cast<usize>(yy) * row;
                sg_write_buffer_transient(&wd);
            }
        }
    }
    PendingCopy c;
    c.texture = to_internal(texture);
    c.desc = sg_copy_buffer_to_image_desc{};
    c.desc.src.buffer = r->staging;
    c.desc.src.offset = r->staging_used;
    c.desc.src.bytes_per_row = static_cast<int>(row);
    c.desc.src.bytes_per_slice = static_cast<int>(bytes);
    c.desc.dst.image = r->image;
    c.desc.dst.mip_level = 0;
    c.desc.dst.x = x;
    c.desc.dst.y = y;
    c.desc.dst.slice = 0;
    c.desc.size.width = width;
    c.desc.size.height = height;
    c.desc.size.num_slices = 1;
    s.pending.push_back(c);
    r->staging_used += bytes;
    render_detail::stats_add_uploaded(bytes);
    return true;
}

void texture_release(TextureHandle texture) {
    TextureRecord* r = record(texture);
    if (!r || r->builtin) return;
    if (r->info.refcount > 0) --r->info.refcount;
    if (r->info.refcount == 0) destroy_record(to_internal(texture));
}

bool texture_valid(TextureHandle texture) { return record(texture) != nullptr; }

const TextureInfo* texture_info(TextureHandle texture) {
    TextureRecord* r = record(texture);
    return r ? &r->info : nullptr;
}

sg_view texture_view(TextureHandle texture) {
    TextureRecord* r = record(texture);
    if (r) return r->view;
    TextureRecord* p = ts().textures.get(ts().placeholder);
    return p ? p->view : sg_view{};
}

sg_image texture_image(TextureHandle texture) {
    TextureRecord* r = record(texture);
    if (r) return r->image;
    TextureRecord* p = ts().textures.get(ts().placeholder);
    return p ? p->image : sg_image{};
}

TextureHandle texture_white() { return to_public(ts().white); }
TextureHandle texture_black() { return to_public(ts().black); }
TextureHandle texture_placeholder() { return to_public(ts().placeholder); }
u32 texture_count() { return ts().textures.size(); }
u32 texture_reload_count() { return ts().reload_count; }
usize texture_total_bytes() { return ts().total_bytes; }

sg_sampler render_sampler(SamplerKind kind) {
    const usize i = static_cast<usize>(kind);
    return i < static_cast<usize>(SamplerKind::Count) ? ts().samplers[i] : sg_sampler{};
}

u32 render_sampler_generation() { return ts().sampler_generation; }
i32 render_texture_filter_mode() { return parse_filter_mode(); }

}  // namespace grim
