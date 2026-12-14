// World lightmaps (engine/render/lightmap_build.h): RGBM encode/decode error
// bounds, page building from a synthetic BspMap (block placement, border
// replication, untouched texels), dynamic compositing equals the sum of the
// styled layers.
#include <doctest.h>

#include <cmath>
#include <cstring>
#include <vector>

#include "engine/bsp/bsp_map.h"
#include "engine/render/lightmap_build.h"
#include "world_test_map.h"

using namespace grim;

namespace {

Vec3 decode_at(const std::vector<u8>& page, u32 pw, u32 x, u32 y) { return rgbm_decode(&page[(y * pw + x) * 4]); }

bool texel_equal(const std::vector<u8>& page, u32 pw, u32 x0, u32 y0, u32 x1, u32 y1) {
    return std::memcmp(&page[(y0 * pw + x0) * 4], &page[(y1 * pw + x1) * 4], 4) == 0;
}

// Layer pattern: distinct values per layer, luxel and channel.
u8 pattern(u32 layer, u32 s, u32 t, u32 ch) { return static_cast<u8>(20 + layer * 40 + s * 7 + t * 13 + ch * 3); }

struct LightmapMap {
    world_test::MapData data;
    world_test::Rooms rooms;
    BspMap map;
    u32 face_static = 0;   // 5 x 3 block at (3, 2) of page 0, one layer
    u32 face_edge = 0;     // 2 x 2 block at the page corner (0, 0): border partly outside the page
    u32 face_dynamic = 0;  // 4 x 3 block at (2, 2) of page 1, styles {0, 1, 5}

    LightmapMap() {
        rooms = world_test::build_rooms(data);
        // Replace the room blocks of interest with richer patterns.
        face_static = rooms.a_floor_0;
        face_edge = rooms.b_floor;
        face_dynamic = rooms.a_floor_1;
        data.set_lightmap(face_static, 0, 40, 20, 5, 3, {0}, pattern);
        data.set_lightmap(face_edge, 0, 0, 0, 2, 2, {0}, pattern);
        data.set_lightmap(face_dynamic, 1, 20, 30, 4, 3, {0, 1, 5}, pattern);
        REQUIRE(world_test::load(data, map));
    }
};

}  // namespace

TEST_CASE("lightmap: RGBM encode/decode error bound") {
    u8 px[4];
    // Black, and the nominal luxel (1.0 == kLuxelOne) leaves albedo unchanged.
    rgbm_encode(Vec3(0, 0, 0), px);
    CHECK(rgbm_decode(px).x == 0.0f);
    rgbm_encode(Vec3(1, 1, 1), px);
    CHECK(rgbm_decode(px).x == doctest::Approx(1.0f).epsilon(0.002));
    CHECK(rgbm_decode(px).y == doctest::Approx(1.0f).epsilon(0.002));
    // Every single-channel byte value round trips within the bound.
    f32 worst = 0.0f;
    for (int b = 0; b < 256; ++b) {
        const f32 l = static_cast<f32>(b) / gbsp::kLuxelOne;
        for (const Vec3 c : {Vec3(l, l, l), Vec3(l, 0, 0), Vec3(l, l * 0.5f, l * 0.25f)}) {
            rgbm_encode(c, px);
            const Vec3 d = rgbm_decode(px);
            const f32 bound = rgbm_error_bound(c.x);
            REQUIRE(std::fabs(d.x - c.x) <= bound);
            REQUIRE(std::fabs(d.y - c.y) <= bound);
            REQUIRE(std::fabs(d.z - c.z) <= bound);
            worst = std::fmax(worst, std::fabs(d.x - c.x));
        }
    }
    CHECK(worst < 0.01f);
    // Dense sweep up to the range (overbright up to 4x).
    for (int i = 0; i <= 4000; ++i) {
        const f32 m = 4.0f * static_cast<f32>(i) / 4000.0f;
        const Vec3 c(m, m * 0.37f, m * 0.81f);
        rgbm_encode(c, px);
        const Vec3 d = rgbm_decode(px);
        const f32 bound = rgbm_error_bound(m);
        REQUIRE(std::fabs(d.x - c.x) <= bound);
        REQUIRE(std::fabs(d.y - c.y) <= bound);
        REQUIRE(std::fabs(d.z - c.z) <= bound);
    }
    // Above the range: saturates at 4.0, never wraps.
    rgbm_encode(Vec3(9, 1, 0.5f), px);
    CHECK(rgbm_decode(px).x == doctest::Approx(4.0f).epsilon(0.01));
    CHECK(px[3] == 255);
    // Garbage input stays finite and black.
    rgbm_encode(Vec3(-1, -2, NAN), px);
    CHECK(px[0] == 0);
    CHECK(px[1] == 0);
    CHECK(px[3] >= 1);
}

TEST_CASE("lightmap: composite block with weights equals the sum of the styled layers") {
    // 3 x 2 block, 3 layers.
    const u32 w = 3, h = 2;
    std::vector<u8> layers(3 * w * h * 3);
    for (u32 l = 0; l < 3; ++l)
        for (u32 t = 0; t < h; ++t)
            for (u32 s = 0; s < w; ++s)
                for (u32 c = 0; c < 3; ++c) layers[((l * h + t) * w + s) * 3 + c] = pattern(l, s, t, c);
    for (const f32 k1 : {0.0f, 0.5f, 1.0f, 25.0f / 12.0f}) {
        for (u32 count = 0; count <= 3; ++count) {
            CAPTURE(k1);
            CAPTURE(count);
            const f32 scale[4] = {1.0f, k1, 0.75f, 0.0f};
            std::vector<u8> out(w * h * 4 + 8, 0xAB);
            lightmap_composite_block(layers.data(), count, scale, w, h, out.data(), w * 4);
            for (u32 t = 0; t < h; ++t) {
                for (u32 s = 0; s < w; ++s) {
                    f32 want[3] = {};
                    for (u32 l = 0; l < count; ++l)
                        for (u32 c = 0; c < 3; ++c)
                            want[c] += pattern(l, s, t, c) * scale[l] / gbsp::kLuxelOne;
                    const Vec3 got = rgbm_decode(&out[(t * w + s) * 4]);
                    const f32 m = std::fmax(want[0], std::fmax(want[1], want[2]));
                    // Fixed-point weights (1/4096) add a tiny error on top of RGBM's.
                    const f32 bound = rgbm_error_bound(m) + 0.002f;
                    CHECK(std::fabs(got.x - want[0]) <= bound);
                    CHECK(std::fabs(got.y - want[1]) <= bound);
                    CHECK(std::fabs(got.z - want[2]) <= bound);
                }
            }
            for (u32 i = w * h * 4; i < out.size(); ++i) CHECK(out[i] == 0xAB);  // nothing written past the block
        }
    }
}

TEST_CASE("lightmap: page building places blocks and replicates borders") {
    LightmapMap lm;
    const BspMap& map = lm.map;
    REQUIRE(map.lightmap_pages().size() == 2);
    const u32 pw = map.lightmap_pages()[0].width, ph = map.lightmap_pages()[0].height;
    std::vector<u8> page(pw * ph * 4);
    const u32 faces = lightmap_build_page(map, 0, nullptr, page.data());
    CHECK(faces >= 3);

    // Block placement: luxel (s, t) of the static face at (40 + s, 20 + t).
    for (u32 t = 0; t < 3; ++t) {
        for (u32 s = 0; s < 5; ++s) {
            const Vec3 d = decode_at(page, pw, 40 + s, 20 + t);
            const f32 r = pattern(0, s, t, 0) / gbsp::kLuxelOne;
            const f32 b = pattern(0, s, t, 2) / gbsp::kLuxelOne;
            CHECK(std::fabs(d.x - r) <= rgbm_error_bound(b));
            CHECK(std::fabs(d.z - b) <= rgbm_error_bound(b));
        }
    }
    // Borders: edge luxels replicated, corners from the corner luxels.
    for (u32 t = 0; t < 3; ++t) {
        CHECK(texel_equal(page, pw, 39, 20 + t, 40, 20 + t));
        CHECK(texel_equal(page, pw, 45, 20 + t, 44, 20 + t));
    }
    for (u32 s = 0; s < 5; ++s) {
        CHECK(texel_equal(page, pw, 40 + s, 19, 40 + s, 20));
        CHECK(texel_equal(page, pw, 40 + s, 23, 40 + s, 22));
    }
    CHECK(texel_equal(page, pw, 39, 19, 40, 20));
    CHECK(texel_equal(page, pw, 45, 19, 44, 20));
    CHECK(texel_equal(page, pw, 39, 23, 40, 22));
    CHECK(texel_equal(page, pw, 45, 23, 44, 22));
    // Texels outside any block (and border) stay RGBM black.
    CHECK(decode_at(page, pw, 38, 20).x == 0.0f);
    CHECK(decode_at(page, pw, 46, 21).x == 0.0f);
    CHECK(decode_at(page, pw, 60, 60).x == 0.0f);
    // A block at the page corner: border texels outside the page are skipped,
    // the inside ones are written.
    CHECK(texel_equal(page, pw, 2, 0, 1, 0));
    CHECK(texel_equal(page, pw, 0, 2, 0, 1));
    CHECK(texel_equal(page, pw, 2, 2, 1, 1));
    // The face rectangle includes the border, clamped to the page.
    const LightmapRect r = lightmap_face_rect(map.faces()[lm.face_static], pw, ph);
    CHECK(r.x0 == 39);
    CHECK(r.y0 == 19);
    CHECK(r.x1 == 46);
    CHECK(r.y1 == 24);
    const LightmapRect e = lightmap_face_rect(map.faces()[lm.face_edge], pw, ph);
    CHECK(e.x0 == 0);
    CHECK(e.y0 == 0);
    CHECK(e.x1 == 3);
    CHECK(e.y1 == 3);
    // Out of range pages build nothing.
    CHECK(lightmap_build_page(map, 7, nullptr, page.data()) == 0);
}

TEST_CASE("lightmap: dynamic pages composite style-scaled layers") {
    LightmapMap lm;
    const BspMap& map = lm.map;
    const gbsp::Face& face = map.faces()[lm.face_dynamic];
    CHECK(BspMap::face_layer_count(face) == 3);
    CHECK(lightmap_face_style_mask(face) == ((1ull << 0) | (1ull << 1) | (1ull << 5)));
    f32 values[64];
    for (f32& v : values) v = 1.0f;
    values[1] = 0.25f;
    values[5] = 25.0f / 12.0f;
    f32 scale[4];
    CHECK(lightmap_face_layer_scales(face, values, scale) == 3);
    CHECK(scale[0] == 1.0f);
    CHECK(scale[1] == 0.25f);
    CHECK(scale[2] == doctest::Approx(25.0f / 12.0f));

    const u32 pw = map.lightmap_pages()[1].width, ph = map.lightmap_pages()[1].height;
    std::vector<u8> page(pw * ph * 4);
    lightmap_build_page(map, 1, values, page.data());
    for (u32 t = 0; t < 3; ++t) {
        for (u32 s = 0; s < 4; ++s) {
            f32 want[3] = {};
            for (u32 l = 0; l < 3; ++l)
                for (u32 c = 0; c < 3; ++c) want[c] += pattern(l, s, t, c) * scale[l] / gbsp::kLuxelOne;
            const Vec3 got = decode_at(page, pw, 20 + s, 30 + t);
            const f32 m = std::fmax(want[0], std::fmax(want[1], want[2]));
            CHECK(std::fabs(got.x - want[0]) <= rgbm_error_bound(m) + 0.002f);
            CHECK(std::fabs(got.y - want[1]) <= rgbm_error_bound(m) + 0.002f);
            CHECK(std::fabs(got.z - want[2]) <= rgbm_error_bound(m) + 0.002f);
        }
    }
    // A different style value changes the result (the 10 Hz recomposite).
    std::vector<u8> page2(pw * ph * 4);
    values[1] = 2.0f;
    lightmap_build_page(map, 1, values, page2.data());
    CHECK(decode_at(page2, pw, 20, 30).x > decode_at(page, pw, 20, 30).x);
    // Without style values every layer counts 1.0.
    lightmap_build_page(map, 1, nullptr, page2.data());
    f32 sum = 0.0f;
    for (u32 l = 0; l < 3; ++l) sum += pattern(l, 0, 0, 0) / gbsp::kLuxelOne;
    CHECK(decode_at(page2, pw, 20, 30).x == doctest::Approx(sum).epsilon(0.01));
}

TEST_CASE("lightmap: border fill is safe at the page edges") {
    std::vector<u8> page(4 * 4 * 4, 0);
    for (u32 i = 0; i < 16; ++i) page[i * 4] = static_cast<u8>(i + 1);
    lightmap_fill_border(page.data(), 4, 4, 0, 0, 4, 4);   // whole page: no border at all
    for (u32 i = 0; i < 16; ++i) CHECK(page[i * 4] == i + 1);
    lightmap_fill_border(page.data(), 4, 4, 3, 3, 2, 2);   // outside: ignored
    lightmap_fill_border(page.data(), 4, 4, 1, 1, 2, 2);   // full border inside
    CHECK(page[(0 * 4 + 0) * 4] == page[(1 * 4 + 1) * 4]);
    CHECK(page[(3 * 4 + 3) * 4] == page[(2 * 4 + 2) * 4]);
    lightmap_fill_border(nullptr, 4, 4, 1, 1, 2, 2);
}
