// CPU side of the world lightmaps (PROJECT_PLAN 6.4): RGBM encoding, page
// building from the .gbsp Lightmaps lump and light-style compositing. Pure
// functions without GPU state, so they are unit-tested
// (tests/client/render/world_lightmap_test.cpp); engine/render/lightmap.cpp
// owns the GPU pages and the 10 Hz update.
//
// Units. A .gbsp luxel byte b means linear light b / gbsp::kLuxelOne
// (byte 128 == 1.0 == "the albedo unchanged"; ericw's 0.5 range scale is
// already in the bytes, see docs/design/grimc.md 3.3). A face's light is
//     L = sum over its layers of  layer_byte * style_value(layer style) / 128
// GPU pages store L as RGBA8 RGBM with range kLightmapRgbmRange (4):
//     L = rgb * a * 4          (rgb, a in 0..1 after the usual byte / 255)
// so the shader decode is exactly  lm.rgb * lm.a * 4.0  and a 128 luxel
// renders the albedo unchanged, while brighter luxels overbright up to 4x.
// Encoding picks the smallest alpha that holds the brightest channel
// (a = ceil(max(L) / 4 * 255) / 255, at least 1/255), then rounds
// rgb = L / (4a). The decode error is at most 0.5 / 255 * 4a per channel,
// i.e. below max(L) / 510 + 0.004 (in units of 1.0); values above the range
// saturate per channel.
//
// Page layout (grimc.md 3.3): each face block occupies (lm_w x lm_h) luxels
// at (lm_x, lm_y) of its page plus a 1-luxel border on every side that the
// renderer fills by replicating the block's edge luxels (corners from the
// corner luxels), so bilinear filtering never bleeds between faces. Layer
// samples of a face live in the Lightmaps lump at
//     lm_offset + ((layer * lm_h + t) * lm_w + s) * 3        (s along tex_vecs[0])
// and luxel (s, t) goes to page texel (lm_x + s, lm_y + t).
#pragma once

#include "engine/core/math.h"
#include "engine/core/types.h"
#include "engine/formats/gbsp.h"

namespace grim {

class BspMap;

inline constexpr f32 kLightmapRgbmRange = 4.0f;  // PROJECT_PLAN 6.4
// Luxel byte value that the RGBM range maps to (4 * 128 = 512).
inline constexpr f32 kLightmapRgbmMaxByte = kLightmapRgbmRange * gbsp::kLuxelOne;

// Encodes linear light (1.0 == kLuxelOne) into RGBM bytes out[0..3].
void rgbm_encode(Vec3 light, u8 out[4]);
// Same, from values in luxel byte units (128 == 1.0); the fast path used by
// the page builder (no division: a 255-entry reciprocal table).
void rgbm_encode_bytes(f32 r, f32 g, f32 b, u8 out[4]);
// Exact CPU mirror of the shader decode: rgb * a * 4 (1.0 == kLuxelOne).
inline Vec3 rgbm_decode(const u8 rgbm[4]) {
    const f32 s = static_cast<f32>(rgbm[3]) * (kLightmapRgbmRange / (255.0f * 255.0f));
    return Vec3(static_cast<f32>(rgbm[0]) * s, static_cast<f32>(rgbm[1]) * s, static_cast<f32>(rgbm[2]) * s);
}
// Upper bound of |rgbm_decode(rgbm_encode(L)) - L| per channel for
// max(L) <= kLightmapRgbmRange (documented above; asserted by the tests).
inline f32 rgbm_error_bound(f32 max_channel) {
    return (max_channel + kLightmapRgbmRange / 255.0f) * (0.5f / 255.0f) + 1e-5f;
}

// Composites one face block: for every luxel the sum over `layer_count`
// layers of (byte * layer_scale[layer]), RGBM-encoded into `dst` (RGBA8,
// `dst_pitch` bytes per row, pointing at the block's top-left texel).
// `layers` holds layer_count consecutive layers of w * h RGB bytes.
void lightmap_composite_block(const u8* layers, u32 layer_count, const f32* layer_scale, u32 w, u32 h, u8* dst,
                              usize dst_pitch);

// Fills the 1-luxel border around the block (x, y, w, h) of an RGBA8 page
// (page_w x page_h, tightly packed) by replicating edge luxels. Border texels
// outside the page are skipped.
void lightmap_fill_border(u8* page, u32 page_w, u32 page_h, u32 x, u32 y, u32 w, u32 h);

// Texel rectangle a face block touches including its border, clamped to the
// page: x0 <= x < x1, y0 <= y < y1.
struct LightmapRect {
    u32 x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool empty() const { return x1 <= x0 || y1 <= y0; }
    void add(const LightmapRect& r) {
        if (r.empty()) return;
        if (empty()) {
            *this = r;
            return;
        }
        if (r.x0 < x0) x0 = r.x0;
        if (r.y0 < y0) y0 = r.y0;
        if (r.x1 > x1) x1 = r.x1;
        if (r.y1 > y1) y1 = r.y1;
    }
};
LightmapRect lightmap_face_rect(const gbsp::Face& face, u32 page_w, u32 page_h);

// Scale of each of the face's layers: render style value of styles[layer]
// (`style_values[64]`, 1.0 for unknown styles). Returns the layer count.
u32 lightmap_face_layer_scales(const gbsp::Face& face, const f32* style_values, f32 out_scale[gbsp::kMaxLightStyles]);

// Bit mask of the light styles a face uses (bit s for style s < 64; styles
// >= 64 map to bit 63 so they are never forgotten).
u64 lightmap_face_style_mask(const gbsp::Face& face);

// Builds the whole page `page` of `map` into `out` (page_w * page_h * 4
// bytes, cleared to RGBM black first): every face on that page composited
// with `style_values` (64 entries; nullptr = every style 1.0) plus its
// border. Returns the number of faces written.
u32 lightmap_build_page(const BspMap& map, u32 page, const f32* style_values, u8* out);

}  // namespace grim
