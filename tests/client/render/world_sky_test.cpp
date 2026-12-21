// Sky face math (engine/render/sky_math.h, mirrored by shaders/sky.glsl)
// against the face table of tools/content_gen/README.md, the GPU recipe
// (API face layout + lookup vector, engine/render/sky.cpp) under the GL / D3D11
// cube rules, and the committed sky_dusk faces' seams under that convention. Also the fog settings parser (engine/render/fog.h).
#include <doctest.h>

#include <cmath>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "engine/bsp/entity_list.h"
#include "engine/render/fog.h"
#include "engine/render/sky.h"
#include "engine/render/sky_math.h"
#include "engine/render/texture_codec.h"
#include "test_support.h"

using namespace grim;

namespace {

// Direction that the README maps to (face, u, v): F + (2u - 1) R + (1 - 2v) T.
Vec3 readme_direction(u32 face, f32 u, f32 v) {
    const SkyFaceAxes a = sky_face_axes(face);
    return a.f + a.r * (2.0f * u - 1.0f) + a.t * (1.0f - 2.0f * v);
}

bool load_face(const char* suffix, DecodedImage* out) {
    const std::string path = grim_test::source_path("content/textures/sky/sky_dusk_") + suffix + ".png";
    std::ifstream in(path, std::ios::binary);
    if (!in.good()) return false;
    std::stringstream ss;
    ss << in.rdbuf();
    const std::string bytes = ss.str();
    return static_cast<bool>(image_decode_rgba8(bytes.data(), bytes.size(), path.c_str(), MemTag::Temp, out));
}

// RGB of the face texel nearest to README coordinates (u, v).
Vec3 texel(const DecodedImage& img, f32 u, f32 v) {
    i32 x = static_cast<i32>(u * static_cast<f32>(img.width));
    i32 y = static_cast<i32>(v * static_cast<f32>(img.height));
    x = x < 0 ? 0 : (x >= img.width ? img.width - 1 : x);
    y = y < 0 ? 0 : (y >= img.height ? img.height - 1 : y);
    const u8* p = &img.pixels[(static_cast<usize>(y) * static_cast<usize>(img.width) + static_cast<usize>(x)) * 4];
    return Vec3(p[0], p[1], p[2]);
}

}  // namespace

TEST_CASE("sky: README face table") {
    // R = F x T for every face (an ordinary right-handed camera).
    for (u32 f = 0; f < kSkyFaceCount; ++f) {
        const SkyFaceAxes a = sky_face_axes(f);
        const Vec3 rr = cross(a.f, a.t);
        CHECK(rr.x == a.r.x);
        CHECK(rr.y == a.r.y);
        CHECK(rr.z == a.r.z);
    }
    // Looking along +X shows the centre of ft; +Y lf; -Y rt; -X bk; up/down.
    struct Case {
        Vec3 d;
        u32 face;
    } cases[] = {{Vec3(1, 0, 0), kSkyFt},  {Vec3(-1, 0, 0), kSkyBk}, {Vec3(0, 1, 0), kSkyLf},
                 {Vec3(0, -1, 0), kSkyRt}, {Vec3(0, 0, 1), kSkyUp},  {Vec3(0, 0, -1), kSkyDn}};
    for (const Case& c : cases) {
        const SkyFaceUv s = sky_face_uv(c.d);
        CHECK(s.face == c.face);
        CHECK(s.u == doctest::Approx(0.5f));
        CHECK(s.v == doctest::Approx(0.5f));
    }
    // Forward and a little to the right (-Y): ft, right half of the image.
    SkyFaceUv s = sky_face_uv(Vec3(1, -0.5f, 0));
    CHECK(s.face == kSkyFt);
    CHECK(s.u == doctest::Approx(0.75f));
    // Forward and up: upper half (v < 0.5, v = 0 is the top row).
    s = sky_face_uv(Vec3(1, 0, 0.5f));
    CHECK(s.v == doctest::Approx(0.25f));
    // Straight up, leaning forward (+X): the top of the "up" image (T = +X).
    s = sky_face_uv(Vec3(0.5f, 0, 1));
    CHECK(s.face == kSkyUp);
    CHECK(s.v == doctest::Approx(0.25f));
    // Straight down, leaning forward: the top of the "dn" image (T = +X).
    s = sky_face_uv(Vec3(0.5f, 0, -1));
    CHECK(s.face == kSkyDn);
    CHECK(s.v == doctest::Approx(0.25f));
    // Up, leaning left (+Y): the right half of "up" (R = +Y).
    s = sky_face_uv(Vec3(0, 0.5f, 1));
    CHECK(s.u == doctest::Approx(0.75f));
}

TEST_CASE("sky: direction -> (face, u, v) inverts the README parameterisation") {
    for (u32 f = 0; f < kSkyFaceCount; ++f) {
        for (int iu = 1; iu < 16; ++iu) {
            for (int iv = 1; iv < 16; ++iv) {
                const f32 u = static_cast<f32>(iu) / 16.0f, v = static_cast<f32>(iv) / 16.0f;
                const SkyFaceUv s = sky_face_uv(readme_direction(f, u, v) * 3.7f);
                REQUIRE(s.face == f);
                REQUIRE(s.u == doctest::Approx(u).epsilon(1e-5));
                REQUIRE(s.v == doctest::Approx(v).epsilon(1e-5));
            }
        }
    }
}

TEST_CASE("sky: the GPU recipe makes the hardware cube rules read the README texel") {
    // sky.cpp uploads API faces +X -X +Y -Y +Z -Z = ft, bk, up (cw), dn (cw),
    // lf, rt and sky.glsl samples g = (d.x, d.z, d.y). For every direction the
    // GL / D3D11 addressing (table 8.19) must land on the README texel.
    u32 checked = 0;
    for (int ia = 0; ia < 97; ++ia) {
        for (int ib = 0; ib < 49; ++ib) {
            const f32 yaw = 6.2831853f * (static_cast<f32>(ia) + 0.37f) / 97.0f;
            const f32 pitch = 3.1415926f * ((static_cast<f32>(ib) + 0.41f) / 49.0f - 0.5f);
            const Vec3 d(std::cos(pitch) * std::cos(yaw), std::cos(pitch) * std::sin(yaw), std::sin(pitch));
            const SkyFaceUv readme = sky_face_uv(d);
            const SkyFaceUv api = sky_api_face_uv(sky_lookup_vector(d));
            const SkyFaceUv src = sky_api_source(api.face, api.u, api.v);
            REQUIRE(src.face == readme.face);
            REQUIRE(src.u == doctest::Approx(readme.u).epsilon(1e-4));
            REQUIRE(src.v == doctest::Approx(readme.v).epsilon(1e-4));
            ++checked;
        }
    }
    CHECK(checked == 97u * 49u);
    // The README's spot checks through the full GPU path.
    const SkyFaceUv up = sky_api_face_uv(sky_lookup_vector(Vec3(0.5f, 0, 1)));  // up, toward +X: top half
    CHECK(sky_api_source(up.face, up.u, up.v).face == kSkyUp);
    CHECK(sky_api_source(up.face, up.u, up.v).v < 0.5f);
}

TEST_CASE("sky: clockwise face rotation matches sky_api_source") {
    constexpr i32 kN = 5;
    u8 src[kN * kN * 4];
    u8 dst[kN * kN * 4];
    for (i32 i = 0; i < kN * kN; ++i) {
        src[i * 4 + 0] = static_cast<u8>(i % kN);  // x
        src[i * 4 + 1] = static_cast<u8>(i / kN);  // y
        src[i * 4 + 2] = 7;
        src[i * 4 + 3] = 255;
    }
    sky_rotate_face_cw(src, kN, dst);
    // Top-left source texel ends in the top-right corner.
    CHECK(dst[(0 * kN + (kN - 1)) * 4 + 0] == 0);
    CHECK(dst[(0 * kN + (kN - 1)) * 4 + 1] == 0);
    for (i32 y = 0; y < kN; ++y) {
        for (i32 x = 0; x < kN; ++x) {
            const SkyFaceUv s = sky_api_source(2, (static_cast<f32>(x) + 0.5f) / kN, (static_cast<f32>(y) + 0.5f) / kN);
            const i32 sx = static_cast<i32>(s.u * kN), sy = static_cast<i32>(s.v * kN);
            REQUIRE(dst[(y * kN + x) * 4 + 0] == sx);
            REQUIRE(dst[(y * kN + x) * 4 + 1] == sy);
        }
    }
}

TEST_CASE("sky: r_sky_size halves big skies at load") {
    CHECK(sky_face_size_for(512, 0) == 512);    // 0: full size (Medium, High)
    CHECK(sky_face_size_for(512, 256) == 256);  // Classic, Low: the new 512 skies at half size
    CHECK(sky_face_size_for(256, 256) == 256);  // the old 256 skies unchanged
    CHECK(sky_face_size_for(256, 128) == 128);
    CHECK(sky_face_size_for(512, 200) == 128);  // halved until it fits
    CHECK(sky_face_size_for(512, -1) == 512);

    // A synthetic 512 face: left half white, right half a 1-texel black / white checker.
    constexpr usize kN = 512;
    std::vector<u8> face(kN * kN * 4);
    for (usize y = 0; y < kN; ++y) {
        for (usize x = 0; x < kN; ++x) {
            const u8 v = x < kN / 2 ? 255 : (((x + y) & 1) ? 255 : 0);
            u8* t = &face[(y * kN + x) * 4];
            t[0] = t[1] = t[2] = v;
            t[3] = 255;
        }
    }
    constexpr i32 kSize = static_cast<i32>(kN);
    Array<u8> half(MemTag::Temp);
    REQUIRE(sky_downscale_face(face.data(), kSize, kSize / 2, &half));
    REQUIRE(half.size() == (kN / 2) * (kN / 2) * 4);
    CHECK(half[0] == 255);                            // white stays white
    const u8 grey = half[(10 * (kN / 2) + 200) * 4];  // the checker: half the light,
    CHECK(grey >= 186);                               // averaged in linear light
    CHECK(grey <= 189);                               // (sRGB 187/188, not 127)
    Array<u8> quarter(MemTag::Temp);
    REQUIRE(sky_downscale_face(face.data(), kSize, kSize / 4, &quarter));
    CHECK(quarter.size() == (kN / 4) * (kN / 4) * 4);
    CHECK_FALSE(sky_downscale_face(face.data(), kSize, 300, &quarter));   // not size / 2^k
    CHECK_FALSE(sky_downscale_face(face.data(), kSize, 1024, &quarter));  // never upscales
}

TEST_CASE("sky: the committed sky_dusk faces are seamless under the convention") {
    const char* suffix[6] = {"ft", "bk", "lf", "rt", "up", "dn"};
    DecodedImage img[6];
    for (u32 f = 0; f < 6; ++f) {
        if (!load_face(suffix[f], &img[f])) {
            WARN("content/textures/sky/sky_dusk_* not found; seam test skipped");
            return;
        }
        REQUIRE(img[f].width == img[f].height);
    }
    // Walk every cube edge: for directions just on either side of the edge
    // the two faces' texels must match (generated content: small differences).
    f64 total = 0.0;
    u32 samples = 0;
    f64 worst = 0.0;
    for (u32 f = 0; f < 6; ++f) {
        const SkyFaceAxes a = sky_face_axes(f);
        for (int side = 0; side < 4; ++side) {
            const Vec3 edge_dir = side == 0 ? a.r : side == 1 ? -a.r : side == 2 ? a.t : -a.t;
            const Vec3 other = edge_dir;  // the neighbour's forward axis
            for (int i = 1; i < 64; ++i) {
                const f32 k = -1.0f + 2.0f * static_cast<f32>(i) / 64.0f;
                const Vec3 along = side < 2 ? a.t : a.r;
                // Points on the shared edge: F + edge_dir + k * along, nudged into each face.
                const Vec3 p = a.f + edge_dir + along * (k * 0.98f);
                const SkyFaceUv s0 = sky_face_uv(p - other * 0.004f);
                const SkyFaceUv s1 = sky_face_uv(p - a.f * 0.004f);
                REQUIRE(s0.face == f);
                REQUIRE(s0.face != s1.face);
                const Vec3 c0 = texel(img[s0.face], s0.u, s0.v);
                const Vec3 c1 = texel(img[s1.face], s1.u, s1.v);
                const f64 diff = std::fabs(c0.x - c1.x) + std::fabs(c0.y - c1.y) + std::fabs(c0.z - c1.z);
                total += diff;
                worst = diff > worst ? diff : worst;
                ++samples;
            }
        }
    }
    const f64 mean = total / samples;
    MESSAGE("sky seams: mean |dRGB| " << mean << ", worst " << worst << " over " << samples << " edge samples");
    CHECK(mean < 12.0);
    // A wrong orientation (e.g. a transposed face) gives large differences:
    // compare ft's left edge against lf's LEFT edge instead of its right edge.
    f64 wrong = 0.0;
    for (int i = 0; i < 64; ++i) {
        const f32 v = (static_cast<f32>(i) + 0.5f) / 64.0f;
        const Vec3 c0 = texel(img[kSkyFt], 0.0f, v);
        const Vec3 c1 = texel(img[kSkyLf], 0.0f, 1.0f - v);
        wrong += std::fabs(c0.x - c1.x) + std::fabs(c0.y - c1.y) + std::fabs(c0.z - c1.z);
    }
    CHECK(wrong / 64.0 > mean);
}

TEST_CASE("fog: worldspawn, info_map_params and fog planes") {
    EntityList ents;
    REQUIRE(
        static_cast<bool>(ents.parse("{\n\"classname\" \"worldspawn\"\n}\n"
                                     "{\n\"classname\" \"info_map_params\"\n\"fog_color\" \"48 52 72\"\n"
                                     "\"fog_start\" \"1536\"\n\"fog_end\" \"6000\"\n}\n"
                                     "{\n\"classname\" \"env_fog_plane\"\n\"origin\" \"0 64 -32\"\n"
                                     "\"fog_height\" \"40\"\n\"fog_density\" \"0.02\"\n\"radius\" \"512\"\n"
                                     "\"fog_color\" \"0.5 0.6 0.7\"\n}\n",
                                     MemTag::Temp)));
    WorldFog fog;
    fog_parse(ents, nullptr, &fog);
    CHECK(fog.linear);
    CHECK(fog.color.x == doctest::Approx(48.0f / 255.0f));
    CHECK(fog.start == 1536.0f);
    CHECK(fog.end == 6000.0f);
    REQUIRE(fog.planes.size() == 1);
    CHECK(fog.planes[0].top == -32.0f);
    CHECK(fog.planes[0].bottom == -72.0f);
    CHECK(fog.planes[0].density == doctest::Approx(0.02f));
    CHECK(fog.planes[0].radius == 512.0f);
    CHECK(fog.planes[0].color.y == doctest::Approx(0.6f));  // 0..1 colours accepted
    FogShaderBlock block;
    fog_pack(fog, Vec3(1, 2, 3), true, &block);
    CHECK(block.eye[3] == 1.0f);
    CHECK(block.fog_range[1] == doctest::Approx(1.0f / 4464.0f));
    CHECK(block.fog_range[2] == 1.0f);
    CHECK(block.fog_plane[0][2] == -32.0f);
    fog_pack(fog, Vec3(), false, &block);
    CHECK(block.eye[3] == 0.0f);
    CHECK(block.fog_range[2] == 0.0f);
    // Bad ranges are ignored.
    EntityList bad;
    REQUIRE(static_cast<bool>(
        bad.parse("{\n\"classname\" \"worldspawn\"\n\"fog_start\" \"500\"\n\"fog_end\" \"100\"\n}\n", MemTag::Temp)));
    fog_parse(bad, nullptr, &fog);
    CHECK_FALSE(fog.linear);
    Vec3 c;
    CHECK_FALSE(fog_parse_color("1 2", &c));
    CHECK(fog_parse_color("255 0 128", &c));
    CHECK(c.z == doctest::Approx(128.0f / 255.0f));
}
