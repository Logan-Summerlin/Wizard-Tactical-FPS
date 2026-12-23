// Sky and cube map orientation (engine/render/sky_math.h, mirrored by shaders/sky.glsl; cube_faces_source_to_api): the
// face table of tools/content_gen/README.md, the GL / D3D11 cube rules, the committed faces' seams; and fog parsing.
#include "engine/render/sky_math.h"

#include <doctest.h>

#include <algorithm>
#include <vector>

#include "engine/bsp/entity_list.h"
#include "engine/core/rng.h"
#include "engine/render/fog.h"
#include "engine/render/sky.h"
#include "engine/render/texture_codec.h"
#include "test_support.h"

using namespace grim;
using doctest::Approx;

namespace {

// Texel index of coordinate u in a face of `size` texels.
i32 texel_at(f32 u, i32 size) { return std::clamp(static_cast<i32>(u * static_cast<f32>(size)), 0, size - 1); }

Vec3 texel(const DecodedImage& img, f32 u, f32 v) {
    const u8* p = &img.pixels[static_cast<usize>(texel_at(v, img.height) * img.width + texel_at(u, img.width)) * 4];
    return Vec3(p[0], p[1], p[2]);
}

f32 difference(Vec3 a, Vec3 b) { return std::fabs(a.x - b.x) + std::fabs(a.y - b.y) + std::fabs(a.z - b.z); }

Vec3 random_direction(Rng& rng) {
    const Vec3 d{rng.range_f32(-1.0f, 1.0f), rng.range_f32(-1.0f, 1.0f), rng.range_f32(-1.0f, 1.0f)};
    return length(d) > 1e-3f ? normalize(d) : Vec3(1, 0, 0);
}

// Away from the cube's edges, where rounding may pick either face.
bool near_edge(Vec3 d) {
    const f32 x = std::fabs(d.x), y = std::fabs(d.y), z = std::fabs(d.z);
    const f32 largest = std::max({x, y, z}), second = std::max(std::min(x, y), std::min(std::max(x, y), z));
    return largest - second < 1e-3f;
}

}  // namespace

TEST_CASE("sky: README face table and its inverse") {
    struct Case {
        Vec3 direction;
        u32 face;
        f32 u, v;
    };
    for (const Case& c : {Case{Vec3(1, 0, 0), kSkyFt, 0.5f, 0.5f}, Case{Vec3(-1, 0, 0), kSkyBk, 0.5f, 0.5f},
                          Case{Vec3(0, 1, 0), kSkyLf, 0.5f, 0.5f}, Case{Vec3(0, -1, 0), kSkyRt, 0.5f, 0.5f},
                          Case{Vec3(0, 0, 1), kSkyUp, 0.5f, 0.5f}, Case{Vec3(0, 0, -1), kSkyDn, 0.5f, 0.5f},
                          Case{Vec3(1, -0.5f, 0), kSkyFt, 0.75f, 0.5f},    // a little to the right
                          Case{Vec3(1, 0, 0.5f), kSkyFt, 0.5f, 0.25f},     // up: v = 0 is the top row
                          Case{Vec3(0.5f, 0, 1), kSkyUp, 0.5f, 0.25f},     // straight up, leaning forward
                          Case{Vec3(0.5f, 0, -1), kSkyDn, 0.5f, 0.25f},    // straight down, leaning forward
                          Case{Vec3(0, 0.5f, 1), kSkyUp, 0.75f, 0.5f}}) {  // up, leaning left
        const SkyFaceUv s = sky_face_uv(c.direction);
        CHECK(s.face == c.face);
        CHECK(s.u == Approx(c.u));
        CHECK(s.v == Approx(c.v));
    }
    for (u32 f = 0; f < kSkyFaceCount; ++f) {
        const SkyFaceAxes a = sky_face_axes(f);
        CHECK(length(cross(a.f, a.t) - a.r) == 0.0f);  // a right-handed camera
        for (int i = 0; i < 15 * 15; ++i) {
            const int x = 1 + i % 15, y = 1 + i / 15;
            const f32 u = static_cast<f32>(x) / 16.0f, v = static_cast<f32>(y) / 16.0f;
            const SkyFaceUv s = sky_face_uv((a.f + a.r * (2.0f * u - 1.0f) + a.t * (1.0f - 2.0f * v)) * 3.7f);
            REQUIRE(s.face == f);
            REQUIRE(s.u == Approx(u).epsilon(1e-5));
            REQUIRE(s.v == Approx(v).epsilon(1e-5));
        }
    }
}

TEST_CASE("sky and cube maps: the hardware cube rules read the README texel") {
    // cube_faces_source_to_api: source texels hold their own id; the API faces are sampled with the engine direction.
    constexpr i32 kSize = 16;
    std::vector<u8> src_texels[6], dst_texels[6];
    const u8* src[6];
    u8* dst[6];
    for (u32 f = 0; f < 6; ++f) {
        for (u32 i = 0; i < kSize * kSize; ++i) {
            for (const u32 v : {f, i, 0u, 0u}) src_texels[f].push_back(static_cast<u8>(v));
        }
        dst_texels[f].resize(src_texels[f].size());
        src[f] = src_texels[f].data();
        dst[f] = dst_texels[f].data();
    }
    cube_faces_source_to_api(src, dst, kSize, 4);
    Rng rng(0xC0BE);
    for (int i = 0; i < 20000; ++i) {
        const Vec3 d = random_direction(rng);
        if (near_edge(d)) continue;
        const SkyFaceUv want = sky_face_uv(d);
        const SkyFaceUv cube = sky_api_face_uv(d);
        const u8* t =
            &dst_texels[cube.face][static_cast<usize>(texel_at(cube.v, kSize) * kSize + texel_at(cube.u, kSize)) * 4];
        REQUIRE(t[0] == want.face);
        REQUIRE(t[1] == texel_at(want.v, kSize) * kSize + texel_at(want.u, kSize));

        // The sky: API faces ft, bk, up (cw), dn (cw), lf, rt sampled with (x, z, y).
        const SkyFaceUv api = sky_api_face_uv(sky_lookup_vector(d));
        const SkyFaceUv sky = sky_api_source(api.face, api.u, api.v);
        REQUIRE(sky.face == want.face);
        REQUIRE(sky.u == Approx(want.u).epsilon(1e-4));
        REQUIRE(sky.v == Approx(want.v).epsilon(1e-4));
    }
}

TEST_CASE("sky: clockwise face rotation matches sky_api_source") {
    constexpr i32 kN = 5;
    u8 src[kN * kN * 4] = {};
    u8 dst[kN * kN * 4];
    for (i32 i = 0; i < kN * kN; ++i) src[i * 4] = static_cast<u8>(i);
    sky_rotate_face_cw(src, kN, dst);
    CHECK(dst[(kN - 1) * 4] == 0);  // the top-left texel ends top right
    for (i32 i = 0; i < kN * kN; ++i) {
        const i32 x = i % kN, y = i / kN;
        const f32 u = (static_cast<f32>(x) + 0.5f) / kN, v = (static_cast<f32>(y) + 0.5f) / kN;
        const SkyFaceUv s = sky_api_source(2, u, v);
        CHECK(dst[i * 4] == texel_at(s.v, kN) * kN + texel_at(s.u, kN));
    }
}

TEST_CASE("sky: r_sky_size halves big skies at load") {
    CHECK(sky_face_size_for(512, 0) == 512);  // full size
    CHECK(sky_face_size_for(512, 256) == 256);
    CHECK(sky_face_size_for(256, 256) == 256);
    CHECK(sky_face_size_for(512, 200) == 128);  // halved until it fits
    CHECK(sky_face_size_for(512, -1) == 512);

    // Left half white, right half a 1-texel black / white checker: averaged in linear light (sRGB 188, not 127).
    constexpr i32 kN = 64;
    std::vector<u8> face(kN * kN * 4, 255);
    for (usize i = 0; i < kN * kN; ++i) {
        const usize x = i % kN, y = i / kN;
        if (x >= kN / 2 && ((x + y) & 1) == 0) face[i * 4] = 0;
    }
    Array<u8> half(MemTag::Temp);
    REQUIRE(sky_downscale_face(face.data(), kN, kN / 2, &half));
    REQUIRE(half.size() == kN * kN);
    CHECK(half[0] == 255);
    CHECK((half[(kN / 2 - 1) * 4] >= 186 && half[(kN / 2 - 1) * 4] <= 189));
    REQUIRE(sky_downscale_face(face.data(), kN, kN / 4, &half));
    CHECK(half.size() == kN * kN / 4);
    CHECK_FALSE(sky_downscale_face(face.data(), kN, 30, &half));      // not size / 2^k
    CHECK_FALSE(sky_downscale_face(face.data(), kN, kN * 2, &half));  // never upscales
}

TEST_CASE("sky: the committed sky_dusk faces are seamless under the convention") {
    const char* const suffix[6] = {"ft", "bk", "lf", "rt", "up", "dn"};
    DecodedImage img[6];
    for (u32 f = 0; f < 6; ++f) {
        const std::string rel = std::string("content/textures/sky/sky_dusk_") + suffix[f] + ".png";
        const std::string bytes = grim_test::read_source_text(rel.c_str());
        REQUIRE(image_decode_rgba8(bytes.data(), bytes.size(), rel.c_str(), MemTag::Temp, &img[f]).ok());
    }
    // Directions just on either side of every cube edge: the two faces' texels match.
    f32 total = 0.0f;
    u32 samples = 0;
    for (u32 f = 0; f < 6; ++f) {
        const SkyFaceAxes a = sky_face_axes(f);
        for (const Vec3 edge : {a.r, -a.r, a.t, -a.t}) {
            const Vec3 along = cross(a.f, edge);
            for (int i = 1; i < 64; ++i) {
                const Vec3 p = a.f + edge + along * (0.98f * (static_cast<f32>(i) / 32.0f - 1.0f));
                const SkyFaceUv s0 = sky_face_uv(p - edge * 0.004f);
                const SkyFaceUv s1 = sky_face_uv(p - a.f * 0.004f);
                REQUIRE((s0.face == f && s1.face != f));
                total += difference(texel(img[s0.face], s0.u, s0.v), texel(img[s1.face], s1.u, s1.v));
                ++samples;
            }
        }
    }
    const f32 mean = total / static_cast<f32>(samples);
    CHECK(mean < 12.0f);
    // The measure notices a wrong orientation: ft's left edge against lf's left edge instead of its right one.
    f32 wrong = 0.0f;
    for (int i = 0; i < 64; ++i) {
        const f32 v = (static_cast<f32>(i) + 0.5f) / 64.0f;
        wrong += difference(texel(img[kSkyFt], 0.0f, v), texel(img[kSkyLf], 0.0f, 1.0f - v));
    }
    CHECK(wrong / 64.0f > mean);
}

TEST_CASE("fog: worldspawn, info_map_params and fog planes") {
    const auto parse = [](const char* text, WorldFog* fog) {
        EntityList ents;
        REQUIRE(ents.parse(text, MemTag::Temp).ok());
        fog_parse(ents, nullptr, fog);
    };
    WorldFog fog;
    parse(R"({ "classname" "worldspawn" }
             { "classname" "info_map_params" "fog_color" "48 52 72" "fog_start" "1536" "fog_end" "6000" }
             { "classname" "env_fog_plane" "origin" "0 64 -32" "fog_height" "40" "fog_density" "0.02"
               "radius" "512" "fog_color" "0.5 0.6 0.7" })",
          &fog);
    CHECK((fog.linear && fog.start == 1536.0f && fog.end == 6000.0f));
    CHECK(fog.color.x == Approx(48.0f / 255.0f));
    REQUIRE(fog.planes.size() == 1);
    CHECK((fog.planes[0].top == -32.0f && fog.planes[0].bottom == -72.0f && fog.planes[0].radius == 512.0f));
    CHECK(fog.planes[0].density == Approx(0.02f));
    CHECK(fog.planes[0].color.y == Approx(0.6f));  // 0..1 colours are accepted
    FogShaderBlock block;
    fog_pack(fog, Vec3(1, 2, 3), true, &block);
    CHECK((block.eye[3] == 1.0f && block.fog_range[2] == 1.0f && block.fog_plane[0][2] == -32.0f));
    CHECK(block.fog_range[1] == Approx(1.0f / 4464.0f));
    fog_pack(fog, Vec3(), false, &block);
    CHECK((block.eye[3] == 0.0f && block.fog_range[2] == 0.0f));
    parse(R"({ "classname" "worldspawn" "fog_start" "500" "fog_end" "100" })", &fog);  // a bad range is ignored
    CHECK_FALSE(fog.linear);
    Vec3 c;
    CHECK_FALSE(fog_parse_color("1 2", &c));
    CHECK(fog_parse_color("255 0 128", &c));
    CHECK(c.z == Approx(128.0f / 255.0f));
}
