// CPU texture codecs: BC1/BC3/BC4 decoding against hand-computed blocks and an
// independent encoder (stb_dxt), .gtex validation with hostile inputs, mip
// generation in linear light, PNG round trips.
#include <doctest.h>

#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <random>
#include <vector>

#include "engine/core/types.h"
#include "engine/formats/gtex.h"
#include "engine/render/texture_codec.h"

#include "stb_dxt.h"

using namespace grim;

namespace {

void put_u16(u8* p, u16 v) {
    p[0] = static_cast<u8>(v & 0xFF);
    p[1] = static_cast<u8>(v >> 8);
}

// Packs 16 two-bit indices (texel 0 in the lowest bits).
void put_indices2(u8* p, const int idx[16]) {
    u32 bits = 0;
    for (int t = 0; t < 16; ++t) bits |= static_cast<u32>(idx[t] & 3) << (2 * t);
    for (int i = 0; i < 4; ++i) p[i] = static_cast<u8>(bits >> (8 * i));
}

// Packs 16 three-bit indices into 6 bytes.
void put_indices3(u8* p, const int idx[16]) {
    u64 bits = 0;
    for (int t = 0; t < 16; ++t) bits |= static_cast<u64>(idx[t] & 7) << (3 * t);
    for (int i = 0; i < 6; ++i) p[i] = static_cast<u8>(bits >> (8 * i));
}

void check_rgba(const u8* texel, int r, int g, int b, int a) {
    CHECK(texel[0] == r);
    CHECK(texel[1] == g);
    CHECK(texel[2] == b);
    CHECK(texel[3] == a);
}

struct GtexBuilder {
    std::vector<u8> bytes;
    void header(u32 magic, u32 version, u16 w, u16 h, u8 format, u8 mips, u8 faces, u32 flags) {
        auto u32le = [&](u32 v) {
            for (int i = 0; i < 4; ++i) bytes.push_back(static_cast<u8>(v >> (8 * i)));
        };
        u32le(magic);
        u32le(version);
        bytes.push_back(static_cast<u8>(w & 0xFF));
        bytes.push_back(static_cast<u8>(w >> 8));
        bytes.push_back(static_cast<u8>(h & 0xFF));
        bytes.push_back(static_cast<u8>(h >> 8));
        bytes.push_back(format);
        bytes.push_back(mips);
        bytes.push_back(faces);
        bytes.push_back(0);
        u32le(flags);
        u32le(w);
        u32le(h);
    }
    void mip(u32 size, u8 fill) {
        for (int i = 0; i < 4; ++i) bytes.push_back(static_cast<u8>(size >> (8 * i)));
        for (u32 i = 0; i < size; ++i) bytes.push_back(static_cast<u8>(fill + i));
    }
};

// Valid 8x8 BC1 texture with a full chain (4 mips).
std::vector<u8> make_valid_gtex() {
    GtexBuilder b;
    b.header(gtex::kMagic, gtex::kVersion, 8, 8, gtex::kFormatBC1, 4, 1, 0);
    b.mip(32, 1);
    b.mip(8, 2);
    b.mip(8, 3);
    b.mip(8, 4);
    return b.bytes;
}

}  // namespace

TEST_CASE("texture sizes") {
    CHECK(texture_full_mip_count(1, 1) == 1);
    CHECK(texture_full_mip_count(256, 256) == 9);
    CHECK(texture_full_mip_count(256, 64) == 9);
    CHECK(texture_full_mip_count(8192, 1) == 14);
    CHECK(texture_full_mip_count(5, 3) == 3);
    CHECK(gtex_mip_bytes(gtex::kFormatBC1, 5, 5) == 32);
    CHECK(gtex_mip_bytes(gtex::kFormatBC1, 1, 1) == 8);
    CHECK(gtex_mip_bytes(gtex::kFormatBC3, 4, 4) == 16);
    CHECK(gtex_mip_bytes(gtex::kFormatBC4, 2, 9) == 24);
    CHECK(gtex_mip_bytes(gtex::kFormatRGBA8, 3, 3) == 36);
    CHECK(gtex_mip_bytes(gtex::kFormatR8, 3, 3) == 9);
    CHECK(gtex_mip_bytes(99, 4, 4) == 0);
    CHECK(gtex_mip_bytes(gtex::kFormatRGBA8, 0, 4) == 0);
}

TEST_CASE("BC1 four-colour block") {
    u8 block[8];
    put_u16(block, 0xF800);      // c0 red
    put_u16(block + 2, 0x001F);  // c1 blue  (c0 > c1: four-colour mode)
    int idx[16] = {0, 1, 2, 3, 0, 0, 0, 0, 1, 1, 1, 1, 3, 2, 1, 0};
    put_indices2(block + 4, idx);
    u8 out[64];
    bc1_decode_block(block, out);
    check_rgba(out + 0, 255, 0, 0, 255);
    check_rgba(out + 4, 0, 0, 255, 255);
    check_rgba(out + 8, 170, 0, 85, 255);   // (2*c0 + c1) / 3
    check_rgba(out + 12, 85, 0, 170, 255);  // (c0 + 2*c1) / 3
    check_rgba(out + 48, 85, 0, 170, 255);
    check_rgba(out + 60, 255, 0, 0, 255);
}

TEST_CASE("BC1 three-colour block with transparent black") {
    u8 block[8];
    put_u16(block, 0x001F);      // c0 blue
    put_u16(block + 2, 0xF800);  // c1 red  (c0 <= c1: three-colour mode)
    int idx[16] = {0, 1, 2, 3, 3, 3, 3, 3, 2, 2, 2, 2, 0, 0, 0, 0};
    put_indices2(block + 4, idx);
    u8 out[64];
    bc1_decode_block(block, out);
    check_rgba(out + 0, 0, 0, 255, 255);
    check_rgba(out + 4, 255, 0, 0, 255);
    check_rgba(out + 8, 128, 0, 128, 255);  // (c0 + c1) / 2
    check_rgba(out + 12, 0, 0, 0, 0);       // transparent black
    check_rgba(out + 16, 0, 0, 0, 0);
}

TEST_CASE("BC1 endpoint expansion replicates bits") {
    u8 block[8] = {};
    put_u16(block, 0x07E0);  // pure green, 6 bits all ones
    put_u16(block + 2, 0x0000);
    u8 out[64];
    bc1_decode_block(block, out);
    check_rgba(out, 0, 255, 0, 255);
    put_u16(block, 0xFFFF);
    bc1_decode_block(block, out);
    check_rgba(out, 255, 255, 255, 255);
    put_u16(block, 0x8410);  // r=16/31, g=32/63, b=16/31 -> 132, 130, 132
    bc1_decode_block(block, out);
    check_rgba(out, 132, 130, 132, 255);
}

TEST_CASE("BC4 eight-value and six-value modes") {
    u8 block[8];
    int idx[16];
    for (int t = 0; t < 16; ++t) idx[t] = t % 8;
    block[0] = 200;
    block[1] = 100;  // r0 > r1: 6 interpolated values
    put_indices3(block + 2, idx);
    u8 out[16];
    bc4_decode_block(block, out);
    const u8 expect8[8] = {200, 100, 186, 171, 157, 143, 129, 114};
    for (int t = 0; t < 16; ++t) CHECK(out[t] == expect8[t % 8]);

    block[0] = 50;
    block[1] = 150;  // r0 <= r1: 4 interpolated values + 0 + 255
    bc4_decode_block(block, out);
    const u8 expect6[8] = {50, 150, 70, 90, 110, 130, 0, 255};
    for (int t = 0; t < 16; ++t) CHECK(out[t] == expect6[t % 8]);
}

TEST_CASE("BC3 alpha block plus four-colour colour block") {
    u8 block[16];
    int aidx[16];
    for (int t = 0; t < 16; ++t) aidx[t] = (t + 1) % 8;
    block[0] = 255;
    block[1] = 0;
    put_indices3(block + 2, aidx);
    // Colour endpoints with c0 <= c1: BC3 still decodes four colours.
    put_u16(block + 8, 0x001F);
    put_u16(block + 10, 0xF800);
    int cidx[16] = {0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 2, 3};
    put_indices2(block + 12, cidx);
    u8 out[64];
    bc3_decode_block(block, out);
    const u8 alpha_palette[8] = {255, 0, 219, 182, 146, 109, 73, 36};
    for (int t = 0; t < 16; ++t) CHECK(out[t * 4 + 3] == alpha_palette[(t + 1) % 8]);
    CHECK(out[0] == 0);
    CHECK(out[2] == 255);
    CHECK(out[4] == 255);
    CHECK(out[6] == 0);
    CHECK(out[8] == 85);  // (2*blue + red)/3 -> r 85, b 170
    CHECK(out[10] == 170);
    CHECK(out[12] == 170);
    CHECK(out[14] == 85);
}

TEST_CASE("bc_decode_image clips partial edge blocks and respects the output size") {
    const int w = 6, h = 5;  // 2 x 2 blocks
    std::vector<u8> src(gtex_mip_bytes(gtex::kFormatBC1, w, h));
    REQUIRE(src.size() == 32);
    for (usize b = 0; b < 4; ++b) {
        u8* block = src.data() + b * 8;
        put_u16(block, static_cast<u16>(b == 0 ? 0xF800 : (b == 1 ? 0x07E0 : (b == 2 ? 0x001F : 0xFFFF))));
        put_u16(block + 2, 0);
        int idx[16] = {};
        put_indices2(block + 4, idx);
    }
    std::vector<u8> dst(static_cast<usize>(w) * h * 4 + 16, 0xAB);
    REQUIRE(bc_decode_image(gtex::kFormatBC1, src.data(), src.size(), w, h, dst.data(), static_cast<usize>(w) * h * 4));
    auto px = [&](int x, int y) { return dst.data() + (y * w + x) * 4; };
    check_rgba(px(0, 0), 255, 0, 0, 255);
    check_rgba(px(5, 0), 0, 255, 0, 255);
    check_rgba(px(0, 4), 0, 0, 255, 255);
    check_rgba(px(5, 4), 255, 255, 255, 255);
    for (usize i = static_cast<usize>(w) * h * 4; i < dst.size(); ++i) CHECK(dst[i] == 0xAB);  // no overrun
    // Too small output or source is refused.
    CHECK_FALSE(bc_decode_image(gtex::kFormatBC1, src.data(), src.size(), w, h, dst.data(), 10));
    CHECK_FALSE(bc_decode_image(gtex::kFormatBC1, src.data(), 31, w, h, dst.data(), dst.size()));
    CHECK_FALSE(bc_decode_image(gtex::kFormatRGBA8, src.data(), src.size(), w, h, dst.data(), dst.size()));
}

TEST_CASE("BC round trip through an independent encoder (stb_dxt)") {
    std::mt19937 rng(1234);
    for (int iter = 0; iter < 200; ++iter) {
        // Smooth gradients compress well; random corners keep it varied.
        u8 rgba[64];
        const int r0 = static_cast<int>(rng() % 256), r1 = static_cast<int>(rng() % 256);
        const int g0 = static_cast<int>(rng() % 256), g1 = static_cast<int>(rng() % 256);
        const int b0 = static_cast<int>(rng() % 256), b1 = static_cast<int>(rng() % 256);
        for (int t = 0; t < 16; ++t) {
            const int f = t;  // 0..15 along the block
            rgba[t * 4 + 0] = static_cast<u8>(r0 + (r1 - r0) * f / 15);
            rgba[t * 4 + 1] = static_cast<u8>(g0 + (g1 - g0) * f / 15);
            rgba[t * 4 + 2] = static_cast<u8>(b0 + (b1 - b0) * f / 15);
            rgba[t * 4 + 3] = static_cast<u8>(255 - f * 16);
        }
        u8 bc1[8], bc3[16];
        stb_compress_dxt_block(bc1, rgba, 0, STB_DXT_HIGHQUAL);
        stb_compress_dxt_block(bc3, rgba, 1, STB_DXT_HIGHQUAL);
        u8 out1[64], out3[64];
        bc1_decode_block(bc1, out1);
        bc3_decode_block(bc3, out3);
        int max_err1 = 0, max_err3 = 0, max_err_a = 0;
        for (int t = 0; t < 16; ++t) {
            for (int c = 0; c < 3; ++c) {
                const int e1 = std::abs(static_cast<int>(out1[t * 4 + c]) - rgba[t * 4 + c]);
                const int e3 = std::abs(static_cast<int>(out3[t * 4 + c]) - rgba[t * 4 + c]);
                max_err1 = e1 > max_err1 ? e1 : max_err1;
                max_err3 = e3 > max_err3 ? e3 : max_err3;
            }
            const int ea = std::abs(static_cast<int>(out3[t * 4 + 3]) - rgba[t * 4 + 3]);
            max_err_a = ea > max_err_a ? ea : max_err_a;
            CHECK(out1[t * 4 + 3] == 255);  // stb never emits the punch-through mode
        }
        // A linear gradient spans the block's 4-colour line: small error only.
        CHECK(max_err1 <= 48);
        CHECK(max_err3 <= 48);
        CHECK(max_err_a <= 20);
    }
}

TEST_CASE("BC4 round trip through stb_dxt") {
    std::mt19937 rng(99);
    for (int iter = 0; iter < 200; ++iter) {
        u8 src[16];
        const int a = static_cast<int>(rng() % 256), b = static_cast<int>(rng() % 256);
        for (int t = 0; t < 16; ++t) src[t] = static_cast<u8>(a + (b - a) * t / 15);
        u8 block[8];
        stb_compress_bc4_block(block, src);
        u8 out[16];
        bc4_decode_block(block, out);
        for (int t = 0; t < 16; ++t) CHECK(std::abs(static_cast<int>(out[t]) - src[t]) <= 20);
    }
}

TEST_CASE("gtex_parse accepts a valid file and indexes every mip") {
    const std::vector<u8> file = make_valid_gtex();
    GtexImage img;
    const Status st = gtex_parse(file.data(), file.size(), "t", &img);
    REQUIRE(st.ok());
    CHECK(img.width == 8);
    CHECK(img.height == 8);
    CHECK(img.format == gtex::kFormatBC1);
    CHECK(img.mip_count == 4);
    CHECK(img.face_count == 1);
    CHECK(img.size[0][0] == 32);
    CHECK(img.size[0][3] == 8);
    CHECK(img.data[0][0] == file.data() + 28 + 4);
    CHECK(img.data[0][0][0] == 1);
    CHECK(img.data[0][1][0] == 2);
    CHECK(img.data[0][3][0] == 4);
}

TEST_CASE("gtex_parse rejects every truncation and hostile header") {
    const std::vector<u8> good = make_valid_gtex();
    for (usize n = 0; n < good.size(); ++n) {
        GtexImage img;
        CHECK_FALSE(gtex_parse(good.data(), n, "t", &img).ok());
    }
    {
        std::vector<u8> f = good;
        f.push_back(0);  // trailing byte
        GtexImage img;
        CHECK_FALSE(gtex_parse(f.data(), f.size(), "t", &img).ok());
    }
    auto corrupt = [&](usize offset, u8 value) {
        std::vector<u8> f = good;
        f[offset] = value;
        GtexImage img;
        return gtex_parse(f.data(), f.size(), "t", &img);
    };
    CHECK(corrupt(0, 'X').code() == ErrorCode::Corrupt);    // magic
    CHECK(corrupt(4, 2).code() == ErrorCode::Unsupported);  // version
    CHECK_FALSE(corrupt(8, 0).ok());                        // width 8 -> 0
    CHECK_FALSE(corrupt(12, 9).ok());                       // unknown format
    CHECK_FALSE(corrupt(13, 5).ok());                       // 5 mips > full chain of 8x8 (4)
    CHECK_FALSE(corrupt(13, 0).ok());                       // 0 mips
    CHECK_FALSE(corrupt(14, 6).ok());                       // 6 faces without the cube flag
    CHECK_FALSE(corrupt(28, 33).ok());                      // mip 0 byte_size wrong
    CHECK_FALSE(corrupt(31, 0x80).ok());                    // huge byte_size
    {
        // Oversized dimensions.
        GtexBuilder b;
        b.header(gtex::kMagic, gtex::kVersion, 16384, 16, gtex::kFormatR8, 1, 1, 0);
        GtexImage img;
        CHECK_FALSE(gtex_parse(b.bytes.data(), b.bytes.size(), "t", &img).ok());
    }
    {
        // Cube flag with one face, and a non-square cube.
        GtexBuilder b;
        b.header(gtex::kMagic, gtex::kVersion, 4, 4, gtex::kFormatR8, 1, 1, gtex::kFlagCubemap);
        b.mip(16, 0);
        GtexImage img;
        CHECK_FALSE(gtex_parse(b.bytes.data(), b.bytes.size(), "t", &img).ok());
        GtexBuilder c;
        c.header(gtex::kMagic, gtex::kVersion, 4, 2, gtex::kFormatR8, 1, 6, gtex::kFlagCubemap);
        for (int f = 0; f < 6; ++f) c.mip(8, 0);
        CHECK_FALSE(gtex_parse(c.bytes.data(), c.bytes.size(), "t", &img).ok());
    }
    {
        // A valid cube map (faces face-major in the file).
        GtexBuilder b;
        b.header(gtex::kMagic, gtex::kVersion, 4, 4, gtex::kFormatRGBA8, 3, 6, gtex::kFlagCubemap);
        for (int f = 0; f < 6; ++f) {
            b.mip(64, static_cast<u8>(f * 10));
            b.mip(16, static_cast<u8>(f * 10 + 1));
            b.mip(4, static_cast<u8>(f * 10 + 2));
        }
        GtexImage img;
        REQUIRE(gtex_parse(b.bytes.data(), b.bytes.size(), "t", &img).ok());
        CHECK(img.face_count == 6);
        CHECK(img.data[5][2][0] == 52);
    }
    CHECK_FALSE(gtex_parse(nullptr, 100, "t", nullptr).ok());
}

TEST_CASE("gtex_parse survives random corruption") {
    const std::vector<u8> good = make_valid_gtex();
    std::mt19937 rng(7);
    for (int iter = 0; iter < 2000; ++iter) {
        std::vector<u8> f = good;
        const int flips = 1 + static_cast<int>(rng() % 4);
        for (int k = 0; k < flips; ++k) f[rng() % f.size()] = static_cast<u8>(rng());
        if (rng() % 4 == 0) f.resize(rng() % f.size());
        GtexImage img;
        const Status st = gtex_parse(f.data(), f.size(), "t", &img);
        if (st.ok()) {
            // Anything accepted must describe data inside the buffer.
            for (int face = 0; face < img.face_count; ++face) {
                for (int m = 0; m < img.mip_count; ++m) {
                    CHECK(img.data[face][m] >= f.data());
                    CHECK(img.data[face][m] + img.size[face][m] <= f.data() + f.size());
                }
            }
        }
    }
}

TEST_CASE("mip_downsample averages colour in linear light") {
    // Two black and two white texels: linear 0.5 -> sRGB 188.
    const u8 src[16] = {0, 0, 0, 255, 255, 255, 255, 255, 255, 255, 255, 255, 0, 0, 0, 255};
    u8 dst[4];
    mip_downsample(src, 2, 2, 4, true, dst);
    CHECK(dst[0] == 188);
    CHECK(dst[1] == 188);
    CHECK(dst[2] == 188);
    CHECK(dst[3] == 255);
    mip_downsample(src, 2, 2, 4, false, dst);  // raw average (data textures)
    CHECK(dst[0] == 128);
    // Single channel data is never gamma-converted.
    const u8 r8[4] = {0, 255, 255, 0};
    u8 r8_out = 0;
    mip_downsample(r8, 2, 2, 1, true, &r8_out);
    CHECK(r8_out == 128);
}

TEST_CASE("mip_downsample weights colour by alpha") {
    // One opaque red texel among transparent black: the colour stays red.
    const u8 src[16] = {255, 0, 0, 255, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    u8 dst[4];
    mip_downsample(src, 2, 2, 4, true, dst);
    CHECK(dst[0] == 255);
    CHECK(dst[1] == 0);
    CHECK(dst[2] == 0);
    CHECK(dst[3] == 64);
    // All transparent: plain average, no division by zero.
    const u8 clear[16] = {10, 20, 30, 0, 10, 20, 30, 0, 10, 20, 30, 0, 10, 20, 30, 0};
    mip_downsample(clear, 2, 2, 4, false, dst);
    CHECK(dst[0] == 10);
    CHECK(dst[3] == 0);
}

TEST_CASE("mip chains for odd sizes") {
    std::vector<u8> src(5 * 3 * 4);
    for (usize i = 0; i < src.size(); ++i) src[i] = static_cast<u8>(i * 7);
    Array<u8> chain(MemTag::Temp);
    i32 mips = 0;
    REQUIRE(mip_build_chain(src.data(), 5, 3, 4, true, 0, MemTag::Temp, &chain, &mips));
    CHECK(mips == 3);  // 5x3 -> 2x1 -> 1x1
    CHECK(chain.size() == (15 + 2 + 1) * 4);
    CHECK(std::memcmp(chain.data(), src.data(), src.size()) == 0);
    Array<u8> limited(MemTag::Temp);
    REQUIRE(mip_build_chain(src.data(), 5, 3, 4, true, 2, MemTag::Temp, &limited, &mips));
    CHECK(mips == 2);
    // 1x1 stays 1x1.
    const u8 one[4] = {1, 2, 3, 4};
    u8 out[4];
    mip_downsample(one, 1, 1, 4, true, out);
    CHECK(out[3] == 4);
}

TEST_CASE("PNG encode/decode round trip and corrupt images") {
    const int w = 7, h = 5;
    std::vector<u8> px(static_cast<usize>(w) * h * 4);
    for (usize i = 0; i < px.size(); ++i) px[i] = static_cast<u8>((i * 37) ^ (i >> 3));
    px[3] = 10;  // some alpha
    Array<u8> png(MemTag::Temp);
    REQUIRE(image_encode_png(px.data(), w, h, 4, &png));
    DecodedImage img;
    REQUIRE(image_decode_rgba8(png.data(), png.size(), "t.png", MemTag::Temp, &img).ok());
    CHECK(img.width == w);
    CHECK(img.height == h);
    CHECK(img.has_alpha);
    REQUIRE(img.pixels.size() == px.size());
    CHECK(std::memcmp(img.pixels.data(), px.data(), px.size()) == 0);

    // Truncated and garbage input fail cleanly.
    for (usize n : {usize(0), usize(8), usize(30), png.size() / 2}) {
        DecodedImage bad;
        CHECK_FALSE(image_decode_rgba8(png.data(), n, "t.png", MemTag::Temp, &bad).ok());
    }
    std::vector<u8> garbage(512);
    std::mt19937 rng(3);
    for (u8& b : garbage) b = static_cast<u8>(rng());
    DecodedImage bad;
    CHECK_FALSE(image_decode_rgba8(garbage.data(), garbage.size(), "g", MemTag::Temp, &bad).ok());

    // A caller-supplied size limit rejects before decoding; a limit above
    // kTextureMaxSize is clamped to it.
    DecodedImage limited;
    const Status small = image_decode_rgba8(png.data(), png.size(), "t.png", MemTag::Temp, &limited, 6);
    CHECK_FALSE(small.ok());
    CHECK(small.error().code == ErrorCode::LimitExceeded);
    CHECK(limited.pixels.empty());
    CHECK(image_decode_rgba8(png.data(), png.size(), "t.png", MemTag::Temp, &limited, 7).ok());
    CHECK(image_decode_rgba8(png.data(), png.size(), "t.png", MemTag::Temp, &limited, kTextureMaxSize * 2).ok());
}

TEST_CASE("a PNG whose first IDAT chunk is empty is corrupt (fuzz regression: stb_image null + 0)") {
    const u8 px[4] = {1, 2, 3, 4};
    Array<u8> png(MemTag::Temp);
    REQUIRE(image_encode_png(px, 1, 1, 4, &png));
    // Signature (8 bytes) and IHDR (25 bytes), then an empty IDAT, then the rest.
    const usize after_ihdr = 8 + 25;
    REQUIRE(png.size() > after_ihdr);
    REQUIRE(std::memcmp(png.data() + 12, "IHDR", 4) == 0);
    const u8 empty_idat[12] = {0, 0, 0, 0, 'I', 'D', 'A', 'T', 0x35, 0xAF, 0x06, 0x1E};
    std::vector<u8> bad(png.data(), png.data() + after_ihdr);
    bad.insert(bad.end(), empty_idat, empty_idat + sizeof(empty_idat));
    bad.insert(bad.end(), png.data() + after_ihdr, png.data() + png.size());
    DecodedImage img;
    const Status st = image_decode_rgba8(bad.data(), bad.size(), "t.png", MemTag::Temp, &img);
    REQUIRE_FALSE(st.ok());
    CHECK(st.error().code == ErrorCode::Corrupt);
    CHECK(img.pixels.empty());
}

TEST_CASE("missing-texture checker") {
    u8 px[16 * 16 * 4];
    texture_make_checker(px, 16, 16, 8);
    check_rgba(px, 255, 0, 255, 255);
    check_rgba(px + 8 * 4, 0, 0, 0, 255);
    check_rgba(px + (8 * 16 + 8) * 4, 255, 0, 255, 255);
}
