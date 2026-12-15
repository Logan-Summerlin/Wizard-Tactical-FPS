// texc: block compression quality (own reference decoders), mip chains,
// palette quantisation, gamma-correct filtering, alpha coverage, cube map
// face orientation, .gtex headers and the command line.
#include <doctest.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include "stb_image_write.h"
#include "test_support.h"
#include "tools/texc/texc.h"

namespace gtex = grim::gtex;
namespace fsys = std::filesystem;
using texc::Format;
using texc::Image;

namespace {

// ---------------------------------------------------------------------------
// Reference block decoders (written from the BCn format description, not
// shared with texc or rgbcx).
// ---------------------------------------------------------------------------

void rgb565(uint16_t c, int out[3]) {
    const int r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31;
    out[0] = (r << 3) | (r >> 2);
    out[1] = (g << 2) | (g >> 4);
    out[2] = (b << 3) | (b >> 2);
}

// Colour block; `four_color_only` for BC2/BC3 colour blocks.
void ref_decode_color(const uint8_t* blk, bool four_color_only, uint8_t out[16][4]) {
    const uint16_t c0 = static_cast<uint16_t>(blk[0] | (blk[1] << 8));
    const uint16_t c1 = static_cast<uint16_t>(blk[2] | (blk[3] << 8));
    int pal[4][4];
    rgb565(c0, pal[0]);
    rgb565(c1, pal[1]);
    pal[0][3] = pal[1][3] = 255;
    if (c0 > c1 || four_color_only) {
        for (int i = 0; i < 3; ++i) {
            pal[2][i] = (2 * pal[0][i] + pal[1][i]) / 3;
            pal[3][i] = (pal[0][i] + 2 * pal[1][i]) / 3;
        }
        pal[2][3] = pal[3][3] = 255;
    } else {
        for (int i = 0; i < 3; ++i) {
            pal[2][i] = (pal[0][i] + pal[1][i]) / 2;
            pal[3][i] = 0;
        }
        pal[2][3] = 255;
        pal[3][3] = 0;
    }
    const uint32_t bits =
        uint32_t(blk[4]) | (uint32_t(blk[5]) << 8) | (uint32_t(blk[6]) << 16) | (uint32_t(blk[7]) << 24);
    for (int t = 0; t < 16; ++t) {
        const int idx = (bits >> (2 * t)) & 3;
        for (int c = 0; c < 4; ++c) out[t][c] = static_cast<uint8_t>(pal[idx][c]);
    }
}

void ref_decode_bc4(const uint8_t* blk, uint8_t out[16]) {
    const int r0 = blk[0], r1 = blk[1];
    int pal[8] = {r0, r1};
    if (r0 > r1) {
        for (int i = 1; i <= 6; ++i) pal[i + 1] = ((7 - i) * r0 + i * r1) / 7;
    } else {
        for (int i = 1; i <= 4; ++i) pal[i + 1] = ((5 - i) * r0 + i * r1) / 5;
        pal[6] = 0;
        pal[7] = 255;
    }
    uint64_t bits = 0;
    for (int i = 0; i < 6; ++i) bits |= uint64_t(blk[2 + i]) << (8 * i);
    for (int t = 0; t < 16; ++t) out[t] = static_cast<uint8_t>(pal[(bits >> (3 * t)) & 7]);
}

Image ref_decode(const std::vector<uint8_t>& data, Format f, int w, int h) {
    Image img;
    img.width = w;
    img.height = h;
    img.rgba.assign(static_cast<size_t>(w) * static_cast<size_t>(h) * 4, 255);
    if (f == Format::RGBA8) {
        img.rgba = data;
        return img;
    }
    const int bw = std::max(1, (w + 3) / 4), bh = std::max(1, (h + 3) / 4);
    const size_t bs = f == Format::BC3 ? 16 : 8;
    REQUIRE(data.size() == bs * static_cast<size_t>(bw) * static_cast<size_t>(bh));
    for (int by = 0; by < bh; ++by) {
        for (int bx = 0; bx < bw; ++bx) {
            const uint8_t* blk = data.data() + texc::pixel_index(bx, by, bw) * bs;
            uint8_t px[16][4];
            if (f == Format::BC1) {
                ref_decode_color(blk, false, px);
            } else if (f == Format::BC3) {
                uint8_t a[16];
                ref_decode_bc4(blk, a);
                ref_decode_color(blk + 8, true, px);
                for (int t = 0; t < 16; ++t) px[t][3] = a[t];
            } else {
                uint8_t r[16];
                ref_decode_bc4(blk, r);
                for (int t = 0; t < 16; ++t) px[t][0] = px[t][1] = px[t][2] = r[t], px[t][3] = 255;
            }
            for (int t = 0; t < 16; ++t) {
                const int x = bx * 4 + t % 4, y = by * 4 + t / 4;
                if (x < w && y < h) std::memcpy(img.px(x, y), px[t], 4);
            }
        }
    }
    return img;
}

double psnr(const Image& a, const Image& b, int first_channel, int channels) {
    REQUIRE(a.width == b.width);
    REQUIRE(a.height == b.height);
    double se = 0.0;
    size_t n = 0;
    for (size_t i = 0; i < a.rgba.size(); i += 4) {
        const size_t c_begin = static_cast<size_t>(first_channel);
        const size_t c_end = c_begin + static_cast<size_t>(channels);
        for (size_t c = c_begin; c < c_end; ++c) {
            const double d = double(a.rgba[i + c]) - double(b.rgba[i + c]);
            se += d * d;
            ++n;
        }
    }
    const double mse = se / double(n);
    return mse <= 1e-12 ? 99.0 : 10.0 * std::log10(255.0 * 255.0 / mse);
}

Image make_image(int w, int h, uint32_t seed, bool alpha) {
    Image img;
    img.width = w;
    img.height = h;
    img.rgba.resize(static_cast<size_t>(w) * static_cast<size_t>(h) * 4);
    std::mt19937 rng(seed);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            uint8_t* p = img.px(x, y);
            // Smooth gradients + mild texture noise: a "painted" surface.
            const int n = static_cast<int>(rng() % 17) - 8;
            p[0] = static_cast<uint8_t>(std::clamp(x * 255 / std::max(1, w - 1) + n, 0, 255));
            p[1] = static_cast<uint8_t>(std::clamp(y * 255 / std::max(1, h - 1) + n, 0, 255));
            p[2] = static_cast<uint8_t>(
                std::clamp(128 + static_cast<int>(60 * std::sin(x * 0.2) * std::cos(y * 0.15)) + n, 0, 255));
            p[3] = alpha ? static_cast<uint8_t>(std::clamp((x + y) * 255 / (w + h - 2), 0, 255)) : 255;
        }
    }
    return img;
}

fsys::path scratch_dir(const char* tag) {
    static std::atomic<int> counter{0};
    static const long long stamp = static_cast<long long>(std::chrono::steady_clock::now().time_since_epoch().count());
    const fsys::path p = fsys::temp_directory_path() /
                         ("grim_texc_test_" + std::to_string(stamp) + "_" + tag + "_" + std::to_string(counter++));
    fsys::remove_all(p);
    fsys::create_directories(p);
    // Removed when the test binary exits.
    struct Cleanup {
        std::vector<fsys::path> dirs;
        Cleanup() = default;
        Cleanup(const Cleanup&) = delete;
        Cleanup& operator=(const Cleanup&) = delete;
        ~Cleanup() {
            std::error_code ec;
            for (const fsys::path& d : dirs) fsys::remove_all(d, ec);
        }
    };
    static Cleanup cleanup;
    cleanup.dirs.push_back(p);
    return p;
}

void write_png(const fsys::path& path, const Image& img) {
    REQUIRE(stbi_write_png(path.string().c_str(), img.width, img.height, 4, img.rgba.data(), img.width * 4) != 0);
}

int run_cli(std::vector<std::string> args, std::string* out_text = nullptr, std::string* err_text = nullptr) {
    args.insert(args.begin(), "texc");
    std::vector<const char*> argv;
    for (const std::string& a : args) argv.push_back(a.c_str());
    std::ostringstream out, err;
    const int code = texc::run(static_cast<int>(argv.size()), argv.data(), out, err);
    if (out_text) *out_text = out.str();
    if (err_text) *err_text = err.str();
    return code;
}

}  // namespace

TEST_CASE("texc: BC1/BC3/BC4 encode and decode within PSNR bounds") {
    const Image img = make_image(64, 64, 1, true);
    // BC1: colour only.
    {
        const std::vector<uint8_t> bc1 = texc::encode_level(img, Format::BC1, 16);
        CHECK(bc1.size() == texc::mip_bytes(Format::BC1, 64, 64));
        const Image dec = ref_decode(bc1, Format::BC1, 64, 64);
        const double p = psnr(img, dec, 0, 3);
        MESSAGE("BC1 PSNR " << p << " dB");
        CHECK(p > 34.0);
        // texc's own decoder (rgbcx) agrees with the reference.
        CHECK(psnr(texc::decode_level(bc1.data(), bc1.size(), Format::BC1, 64, 64), dec, 0, 4) > 60.0);
        // Never the transparent BC1 selector: every texel stays opaque.
        for (size_t i = 3; i < dec.rgba.size(); i += 4) REQUIRE(dec.rgba[i] == 255);
    }
    // BC3: colour + smooth alpha.
    {
        const std::vector<uint8_t> bc3 = texc::encode_level(img, Format::BC3, 16);
        CHECK(bc3.size() == texc::mip_bytes(Format::BC3, 64, 64));
        const Image dec = ref_decode(bc3, Format::BC3, 64, 64);
        const double pc = psnr(img, dec, 0, 3), pa = psnr(img, dec, 3, 1);
        MESSAGE("BC3 PSNR colour " << pc << " dB, alpha " << pa << " dB");
        CHECK(pc > 34.0);
        CHECK(pa > 44.0);
    }
    // BC4: one channel.
    {
        Image gray = img;
        for (size_t i = 0; i < gray.rgba.size(); i += 4) gray.rgba[i + 1] = gray.rgba[i + 2] = gray.rgba[i];
        const std::vector<uint8_t> bc4 = texc::encode_level(gray, Format::BC4, 16);
        CHECK(bc4.size() == texc::mip_bytes(Format::BC4, 64, 64));
        const double p = psnr(gray, ref_decode(bc4, Format::BC4, 64, 64), 0, 1);
        MESSAGE("BC4 PSNR " << p << " dB");
        CHECK(p > 40.0);
    }
    // Blocks smaller than 4x4 (low mips) replicate their edges.
    Image tiny = make_image(2, 1, 3, false);
    const std::vector<uint8_t> t1 = texc::encode_level(tiny, Format::BC1, 16);
    CHECK(t1.size() == 8);
    CHECK(psnr(tiny, ref_decode(t1, Format::BC1, 2, 1), 0, 3) > 30.0);
}

TEST_CASE("texc: content textures keep their quality") {
    const fsys::path tex = fsys::path(grim_test::source_path("content/textures"));
    if (!fsys::exists(tex / "stone_brick1.png")) {
        MESSAGE("content textures not present; skipped");
        return;
    }
    for (const char* name : {"stone_brick1", "rock1", "door_wood1", "gb_nexus_a"}) {
        const Image src = texc::load_image((tex / (std::string(name) + ".png")).string());
        const texc::Texture t = texc::build_texture({src}, name, texc::Options());
        CHECK(t.format == Format::BC1);
        CHECK(t.palette_colors <= 256);
        const double p = psnr(src, ref_decode(t.data[0][0], Format::BC1, src.width, src.height), 0, 3);
        MESSAGE(std::string(name) << ": BC1 + palette PSNR " << p << " dB");
        CHECK(p > 30.0);
    }
    const Image detail = texc::load_image((tex / "detail_grain.png").string());
    const texc::Texture d = texc::build_texture({detail}, "detail_grain", texc::Options());
    CHECK(d.format == Format::BC4);
    CHECK(psnr(detail, ref_decode(d.data[0][0], Format::BC4, detail.width, detail.height), 0, 1) > 38.0);
}

TEST_CASE("texc: mip chains, power-of-two resize and the size clamp") {
    texc::Options o;
    o.palette = 0;
    const texc::Texture t = texc::build_texture({make_image(64, 32, 2, false)}, "wall", o);
    REQUIRE(t.header.mip_count == 7);  // 64x32 .. 1x1
    REQUIRE(t.data.size() == 1);
    REQUIRE(t.data[0].size() == 7);
    size_t total = sizeof(gtex::Header);
    for (int m = 0; m < 7; ++m) {
        const int w = std::max(1, 64 >> m), h = std::max(1, 32 >> m);
        CHECK(t.data[0][static_cast<size_t>(m)].size() == texc::mip_bytes(Format::BC1, w, h));
        total += 4 + t.data[0][static_cast<size_t>(m)].size();
    }
    CHECK(texc::mip_bytes(Format::BC1, 64, 32) == 16 * 8 * 8);
    CHECK(texc::mip_bytes(Format::BC1, 2, 1) == 8);
    CHECK(texc::mip_bytes(Format::BC3, 8, 4) == 2 * 16);
    CHECK(texc::mip_bytes(Format::RGBA8, 3, 5) == 60);
    CHECK(texc::serialize_gtex(t).size() == total);

    // Non-power-of-two: next lower power of two, with a warning; source size kept.
    const texc::Texture npot = texc::build_texture({make_image(100, 60, 3, false)}, "npot", o);
    CHECK(npot.header.width == 64);
    CHECK(npot.header.height == 32);
    CHECK(npot.header.source_width == 100);
    CHECK(npot.header.source_height == 60);
    CHECK(npot.warnings.size() == 1);
    // Size clamp keeps the aspect ratio.
    o.max_size = 16;
    const texc::Texture clamped = texc::build_texture({make_image(64, 32, 4, false)}, "big", o);
    CHECK(clamped.header.width == 16);
    CHECK(clamped.header.height == 8);
    CHECK(clamped.header.mip_count == 5);
    // --no-mips
    o = texc::Options();
    o.mips = false;
    const texc::Texture one = texc::build_texture({make_image(32, 32, 5, false)}, "one", o);
    CHECK(one.header.mip_count == 1);
    CHECK((one.header.flags & gtex::kFlagNoMips) != 0);
}

TEST_CASE("texc: gamma-correct mip filtering") {
    Image checker;
    checker.width = checker.height = 4;
    checker.rgba.resize(64);
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            const uint8_t v = ((x + y) & 1) ? 255 : 0;
            uint8_t* p = checker.px(x, y);
            p[0] = p[1] = p[2] = v;
            p[3] = 255;
        }
    }
    texc::Options o;
    o.palette = 0;
    o.format = Format::RGBA8;
    const texc::Texture srgb = texc::build_texture({checker}, "checker", o);
    // Linear-light average of black and white is 0.5 -> sRGB 188, not 128.
    CHECK(srgb.data[0][1][0] == 188);
    CHECK((srgb.header.flags & gtex::kFlagSrgb) != 0);
    o.linear = 1;
    const texc::Texture lin = texc::build_texture({checker}, "checker", o);
    CHECK(lin.data[0][1][0] == 128);
    CHECK((lin.header.flags & gtex::kFlagSrgb) == 0);
    // Premultiplied-friendly blended images (additive sprites, RGB <= A) are
    // filtered in stored space so every mip keeps RGB <= A.
    Image glow;
    glow.width = glow.height = 16;
    glow.rgba.assign(16 * 16 * 4, 0);
    for (int y = 0; y < 16; ++y) {
        for (int x = 0; x < 16; ++x) {
            const double r = std::hypot(x - 7.5, y - 7.5);
            const uint8_t a = static_cast<uint8_t>(std::clamp(255.0 - r * 40.0, 0.0, 255.0));
            uint8_t* p = glow.px(x, y);
            p[0] = a;
            p[1] = static_cast<uint8_t>(a * 3 / 4);
            p[2] = static_cast<uint8_t>(a / 2);
            p[3] = a;
        }
    }
    texc::Options sprite;
    sprite.palette = 0;
    sprite.format = Format::RGBA8;
    const texc::Texture g = texc::build_texture({glow}, "glow_soft", sprite);
    CHECK((g.header.flags & gtex::kFlagSrgb) != 0);
    for (const auto& level : g.data[0]) {
        for (size_t i = 0; i < level.size(); i += 4) {
            REQUIRE(std::max({level[i], level[i + 1], level[i + 2]}) <= level[i + 3]);
        }
    }
    // Round trip of the sRGB transfer functions.
    for (int i = 0; i < 256; ++i) CHECK(texc::linear_to_srgb(texc::srgb_to_linear(static_cast<uint8_t>(i))) == i);
}

TEST_CASE("texc: palette quantisation") {
    const Image noisy = make_image(64, 64, 6, false);
    CHECK(texc::count_colors(noisy) > 1000);
    for (int n : {256, 64, 16}) {
        texc::Options o;
        o.palette = n;
        o.format = Format::RGBA8;
        const texc::Texture t = texc::build_texture({noisy}, "noisy", o);
        CHECK(t.palette_colors <= n);
        CHECK(t.palette_colors > n / 2);
        CHECK((t.header.flags & gtex::kFlagPalettized) != 0);
        // Every mip uses the same palette (palette-aware mips).
        for (const auto& level : t.data[0]) {
            Image img;
            img.rgba = level;
            CHECK(texc::count_colors(img) <= static_cast<size_t>(n));
        }
        // Linear-light quantisation of a noisy full-gamut image; for scale,
        // PIL's sRGB median cut scores about 31.6 / 26.8 / 21.8 dB on a
        // similar image (linear-light clustering spends fewer entries on
        // dark colours, which costs ~1.5 dB of sRGB PSNR).
        const Image dec = ref_decode(t.data[0][0], Format::RGBA8, 64, 64);
        const double p = psnr(noisy, dec, 0, 3);
        MESSAGE(n << " colours: PSNR " << p << " dB");
        CHECK(p > (n == 256 ? 28.5 : (n == 64 ? 24.0 : 18.5)));
    }
    // Images within the budget keep their exact colours.
    Image few = make_image(32, 32, 7, false);
    for (size_t i = 0; i < few.rgba.size(); i += 4) {
        few.rgba[i] = static_cast<uint8_t>((few.rgba[i] / 64) * 64);
        few.rgba[i + 1] = 10;
        few.rgba[i + 2] = 200;
    }
    const texc::Palette pal = texc::build_palette({&few}, 256);
    CHECK(pal.srgb.size() == texc::count_colors(few));
    Image mapped = few;
    texc::apply_palette(mapped, pal, false);
    CHECK(mapped.rgba == few.rgba);
    // Dithering stays within the palette.
    Image dithered = noisy;
    const texc::Palette p8 = texc::build_palette({&noisy}, 8);
    texc::apply_palette(dithered, p8, true);
    CHECK(texc::count_colors(dithered) <= 8);
    // Palette 0 disables quantisation.
    texc::Options off;
    off.palette = 0;
    off.format = Format::RGBA8;
    CHECK(texc::build_texture({noisy}, "noisy", off).data[0][0] == noisy.rgba);
}

TEST_CASE("texc: alpha-tested mips preserve coverage") {
    // Foliage-like cut-out: thin random twigs on a transparent background.
    // Plain box filtering spreads each one-texel twig over the lower mips,
    // so their alpha falls below the 0.5 test and the twigs vanish.
    Image img = make_image(64, 64, 8, false);
    for (size_t i = 3; i < img.rgba.size(); i += 4) img.rgba[i] = 0;
    std::mt19937 rng(42);
    std::uniform_real_distribution<double> ud(0.0, 1.0);
    for (int twig = 0; twig < 40; ++twig) {
        const double x0 = ud(rng) * 64, y0 = ud(rng) * 64, ang = ud(rng) * 6.2831853, len = 8 + ud(rng) * 24;
        for (int i = 0; i * 0.25 < len; ++i) {  // multiples of 0.25 are exact: same steps as s += 0.25
            const double s = i * 0.25;
            const int x = static_cast<int>(x0 + std::cos(ang) * s) & 63,
                      y = static_cast<int>(y0 + std::sin(ang) * s) & 63;
            img.px(x, y)[3] = 255;
        }
    }
    const double c0 = texc::alpha_coverage(img, 0.5f);
    CHECK(c0 > 0.1);
    CHECK(c0 < 0.5);

    // Without preservation (reference: plain downsampling) coverage collapses.
    texc::ImageF plain = texc::to_float(img, true);
    for (int m = 0; m < 2; ++m) plain = texc::downsample(plain, true);
    MESSAGE("coverage mip 0 " << c0 << ", plain mip 2 " << texc::alpha_coverage(plain, 0.5f));
    CHECK(texc::alpha_coverage(plain, 0.5f) < 0.7 * c0);

    for (Format f : {Format::RGBA8, Format::BC3}) {
        texc::Options o;
        o.palette = 0;
        o.format = f;
        const texc::Texture t = texc::build_texture({img}, "{cutout", o);
        CHECK((t.header.flags & gtex::kFlagAlphaTest) != 0);
        for (size_t m = 1; m < t.data[0].size(); ++m) {
            const int w = std::max(1, 64 >> m);
            if (w < 8) break;  // too few texels to measure
            const Image dec = ref_decode(t.data[0][m], f, w, w);
            const double c = texc::alpha_coverage(dec, 0.5f);
            // Reference: the same level without the alpha scale.
            texc::ImageF ref = texc::to_float(img, true);
            for (size_t k = 0; k < m; ++k) ref = texc::downsample(ref, true);
            const double c_plain = texc::alpha_coverage(ref, 0.5f);
            const double slack = f == Format::BC3 ? 0.02 : 1e-9;  // BC3 alpha rounding near the threshold
            CHECK_MESSAGE(std::fabs(c - c0) <= std::fabs(c_plain - c0) + slack,
                          "mip " << m << " coverage " << c << " (plain " << c_plain << ") vs " << c0);
            // Mip 1 holds only five alpha levels (2x2 averages), so it can be
            // off by a step; deeper mips have enough distinct values.
            if (m >= 2) CHECK_MESSAGE(std::fabs(c - c0) < 0.06, "mip " << m << " coverage " << c << " vs " << c0);
        }
    }
    // '{' textures default to BC3 and bleed colour into the holes.
    const texc::Texture t = texc::build_texture({img}, "{cutout", texc::Options());
    CHECK(t.format == Format::BC3);
    Image bled = img;
    texc::bleed_colors(bled);
    for (size_t i = 0; i < img.rgba.size(); i += 4) {
        if (img.rgba[i + 3] >= 128) CHECK(std::memcmp(&bled.rgba[i], &img.rgba[i], 4) == 0);
    }
}

TEST_CASE("texc: cube map faces sample correctly with engine directions") {
    // Six 8x8 sky faces with a unique colour per texel: R = face, G = x, B = y.
    constexpr int kN = 8;
    std::array<Image, 6> sky;
    for (int f = 0; f < 6; ++f) {
        Image& img = sky[static_cast<size_t>(f)];
        img.width = img.height = kN;
        img.rgba.resize(kN * kN * 4);
        for (int y = 0; y < kN; ++y) {
            for (int x = 0; x < kN; ++x) {
                uint8_t* p = img.px(x, y);
                p[0] = static_cast<uint8_t>(f * 40);
                p[1] = static_cast<uint8_t>(x * 30);
                p[2] = static_cast<uint8_t>(y * 30);
                p[3] = 255;
            }
        }
    }
    const std::array<Image, 6> cube = texc::assemble_cubemap(sky);

    // The asset convention (tools/content_gen/README.md): face F, image right
    // R, image top T, engine axes (+X forward, +Y left, +Z up).
    struct Conv {
        double f[3], r[3], t[3];
    };
    const Conv conv[6] = {
        {{1, 0, 0}, {0, -1, 0}, {0, 0, 1}},  {{-1, 0, 0}, {0, 1, 0}, {0, 0, 1}}, {{0, 1, 0}, {1, 0, 0}, {0, 0, 1}},
        {{0, -1, 0}, {-1, 0, 0}, {0, 0, 1}}, {{0, 0, 1}, {0, 1, 0}, {1, 0, 0}},  {{0, 0, -1}, {0, -1, 0}, {1, 0, 0}},
    };
    auto dot3 = [](const double* a, const double* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
    // What the viewer sees along d, per the asset convention.
    auto expected = [&](const double d[3], int* face, double* u, double* v) {
        int best = 0;
        for (int f = 1; f < 6; ++f) {
            if (dot3(d, conv[f].f) > dot3(d, conv[best].f)) best = f;
        }
        const double fd = dot3(d, conv[best].f);
        *face = best;
        *u = 0.5 + 0.5 * dot3(d, conv[best].r) / fd;
        *v = 0.5 - 0.5 * dot3(d, conv[best].t) / fd;
    };
    // Standard GL/D3D cube map lookup with r = d (OpenGL 4.6 table 8.19).
    auto gl_lookup = [&](const double r[3], int* face, double* s, double* t) {
        const double ax = std::fabs(r[0]), ay = std::fabs(r[1]), az = std::fabs(r[2]);
        double sc, tc, ma;
        if (ax >= ay && ax >= az) {
            ma = ax;
            *face = r[0] > 0 ? 0 : 1;
            sc = r[0] > 0 ? -r[2] : r[2];
            tc = -r[1];
        } else if (ay >= az) {
            ma = ay;
            *face = r[1] > 0 ? 2 : 3;
            sc = r[0];
            tc = r[1] > 0 ? r[2] : -r[2];
        } else {
            ma = az;
            *face = r[2] > 0 ? 4 : 5;
            sc = r[2] > 0 ? r[0] : -r[0];
            tc = -r[1];
        }
        *s = 0.5 * (sc / ma + 1.0);
        *t = 0.5 * (tc / ma + 1.0);
    };
    auto check_direction = [&](const double d[3]) {
        int ef, gf;
        double u, v, s, t;
        expected(d, &ef, &u, &v);
        gl_lookup(d, &gf, &s, &t);
        // Skip ambiguous directions on face edges and texel boundaries.
        const double a[3] = {std::fabs(d[0]), std::fabs(d[1]), std::fabs(d[2])};
        const double mx = std::max({a[0], a[1], a[2]});
        int near = 0;
        for (double c : a) near += (mx - c) < 1e-6 ? 1 : 0;
        auto on_edge = [](double x) { return std::fabs(x * kN - std::round(x * kN)) < 1e-6; };
        if (near > 1 || on_edge(u) || on_edge(v) || on_edge(s) || on_edge(t)) return;
        CHECK(gf == ef);  // same face axis
        const uint8_t* want =
            sky[static_cast<size_t>(ef)].px(std::min(kN - 1, int(u * kN)), std::min(kN - 1, int(v * kN)));
        const uint8_t* got =
            cube[static_cast<size_t>(gf)].px(std::min(kN - 1, int(s * kN)), std::min(kN - 1, int(t * kN)));
        CHECK_MESSAGE(std::memcmp(want, got, 4) == 0, "d=(" << d[0] << "," << d[1] << "," << d[2] << ") face " << ef
                                                            << " want texel (" << int(u * kN) << "," << int(v * kN)
                                                            << ")");
    };
    // Named directions: forward, a little left and up -> ft left of centre, above centre.
    {
        const double d[3] = {1.0, 0.3, 0.2};
        int f;
        double u, v;
        expected(d, &f, &u, &v);
        CHECK(f == 0);
        CHECK(u < 0.5);  // +Y (left) is the image's left side
        CHECK(v < 0.5);  // +Z (up) is the image's top
        check_direction(d);
    }
    // Straight up, leaning forward -> 'up' face, toward its top edge (T = +X).
    {
        const double d[3] = {0.4, 0.1, 1.0};
        int f;
        double u, v;
        expected(d, &f, &u, &v);
        CHECK(f == 4);
        CHECK(v < 0.5);
        check_direction(d);
    }
    // Every face centre and a dense random sweep.
    for (const auto& face : conv) check_direction(face.f);
    std::mt19937 rng(5);
    std::normal_distribution<double> nd;
    for (int i = 0; i < 5000; ++i) {
        const double d[3] = {nd(rng), nd(rng), nd(rng)};
        check_direction(d);
    }
    // The documented per-face transforms.
    auto at = [&](int face, int x, int y) { return cube[static_cast<size_t>(face)].px(x, y); };
    auto src = [&](int face, int x, int y) { return sky[static_cast<size_t>(face)].px(x, y); };
    for (int y = 0; y < kN; ++y) {
        for (int x = 0; x < kN; ++x) {
            CHECK(std::memcmp(at(0, x, y), src(0, y, x), 4) == 0);                    // +X: ft transposed
            CHECK(std::memcmp(at(1, x, y), src(1, kN - 1 - y, kN - 1 - x), 4) == 0);  // -X: bk anti-transposed
            CHECK(std::memcmp(at(2, x, y), src(2, x, kN - 1 - y), 4) == 0);           // +Y: lf flipped vertically
            CHECK(std::memcmp(at(3, x, y), src(3, kN - 1 - x, y), 4) == 0);           // -Y: rt flipped horizontally
            CHECK(std::memcmp(at(4, x, y), src(4, kN - 1 - y, kN - 1 - x), 4) == 0);  // +Z: up anti-transposed
            CHECK(std::memcmp(at(5, x, y), src(5, y, x), 4) == 0);                    // -Z: dn transposed
        }
    }
    // Through the full pipeline: six faces, cube flag, square.
    texc::Options o;
    o.palette = 0;
    o.format = Format::RGBA8;
    o.mips = false;
    const texc::Texture t = texc::build_texture(std::vector<Image>(cube.begin(), cube.end()), "sky_test", o);
    CHECK(t.header.face_count == 6);
    CHECK((t.header.flags & gtex::kFlagCubemap) != 0);
    CHECK(t.data[3][0] == cube[3].rgba);
    std::array<Image, 6> bad = sky;
    bad[2].width = 4;
    CHECK_THROWS_AS(texc::assemble_cubemap(bad), texc::Error);
}

TEST_CASE("texc: gtex header fields and format choice") {
    const Image opaque = make_image(32, 32, 9, false);
    const Image alpha = make_image(32, 32, 10, true);
    Image gray = opaque;
    gray.source_channels = 1;
    for (size_t i = 0; i < gray.rgba.size(); i += 4) gray.rgba[i + 1] = gray.rgba[i + 2] = gray.rgba[i];

    auto header_of = [](const texc::Texture& t) {
        const std::vector<uint8_t> bytes = texc::serialize_gtex(t);
        gtex::Header h;
        std::memcpy(&h, bytes.data(), sizeof(h));
        return h;
    };
    const gtex::Header h1 = header_of(texc::build_texture({opaque}, "stone", texc::Options()));
    CHECK(h1.magic == gtex::kMagic);
    CHECK(h1.version == gtex::kVersion);
    CHECK(h1.format == gtex::kFormatBC1);
    CHECK(h1.width == 32);
    CHECK(h1.height == 32);
    CHECK(h1.mip_count == 6);
    CHECK(h1.face_count == 1);
    CHECK(h1.reserved == 0);
    CHECK(h1.flags == (gtex::kFlagSrgb | gtex::kFlagPalettized));
    CHECK(h1.source_width == 32);

    CHECK(header_of(texc::build_texture({alpha}, "glass", texc::Options())).format == gtex::kFormatBC3);
    const gtex::Header ht = header_of(texc::build_texture({opaque}, "{grate", texc::Options()));
    CHECK(ht.format == gtex::kFormatBC3);
    CHECK((ht.flags & gtex::kFlagAlphaTest) != 0);
    texc::Options at;
    at.alpha_test = true;
    CHECK((header_of(texc::build_texture({opaque}, "grate", at)).flags & gtex::kFlagAlphaTest) != 0);

    const gtex::Header hd = header_of(texc::build_texture({gray}, "detail_grain", texc::Options()));
    CHECK(hd.format == gtex::kFormatBC4);
    CHECK((hd.flags & (gtex::kFlagSrgb | gtex::kFlagPalettized)) == 0);
    // Gray but not a detail texture: still colour BC1.
    CHECK(header_of(texc::build_texture({gray}, "gb_wall", texc::Options())).format == gtex::kFormatBC1);

    texc::Options fb;
    fb.fullbright = true;
    CHECK((header_of(texc::build_texture({opaque}, "rune", fb)).flags & gtex::kFlagFullbright) != 0);
    texc::Options r8;
    r8.format = Format::R8;
    const texc::Texture tr8 = texc::build_texture({gray}, "mask", r8);
    CHECK(tr8.header.format == gtex::kFormatR8);
    CHECK(tr8.data[0][0].size() == 32 * 32);
    texc::Options rgba;
    rgba.format = Format::RGBA8;
    rgba.palette = 0;
    CHECK(header_of(texc::build_texture({alpha}, "sprite", rgba)).format == gtex::kFormatRGBA8);
    // Multipurpose maps are linear data.
    CHECK((header_of(texc::build_texture({alpha}, "blockout_mp", texc::Options())).flags & gtex::kFlagSrgb) == 0);
}

TEST_CASE("texc: command line") {
    const fsys::path dir = scratch_dir("cli");
    write_png(dir / "wall.png", make_image(64, 64, 11, false));
    std::string out, err;
    const std::string gtex_path = (dir / "out" / "wall.gtex").string();
    CHECK(run_cli({(dir / "wall.png").string(), "-o", gtex_path}, &out, &err) == texc::kExitOk);
    CHECK(fsys::exists(gtex_path));
    CHECK(out.find("64x64 bc1, 7 mips") != std::string::npos);
    CHECK(run_cli({"--info", gtex_path}, &out) == texc::kExitOk);
    CHECK(out.find("srgb palettized") != std::string::npos);

    // Options from build_content.py.
    CHECK(run_cli({(dir / "wall.png").string(), "-o", (dir / "s.gtex").string(), "--palette", "0", "--format",
                   "rgba8"}) == texc::kExitOk);
    CHECK(fsys::file_size(dir / "s.gtex") > 64 * 64 * 4);

    // Cube map from six faces.
    std::vector<std::string> args = {"--cubemap"};
    for (const char* f : {"ft", "bk", "lf", "rt", "up", "dn"}) {
        write_png(dir / ("sky_" + std::string(f) + ".png"), make_image(16, 16, 12, false));
        args.push_back((dir / ("sky_" + std::string(f) + ".png")).string());
    }
    args.insert(args.end(), {"-o", (dir / "sky.gtex").string()});
    CHECK(run_cli(args, &out) == texc::kExitOk);
    CHECK(out.find("cube") != std::string::npos);

    // Errors.
    CHECK(run_cli({}) == texc::kExitUsage);
    CHECK(run_cli({(dir / "wall.png").string(), "-o", (dir / "x.gtex").string(), "--format", "bc7"}) ==
          texc::kExitUsage);
    CHECK(run_cli({(dir / "wall.png").string(), "-o", (dir / "x.gtex").string(), "--palette", "-3"}) ==
          texc::kExitUsage);
    CHECK(run_cli({"--cubemap", (dir / "wall.png").string(), "-o", (dir / "x.gtex").string()}) == texc::kExitUsage);
    CHECK(run_cli({(dir / "missing.png").string(), "-o", (dir / "x.gtex").string()}, &out, &err) == texc::kExitError);
    CHECK(err.find("cannot load") != std::string::npos);
    CHECK_FALSE(fsys::exists(dir / "x.gtex"));
    std::ofstream(dir / "junk.png") << "not a png";
    CHECK(run_cli({(dir / "junk.png").string(), "-o", (dir / "x.gtex").string()}) == texc::kExitError);
    CHECK(run_cli({"--info", (dir / "junk.png").string()}) == texc::kExitError);
}
