// texc: block compression quality (own reference decoders), mip chains, palette quantisation, gamma-correct filtering,
// alpha coverage, cube map face orientation, .gtex headers and the command line.
#include <doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <random>
#include <string>
#include <vector>

#include "stb_image_write.h"
#include "test_support.h"
#include "tools/texc/texc.h"
#include "unit/tool_test_util.h"

namespace gtex = grim::gtex;
using grim_test::contains;
using grim_test::TempDir;
using texc::Format;
using texc::Image;

namespace {

// ---- Reference block decoders, written from the BCn format description (not shared with texc or rgbcx) ----

// `four_colors`: the colour blocks of BC3, which have no transparent selector.
void ref_decode_color(const uint8_t* block, bool four_colors, uint8_t out[16][4]) {
    int palette[4][4];
    int c[2];
    for (int e = 0; e < 2; ++e) {
        c[e] = block[2 * e] | (block[2 * e + 1] << 8);
        const int r = c[e] >> 11, g = (c[e] >> 5) & 63, b = c[e] & 31;
        palette[e][0] = (r << 3) | (r >> 2);
        palette[e][1] = (g << 2) | (g >> 4);
        palette[e][2] = (b << 3) | (b >> 2);
        palette[e][3] = 255;
    }
    const bool four = c[0] > c[1] || four_colors;
    for (int i = 0; i < 4; ++i) {
        const int p0 = palette[0][i], p1 = palette[1][i];
        palette[2][i] = four ? (2 * p0 + p1) / 3 : (p0 + p1) / 2;
        palette[3][i] = four ? (p0 + 2 * p1) / 3 : 0;
    }
    for (int t = 0; t < 16; ++t) {
        const int selector = (block[4 + t / 4] >> (2 * (t % 4))) & 3;
        for (int i = 0; i < 4; ++i) out[t][i] = static_cast<uint8_t>(palette[selector][i]);
    }
}

void ref_decode_bc4(const uint8_t* block, uint8_t out[16]) {
    const int r0 = block[0], r1 = block[1];
    int palette[8] = {r0, r1};
    if (r0 > r1) {
        for (int i = 1; i <= 6; ++i) palette[i + 1] = ((7 - i) * r0 + i * r1) / 7;
    } else {
        for (int i = 1; i <= 4; ++i) palette[i + 1] = ((5 - i) * r0 + i * r1) / 5;
        palette[7] = 255;
    }
    uint64_t bits = 0;
    for (int i = 0; i < 6; ++i) bits |= uint64_t(block[2 + i]) << (8 * i);
    for (int t = 0; t < 16; ++t) out[t] = static_cast<uint8_t>(palette[(bits >> (3 * t)) & 7]);
}

Image blank(int w, int h) {
    Image img;
    img.width = w;
    img.height = h;
    img.rgba.assign(static_cast<size_t>(w) * static_cast<size_t>(h) * 4, 255);
    return img;
}

Image ref_decode(const std::vector<uint8_t>& data, Format f, int w, int h) {
    REQUIRE(data.size() == texc::mip_bytes(f, w, h));
    Image img = blank(w, h);
    if (f == Format::RGBA8) {
        img.rgba = data;
        return img;
    }
    const int blocks_x = (w + 3) / 4, blocks_y = (h + 3) / 4;
    const size_t block_size = f == Format::BC3 ? 16 : 8;
    for (int b = 0; b < blocks_x * blocks_y; ++b) {
        const uint8_t* block = data.data() + static_cast<size_t>(b) * block_size;
        uint8_t color[16][4], single[16];
        if (f == Format::BC1) ref_decode_color(block, false, color);
        else ref_decode_bc4(block, single);
        if (f == Format::BC3) ref_decode_color(block + 8, true, color);
        for (int t = 0; t < 16; ++t) {
            const int x = b % blocks_x * 4 + t % 4, y = b / blocks_x * 4 + t / 4;
            if (x >= w || y >= h) continue;
            uint8_t* p = img.px(x, y);
            if (f != Format::BC4) std::copy_n(color[t], 4, p);
            else std::fill_n(p, 3, single[t]);
            if (f == Format::BC3) p[3] = single[t];
        }
    }
    return img;
}

// Peak signal-to-noise ratio of the channels [first, last], in dB.
double psnr(const Image& a, const Image& b, size_t first, size_t last) {
    REQUIRE(a.rgba.size() == b.rgba.size());
    double sum = 0.0;
    for (size_t i = 0; i < a.rgba.size(); ++i) {
        const double d = i % 4 >= first && i % 4 <= last ? double(a.rgba[i]) - double(b.rgba[i]) : 0.0;
        sum += d * d;
    }
    const double mean = 4.0 * sum / (double(a.rgba.size()) * double(last - first + 1));
    return mean <= 1e-12 ? 99.0 : 10.0 * std::log10(255.0 * 255.0 / mean);
}

template <typename Color>
Image paint(int w, int h, Color&& color) {  // color(x, y) -> {r, g, b, a}, clamped to 0..255
    Image img = blank(w, h);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const std::array<double, 4> c = color(x, y);
            for (size_t i = 0; i < 4; ++i) img.px(x, y)[i] = static_cast<uint8_t>(std::clamp(c[i], 0.0, 255.0));
        }
    }
    return img;
}

// Smooth gradients and a mild noise: a "painted" surface.
Image make_image(int w, int h, uint32_t seed, bool alpha = false) {
    std::mt19937 rng(seed);
    return paint(w, h, [&](int x, int y) {
        const double n = static_cast<int>(rng() % 17) - 8;
        return std::array<double, 4>{255.0 * x / std::max(1, w - 1) + n, 255.0 * y / std::max(1, h - 1) + n,
                                     128 + 60 * std::sin(x * 0.2) * std::cos(y * 0.15) + n,
                                     alpha ? 255.0 * (x + y) / (w + h - 2) : 255.0};
    });
}

Image to_gray(Image img) {
    for (size_t i = 0; i < img.rgba.size(); i += 4) img.rgba[i + 1] = img.rgba[i + 2] = img.rgba[i];
    img.source_channels = 1;
    return img;
}

texc::Options exact(Format format) {  // no palette
    texc::Options o;
    o.palette = 0;
    o.format = format;
    return o;
}

texc::Texture build(const Image& img, const char* name, const texc::Options& o = {}) {
    return texc::build_texture({img}, name, o);
}

}  // namespace

TEST_CASE("texc: BC1, BC3 and BC4 encode and decode within PSNR bounds") {
    const Image img = make_image(64, 64, 1, true);
    const std::vector<uint8_t> bc1 = texc::encode_level(img, Format::BC1, 16);
    const Image decoded = ref_decode(bc1, Format::BC1, 64, 64);
    CHECK(psnr(img, decoded, 0, 2) > 34.0);
    CHECK(psnr(texc::decode_level(bc1.data(), bc1.size(), Format::BC1, 64, 64), decoded, 0, 3) > 60.0);
    CHECK(psnr(blank(64, 64), decoded, 3, 3) == 99.0);  // never the transparent selector: every texel is opaque

    const Image bc3 = ref_decode(texc::encode_level(img, Format::BC3, 16), Format::BC3, 64, 64);
    CHECK(psnr(img, bc3, 0, 2) > 34.0);
    CHECK(psnr(img, bc3, 3, 3) > 44.0);
    const Image gray = to_gray(img);
    CHECK(psnr(gray, ref_decode(texc::encode_level(gray, Format::BC4, 16), Format::BC4, 64, 64), 0, 0) > 40.0);
    const Image tiny = make_image(2, 1, 3);  // blocks of low mips repeat their edges
    CHECK(psnr(tiny, ref_decode(texc::encode_level(tiny, Format::BC1, 16), Format::BC1, 2, 1), 0, 2) > 30.0);
}

TEST_CASE("texc: content textures keep their quality") {
    const std::string dir = grim_test::source_path("content/textures/");
    for (const std::string name : {"stone_brick1", "rock1", "door_wood1", "gb_nexus_a", "detail_grain"}) {
        CAPTURE(name);
        const Image src = texc::load_image(dir + name + ".png");
        const texc::Texture t = build(src, name.c_str());
        const bool detail = name == "detail_grain";
        CHECK(t.format == (detail ? Format::BC4 : Format::BC1));
        CHECK(t.palette_colors <= 256);
        const Image decoded = ref_decode(t.data[0][0], t.format, src.width, src.height);
        CHECK(psnr(src, decoded, 0, detail ? 0 : 2) > (detail ? 38.0 : 30.0));
    }
}

TEST_CASE("texc: mip chains, power-of-two resize and the size clamp") {
    texc::Options o = exact(Format::BC1);
    const texc::Texture t = build(make_image(64, 32, 2), "wall", o);
    REQUIRE(t.header.mip_count == 7);  // 64x32 .. 1x1
    REQUIRE(t.data[0].size() == 7);
    size_t total = sizeof(gtex::Header);
    for (int m = 0; m < 7; ++m) {
        const size_t size = texc::mip_bytes(Format::BC1, std::max(1, 64 >> m), std::max(1, 32 >> m));
        CHECK(t.data[0][static_cast<size_t>(m)].size() == size);
        total += 4 + size;
    }
    CHECK(texc::serialize_gtex(t).size() == total);
    CHECK(texc::mip_bytes(Format::BC1, 64, 32) == 16 * 8 * 8);
    CHECK(texc::mip_bytes(Format::BC1, 2, 1) == 8);
    CHECK(texc::mip_bytes(Format::BC3, 8, 4) == 2 * 16);
    CHECK(texc::mip_bytes(Format::RGBA8, 3, 5) == 60);

    // The next lower power of two, with a warning; the source size is kept.
    const texc::Texture odd = build(make_image(100, 60, 3), "npot", o);
    CHECK(odd.header.width == 64);
    CHECK(odd.header.height == 32);
    CHECK(odd.header.source_width == 100);
    CHECK(odd.header.source_height == 60);
    CHECK(odd.warnings.size() == 1);
    o.max_size = 16;
    const texc::Texture clamped = build(make_image(64, 32, 4), "big", o);
    CHECK(clamped.header.width == 16);
    CHECK(clamped.header.height == 8);
    o.mips = false;
    const texc::Texture one = build(make_image(32, 32, 5), "one", o);
    CHECK(one.header.mip_count == 1);
    CHECK((one.header.flags & gtex::kFlagNoMips) != 0);
}

TEST_CASE("texc: gamma-correct mip filtering") {
    const Image checker = paint(4, 4, [](int x, int y) {
        const double v = (x + y) % 2 ? 255 : 0;
        return std::array<double, 4>{v, v, v, 255};
    });
    texc::Options o = exact(Format::RGBA8);
    const texc::Texture srgb = build(checker, "checker", o);
    CHECK(srgb.data[0][1][0] == 188);  // half of the light, not half of the byte
    CHECK((srgb.header.flags & gtex::kFlagSrgb) != 0);
    o.linear = 1;
    const texc::Texture linear = build(checker, "checker", o);
    CHECK(linear.data[0][1][0] == 128);
    CHECK((linear.header.flags & gtex::kFlagSrgb) == 0);
    for (int i = 0; i < 256; ++i) CHECK(texc::linear_to_srgb(texc::srgb_to_linear(static_cast<uint8_t>(i))) == i);

    // Additive sprites (RGB <= A) are filtered as stored, so that every mip keeps RGB <= A.
    const Image glow = paint(16, 16, [](int x, int y) {
        const double a = std::floor(std::clamp(255.0 - std::hypot(x - 7.5, y - 7.5) * 40.0, 0.0, 255.0));
        return std::array<double, 4>{a, a * 0.75, a / 2, a};
    });
    const texc::Texture sprite = build(glow, "glow_soft", exact(Format::RGBA8));
    CHECK((sprite.header.flags & gtex::kFlagSrgb) != 0);
    for (const auto& level : sprite.data[0]) {
        for (size_t i = 0; i < level.size(); i += 4) {
            REQUIRE(std::max({level[i], level[i + 1], level[i + 2]}) <= level[i + 3]);
        }
    }
}

TEST_CASE("texc: palette quantisation") {
    const Image noisy = make_image(64, 64, 6);
    CHECK(texc::count_colors(noisy) > 1000);
    CHECK(build(noisy, "noisy", exact(Format::RGBA8)).data[0][0] == noisy.rgba);
    const struct {
        int colors;
        double quality;
    } cases[] = {{256, 28.5}, {64, 24.0}, {16, 18.5}};
    for (const auto& c : cases) {
        CAPTURE(c.colors);
        texc::Options o = exact(Format::RGBA8);
        o.palette = c.colors;
        const texc::Texture t = build(noisy, "noisy", o);
        CHECK(t.palette_colors > c.colors / 2);
        CHECK((t.header.flags & gtex::kFlagPalettized) != 0);
        for (const auto& level : t.data[0]) {  // every mip uses the same palette
            Image img;
            img.rgba = level;
            CHECK(texc::count_colors(img) <= static_cast<size_t>(c.colors));
        }
        CHECK(psnr(noisy, ref_decode(t.data[0][0], Format::RGBA8, 64, 64), 0, 2) > c.quality);
    }
    // An image within the budget keeps its exact colours; dithering stays within the palette.
    const Image few = paint(32, 32, [](int x, int) { return std::array<double, 4>{(x & ~7) * 8.0, 10, 200, 255}; });
    const texc::Palette palette = texc::build_palette({&few}, 256);
    CHECK(palette.srgb.size() == texc::count_colors(few));
    Image mapped = few;
    texc::apply_palette(mapped, palette, false);
    CHECK(mapped.rgba == few.rgba);
    Image dithered = noisy;
    texc::apply_palette(dithered, texc::build_palette({&noisy}, 8), true);
    CHECK(texc::count_colors(dithered) <= 8);
}

TEST_CASE("texc: alpha-tested mips preserve coverage") {
    // Foliage: thin random twigs on a transparent background. Plain box filtering spreads each one-texel twig, its alpha
    // falls below the 0.5 test and the twig vanishes.
    Image img = make_image(64, 64, 8);
    for (size_t i = 3; i < img.rgba.size(); i += 4) img.rgba[i] = 0;
    std::mt19937 rng(42);
    std::uniform_real_distribution<double> random(0.0, 1.0);
    for (int twig = 0; twig < 40; ++twig) {
        const double x0 = random(rng) * 64, y0 = random(rng) * 64, angle = random(rng) * 6.2831853;
        const double length = 8 + random(rng) * 24;
        for (int i = 0; i * 0.25 < length; ++i) {
            const int x = static_cast<int>(x0 + std::cos(angle) * i * 0.25) & 63;
            const int y = static_cast<int>(y0 + std::sin(angle) * i * 0.25) & 63;
            img.px(x, y)[3] = 255;
        }
    }
    const double wanted = texc::alpha_coverage(img, 0.5f);
    CHECK(wanted > 0.1);
    CHECK(wanted < 0.5);
    for (const Format f : {Format::RGBA8, Format::BC3}) {
        const texc::Texture t = build(img, "{cutout", exact(f));
        CHECK((t.header.flags & gtex::kFlagAlphaTest) != 0);
        texc::ImageF plain = texc::to_float(img, true);  // the same mips without preservation
        for (size_t m = 1; m <= 3; ++m) {
            CAPTURE(m);
            plain = texc::downsample(plain, true);
            const double plain_error = std::fabs(texc::alpha_coverage(plain, 0.5f) - wanted);
            const int size = 64 >> m;
            const double error =
                std::fabs(texc::alpha_coverage(ref_decode(t.data[0][m], f, size, size), 0.5f) - wanted);
            CHECK(error <= plain_error + (f == Format::BC3 ? 0.02 : 1e-9));  // BC3 rounds alpha near the threshold
            if (m < 2) continue;  // mip 1 has only the five alpha levels of 2x2 averages
            CHECK(error < 0.06);
            CHECK(plain_error > 0.3 * wanted);
        }
    }
    CHECK(build(img, "{cutout").format == Format::BC3);
    Image bled = img;  // colour runs into the holes; the covered texels stay
    texc::bleed_colors(bled);
    CHECK(bled.rgba != img.rgba);
    for (size_t i = 0; i < img.rgba.size(); i += 4) {
        if (img.rgba[i + 3] >= 128) CHECK(std::memcmp(&bled.rgba[i], &img.rgba[i], 4) == 0);
    }
}

TEST_CASE("texc: cube map faces sample correctly with engine directions") {
    constexpr int kN = 8;
    // Six sky faces (ft bk lf rt up dn) with a unique colour per texel.
    std::array<Image, 6> sky;
    for (size_t f = 0; f < 6; ++f) {
        sky[f] = paint(kN, kN, [&](int x, int y) {
            return std::array<double, 4>{static_cast<double>(f) * 40.0, x * 30.0, y * 30.0, 255};
        });
    }
    const std::array<Image, 6> cube = texc::assemble_cubemap(sky);

    using Dir = std::array<double, 3>;
    const auto dot = [](const Dir& a, const Dir& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
    // The texel of a face at u, v in 0..1; false near texel borders, where rounding decides.
    const auto texel = [](const Image& face, double u, double v, uint8_t out[4]) {
        for (const double c : {u * kN, v * kN}) {
            if (std::fabs(c - std::round(c)) < 1e-6) return false;
        }
        Image copy = face;
        std::copy_n(copy.px(int(u * kN), int(v * kN)), 4, out);
        return true;
    };
    // What a viewer sees along `d`: each face's forward, image right and image top in engine axes (+X forward, +Y left,
    // +Z up).
    const auto seen = [&](const Dir& d, uint8_t out[4]) {
        const Dir axes[6][3] = {
            {{1, 0, 0}, {0, -1, 0}, {0, 0, 1}}, {{-1, 0, 0}, {0, 1, 0}, {0, 0, 1}},
            {{0, 1, 0}, {1, 0, 0}, {0, 0, 1}},  {{0, -1, 0}, {-1, 0, 0}, {0, 0, 1}},
            {{0, 0, 1}, {0, 1, 0}, {1, 0, 0}},  {{0, 0, -1}, {0, -1, 0}, {1, 0, 0}},
        };
        size_t f = 0;
        for (size_t i = 1; i < 6; ++i) f = dot(d, axes[i][0]) > dot(d, axes[f][0]) ? i : f;
        const double depth = 2.0 * dot(d, axes[f][0]);
        return texel(sky[f], 0.5 + dot(d, axes[f][1]) / depth, 0.5 - dot(d, axes[f][2]) / depth, out);
    };
    // The cube map lookup of OpenGL and D3D (OpenGL 4.6 table 8.19).
    const auto sampled = [&](const Dir& r, uint8_t out[4]) {
        const double x = std::fabs(r[0]), y = std::fabs(r[1]), z = std::fabs(r[2]);
        const double major = std::max({x, y, z});
        size_t face = 4;
        double s = r[2] > 0 ? r[0] : -r[0], t = -r[1];
        if (x == major) {
            face = 0;
            s = r[0] > 0 ? -r[2] : r[2];
        } else if (y == major) {
            face = 2;
            s = r[0];
            t = r[1] > 0 ? r[2] : -r[2];
        }
        const bool negative = r[face / 2] < 0;
        return texel(cube[face + (negative ? 1 : 0)], 0.5 * (s / major + 1.0), 0.5 * (t / major + 1.0), out);
    };
    std::mt19937 rng(5);
    std::normal_distribution<double> random;
    int checked = 0;
    for (int i = 0; i < 5000; ++i) {
        const Dir d = {random(rng), random(rng), random(rng)};
        uint8_t want[4], got[4];
        if (!seen(d, want) || !sampled(d, got)) continue;
        ++checked;
        CHECK_MESSAGE(std::equal(want, want + 4, got), "d = " << d[0] << " " << d[1] << " " << d[2]);
    }
    CHECK(checked > 4900);

    texc::Options o = exact(Format::RGBA8);
    o.mips = false;
    const texc::Texture t = texc::build_texture(std::vector<Image>(cube.begin(), cube.end()), "sky_test", o);
    CHECK(t.header.face_count == 6);
    CHECK((t.header.flags & gtex::kFlagCubemap) != 0);
    CHECK(t.data[3][0] == cube[3].rgba);
    sky[2].width = 4;
    CHECK_THROWS_AS(texc::assemble_cubemap(sky), texc::Error);
}

TEST_CASE("texc: gtex header fields and format choice") {
    const Image opaque = make_image(32, 32, 9), alpha = make_image(32, 32, 10, true), gray = to_gray(opaque);
    const std::vector<uint8_t> bytes = texc::serialize_gtex(build(opaque, "stone"));
    gtex::Header h;
    std::memcpy(&h, bytes.data(), sizeof(h));
    CHECK(h.magic == gtex::kMagic);
    CHECK(h.version == gtex::kVersion);
    CHECK(h.width == 32);
    CHECK(h.height == 32);
    CHECK(h.mip_count == 6);
    CHECK(h.face_count == 1);
    CHECK(h.reserved == 0);
    CHECK(h.source_width == 32);

    constexpr uint32_t kColor = gtex::kFlagSrgb | gtex::kFlagPalettized;
    texc::Options alpha_test, fullbright, r8, rgba = exact(Format::RGBA8);
    alpha_test.alpha_test = true;
    fullbright.fullbright = true;
    r8.format = Format::R8;
    const struct {
        const Image& image;
        const char* name;
        texc::Options options;
        uint32_t format;
        uint32_t flags;  // of kColor, alpha test and fullbright
    } cases[] = {
        {opaque, "stone", {}, gtex::kFormatBC1, kColor},
        {alpha, "glass", {}, gtex::kFormatBC3, kColor},
        {opaque, "{grate", {}, gtex::kFormatBC3, kColor | gtex::kFlagAlphaTest},
        {opaque, "grate", alpha_test, gtex::kFormatBC3, kColor | gtex::kFlagAlphaTest},
        {gray, "detail_grain", {}, gtex::kFormatBC4, 0},
        {gray, "gb_wall", {}, gtex::kFormatBC1, kColor},  // gray, but not a detail texture
        {opaque, "rune", fullbright, gtex::kFormatBC1, kColor | gtex::kFlagFullbright},
        {gray, "mask", r8, gtex::kFormatR8, 0},
        {alpha, "sprite", rgba, gtex::kFormatRGBA8, gtex::kFlagSrgb},
        {alpha, "blockout_mp", {}, gtex::kFormatBC3, 0},  // multipurpose maps are linear data
    };
    for (const auto& c : cases) {
        CAPTURE(c.name);
        const gtex::Header header = build(c.image, c.name, c.options).header;
        CHECK(header.format == c.format);
        CHECK((header.flags & (kColor | gtex::kFlagAlphaTest | gtex::kFlagFullbright)) == c.flags);
    }
    CHECK(build(gray, "mask", r8).data[0][0].size() == 32 * 32);
}

TEST_CASE("texc: command line") {
    const TempDir dir("texc");
    const auto run = [](const std::vector<std::string>& args) { return grim_test::run_tool(texc::run, args); };
    const auto png = [&](const std::string& name, const Image& img) {
        const std::string path = dir.sub(name + ".png");
        REQUIRE(stbi_write_png(path.c_str(), img.width, img.height, 4, img.rgba.data(), img.width * 4) != 0);
        return path;
    };
    const std::string wall = png("wall", make_image(64, 64, 11));
    const std::string out = dir.sub("out/wall.gtex");
    auto r = run({wall, "-o", out});
    CHECK(r.code == texc::kExitOk);
    CHECK(contains(r.out, "64x64 bc1, 7 mips"));
    CHECK(contains(run({"--info", out}).out, "srgb palettized"));
    CHECK(run({wall, "-o", out, "--palette", "0", "--format", "rgba8"}).code == texc::kExitOk);
    CHECK(grim_test::stdfs::file_size(out) > 64 * 64 * 4);
    std::vector<std::string> sky = {"--cubemap"};
    for (const char* face : {"ft", "bk", "lf", "rt", "up", "dn"}) sky.push_back(png(face, make_image(16, 16, 12)));
    sky.insert(sky.end(), {"-o", dir.sub("sky.gtex")});
    CHECK(contains(run(sky).out, "cube"));

    const std::string none = dir.sub("x.gtex");
    const std::vector<std::vector<std::string>> bad = {{},
                                                       {wall, "-o", none, "--format", "bc7"},
                                                       {wall, "-o", none, "--palette", "-3"},
                                                       {"--cubemap", wall, "-o", none}};
    for (const std::vector<std::string>& args : bad) CHECK(run(args).code == texc::kExitUsage);
    r = run({dir.sub("missing.png"), "-o", none});
    CHECK(r.code == texc::kExitError);
    CHECK(contains(r.err, "cannot load"));
    grim_test::write_file(dir.sub("junk.png"), "not a png");
    CHECK(run({dir.sub("junk.png"), "-o", none}).code == texc::kExitError);
    CHECK(run({"--info", dir.sub("junk.png")}).code == texc::kExitError);
    CHECK_FALSE(grim_test::stdfs::exists(none));
}
