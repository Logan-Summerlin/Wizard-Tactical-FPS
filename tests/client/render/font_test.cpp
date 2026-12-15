// Font baking (atlas packing, metrics, pixel-font thresholding), the built-in
// fallback font, UTF-8 decoding and colour codes. CPU only: no GPU needed.
#include <doctest.h>

#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "engine/render/font.h"
#include "test_support.h"

using namespace grim;

namespace {

std::vector<u8> read_file(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return std::vector<u8>(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}

bool is_pow2(i32 v) { return v > 0 && (v & (v - 1)) == 0; }

// Every present glyph lies inside the atlas and no two glyph rectangles
// overlap (the packer keeps at least one pixel of padding).
void check_atlas_layout(const BakedFont& f) {
    REQUIRE(f.atlas_width > 0);
    REQUIRE(f.atlas_height > 0);
    CHECK(is_pow2(f.atlas_width));
    CHECK(is_pow2(f.atlas_height));
    CHECK(f.pixels.size() == static_cast<usize>(f.atlas_width) * static_cast<usize>(f.atlas_height));
    std::vector<const FontGlyph*> rects;
    for (u32 cp = 0; cp < kFontGlyphTableSize; ++cp) {
        const FontGlyph& g = f.glyphs[cp];
        if (!g.present) continue;
        CHECK(g.x + g.w <= f.atlas_width);
        CHECK(g.y + g.h <= f.atlas_height);
        if (g.w > 0 && g.h > 0) rects.push_back(&g);
    }
    for (usize i = 0; i < rects.size(); ++i) {
        for (usize j = i + 1; j < rects.size(); ++j) {
            const FontGlyph& a = *rects[i];
            const FontGlyph& b = *rects[j];
            const bool overlap = a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
            CHECK_FALSE(overlap);
        }
    }
}

// Sum of coverage inside a glyph rectangle.
u32 ink(const BakedFont& f, u32 cp) {
    const FontGlyph& g = f.glyphs[cp];
    u32 sum = 0;
    for (int y = 0; y < g.h; ++y)
        for (int x = 0; x < g.w; ++x)
            sum +=
                f.pixels[static_cast<usize>(g.y + y) * static_cast<usize>(f.atlas_width) + static_cast<usize>(g.x + x)];
    return sum;
}

}  // namespace

TEST_CASE("built-in font covers printable ASCII") {
    BakedFont f;
    REQUIRE(font_bake_builtin(&f));
    CHECK(f.atlas_width == 128);
    CHECK(f.atlas_height == 64);
    CHECK(f.pixel);
    check_atlas_layout(f);
    for (u32 cp = 32; cp <= 126; ++cp) {
        CAPTURE(cp);
        CHECK(f.glyphs[cp].present);
        CHECK(f.glyphs[cp].advance == 6.0f);
    }
    CHECK_FALSE(f.glyphs[200].present);  // no Latin-1 in the fallback
    CHECK(ink(f, ' ') == 0);
    CHECK(ink(f, 'A') > 0);
    CHECK(ink(f, '#') > ink(f, '.'));
    CHECK(f.metrics.line_height == 9.0f);
    CHECK(f.metrics.ascent == 7.0f);
    // Glyph tops sit `ascent` above the baseline.
    CHECK(f.glyphs['A'].yoff == -7.0f);
}

TEST_CASE("TrueType baking: ShareTechMono at 16 px") {
    const std::vector<u8> ttf = read_file(grim_test::source_path("content/fonts/ShareTechMono-Regular.ttf"));
    if (ttf.empty()) {
        MESSAGE("content/fonts/ShareTechMono-Regular.ttf missing; skipped");
        return;
    }
    BakedFont f;
    REQUIRE(font_bake_ttf(ttf.data(), ttf.size(), 16.0f, FONT_NONE, &f));
    check_atlas_layout(f);
    CHECK_FALSE(f.pixel);
    CHECK(f.metrics.pixel_height == 16.0f);
    CHECK(f.metrics.line_height >= 16.0f);
    CHECK(f.metrics.ascent > 0.0f);
    CHECK(f.metrics.descent < 0.0f);
    const f32 mono = f.glyphs['M'].advance;
    CHECK(mono > 4.0f);
    for (u32 cp = 32; cp <= 126; ++cp) {
        CAPTURE(cp);
        REQUIRE(f.glyphs[cp].present);
        CHECK(f.glyphs[cp].advance == doctest::Approx(mono));  // monospace
    }
    CHECK(f.metrics.max_advance == doctest::Approx(mono));
    CHECK(ink(f, 'W') > ink(f, '.'));
    CHECK(ink(f, ' ') == 0);
    // Anti-aliased coverage has intermediate values.
    bool has_partial = false;
    for (u8 v : f.pixels) has_partial |= (v > 0 && v < 255);
    CHECK(has_partial);
}

TEST_CASE("TrueType baking: pixel font thresholding and larger sizes") {
    const std::vector<u8> ttf = read_file(grim_test::source_path("content/fonts/PressStart2P-Regular.ttf"));
    if (ttf.empty()) {
        MESSAGE("content/fonts/PressStart2P-Regular.ttf missing; skipped");
        return;
    }
    BakedFont f;
    REQUIRE(font_bake_ttf(ttf.data(), ttf.size(), 8.0f, FONT_PIXEL, &f));
    CHECK(f.pixel);
    check_atlas_layout(f);
    for (u8 v : f.pixels) CHECK((v == 0 || v == 255));
    for (u32 cp = 32; cp <= 126; ++cp) CHECK(f.glyphs[cp].advance == doctest::Approx(8.0f));

    BakedFont big;
    REQUIRE(font_bake_ttf(ttf.data(), ttf.size(), 64.0f, FONT_PIXEL, &big));
    check_atlas_layout(big);
    CHECK(big.atlas_width * big.atlas_height > f.atlas_width * f.atlas_height);
}

TEST_CASE("font baking rejects invalid data") {
    BakedFont f;
    CHECK_FALSE(font_bake_ttf(nullptr, 0, 16.0f, 0, &f));
    std::vector<u8> junk(4096, 0x5A);
    CHECK_FALSE(font_bake_ttf(junk.data(), junk.size(), 16.0f, 0, &f));
    const u8 tiny[4] = {0, 1, 0, 0};
    CHECK_FALSE(font_bake_ttf(tiny, sizeof(tiny), 16.0f, 0, &f));
}

TEST_CASE("UTF-8 decoding") {
    auto decode_all = [](std::string_view s) {
        std::vector<u32> out;
        usize pos = 0;
        while (pos < s.size()) {
            const usize before = pos;
            out.push_back(utf8_decode(s, &pos));
            REQUIRE(pos > before);  // always progresses
        }
        return out;
    };
    CHECK(decode_all("Az") == std::vector<u32>{'A', 'z'});
    CHECK(decode_all("\xC3\xA9") == std::vector<u32>{0xE9});             // e acute
    CHECK(decode_all("\xE2\x82\xAC") == std::vector<u32>{0x20AC});       // euro sign
    CHECK(decode_all("\xF0\x9F\x98\x80") == std::vector<u32>{0x1F600});  // 4-byte sequence
    CHECK(decode_all("\xC0\x80") == std::vector<u32>{0xFFFD});           // overlong NUL
    CHECK(decode_all("\xED\xA0\x80") == std::vector<u32>{0xFFFD});       // surrogate
    CHECK(decode_all("\x80x") == std::vector<u32>{0xFFFD, 'x'});         // stray continuation
    CHECK(decode_all("\xE2\x82") == std::vector<u32>{0xFFFD, 0xFFFD});   // truncated
    CHECK(decode_all("\xC3x") == std::vector<u32>{0xFFFD, 'x'});         // bad continuation
}

TEST_CASE("colour codes") {
    u8 c[4];
    text_color_code('1', c);
    CHECK(c[0] > 200);
    CHECK(c[1] < 128);
    text_color_code('7', c);
    CHECK(c[0] > 200);
    CHECK(c[1] > 200);
    CHECK(c[2] > 200);
    text_color_code('0', c);
    CHECK(c[0] == 0);
    CHECK(c[3] == 255);
    text_color_code('x', c);  // invalid -> white
    CHECK(c[0] > 200);
}
