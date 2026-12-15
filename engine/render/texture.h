// Textures and samplers (PROJECT_PLAN 6.5, ADR-0013).
//
// Loading (load time, main thread):
//
//   TextureHandle t = texture_load("textures/gb_floor");     // name-keyed cache
//   ...
//   sg_bindings b{};
//   b.views[VIEW_albedo] = texture_view(t);                    // sokol texture view
//   b.samplers[SMP_albedo] = render_sampler(SamplerKind::World);
//   ...
//   texture_release(t);                                         // refcounted
//
// texture_load(name) tries, in order, through the VFS (engine/fs):
//   <name>.gtex   compiled by texc: RGBA8 / R8 / BC1 / BC3 / BC4, all mips,
//                 cube maps with 6 faces. When the GPU lacks BC sampling (or
//                 r_force_bc_decode 1) BC1/BC3 are decoded to RGBA8 and BC4
//                 to R8 on the CPU (same channel semantics as the GPU path).
//   <name>.png, <name>.tga   source images (dev fallback): RGBA8, mips built
//                 on the CPU with a box filter in linear light.
//   cube maps (TEX_CUBEMAP) also accept <name>_ft/_bk/_lf/_rt/_up/_dn.png
//                 (tools/content_gen/README.md orientation). They are
//                 re-oriented exactly like texc --cubemap does, so every
//                 cube map, .gtex or PNG, is sampled with the ENGINE
//                 direction as the lookup vector: texture(cube, d), no
//                 swizzle (cube_faces_source_to_api in texture_codec.h).
// A known extension in `name` (".gtex", ".png", ".tga") is ignored, so
// "textures/a.png" and "textures/a" are the same cache entry.
// Missing or broken textures log once and return the shared magenta/black
// checker (unless TEX_NO_PLACEHOLDER), so callers never get an invalid
// handle by accident.
//
// GPU memory is estimated per texture (all mips and faces) and reported with
// mem_track_external() under the tag given at load (default
// MemTag::RenderTextures; lightmaps use RenderLightmaps).
//
// Samplers come from cvars and are shared:
//   SamplerKind::World       r_texture_filter (nearest|bilinear|trilinear) +
//                            r_anisotropy (trilinear only), repeat
//   SamplerKind::WorldClamp  same filtering, clamp to edge
//   SamplerKind::Lightmap    r_lightmap_filter (0 nearest "chunky luxels",
//                            1 bilinear), clamp, no mip filtering
//   LinearClamp / NearestClamp / LinearRepeat / NearestRepeat  fixed (UI,
//                            fonts, screen copies)
// Hot reload (dev): with FsConfig::dev_mode and fs_hotreload 1, every
// texture loaded by name is watched (<name>.gtex and its source image); an
// edit rebuilds it in place on the main thread (fs_poll_watches).
//
// When those cvars change the samplers are recreated at the next
// render_begin_frame and render_sampler_generation() increments: fetch
// render_sampler() when building bindings each frame (it is a table read),
// or re-fetch when the generation changes. Textures never need reloading.
//
// Dynamic textures (lightmap style pages, video, UI atlases built at
// runtime) are updated with texture_update(); the data is staged at once and
// copied to the GPU texture before the frame's swapchain pass (outside any
// pass), so call it between render_begin_frame and render_end_frame or
// before the first frame (not from inside a Main-phase stage).
#pragma once

#include <sokol_gfx.h>

#include <string_view>

#include "engine/core/memory.h"
#include "engine/core/types.h"

namespace grim {

struct TextureHandle {
    u32 index = 0;
    u32 generation = 0;  // 0 = invalid
    constexpr bool valid() const { return generation != 0; }
    constexpr explicit operator bool() const { return generation != 0; }
    constexpr bool operator==(const TextureHandle&) const = default;
};

enum TextureFlags : u32 {
    TEX_NONE = 0,
    TEX_NO_MIPS = 1u << 0,         // source images: do not build mips (UI images drawn 1:1)
    TEX_CUBEMAP = 1u << 1,         // load as a cube map
    TEX_NO_PLACEHOLDER = 1u << 2,  // return an invalid handle instead of the checker
    TEX_LINEAR_DATA = 1u << 3,     // not colour (masks, normal maps): mips average raw values
    TEX_NO_CACHE = 1u << 4,        // load a private copy (not shared through the cache)
    TEX_OPTIONAL = 1u << 5,        // a missing file is expected: no warning, invalid handle (implies NO_PLACEHOLDER)
};

enum class TexturePixelFormat : u8 { RGBA8, R8 };

enum class SamplerKind : u8 {
    World,
    WorldClamp,
    Lightmap,
    LinearClamp,
    NearestClamp,
    LinearRepeat,
    NearestRepeat,
    Count
};

struct TextureInfo {
    const char* name = "";  // cache key (normalised, no extension); "" for unnamed
    i32 width = 0;
    i32 height = 0;
    i32 mip_count = 0;
    i32 face_count = 0;                            // 1 or 6
    sg_pixel_format format = SG_PIXELFORMAT_NONE;  // format on the GPU
    u32 flags = 0;                                 // TextureFlags used to create it
    u32 gtex_flags = 0;                            // gtex::Flags of the file (alpha test, fullbright, ...)
    usize gpu_bytes = 0;                           // estimate tracked under `tag`
    MemTag tag = MemTag::RenderTextures;
    bool placeholder = false;  // this is the missing-texture checker
    bool dynamic = false;      // created with texture_create_dynamic
    bool has_alpha = false;    // any texel with alpha < 255 (source images / BC3 / alpha-test flag)
    u32 refcount = 0;
};

// Loads (or returns the cached) texture; increments its reference count.
TextureHandle texture_load(std::string_view name, u32 flags = TEX_NONE, MemTag tag = MemTag::RenderTextures);

// Creates a texture from pixels in memory. `mip_data` holds `mip_count`
// tightly packed mips (largest first) for each face (face-major), or only
// mip 0 when `generate_mips` is set (RGBA8/R8 only). `name` may be nullptr
// (not cached) or a name to register in the cache.
struct TextureCreateDesc {
    const char* name = nullptr;
    i32 width = 0;
    i32 height = 0;
    TexturePixelFormat format = TexturePixelFormat::RGBA8;
    const void* data = nullptr;
    usize data_size = 0;
    i32 mip_count = 1;
    bool generate_mips = false;
    bool srgb_mips = true;  // colour data: average generated mips in linear light
    u32 flags = TEX_NONE;
    MemTag tag = MemTag::RenderTextures;
};
TextureHandle texture_create(const TextureCreateDesc& desc);

// Dynamic texture (single mip, one face), contents undefined until updated.
TextureHandle texture_create_dynamic(i32 width, i32 height, TexturePixelFormat format, const char* name,
                                     MemTag tag = MemTag::RenderTextures);
// Replaces a rectangle of a dynamic texture. `row_pitch` is the byte stride
// of `pixels` (0 = tightly packed). Several updates per frame are fine (each
// is staged immediately; one GPU copy per update runs before the frame's
// pass). Returns false for non-dynamic textures, bad rectangles, a full
// staging buffer (the update is dropped and logged) or when called while the
// frame's uploads were already flushed.
bool texture_update(TextureHandle texture, i32 x, i32 y, i32 width, i32 height, const void* pixels, i32 row_pitch = 0);

// Decrements the reference count; destroys the texture at zero (built-in
// textures are never destroyed).
void texture_release(TextureHandle texture);

bool texture_valid(TextureHandle texture);
// Info of a valid texture, or nullptr.
const TextureInfo* texture_info(TextureHandle texture);
// sokol objects; an invalid handle yields the placeholder's (never an
// invalid id, so a bad handle shows the checker instead of dropping draws).
sg_view texture_view(TextureHandle texture);
sg_image texture_image(TextureHandle texture);

// Built-in textures (always valid after render_init).
TextureHandle texture_white();        // 1x1 opaque white RGBA8
TextureHandle texture_black();        // 1x1 opaque black RGBA8
TextureHandle texture_placeholder();  // 64x64 magenta/black checker

// Number of live textures and their total estimated GPU bytes.
u32 texture_count();
usize texture_total_bytes();
// Incremented by every dev-mode hot reload. A reload replaces the texture's
// sg_image/sg_view in place (the handle stays valid), so code that caches
// texture_view() results must re-fetch them when this changes.
u32 texture_reload_count();

// Shared sampler for a kind (never invalid after render_init).
sg_sampler render_sampler(SamplerKind kind);
// Incremented whenever the samplers are recreated (filter cvars changed).
u32 render_sampler_generation();

// Filter selected by r_texture_filter: 0 nearest, 1 bilinear, 2 trilinear.
i32 render_texture_filter_mode();

}  // namespace grim
