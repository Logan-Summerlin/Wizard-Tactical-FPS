// CPU-side texture data handling used by the texture loader (texture.cpp)
// and unit-tested in tests/client/render: .gtex parsing and validation, BC1 /
// BC3 / BC4 block decoding (fallback for GPUs without S3TC/RGTC), mipmap
// generation (box filter in linear light), image decoding (PNG/TGA through
// stb_image) and the missing-texture checker. No GPU calls here.
//
// Everything that reads file data is bounds-checked and treats input as
// untrusted (PROJECT_PLAN 17): malformed data yields an error, never a crash.
#pragma once

#include "engine/core/array.h"
#include "engine/core/result.h"
#include "engine/core/types.h"
#include "engine/formats/gtex.h"

namespace grim {

inline constexpr i32 kTextureMaxSize = 8192;  // largest accepted width/height
inline constexpr i32 kTextureMaxMips = 14;    // 1 + log2(8192)

// ---------------------------------------------------------------------------
// Sizes
// ---------------------------------------------------------------------------

// Number of mips of a full chain down to 1x1.
i32 texture_full_mip_count(i32 width, i32 height);
// Bytes of one mip level of one face in gtex format `format` (tightly packed;
// BC formats round up to whole 4x4 blocks). 0 for unknown formats.
usize gtex_mip_bytes(u8 format, i32 width, i32 height);
bool gtex_format_is_bc(u8 format);
const char* gtex_format_name(u8 format);  // "rgba8", "bc1", ...

// ---------------------------------------------------------------------------
// .gtex parsing
// ---------------------------------------------------------------------------

struct GtexImage {
    gtex::Header header{};
    i32 width = 0;  // mip 0
    i32 height = 0;
    u8 format = 0;  // gtex::Format
    i32 mip_count = 0;
    i32 face_count = 0;  // 1 or 6
    // Pointers into the parsed buffer (which must outlive this struct).
    const u8* data[6][kTextureMaxMips] = {};
    u32 size[6][kTextureMaxMips] = {};
};

// Validates and indexes a .gtex file held in memory: magic/version, sizes
// (1..8192), format, mip count (<= full chain), face count (1, or 6 with
// kFlagCubemap and square faces), every mip's byte_size equal to the size
// implied by format and dimensions, all data inside the buffer and no
// trailing bytes. `name` is only used in error messages.
Status gtex_parse(const void* data, usize size, const char* name, GtexImage* out);

// ---------------------------------------------------------------------------
// BC decoding
// ---------------------------------------------------------------------------

// Decodes one 8-byte BC1 block into 16 RGBA8 texels (row-major 4x4). With
// c0 <= c1 the block uses 3-colour mode and index 3 is transparent black.
void bc1_decode_block(const u8* block, u8* out_rgba64);
// Decodes one 16-byte BC3 block (8 bytes alpha as BC4, then a BC1 colour
// block always interpreted in 4-colour mode) into 16 RGBA8 texels.
void bc3_decode_block(const u8* block, u8* out_rgba64);
// Decodes one 8-byte BC4 (unsigned) block into 16 single-channel texels.
void bc4_decode_block(const u8* block, u8* out_r16);

// Decodes a whole BC1/BC3 mip into RGBA8 (width*height*4 bytes) or a BC4 mip
// into R8 (width*height bytes). `src_size` must be gtex_mip_bytes(...);
// partial edge blocks are clipped. Returns false on bad arguments.
bool bc_decode_image(u8 format, const u8* src, usize src_size, i32 width, i32 height, u8* dst, usize dst_size);

// ---------------------------------------------------------------------------
// Mipmaps
// ---------------------------------------------------------------------------

// Downsamples `src` (width x height, `channels` = 1 or 4, tightly packed) by
// two in each dimension (odd edges clamp) into dst (max(1, w/2) x max(1, h/2)).
// srgb: colour channels (not alpha, not single-channel data) are averaged in
// linear light. With 4 channels colour is weighted by alpha so transparent
// texels do not bleed dark fringes into lower mips.
void mip_downsample(const u8* src, i32 width, i32 height, i32 channels, bool srgb, u8* dst);

// Builds a complete mip chain: returns a buffer with all mips tightly packed
// (largest first) and writes the number of mips. `mip0` is copied as level 0.
bool mip_build_chain(const u8* mip0, i32 width, i32 height, i32 channels, bool srgb, i32 max_mips, MemTag tag,
                     Array<u8>* out, i32* out_mip_count);

// ---------------------------------------------------------------------------
// Images
// ---------------------------------------------------------------------------

struct DecodedImage {
    Array<u8> pixels;  // RGBA8, rows top first
    i32 width = 0;
    i32 height = 0;
    bool has_alpha = false;  // any texel with alpha < 255
};

// Decodes PNG / TGA / (any format stb_image supports) bytes to RGBA8.
// Rejects images wider or taller than `max_size` (at most kTextureMaxSize)
// before decoding a pixel; callers that cannot afford a 256 MB decode (the
// fuzz target) pass a smaller limit.
Status image_decode_rgba8(const void* data, usize size, const char* name, MemTag tag, DecodedImage* out,
                          i32 max_size = kTextureMaxSize);

// Encodes RGBA8 (or RGB8 with channels == 3) as PNG into `out`.
bool image_encode_png(const u8* pixels, i32 width, i32 height, i32 channels, Array<u8>* out);

// Magenta / black checker (8x8 squares) used for missing textures.
void texture_make_checker(u8* rgba, i32 width, i32 height, i32 square);

// Cube map orientation (one convention engine-wide): a GPU cube map is
// sampled with the ENGINE direction as the lookup vector (texture(cube, d),
// no swizzle), faces stored in API order +X -X +Y -Y +Z -Z. This is what
// texc --cubemap writes into .gtex files (docs/design/content-tools.md).
// Source sky images follow tools/content_gen/README.md (ft bk lf rt up dn,
// each the view along its axis with image right R and top T); this converts
// them into the API faces. `src` and `dst` hold 6 square size x size images
// of `channels` bytes per texel (rows top first); src and dst must not alias.
// The mapping is an exact texel permutation.
void cube_faces_source_to_api(const u8* const src[6], u8* const dst[6], i32 size, i32 channels);

}  // namespace grim
