// Textures and samplers.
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

// Creates a texture from pixels in memory. `mip_data` holds `mip_count` tightly packed mips (largest first) for each
// face (face-major), or only mip 0 when `generate_mips` is set (RGBA8/R8 only).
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
// Replaces a rectangle of a dynamic texture. `row_pitch` is the byte stride of `pixels` (0 = tightly packed). Several
// updates per frame are fine (each is staged immediately; one GPU copy per update runs before the frame's pass).
bool texture_update(TextureHandle texture, i32 x, i32 y, i32 width, i32 height, const void* pixels, i32 row_pitch = 0);

// Decrements the reference count; destroys the texture at zero (built-in
// textures are never destroyed).
void texture_release(TextureHandle texture);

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
// Incremented by every dev-mode hot reload. A reload replaces the texture's sg_image/sg_view in place (the handle stays
// valid), so code that caches texture_view() results must re-fetch them when this changes.
u32 texture_reload_count();

// Shared sampler for a kind (never invalid after render_init).
sg_sampler render_sampler(SamplerKind kind);
// Incremented whenever the samplers are recreated (filter cvars changed).
u32 render_sampler_generation();

}  // namespace grim
