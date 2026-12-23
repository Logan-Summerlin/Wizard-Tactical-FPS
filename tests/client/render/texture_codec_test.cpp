// CPU texture codecs (engine/render/texture_codec.h): BC1/BC3/BC4 decoding against hand-computed blocks and an
// independent encoder (stb_dxt), .gtex validation, mip generation in linear light, PNG round trips.
#include "engine/render/texture_codec.h"

#include <doctest.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <vector>

#include "engine/core/rng.h"
#include "engine/formats/gtex.h"

#include "stb_dxt.h"

using namespace grim;

namespace {

using Rgba = std::array<u8, 4>;

Rgba rgba(const u8* p) { return {p[0], p[1], p[2], p[3]}; }

void put(std::vector<u8>& out, u64 v, int bytes) {
    for (int i = 0; i < bytes; ++i) out.push_back(static_cast<u8>(v >> (8 * i)));
}

// The texels' palette indices, `bits` each, texel 0 in the lowest bits: `pattern` repeated over the block.
u64 pack_indices(const std::vector<u32>& pattern, u32 bits) {
    u64 v = 0;
    for (usize t = 0; t < 16; ++t) v |= static_cast<u64>(pattern[t % pattern.size()]) << (bits * t);
    return v;
}

std::vector<u8> bc1_block(u16 c0, u16 c1, const std::vector<u32>& pattern) {
    std::vector<u8> b;
    put(b, c0, 2);
    put(b, c1, 2);
    put(b, pack_indices(pattern, 2), 4);
    return b;
}

std::vector<u8> bc4_block(u8 r0, u8 r1) {
    std::vector<u8> b = {r0, r1};
    put(b, pack_indices({0, 1, 2, 3, 4, 5, 6, 7}, 3), 6);
    return b;
}

struct GtexFile {
    u16 w = 8, h = 8;
    u8 format = gtex::kFormatBC1;
    u8 faces = 1;
    u32 flags = 0;
    std::vector<u32> mips = {32, 8, 8, 8};  // bytes; mip m of face f is filled with f * 16 + m

    std::vector<u8> bytes() const {
        std::vector<u8> b;
        for (const u32 v : {gtex::kMagic, gtex::kVersion}) put(b, v, 4);
        put(b, w, 2);
        put(b, h, 2);
        for (const usize v : {usize{format}, mips.size(), usize{faces}, usize{0}}) put(b, v, 1);
        put(b, flags, 4);
        put(b, w, 4);
        put(b, h, 4);
        for (u32 f = 0; f < faces; ++f) {
            for (u32 m = 0; m < mips.size(); ++m) {
                put(b, mips[m], 4);
                b.insert(b.end(), mips[m], static_cast<u8>(f * 16 + m));
            }
        }
        return b;
    }
};

Status parse(const std::vector<u8>& file, GtexImage* out = nullptr) {
    GtexImage img;
    return gtex_parse(file.data(), file.size(), "t", out ? out : &img);
}

}  // namespace

TEST_CASE("texture sizes") {
    CHECK(texture_full_mip_count(1, 1) == 1);
    CHECK(texture_full_mip_count(256, 64) == 9);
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

TEST_CASE("BC1 blocks: four colours, three colours with transparent black, endpoint expansion") {
    constexpr u16 kRed = 0xF800, kGreen = 0x07E0, kBlue = 0x001F;
    struct Case {
        u16 c0, c1;
        Rgba palette[4];
    };
    for (const Case& c :
         {Case{kRed, kBlue, {{255, 0, 0, 255}, {0, 0, 255, 255}, {170, 0, 85, 255}, {85, 0, 170, 255}}},
          Case{kBlue, kRed, {{0, 0, 255, 255}, {255, 0, 0, 255}, {128, 0, 128, 255}, {0, 0, 0, 0}}},
          Case{kGreen, 0, {{0, 255, 0, 255}, {0, 0, 0, 255}, {0, 170, 0, 255}, {0, 85, 0, 255}}},
          Case{0x8410, 0, {{132, 130, 132, 255}, {0, 0, 0, 255}, {88, 87, 88, 255}, {44, 43, 44, 255}}}}) {
        u8 out[64];
        bc1_decode_block(bc1_block(c.c0, c.c1, {0, 1, 2, 3}).data(), out);
        for (usize t = 0; t < 16; ++t) CHECK(rgba(out + t * 4) == c.palette[t % 4]);
    }
}

TEST_CASE("BC4 eight-value and six-value modes, and a BC3 block") {
    u8 out[64];
    bc4_decode_block(bc4_block(200, 100).data(), out);  // r0 > r1: 6 interpolated values
    const u8 eight[8] = {200, 100, 186, 171, 157, 143, 129, 114};
    for (usize t = 0; t < 16; ++t) CHECK(out[t] == eight[t % 8]);
    bc4_decode_block(bc4_block(50, 150).data(), out);  // r0 <= r1: 4 interpolated values, 0 and 255
    const u8 six[8] = {50, 150, 70, 90, 110, 130, 0, 255};
    for (usize t = 0; t < 16; ++t) CHECK(out[t] == six[t % 8]);

    std::vector<u8> bc3 = bc4_block(255, 0);
    const std::vector<u8> color = bc1_block(0x001F, 0xF800, {0, 1, 2, 3});  // c0 <= c1 still means four colours
    bc3.insert(bc3.end(), color.begin(), color.end());
    bc3_decode_block(bc3.data(), out);
    const u8 alpha[8] = {255, 0, 219, 182, 146, 109, 73, 36};
    const u8 red[4] = {0, 255, 85, 170};
    for (usize t = 0; t < 16; ++t) {
        CHECK(rgba(out + t * 4) == Rgba{red[t % 4], 0, static_cast<u8>(255 - red[t % 4]), alpha[t % 8]});
    }
}

TEST_CASE("bc_decode_image clips partial edge blocks and respects the output size") {
    constexpr int kW = 6, kH = 5;  // 2 x 2 blocks: red, green, blue, white
    std::vector<u8> src;
    for (const u16 c : {u16{0xF800}, u16{0x07E0}, u16{0x001F}, u16{0xFFFF}}) {
        const std::vector<u8> b = bc1_block(c, 0, {0});
        src.insert(src.end(), b.begin(), b.end());
    }
    constexpr usize kBytes = kW * kH * 4;
    std::vector<u8> dst(kBytes + 16, 0xAB);
    REQUIRE(bc_decode_image(gtex::kFormatBC1, src.data(), src.size(), kW, kH, dst.data(), kBytes));
    const auto px = [&](usize x, usize y) { return rgba(&dst[(y * kW + x) * 4]); };
    CHECK(px(0, 0) == Rgba{255, 0, 0, 255});
    CHECK(px(5, 0) == Rgba{0, 255, 0, 255});
    CHECK(px(0, 4) == Rgba{0, 0, 255, 255});
    CHECK(px(5, 4) == Rgba{255, 255, 255, 255});
    CHECK(std::count(dst.begin() + kBytes, dst.end(), u8{0xAB}) == 16);
    CHECK_FALSE(bc_decode_image(gtex::kFormatRGBA8, src.data(), src.size(), kW, kH, dst.data(), dst.size()));
}

TEST_CASE("BC round trip through an independent encoder (stb_dxt)") {
    Rng rng(1234);
    for (int iter = 0; iter < 200; ++iter) {
        // A gradient between two random colours (an encoder's easy case), alpha 255 .. 15.
        int from[3], to[3];
        for (int c = 0; c < 3; ++c) from[c] = rng.range_i32(0, 255), to[c] = rng.range_i32(0, 255);
        u8 src[64], red[16];
        for (int t = 0; t < 16; ++t) {
            for (int c = 0; c < 3; ++c) src[t * 4 + c] = static_cast<u8>(from[c] + (to[c] - from[c]) * t / 15);
            src[t * 4 + 3] = static_cast<u8>(255 - t * 16);
            red[t] = src[t * 4];
        }
        u8 bc1[8], bc3[16], bc4[8];
        stb_compress_dxt_block(bc1, src, 0, STB_DXT_HIGHQUAL);
        stb_compress_dxt_block(bc3, src, 1, STB_DXT_HIGHQUAL);
        stb_compress_bc4_block(bc4, red);
        u8 out1[64], out3[64], out4[16];
        bc1_decode_block(bc1, out1);
        bc3_decode_block(bc3, out3);
        bc4_decode_block(bc4, out4);
        int color_error = 0, value_error = 0;
        for (int i = 0; i < 64; ++i) {
            if (i % 4 == 3) {
                CHECK(out1[i] == 255);  // stb never emits the punch-through mode
                value_error = std::max(value_error, std::abs(out3[i] - src[i]));
            } else {
                color_error = std::max({color_error, std::abs(out1[i] - src[i]), std::abs(out3[i] - src[i])});
            }
        }
        for (int t = 0; t < 16; ++t) value_error = std::max(value_error, std::abs(out4[t] - red[t]));
        CHECK(color_error <= 48);
        CHECK(value_error <= 20);
    }
}

TEST_CASE("gtex_parse accepts valid files and indexes every mip") {
    const std::vector<u8> file = GtexFile{}.bytes();
    GtexImage img;
    REQUIRE(parse(file, &img).ok());
    CHECK((img.width == 8 && img.height == 8 && img.format == gtex::kFormatBC1));
    CHECK((img.mip_count == 4 && img.face_count == 1));
    CHECK((img.size[0][0] == 32 && img.size[0][3] == 8));
    CHECK(img.data[0][0] == file.data() + 28 + 4);
    CHECK(img.data[0][3][0] == 3);

    const std::vector<u8> cube = GtexFile{4, 4, gtex::kFormatRGBA8, 6, gtex::kFlagCubemap, {64, 16, 4}}.bytes();
    REQUIRE(parse(cube, &img).ok());
    CHECK(img.face_count == 6);
    CHECK(img.data[5][2][0] == 5 * 16 + 2);  // face-major
}

TEST_CASE("gtex_parse rejects every truncation and hostile header") {
    const std::vector<u8> good = GtexFile{}.bytes();
    for (usize n = 0; n < good.size(); ++n) CHECK_FALSE(parse({good.begin(), good.begin() + static_cast<i64>(n)}).ok());
    std::vector<u8> longer = good;
    longer.push_back(0);
    CHECK_FALSE(parse(longer).ok());
    struct Corruption {
        usize offset;
        u8 value;
        ErrorCode code;
    };
    for (const Corruption& c : {Corruption{0, 'X', ErrorCode::Corrupt},     // magic
                                Corruption{4, 2, ErrorCode::Unsupported},   // version
                                Corruption{8, 0, ErrorCode::Corrupt},       // width 0
                                Corruption{12, 9, ErrorCode::Unsupported},  // format
                                Corruption{13, 5, ErrorCode::Corrupt},      // more mips than the full chain
                                Corruption{13, 0, ErrorCode::Corrupt},      // no mips
                                Corruption{14, 6, ErrorCode::Corrupt},      // 6 faces without the cube flag
                                Corruption{28, 33, ErrorCode::Corrupt},     // size of mip 0
                                Corruption{31, 0x80, ErrorCode::Corrupt}}) {
        std::vector<u8> f = good;
        f[c.offset] = c.value;
        CAPTURE(c.offset);
        CHECK(parse(f).code() == c.code);
    }
    CHECK_FALSE(parse(GtexFile{16384, 16, gtex::kFormatR8, 1, 0, {16384 * 16}}.bytes()).ok());      // too big
    CHECK_FALSE(parse(GtexFile{4, 4, gtex::kFormatR8, 1, gtex::kFlagCubemap, {16}}.bytes()).ok());  // one face
    CHECK_FALSE(parse(GtexFile{4, 2, gtex::kFormatR8, 6, gtex::kFlagCubemap, {8}}.bytes()).ok());   // not square
    CHECK_FALSE(gtex_parse(nullptr, 100, "t", nullptr).ok());
}

TEST_CASE("mip_downsample averages in linear light, weighted by alpha") {
    constexpr Rgba kBlack = {0, 0, 0, 255}, kWhite = {255, 255, 255, 255}, kClear = {0, 0, 0, 0};
    const auto average = [](Rgba a, Rgba b, Rgba c, Rgba d, bool srgb) {
        const Rgba src[4] = {a, b, c, d};
        u8 dst[4];
        mip_downsample(src[0].data(), 2, 2, 4, srgb, dst);
        return rgba(dst);
    };
    CHECK(average(kBlack, kWhite, kWhite, kBlack, true) == Rgba{188, 188, 188, 255});
    CHECK(average(kBlack, kWhite, kWhite, kBlack, false) == Rgba{128, 128, 128, 255});
    CHECK(average({255, 0, 0, 255}, kClear, kClear, kClear, true) == Rgba{255, 0, 0, 64});  // the colour stays red
    const Rgba faint = {10, 20, 30, 0};
    CHECK(average(faint, faint, faint, faint, false) == faint);
    const u8 r8[4] = {0, 255, 255, 0};
    u8 grey = 0;
    mip_downsample(r8, 2, 2, 1, true, &grey);  // single-channel data is never gamma-converted
    CHECK(grey == 128);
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
    REQUIRE(mip_build_chain(src.data(), 5, 3, 4, true, 2, MemTag::Temp, &chain, &mips));
    CHECK(mips == 2);
}

TEST_CASE("PNG encode/decode round trip, limits and corrupt images") {
    constexpr int kW = 7, kH = 5;
    std::vector<u8> px(kW * kH * 4);
    for (usize i = 0; i < px.size(); ++i) px[i] = static_cast<u8>((i * 37) ^ (i >> 3));
    Array<u8> png(MemTag::Temp);
    REQUIRE(image_encode_png(px.data(), kW, kH, 4, &png));
    DecodedImage img;
    const auto decode = [&](const u8* data, usize size, i32 limit) {
        return image_decode_rgba8(data, size, "t.png", MemTag::Temp, &img, limit).code();
    };
    CHECK(decode(png.data(), png.size() / 2, kTextureMaxSize) == ErrorCode::Corrupt);
    CHECK(decode(png.data(), png.size(), 6) == ErrorCode::LimitExceeded);  // rejected before decoding
    // An empty first IDAT chunk between the header (8 + 25 bytes) and the data: stb_image offsets a null pointer.
    std::vector<u8> empty_idat(png.data(), png.data() + png.size());
    const u8 chunk[12] = {0, 0, 0, 0, 'I', 'D', 'A', 'T', 0x35, 0xAF, 0x06, 0x1E};
    empty_idat.insert(empty_idat.begin() + 33, chunk, chunk + sizeof(chunk));
    CHECK(decode(empty_idat.data(), empty_idat.size(), kTextureMaxSize) == ErrorCode::Corrupt);
    CHECK(img.pixels.empty());

    REQUIRE(decode(png.data(), png.size(), 7) == ErrorCode::None);
    CHECK((img.width == kW && img.height == kH && img.has_alpha));
    CHECK(std::equal(px.begin(), px.end(), img.pixels.data(), img.pixels.data() + img.pixels.size()));
}

TEST_CASE("missing-texture checker") {
    u8 px[16 * 16 * 4];
    texture_make_checker(px, 16, 16, 8);
    CHECK(rgba(px) == Rgba{255, 0, 255, 255});
    CHECK(rgba(px + 8 * 4) == Rgba{0, 0, 0, 255});
    CHECK(rgba(px + (8 * 16 + 8) * 4) == Rgba{255, 0, 255, 255});
}
