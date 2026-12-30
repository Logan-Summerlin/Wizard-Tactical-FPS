// World lightmaps (engine/render/lightmap_build.h): RGBM error bounds, page building from the synthetic map (block
// placement, border replication, untouched texels) and dynamic compositing of styled layers.
#include "engine/render/lightmap_build.h"
#include "engine/render/lightmap_queue.h"

#include <doctest.h>

#include <algorithm>
#include <vector>

#include "engine/bsp/bsp_map.h"
#include "world_test_map.h"

using namespace grim;
using doctest::Approx;

namespace {

constexpr u32 kPageSize = 64;  // of the pages of world_test_map.h

// Distinct values per layer, luxel and channel.
u8 pattern(u32 layer, u32 s, u32 t, u32 ch) { return static_cast<u8>(20 + layer * 40 + s * 7 + t * 13 + ch * 3); }

// The sum of the first `count` layers of the pattern, scaled.
Vec3 expected(u32 count, const f32* scale, u32 s, u32 t) {
    Vec3 sum;
    for (u32 l = 0; l < count; ++l) {
        sum += Vec3(pattern(l, s, t, 0), pattern(l, s, t, 1), pattern(l, s, t, 2)) * (scale[l] / gbsp::kLuxelOne);
    }
    return sum;
}

// `got` is `want` within RGBM's error (plus `extra`: the compositor's fixed-point weights).
bool within_rgbm(Vec3 got, Vec3 want, f32 extra = 0.0f) {
    const f32 bound = rgbm_error_bound(std::max({want.x, want.y, want.z})) + extra;
    return std::fabs(got.x - want.x) <= bound && std::fabs(got.y - want.y) <= bound &&
           std::fabs(got.z - want.z) <= bound;
}

struct Page {
    std::vector<u8> texels = std::vector<u8>(kPageSize * kPageSize * 4);
    const u8* at(u32 x, u32 y) const { return &texels[(y * kPageSize + x) * 4]; }
    Vec3 color(u32 x, u32 y) const { return rgbm_decode(at(x, y)); }
    bool same(u32 x0, u32 y0, u32 x1, u32 y1) const { return std::memcmp(at(x0, y0), at(x1, y1), 4) == 0; }
};

// The three-room map with patterned lightmaps on three faces.
struct LightmapMap {
    world_test::Rooms rooms;
    BspMap map;
    LightmapMap() {
        world_test::MapData data;
        rooms = world_test::build_rooms(data);
        data.set_lightmap(rooms.a_floor_0, 0, 40, 20, 5, 3, {0}, pattern);
        data.set_lightmap(rooms.b_floor, 0, 0, 0, 2, 2, {0}, pattern);  // its border is partly outside the page
        data.set_lightmap(rooms.a_floor_1, 1, 20, 30, 4, 3, {0, 1, 5}, pattern);
        REQUIRE(data.load(map));
    }
};

}  // namespace

TEST_CASE("lightmap: RGBM encode/decode error bound") {
    u8 px[4];
    f32 worst = 0.0f;
    for (int i = 0; i <= 4096; ++i) {  // up to the range (overbright 4x); 1.0 leaves albedo unchanged
        const f32 m = 4.0f * static_cast<f32>(i) / 4096.0f;
        for (const Vec3 c : {Vec3(m, m, m), Vec3(m, 0, 0), Vec3(m, m * 0.37f, m * 0.81f)}) {
            rgbm_encode(c, px);
            REQUIRE(within_rgbm(rgbm_decode(px), c));
            if (m <= 2.0f) worst = std::max(worst, std::fabs(rgbm_decode(px).x - m));
        }
    }
    CHECK(worst < 0.01f);
    rgbm_encode(Vec3(9, 1, 0.5f), px);  // saturates, never wraps
    CHECK(rgbm_decode(px).x == Approx(4.0f).epsilon(0.01));
    CHECK(px[3] == 255);
    rgbm_encode(Vec3(-1, -2, NAN), px);  // garbage: finite and black
    CHECK((px[0] == 0 && px[1] == 0 && px[3] >= 1));
    rgbm_encode(Vec3(), px);
    CHECK(rgbm_decode(px).x == 0.0f);
}

TEST_CASE("lightmap: a composited block equals the weighted sum of its layers") {
    constexpr u32 kW = 3, kH = 2;
    std::vector<u8> layers;
    for (u32 i = 0; i < 3 * kH * kW * 3; ++i)
        layers.push_back(pattern(i / (kH * kW * 3), i / 3 % kW, i / 3 / kW % kH, i % 3));
    for (const f32 k1 : {0.0f, 0.5f, 1.0f, 25.0f / 12.0f}) {
        for (u32 count = 0; count <= 3; ++count) {
            const f32 scale[4] = {1.0f, k1, 0.75f, 0.0f};
            std::vector<u8> out(kW * kH * 4 + 8, 0xAB);
            lightmap_composite_block(layers.data(), count, scale, kW, kH, out.data(), kW * 4);
            for (u32 i = 0; i < kW * kH; ++i) {
                CHECK(within_rgbm(rgbm_decode(&out[i * 4]), expected(count, scale, i % kW, i / kW), 0.002f));
            }
            for (usize i = kW * kH * 4; i < out.size(); ++i) CHECK(out[i] == 0xAB);
        }
    }
}

TEST_CASE("lightmap: page building places blocks and replicates borders") {
    const LightmapMap lm;
    Page page;
    CHECK(lightmap_build_page(lm.map, 0, nullptr, page.texels.data()) >= 3);
    const f32 one[1] = {1.0f};
    for (u32 t = 0; t < 3; ++t) {
        for (u32 s = 0; s < 5; ++s) CHECK(within_rgbm(page.color(40 + s, 20 + t), expected(1, one, s, t)));
    }
    // Every border texel repeats the nearest texel of the block (40..44, 20..22).
    for (u32 y = 19; y <= 23; ++y) {
        for (u32 x = 39; x <= 45; ++x) CHECK(page.same(x, y, std::clamp(x, 40u, 44u), std::clamp(y, 20u, 22u)));
    }
    CHECK(page.color(38, 20).x == 0.0f);  // outside any block and border
    CHECK(page.color(46, 21).x == 0.0f);
    // A block at the page corner: only the border texels inside the page.
    CHECK((page.same(2, 0, 1, 0) && page.same(0, 2, 0, 1) && page.same(2, 2, 1, 1)));

    LightmapRect r = lightmap_face_rect(lm.map.faces()[lm.rooms.a_floor_0], kPageSize, kPageSize);
    CHECK((r.x0 == 39 && r.y0 == 19 && r.x1 == 46 && r.y1 == 24));
    r = lightmap_face_rect(lm.map.faces()[lm.rooms.b_floor], kPageSize, kPageSize);
    CHECK((r.x0 == 0 && r.y0 == 0 && r.x1 == 3 && r.y1 == 3));
    CHECK(lightmap_build_page(lm.map, 7, nullptr, page.texels.data()) == 0);  // no such page
}

TEST_CASE("lightmap: dynamic pages composite style-scaled layers") {
    const LightmapMap lm;
    const gbsp::Face& face = lm.map.faces()[lm.rooms.a_floor_1];
    CHECK(BspMap::face_layer_count(face) == 3);
    CHECK(lightmap_face_style_mask(face) == ((1ull << 0) | (1ull << 1) | (1ull << 5)));
    f32 values[64];
    std::fill(values, values + 64, 1.0f);
    values[1] = 0.25f;
    values[5] = 25.0f / 12.0f;
    f32 scale[4];
    REQUIRE(lightmap_face_layer_scales(face, values, scale) == 3);
    CHECK((scale[0] == 1.0f && scale[1] == 0.25f && scale[2] == 25.0f / 12.0f));

    Page page;
    const f32 ones[3] = {1.0f, 1.0f, 1.0f};
    for (const f32* layer_scales : {static_cast<const f32*>(scale), ones}) {
        // Without style values every layer counts 1.0.
        lightmap_build_page(lm.map, 1, layer_scales == ones ? nullptr : values, page.texels.data());
        for (u32 i = 0; i < 12; ++i) {
            CHECK(within_rgbm(page.color(20 + i % 4, 30 + i / 4), expected(3, layer_scales, i % 4, i / 4), 0.002f));
        }
    }
}

TEST_CASE("lightmap: border fill is safe at the page edges") {
    std::vector<u8> page(4 * 4 * 4);
    for (usize i = 0; i < page.size(); ++i) page[i] = static_cast<u8>(i);
    const std::vector<u8> before = page;
    lightmap_fill_border(page.data(), 4, 4, 0, 0, 4, 4);  // the whole page: no border at all
    lightmap_fill_border(page.data(), 4, 4, 3, 3, 2, 2);  // partly outside: ignored
    lightmap_fill_border(nullptr, 4, 4, 1, 1, 2, 2);
    CHECK(page == before);
}

TEST_CASE("lightmap queue: what comes into view is done at once, the rest takes turns, hidden faces wait") {
    LightmapQueue q;
    q.reset(6);
    std::vector<u32> done;
    const auto work = [&](u32 item) {
        done.push_back(item);
        return 10u;  // light pixels
    };
    const auto frame = [&](std::initializer_list<u32> in_view, u64 budget) {
        done.clear();
        q.begin_frame();
        for (const u32 i : in_view) q.see(i, work);
        q.run_waiting(budget, work);
        return done;
    };
    using Items = std::vector<u32>;
    CHECK(frame({0, 1, 2, 3}, 100).empty());  // nothing changed yet
    const auto mark_all = [&] {
        for (u32 i = 0; i < q.count(); ++i) q.mark(i);
    };
    mark_all();
    CHECK(frame({0, 1, 2, 3}, 20) == Items{0, 1});
    mark_all();  // the next step before the last one was finished: 2 and 3 are first now
    CHECK(frame({0, 1, 2, 3}, 20) == Items{2, 3});
    CHECK(frame({0, 1, 2, 3}, 20) == Items{0, 1});
    CHECK(frame({0, 1, 2, 3}, 20).empty());
    CHECK(q.pending(4));
    CHECK(q.pending(5));
    CHECK(frame({0, 1, 2, 3, 4, 5}, 0) == Items{4, 5});  // whatever the budget
    CHECK_FALSE(q.pending(4));
    // Out of view for a frame counts as new.
    CHECK(frame({0}, 0).empty());
    q.mark(1);
    q.mark(0);
    CHECK(frame({0, 1, 1}, 0) == Items{1});
    CHECK(q.pending(0));

    done.clear();
    q.run_all(work);
    CHECK(done.size() == 6);
    CHECK_FALSE(q.pending(0));
}
