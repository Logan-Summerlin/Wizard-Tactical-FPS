// .gtex: Grimoire texture, version 1. Written by `texc`, read by engine/render.
//
//   Header
//   for face in [0, face_count):         (1, or 6 for cube maps: +X -X +Y -Y +Z -Z)
//     for mip in [0, mip_count):         (largest first)
//       uint32_t byte_size
//       uint8_t  data[byte_size]          (block-compressed rows, top row first)
//
// Formats are chosen by texc: BC1 for opaque, BC3 for alpha, BC4 for single
// channel detail/mask maps, RGBA8 when uncompressed output is requested.
// Renderers that lack BC support decode to RGBA8 at load (engine/render).
#pragma once

#include <cstdint>

namespace grim::gtex {

constexpr uint32_t kMagic   = 0x58455447u;  // "GTEX"
constexpr uint32_t kVersion = 1;

enum Format : uint8_t {
    kFormatRGBA8 = 0,
    kFormatBC1   = 1,   // RGB + 1-bit alpha, 8 bytes per 4x4 block
    kFormatBC3   = 2,   // RGBA, 16 bytes per 4x4 block
    kFormatBC4   = 3,   // single channel, 8 bytes per 4x4 block
    kFormatR8    = 4,
};

enum Flags : uint32_t {
    kFlagAlphaTest  = 1u << 0,   // '{' textures: alpha is a cut-out mask
    kFlagCubemap    = 1u << 1,   // face_count == 6
    kFlagFullbright = 1u << 2,   // material ignores lightmaps
    kFlagSrgb       = 1u << 3,   // colour data authored in sRGB (informational; Grimoire renders in gamma space)
    kFlagNoMips     = 1u << 4,
    kFlagPalettized = 1u << 5,   // source was quantised to a 256-colour palette
};

struct Header {
    uint32_t magic;
    uint32_t version;
    uint16_t width;          // of mip 0
    uint16_t height;
    uint8_t  format;         // Format
    uint8_t  mip_count;
    uint8_t  face_count;     // 1 or 6
    uint8_t  reserved;
    uint32_t flags;          // Flags
    uint32_t source_width;   // authored size before downsampling (UV normalisation uses width/height)
    uint32_t source_height;
};

}  // namespace grim::gtex
