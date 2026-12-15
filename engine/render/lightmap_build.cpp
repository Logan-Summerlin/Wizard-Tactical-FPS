// CPU lightmap page building and RGBM encoding (see lightmap_build.h).
#include "engine/render/lightmap_build.h"

#include <cmath>
#include <cstring>

#include "engine/bsp/bsp_map.h"

namespace grim {
namespace {

// k[a] = 255 * 255 / (kLightmapRgbmMaxByte * a): maps a channel in luxel
// byte units to its RGBM byte for alpha byte a (decode: rgb * a * 512 / 65025).
struct RgbmTable {
    f32 k[256];
    RgbmTable() {
        k[0] = 0.0f;
        for (int a = 1; a < 256; ++a) k[a] = (255.0f * 255.0f) / (kLightmapRgbmMaxByte * static_cast<f32>(a));
    }
};

const RgbmTable& rgbm_table() {
    static const RgbmTable t;
    return t;
}

inline u8 quantize_channel(f32 v, f32 k) {
    const f32 q = v * k + 0.5f;
    if (!(q > 0.0f)) return 0;  // also catches NaN
    if (q >= 255.0f) return 255;
    return static_cast<u8>(q);
}

}  // namespace

void rgbm_encode_bytes(f32 r, f32 g, f32 b, u8 out[4]) {
    f32 m = r > g ? r : g;
    if (b > m) m = b;
    if (!(m > 0.0f)) {  // black (or negative / NaN input)
        out[0] = out[1] = out[2] = 0;
        out[3] = 1;
        return;
    }
    // Smallest alpha byte with a * 512 / 255 >= m (in luxel byte units).
    f32 af = std::ceil(m * (255.0f / kLightmapRgbmMaxByte));
    if (af < 1.0f) af = 1.0f;
    if (af > 255.0f) af = 255.0f;
    const int a = static_cast<int>(af);
    const f32 k = rgbm_table().k[a];
    out[0] = quantize_channel(r, k);
    out[1] = quantize_channel(g, k);
    out[2] = quantize_channel(b, k);
    out[3] = static_cast<u8>(a);
}

void rgbm_encode(Vec3 light, u8 out[4]) {
    rgbm_encode_bytes(light.x * gbsp::kLuxelOne, light.y * gbsp::kLuxelOne, light.z * gbsp::kLuxelOne, out);
}

namespace {

// Fixed-point compositing (the 10 Hz hot path): layer weights are style
// values in 1/4096 steps, so a luxel sum S is in luxel bytes * 4096 (at most
// 255 * 64 * 4096 * 4 < 2^28). RGBM: a = ceil(max(S) * 255 / (512 * 4096)),
// channel = round(S * 65025 / (512 * 4096 * a)) via a 2^32-scaled table.
constexpr u32 kWeightShift = 12;
constexpr u64 kSumPerAlpha = 512ull << kWeightShift;  // kLightmapRgbmMaxByte in fixed point

struct RgbmFixedTable {
    u64 k[256];
    RgbmFixedTable() {
        k[0] = 0;
        for (u64 a = 1; a < 256; ++a) {
            const long double v = 65025.0L * 4294967296.0L / (static_cast<long double>(kSumPerAlpha) * a);
            k[a] = static_cast<u64>(v + 0.5L);
        }
    }
};

const RgbmFixedTable& rgbm_fixed_table() {
    static const RgbmFixedTable t;
    return t;
}

inline u8 fixed_channel(u32 v, u64 k) {
    const u64 q = (static_cast<u64>(v) * k + (1ull << 31)) >> 32;
    return q > 255u ? static_cast<u8>(255) : static_cast<u8>(q);
}

inline void rgbm_encode_fixed(u32 r, u32 g, u32 b, const u64* table, u8* out) {
    u32 m = r > g ? r : g;
    if (b > m) m = b;
    u64 a = (static_cast<u64>(m) * 255u + (kSumPerAlpha - 1)) / kSumPerAlpha;
    if (a < 1) a = 1;
    if (a > 255) a = 255;
    const u64 k = table[a];
    out[0] = fixed_channel(r, k);
    out[1] = fixed_channel(g, k);
    out[2] = fixed_channel(b, k);
    out[3] = static_cast<u8>(a);
}

inline u32 layer_weight(f32 scale) {
    if (!(scale > 0.0f)) return 0;           // also NaN
    if (scale > 64.0f) scale = 64.0f;
    return static_cast<u32>(scale * static_cast<f32>(1u << kWeightShift) + 0.5f);
}

}  // namespace

void lightmap_composite_block(const u8* layers, u32 layer_count, const f32* layer_scale, u32 w, u32 h, u8* dst,
                              usize dst_pitch) {
    const u64* table = rgbm_fixed_table().k;
    const usize layer_bytes = static_cast<usize>(w) * h * 3u;
    if (layer_count > gbsp::kMaxLightStyles) layer_count = gbsp::kMaxLightStyles;
    u32 wt[gbsp::kMaxLightStyles] = {};
    for (u32 l = 0; l < layer_count; ++l) wt[l] = layer_weight(layer_scale[l]);
    switch (layer_count) {
        case 0:
            for (u32 t = 0; t < h; ++t) {
                u8* row = dst + t * dst_pitch;
                for (u32 s = 0; s < w; ++s) rgbm_encode_fixed(0, 0, 0, table, row + s * 4u);
            }
            return;
        case 1: {
            const u32 w0 = wt[0];
            for (u32 t = 0; t < h; ++t) {
                const u8* a = layers + static_cast<usize>(t) * w * 3u;
                u8* row = dst + t * dst_pitch;
                for (u32 s = 0; s < w; ++s, a += 3) {
                    rgbm_encode_fixed(a[0] * w0, a[1] * w0, a[2] * w0, table, row + s * 4u);
                }
            }
            return;
        }
        case 2: {
            // The common dynamic case: style 0 + one animated style.
            const u32 w0 = wt[0], w1 = wt[1];
            for (u32 t = 0; t < h; ++t) {
                const u8* a = layers + static_cast<usize>(t) * w * 3u;
                const u8* b = a + layer_bytes;
                u8* row = dst + t * dst_pitch;
                for (u32 s = 0; s < w; ++s, a += 3, b += 3) {
                    rgbm_encode_fixed(a[0] * w0 + b[0] * w1, a[1] * w0 + b[1] * w1, a[2] * w0 + b[2] * w1, table,
                                      row + s * 4u);
                }
            }
            return;
        }
        default:
            for (u32 t = 0; t < h; ++t) {
                u8* row = dst + t * dst_pitch;
                for (u32 s = 0; s < w; ++s) {
                    const usize o = (static_cast<usize>(t) * w + s) * 3u;
                    u32 r = 0, g = 0, bl = 0;
                    for (u32 l = 0; l < layer_count; ++l) {
                        const u8* src = layers + l * layer_bytes + o;
                        r += src[0] * wt[l];
                        g += src[1] * wt[l];
                        bl += src[2] * wt[l];
                    }
                    rgbm_encode_fixed(r, g, bl, table, row + s * 4u);
                }
            }
            return;
    }
}

void lightmap_fill_border(u8* page, u32 page_w, u32 page_h, u32 x, u32 y, u32 w, u32 h) {
    if (!page || w == 0 || h == 0) return;
    if (x >= page_w || y >= page_h || x + w > page_w || y + h > page_h) return;
    const usize pitch = static_cast<usize>(page_w) * 4u;
    auto texel = [&](u32 tx, u32 ty) { return page + ty * pitch + tx * 4u; };
    // Left and right columns (interior rows).
    for (u32 t = 0; t < h; ++t) {
        if (x > 0) std::memcpy(texel(x - 1, y + t), texel(x, y + t), 4);
        if (x + w < page_w) std::memcpy(texel(x + w, y + t), texel(x + w - 1, y + t), 4);
    }
    // Top and bottom rows, including the corners (copied from the already
    // replicated side columns, i.e. from the corner luxels).
    const u32 cx0 = x > 0 ? x - 1 : x;
    const u32 cx1 = x + w < page_w ? x + w + 1 : x + w;
    const usize row_bytes = static_cast<usize>(cx1 - cx0) * 4u;
    if (y > 0) std::memcpy(texel(cx0, y - 1), texel(cx0, y), row_bytes);
    if (y + h < page_h) std::memcpy(texel(cx0, y + h), texel(cx0, y + h - 1), row_bytes);
}

LightmapRect lightmap_face_rect(const gbsp::Face& face, u32 page_w, u32 page_h) {
    LightmapRect r;
    if (face.lm_page < 0 || face.lm_w == 0 || face.lm_h == 0) return r;
    const u32 x = face.lm_x, y = face.lm_y;
    if (x + face.lm_w > page_w || y + face.lm_h > page_h) return r;
    r.x0 = x > 0 ? x - 1 : 0;
    r.y0 = y > 0 ? y - 1 : 0;
    r.x1 = x + face.lm_w + 1 <= page_w ? x + face.lm_w + 1 : page_w;
    r.y1 = y + face.lm_h + 1 <= page_h ? y + face.lm_h + 1 : page_h;
    return r;
}

u32 lightmap_face_layer_scales(const gbsp::Face& face, const f32* style_values, f32 out_scale[gbsp::kMaxLightStyles]) {
    const u32 layers = BspMap::face_layer_count(face);
    for (u32 l = 0; l < layers; ++l) {
        const u32 style = face.styles[l];
        out_scale[l] = (style_values && style < 64u) ? style_values[style] : 1.0f;
    }
    return layers;
}

u64 lightmap_face_style_mask(const gbsp::Face& face) {
    u64 mask = 0;
    const u32 layers = BspMap::face_layer_count(face);
    for (u32 l = 0; l < layers; ++l) {
        const u32 style = face.styles[l];
        mask |= 1ull << (style < 64u ? style : 63u);
    }
    return mask;
}

u32 lightmap_build_page(const BspMap& map, u32 page, const f32* style_values, u8* out) {
    const auto pages = map.lightmap_pages();
    if (page >= pages.size() || !out) return 0;
    const u32 pw = pages[page].width, ph = pages[page].height;
    // RGBM black: rgb 0, a 1 (any alpha decodes to 0 with rgb 0).
    for (usize i = 0, n = static_cast<usize>(pw) * ph; i < n; ++i) {
        out[i * 4 + 0] = 0;
        out[i * 4 + 1] = 0;
        out[i * 4 + 2] = 0;
        out[i * 4 + 3] = 1;
    }
    const auto faces = map.faces();
    const auto data = map.lightmap_data();
    u32 written = 0;
    for (u32 f = 0; f < faces.size(); ++f) {
        const gbsp::Face& face = faces[f];
        if (face.lm_page != static_cast<i32>(page)) continue;
        if (face.lm_w == 0 || face.lm_h == 0 || u32(face.lm_x) + face.lm_w > pw || u32(face.lm_y) + face.lm_h > ph) continue;
        f32 scale[gbsp::kMaxLightStyles];
        const u32 layers = lightmap_face_layer_scales(face, style_values, scale);
        const usize bytes = static_cast<usize>(face.lm_w) * face.lm_h * 3u * layers;
        if (layers > 0 && (face.lm_offset == gbsp::kNone || face.lm_offset > data.size() ||
                           bytes > data.size() - face.lm_offset)) {
            continue;  // BspMap validated this; stay safe anyway
        }
        const u8* src = layers > 0 ? data.data() + face.lm_offset : nullptr;
        u8* dst = out + (static_cast<usize>(face.lm_y) * pw + face.lm_x) * 4u;
        lightmap_composite_block(src, layers, scale, face.lm_w, face.lm_h, dst, static_cast<usize>(pw) * 4u);
        lightmap_fill_border(out, pw, ph, face.lm_x, face.lm_y, face.lm_w, face.lm_h);
        ++written;
    }
    return written;
}

}  // namespace grim
