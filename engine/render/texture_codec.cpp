// CPU texture codecs (see texture_codec.h). Implemented from the public
// format descriptions: S3TC/BC1-3 (DirectX "Block Compression" docs) and
// BC4 (RGTC1).
#include "engine/render/texture_codec.h"

#include <cmath>
#include <cstring>

#include "engine/core/bitstream.h"
#include "engine/core/log.h"

#include "stb_image.h"
#include "stb_image_write.h"

namespace grim {

// ---------------------------------------------------------------------------
// Sizes
// ---------------------------------------------------------------------------

i32 texture_full_mip_count(i32 width, i32 height) {
    i32 size = width > height ? width : height;
    i32 count = 1;
    while (size > 1) {
        size >>= 1;
        ++count;
    }
    return count;
}

bool gtex_format_is_bc(u8 format) {
    return format == gtex::kFormatBC1 || format == gtex::kFormatBC3 || format == gtex::kFormatBC4;
}

usize gtex_mip_bytes(u8 format, i32 width, i32 height) {
    if (width <= 0 || height <= 0) return 0;
    const usize w = static_cast<usize>(width);
    const usize h = static_cast<usize>(height);
    const usize bw = (w + 3) / 4;
    const usize bh = (h + 3) / 4;
    switch (format) {
        case gtex::kFormatRGBA8: return w * h * 4;
        case gtex::kFormatR8: return w * h;
        case gtex::kFormatBC1: return bw * bh * 8;
        case gtex::kFormatBC3: return bw * bh * 16;
        case gtex::kFormatBC4: return bw * bh * 8;
        default: return 0;
    }
}

const char* gtex_format_name(u8 format) {
    switch (format) {
        case gtex::kFormatRGBA8: return "rgba8";
        case gtex::kFormatBC1: return "bc1";
        case gtex::kFormatBC3: return "bc3";
        case gtex::kFormatBC4: return "bc4";
        case gtex::kFormatR8: return "r8";
        default: return "unknown";
    }
}

// ---------------------------------------------------------------------------
// .gtex parsing
// ---------------------------------------------------------------------------

Status gtex_parse(const void* data, usize size, const char* name, GtexImage* out) {
    if (!out) return make_error(ErrorCode::InvalidArgument, "gtex_parse: null output");
    *out = GtexImage{};
    if (!name) name = "?";
    if (!data) return make_error(ErrorCode::InvalidArgument, "%s: no data", name);

    ByteReader reader(static_cast<const u8*>(data), size);
    gtex::Header h{};
    h.magic = reader.read<u32>();
    h.version = reader.read<u32>();
    h.width = reader.read<u16>();
    h.height = reader.read<u16>();
    h.format = reader.read<u8>();
    h.mip_count = reader.read<u8>();
    h.face_count = reader.read<u8>();
    h.reserved = reader.read<u8>();
    h.flags = reader.read<u32>();
    h.source_width = reader.read<u32>();
    h.source_height = reader.read<u32>();
    if (reader.has_error()) return make_error(ErrorCode::Corrupt, "%s: truncated header (%zu bytes)", name, size);
    if (h.magic != gtex::kMagic) return make_error(ErrorCode::Corrupt, "%s: not a .gtex file (bad magic)", name);
    if (h.version != gtex::kVersion) {
        return make_error(ErrorCode::Unsupported, "%s: .gtex version %u (expected %u)", name, h.version,
                          gtex::kVersion);
    }
    if (h.width == 0 || h.height == 0 || h.width > kTextureMaxSize || h.height > kTextureMaxSize) {
        return make_error(ErrorCode::Corrupt, "%s: bad size %ux%u", name, h.width, h.height);
    }
    if (gtex_mip_bytes(h.format, 1, 1) == 0)
        return make_error(ErrorCode::Unsupported, "%s: unknown format %u", name, h.format);
    const i32 full_mips = texture_full_mip_count(h.width, h.height);
    if (h.mip_count == 0 || h.mip_count > full_mips) {
        return make_error(ErrorCode::Corrupt, "%s: bad mip count %u (max %d)", name, h.mip_count, full_mips);
    }
    const bool cube = (h.flags & gtex::kFlagCubemap) != 0;
    if (cube) {
        if (h.face_count != 6) return make_error(ErrorCode::Corrupt, "%s: cube map with %u faces", name, h.face_count);
        if (h.width != h.height) return make_error(ErrorCode::Corrupt, "%s: cube faces are not square", name);
    } else if (h.face_count != 1) {
        return make_error(ErrorCode::Corrupt, "%s: %u faces without the cube map flag", name, h.face_count);
    }

    out->header = h;
    out->width = h.width;
    out->height = h.height;
    out->format = h.format;
    out->mip_count = h.mip_count;
    out->face_count = h.face_count;

    const u8* base = static_cast<const u8*>(data);
    for (i32 face = 0; face < h.face_count; ++face) {
        for (i32 mip = 0; mip < h.mip_count; ++mip) {
            const i32 mw = (h.width >> mip) > 0 ? (h.width >> mip) : 1;
            const i32 mh = (h.height >> mip) > 0 ? (h.height >> mip) : 1;
            const usize expected = gtex_mip_bytes(h.format, mw, mh);
            const u32 byte_size = reader.read<u32>();
            if (reader.has_error()) {
                return make_error(ErrorCode::Corrupt, "%s: truncated at face %d mip %d", name, face, mip);
            }
            if (byte_size != expected) {
                return make_error(ErrorCode::Corrupt, "%s: face %d mip %d is %u bytes, expected %zu", name, face, mip,
                                  byte_size, expected);
            }
            if (reader.remaining() < byte_size) {
                return make_error(ErrorCode::Corrupt, "%s: face %d mip %d data truncated", name, face, mip);
            }
            out->data[face][mip] = base + reader.tell();
            out->size[face][mip] = byte_size;
            reader.skip(byte_size);
        }
    }
    if (reader.has_error()) return make_error(ErrorCode::Corrupt, "%s: truncated data", name);
    if (reader.remaining() != 0) {
        return make_error(ErrorCode::Corrupt, "%s: %zu unexpected trailing bytes", name, reader.remaining());
    }
    return {};
}

// ---------------------------------------------------------------------------
// BC decoding
// ---------------------------------------------------------------------------

namespace {

inline u16 read_u16_le(const u8* p) { return static_cast<u16>(p[0] | (p[1] << 8)); }

// RGB565 -> RGB888 with bit replication (exact for 0 and full scale).
inline void unpack_565(u16 c, u8* rgb) {
    const u32 r = (c >> 11) & 31u;
    const u32 g = (c >> 5) & 63u;
    const u32 b = c & 31u;
    rgb[0] = static_cast<u8>((r << 3) | (r >> 2));
    rgb[1] = static_cast<u8>((g << 2) | (g >> 4));
    rgb[2] = static_cast<u8>((b << 3) | (b >> 2));
}

// Builds the 4-entry RGBA palette of a BC1 colour block.
void bc1_palette(const u8* block, bool allow_three_color, u8 palette[4][4]) {
    const u16 c0 = read_u16_le(block);
    const u16 c1 = read_u16_le(block + 2);
    unpack_565(c0, palette[0]);
    unpack_565(c1, palette[1]);
    palette[0][3] = 255;
    palette[1][3] = 255;
    if (c0 > c1 || !allow_three_color) {
        for (int i = 0; i < 3; ++i) {
            palette[2][i] = static_cast<u8>((2u * palette[0][i] + palette[1][i] + 1u) / 3u);
            palette[3][i] = static_cast<u8>((palette[0][i] + 2u * palette[1][i] + 1u) / 3u);
        }
        palette[2][3] = 255;
        palette[3][3] = 255;
    } else {
        for (int i = 0; i < 3; ++i) {
            palette[2][i] = static_cast<u8>((palette[0][i] + palette[1][i] + 1u) / 2u);
            palette[3][i] = 0;
        }
        palette[2][3] = 255;
        palette[3][3] = 0;  // transparent black
    }
}

void bc1_decode_colors(const u8* block, bool allow_three_color, u8* out_rgba64) {
    u8 palette[4][4];
    bc1_palette(block, allow_three_color, palette);
    const u32 indices = static_cast<u32>(block[4]) | (static_cast<u32>(block[5]) << 8) |
                        (static_cast<u32>(block[6]) << 16) | (static_cast<u32>(block[7]) << 24);
    for (int t = 0; t < 16; ++t) {
        const u32 idx = (indices >> (2 * t)) & 3u;
        std::memcpy(out_rgba64 + t * 4, palette[idx], 4);
    }
}

}  // namespace

void bc1_decode_block(const u8* block, u8* out_rgba64) { bc1_decode_colors(block, true, out_rgba64); }

void bc4_decode_block(const u8* block, u8* out_r16) {
    const u32 r0 = block[0];
    const u32 r1 = block[1];
    u8 palette[8];
    palette[0] = static_cast<u8>(r0);
    palette[1] = static_cast<u8>(r1);
    if (r0 > r1) {
        for (u32 i = 1; i < 7; ++i) palette[i + 1] = static_cast<u8>(((7u - i) * r0 + i * r1 + 3u) / 7u);
    } else {
        for (u32 i = 1; i < 5; ++i) palette[i + 1] = static_cast<u8>(((5u - i) * r0 + i * r1 + 2u) / 5u);
        palette[6] = 0;
        palette[7] = 255;
    }
    // 16 x 3-bit indices, little-endian, texel 0 in the lowest bits.
    u64 bits = 0;
    for (int i = 0; i < 6; ++i) bits |= static_cast<u64>(block[2 + i]) << (8 * i);
    for (int t = 0; t < 16; ++t) out_r16[t] = palette[(bits >> (3 * t)) & 7u];
}

void bc3_decode_block(const u8* block, u8* out_rgba64) {
    u8 alpha[16];
    bc4_decode_block(block, alpha);
    bc1_decode_colors(block + 8, false, out_rgba64);
    for (int t = 0; t < 16; ++t) out_rgba64[t * 4 + 3] = alpha[t];
}

bool bc_decode_image(u8 format, const u8* src, usize src_size, i32 width, i32 height, u8* dst, usize dst_size) {
    if (!src || !dst || width <= 0 || height <= 0) return false;
    if (!gtex_format_is_bc(format)) return false;
    if (src_size < gtex_mip_bytes(format, width, height)) return false;
    const usize channels = format == gtex::kFormatBC4 ? 1 : 4;
    if (dst_size < static_cast<usize>(width) * static_cast<usize>(height) * channels) return false;
    const usize block_bytes = format == gtex::kFormatBC3 ? 16 : 8;
    const i32 bw = (width + 3) / 4;
    const i32 bh = (height + 3) / 4;
    u8 texels[64];
    for (i32 by = 0; by < bh; ++by) {
        for (i32 bx = 0; bx < bw; ++bx) {
            const u8* block =
                src + (static_cast<usize>(by) * static_cast<usize>(bw) + static_cast<usize>(bx)) * block_bytes;
            switch (format) {
                case gtex::kFormatBC1: bc1_decode_block(block, texels); break;
                case gtex::kFormatBC3: bc3_decode_block(block, texels); break;
                default: bc4_decode_block(block, texels); break;
            }
            for (i32 ty = 0; ty < 4; ++ty) {
                const i32 y = by * 4 + ty;
                if (y >= height) break;
                for (i32 tx = 0; tx < 4; ++tx) {
                    const i32 x = bx * 4 + tx;
                    if (x >= width) break;
                    const usize d =
                        (static_cast<usize>(y) * static_cast<usize>(width) + static_cast<usize>(x)) * channels;
                    std::memcpy(dst + d, texels + static_cast<usize>(ty * 4 + tx) * channels, channels);
                }
            }
        }
    }
    return true;
}

// ---------------------------------------------------------------------------
// Mipmaps
// ---------------------------------------------------------------------------

namespace {

constexpr int kLinearLutSize = 16384;

struct SrgbTables {
    f32 to_linear[256];
    u8 to_srgb[kLinearLutSize + 1];
    SrgbTables() {
        for (int i = 0; i < 256; ++i) {
            const f64 c = i / 255.0;
            to_linear[i] = static_cast<f32>(c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4));
        }
        for (int i = 0; i <= kLinearLutSize; ++i) {
            const f64 l = static_cast<f64>(i) / kLinearLutSize;
            const f64 s = l <= 0.0031308 ? l * 12.92 : 1.055 * std::pow(l, 1.0 / 2.4) - 0.055;
            int v = static_cast<int>(s * 255.0 + 0.5);
            to_srgb[i] = static_cast<u8>(v < 0 ? 0 : (v > 255 ? 255 : v));
        }
    }
};

const SrgbTables& srgb_tables() {
    static const SrgbTables tables;
    return tables;
}

inline u8 linear_to_srgb8(f32 l) {
    if (!(l > 0.0f)) return 0;
    if (l >= 1.0f) return 255;
    return srgb_tables().to_srgb[static_cast<int>(l * kLinearLutSize + 0.5f)];
}

inline u8 to_u8(f32 v) {
    const int i = static_cast<int>(v + 0.5f);
    return static_cast<u8>(i < 0 ? 0 : (i > 255 ? 255 : i));
}

}  // namespace

void mip_downsample(const u8* src, i32 width, i32 height, i32 channels, bool srgb, u8* dst) {
    if (!src || !dst || width <= 0 || height <= 0 || (channels != 1 && channels != 4)) return;
    const i32 dw = width > 1 ? width / 2 : 1;
    const i32 dh = height > 1 ? height / 2 : 1;
    const SrgbTables& t = srgb_tables();
    const bool colour_srgb = srgb && channels == 4;
    const usize uw = static_cast<usize>(width);
    const usize uc = static_cast<usize>(channels);
    for (i32 y = 0; y < dh; ++y) {
        const i32 y0 = y * 2 < height ? y * 2 : height - 1;
        const i32 y1 = y * 2 + 1 < height ? y * 2 + 1 : height - 1;
        for (i32 x = 0; x < dw; ++x) {
            const i32 x0 = x * 2 < width ? x * 2 : width - 1;
            const i32 x1 = x * 2 + 1 < width ? x * 2 + 1 : width - 1;
            const u8* s[4] = {
                src + (static_cast<usize>(y0) * uw + static_cast<usize>(x0)) * uc,
                src + (static_cast<usize>(y0) * uw + static_cast<usize>(x1)) * uc,
                src + (static_cast<usize>(y1) * uw + static_cast<usize>(x0)) * uc,
                src + (static_cast<usize>(y1) * uw + static_cast<usize>(x1)) * uc,
            };
            u8* d = dst + (static_cast<usize>(y) * static_cast<usize>(dw) + static_cast<usize>(x)) * uc;
            if (channels == 1) {
                d[0] = static_cast<u8>((s[0][0] + s[1][0] + s[2][0] + s[3][0] + 2) / 4);
                continue;
            }
            const u32 alpha_sum = static_cast<u32>(s[0][3]) + s[1][3] + s[2][3] + s[3][3];
            d[3] = static_cast<u8>((alpha_sum + 2) / 4);
            for (int c = 0; c < 3; ++c) {
                f32 sum = 0.0f;
                f32 weight = 0.0f;
                for (const auto& texel : s) {
                    // Alpha weighting (premultiply-average-unpremultiply);
                    // all-transparent quads fall back to a plain average.
                    const f32 w = alpha_sum > 0 ? static_cast<f32>(texel[3]) : 1.0f;
                    const f32 v = colour_srgb ? t.to_linear[texel[c]] : static_cast<f32>(texel[c]);
                    sum += v * w;
                    weight += w;
                }
                const f32 avg = sum / weight;
                d[c] = colour_srgb ? linear_to_srgb8(avg) : to_u8(avg);
            }
        }
    }
}

bool mip_build_chain(const u8* mip0, i32 width, i32 height, i32 channels, bool srgb, i32 max_mips, MemTag tag,
                     Array<u8>* out, i32* out_mip_count) {
    if (!mip0 || !out || width <= 0 || height <= 0 || (channels != 1 && channels != 4)) return false;
    i32 mips = texture_full_mip_count(width, height);
    if (max_mips > 0 && mips > max_mips) mips = max_mips;
    usize total = 0;
    for (i32 m = 0; m < mips; ++m) {
        const i32 w = (width >> m) > 0 ? (width >> m) : 1;
        const i32 h = (height >> m) > 0 ? (height >> m) : 1;
        total += static_cast<usize>(w) * static_cast<usize>(h) * static_cast<usize>(channels);
    }
    *out = Array<u8>(tag);
    out->resize_uninitialized(total);
    std::memcpy(out->data(), mip0,
                static_cast<usize>(width) * static_cast<usize>(height) * static_cast<usize>(channels));
    usize offset = 0;
    for (i32 m = 1; m < mips; ++m) {
        const i32 pw = (width >> (m - 1)) > 0 ? (width >> (m - 1)) : 1;
        const i32 ph = (height >> (m - 1)) > 0 ? (height >> (m - 1)) : 1;
        const usize prev_size = static_cast<usize>(pw) * static_cast<usize>(ph) * static_cast<usize>(channels);
        mip_downsample(out->data() + offset, pw, ph, channels, srgb, out->data() + offset + prev_size);
        offset += prev_size;
    }
    if (out_mip_count) *out_mip_count = mips;
    return true;
}

// ---------------------------------------------------------------------------
// Images
// ---------------------------------------------------------------------------

namespace {

u32 load_be32(const u8* p) {
    return (static_cast<u32>(p[0]) << 24) | (static_cast<u32>(p[1]) << 16) | (static_cast<u32>(p[2]) << 8) | p[3];
}

// A PNG whose first IDAT chunk is empty. stb_image (the pinned version and
// upstream's master) then reads zero bytes to a null pointer plus zero:
// undefined behaviour, which the fuzz build's UBSan stops on
// (tests/fuzz/README.md: guard third-party bugs in our wrapper). No PNG
// writer emits such a file.
bool png_first_idat_is_empty(const u8* data, usize size) {
    static constexpr u8 kSignature[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    if (size < sizeof(kSignature) || std::memcmp(data, kSignature, sizeof(kSignature)) != 0) return false;
    usize at = sizeof(kSignature);
    while (size - at >= 12) {  // length, type, CRC
        const u32 length = load_be32(data + at);
        if (std::memcmp(data + at + 4, "IDAT", 4) == 0) return length == 0;
        if (length > size - at - 12) return false;
        at += 12 + length;
    }
    return false;
}

}  // namespace

Status image_decode_rgba8(const void* data, usize size, const char* name, MemTag tag, DecodedImage* out, i32 max_size) {
    if (!out) return make_error(ErrorCode::InvalidArgument, "image_decode_rgba8: null output");
    *out = DecodedImage{};
    if (!name) name = "?";
    if (!data || size == 0) return make_error(ErrorCode::Corrupt, "%s: empty image file", name);
    if (size > 0x7FFFFFFFu) return make_error(ErrorCode::LimitExceeded, "%s: image file too large", name);
    if (png_first_idat_is_empty(static_cast<const u8*>(data), size)) {
        return make_error(ErrorCode::Corrupt, "%s: PNG with an empty first IDAT chunk", name);
    }
    int w = 0, h = 0, comp = 0;
    if (!stbi_info_from_memory(static_cast<const stbi_uc*>(data), static_cast<int>(size), &w, &h, &comp)) {
        return make_error(ErrorCode::Corrupt, "%s: unsupported or corrupt image (%s)", name, stbi_failure_reason());
    }
    if (max_size > kTextureMaxSize) max_size = kTextureMaxSize;
    if (w <= 0 || h <= 0 || w > max_size || h > max_size) {
        return make_error(ErrorCode::LimitExceeded, "%s: image size %dx%d out of range", name, w, h);
    }
    stbi_uc* pixels =
        stbi_load_from_memory(static_cast<const stbi_uc*>(data), static_cast<int>(size), &w, &h, &comp, 4);
    if (!pixels) return make_error(ErrorCode::Corrupt, "%s: decode failed (%s)", name, stbi_failure_reason());
    const usize bytes = static_cast<usize>(w) * static_cast<usize>(h) * 4;
    out->pixels = Array<u8>(tag);
    out->pixels.resize_uninitialized(bytes);
    std::memcpy(out->pixels.data(), pixels, bytes);
    stbi_image_free(pixels);
    out->width = w;
    out->height = h;
    out->has_alpha = false;
    for (usize i = 3; i < bytes; i += 4) {
        if (out->pixels[i] != 255) {
            out->has_alpha = true;
            break;
        }
    }
    return {};
}

namespace {

void png_write_callback(void* context, void* data, int size) {
    Array<u8>* out = static_cast<Array<u8>*>(context);
    if (size > 0) out->append(Span<const u8>(static_cast<const u8*>(data), static_cast<usize>(size)));
}

}  // namespace

bool image_encode_png(const u8* pixels, i32 width, i32 height, i32 channels, Array<u8>* out) {
    if (!pixels || !out || width <= 0 || height <= 0 || (channels != 3 && channels != 4)) return false;
    out->clear();
    const int ok = stbi_write_png_to_func(png_write_callback, out, width, height, channels, pixels, width * channels);
    return ok != 0 && !out->empty();
}

void texture_make_checker(u8* rgba, i32 width, i32 height, i32 square) {
    if (!rgba || width <= 0 || height <= 0) return;
    if (square <= 0) square = 8;
    for (i32 y = 0; y < height; ++y) {
        for (i32 x = 0; x < width; ++x) {
            const bool magenta = ((x / square) + (y / square)) % 2 == 0;
            u8* p = rgba + (static_cast<usize>(y) * static_cast<usize>(width) + static_cast<usize>(x)) * 4;
            p[0] = magenta ? 255 : 0;
            p[1] = 0;
            p[2] = magenta ? 255 : 0;
            p[3] = 255;
        }
    }
}

void cube_faces_source_to_api(const u8* const src[6], u8* const dst[6], i32 size, i32 channels) {
    if (size <= 0 || channels <= 0) return;
    // README source faces (engine axes): view axis F, image right R, image top T.
    static const f32 kF[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    static const f32 kR[6][3] = {{0, -1, 0}, {0, 1, 0}, {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}};
    static const f32 kT[6][3] = {{0, 0, 1}, {0, 0, 1}, {0, 0, 1}, {0, 0, 1}, {1, 0, 0}, {1, 0, 0}};
    const f32 n = static_cast<f32>(size);
    const usize side = static_cast<usize>(size);
    const usize uc = static_cast<usize>(channels);
    for (i32 face = 0; face < 6; ++face) {
        for (i32 row = 0; row < size; ++row) {
            for (i32 col = 0; col < size; ++col) {
                // GL/D3D cube rules (OpenGL 4.6 table 8.19) inverted: API face
                // `face` at (sc, tc) is the direction d below.
                const f32 sc = 2.0f * (static_cast<f32>(col) + 0.5f) / n - 1.0f;
                const f32 tc = 2.0f * (static_cast<f32>(row) + 0.5f) / n - 1.0f;
                f32 d[3];
                switch (face) {
                    case 0:
                        d[0] = 1.0f;
                        d[1] = -tc;
                        d[2] = -sc;
                        break;  // +X
                    case 1:
                        d[0] = -1.0f;
                        d[1] = -tc;
                        d[2] = sc;
                        break;  // -X
                    case 2:
                        d[0] = sc;
                        d[1] = 1.0f;
                        d[2] = tc;
                        break;  // +Y
                    case 3:
                        d[0] = sc;
                        d[1] = -1.0f;
                        d[2] = -tc;
                        break;  // -Y
                    case 4:
                        d[0] = sc;
                        d[1] = -tc;
                        d[2] = 1.0f;
                        break;  // +Z
                    default:
                        d[0] = -sc;
                        d[1] = -tc;
                        d[2] = -1.0f;
                        break;  // -Z
                }
                // The source face looking along the same axis; README (u, v).
                const f32 df = d[0] * kF[face][0] + d[1] * kF[face][1] + d[2] * kF[face][2];
                const f32 dr = d[0] * kR[face][0] + d[1] * kR[face][1] + d[2] * kR[face][2];
                const f32 dt = d[0] * kT[face][0] + d[1] * kT[face][1] + d[2] * kT[face][2];
                const f32 u = 0.5f + 0.5f * dr / df;
                const f32 v = 0.5f - 0.5f * dt / df;
                i32 sx = static_cast<i32>(u * n);
                i32 sy = static_cast<i32>(v * n);
                sx = sx < 0 ? 0 : (sx >= size ? size - 1 : sx);
                sy = sy < 0 ? 0 : (sy >= size ? size - 1 : sy);
                const u8* s_px = src[face] + (static_cast<usize>(sy) * side + static_cast<usize>(sx)) * uc;
                u8* d_px = dst[face] + (static_cast<usize>(row) * side + static_cast<usize>(col)) * uc;
                for (i32 c = 0; c < channels; ++c) d_px[c] = s_px[c];
            }
        }
    }
}

}  // namespace grim
