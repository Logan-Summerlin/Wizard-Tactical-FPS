// Font baking (engine/render/font.h): atlas packing, metrics, pixel-font thresholding, the built-in fallback font; UTF-8
// decoding and colour codes.
#include "engine/render/font.h"

#include <doctest.h>

#include <algorithm>
#include <string>
#include <vector>

#include "test_support.h"

using namespace grim;
using doctest::Approx;

namespace {

// Bakes a content font and checks its atlas.
void bake(const char* file, f32 size, u32 flags, BakedFont* out) {
    const std::string ttf = grim_test::read_source_text(file);
    REQUIRE(font_bake_ttf(reinterpret_cast<const u8*>(ttf.data()), ttf.size(), size, flags, out));
}

// The atlas is a power of two and holds every glyph; no two glyph rectangles overlap.
void check_atlas(const BakedFont& f) {
    for (const i32 size : {f.atlas_width, f.atlas_height}) CHECK((size > 0 && (size & (size - 1)) == 0));
    CHECK(f.pixels.size() == static_cast<usize>(f.atlas_width) * static_cast<usize>(f.atlas_height));
    std::vector<FontGlyph> glyphs;
    for (const FontGlyph& g : f.glyphs) {
        if (!g.present) continue;
        CHECK((g.x + g.w <= f.atlas_width && g.y + g.h <= f.atlas_height));
        for (const FontGlyph& o : glyphs) {
            CHECK_FALSE((g.x < o.x + o.w && o.x < g.x + g.w && g.y < o.y + o.h && o.y < g.y + g.h));
        }
        if (g.w > 0 && g.h > 0) glyphs.push_back(g);
    }
}

// Printable ASCII is present and monospaced.
void check_monospace(const BakedFont& f, f32 advance) {
    for (u32 cp = 32; cp <= 126; ++cp) {
        CAPTURE(cp);
        CHECK(f.glyphs[cp].present);
        CHECK(f.glyphs[cp].advance == Approx(advance));
    }
}

// Sum of coverage inside a glyph rectangle.
u32 ink(const BakedFont& f, u32 cp) {
    const FontGlyph& g = f.glyphs[cp];
    u32 sum = 0;
    for (int i = 0; i < g.w * g.h; ++i) {
        const int texel = (g.y + i / g.w) * f.atlas_width + g.x + i % g.w;
        sum += f.pixels[static_cast<usize>(texel)];
    }
    return sum;
}

}  // namespace

TEST_CASE("fonts: the built-in font covers printable ASCII") {
    BakedFont f;
    REQUIRE(font_bake_builtin(&f));
    CHECK((f.atlas_width == 128 && f.atlas_height == 64 && f.pixel));
    check_atlas(f);
    check_monospace(f, 6.0f);
    CHECK_FALSE(f.glyphs[200].present);  // no Latin-1
    CHECK((ink(f, ' ') == 0 && ink(f, 'A') > 0 && ink(f, '#') > ink(f, '.')));
    CHECK((f.metrics.line_height == 9.0f && f.metrics.ascent == 7.0f && f.glyphs['A'].yoff == -7.0f));
}

TEST_CASE("fonts: TrueType baking, smooth and thresholded") {
    BakedFont smooth;
    bake("content/fonts/ShareTechMono-Regular.ttf", 16.0f, FONT_NONE, &smooth);
    check_atlas(smooth);
    check_monospace(smooth, smooth.metrics.max_advance);
    CHECK((!smooth.pixel && smooth.metrics.pixel_height == 16.0f && smooth.metrics.max_advance > 4.0f));
    CHECK((smooth.metrics.line_height >= 16.0f && smooth.metrics.ascent > 0.0f && smooth.metrics.descent < 0.0f));
    CHECK((ink(smooth, 'W') > ink(smooth, '.') && ink(smooth, ' ') == 0));
    const auto partial = [](u8 v) { return v > 0 && v < 255; };
    CHECK(std::any_of(smooth.pixels.begin(), smooth.pixels.end(), partial));

    BakedFont pixel, big;
    bake("content/fonts/PressStart2P-Regular.ttf", 8.0f, FONT_PIXEL, &pixel);
    check_atlas(pixel);
    check_monospace(pixel, 8.0f);
    CHECK(pixel.pixel);
    CHECK_FALSE(std::any_of(pixel.pixels.begin(), pixel.pixels.end(), partial));
    bake("content/fonts/PressStart2P-Regular.ttf", 64.0f, FONT_PIXEL, &big);
    check_atlas(big);
    CHECK(big.atlas_width * big.atlas_height > pixel.atlas_width * pixel.atlas_height);

    CHECK_FALSE(font_bake_ttf(nullptr, 0, 16.0f, 0, &big));
    const std::vector<u8> junk(4096, 0x5A);
    CHECK_FALSE(font_bake_ttf(junk.data(), junk.size(), 16.0f, 0, &big));
    const u8 tiny[4] = {0, 1, 0, 0};
    CHECK_FALSE(font_bake_ttf(tiny, sizeof(tiny), 16.0f, 0, &big));
}

TEST_CASE("fonts: UTF-8 decoding") {
    struct Case {
        const char* text;
        std::vector<u32> code_points;
    };
    for (const Case& c : {Case{"Az", {'A', 'z'}}, Case{"\xC3\xA9", {0xE9}}, Case{"\xE2\x82\xAC", {0x20AC}},
                          Case{"\xF0\x9F\x98\x80", {0x1F600}}, Case{"\xC0\x80", {0xFFFD}},  // overlong NUL
                          Case{"\xED\xA0\x80", {0xFFFD}},                                   // surrogate
                          Case{"\x80x", {0xFFFD, 'x'}},                                     // stray continuation
                          Case{"\xE2\x82", {0xFFFD, 0xFFFD}},                               // truncated
                          Case{"\xC3x", {0xFFFD, 'x'}}}) {                                  // bad continuation
        std::vector<u32> got;
        const std::string_view s(c.text);
        for (usize pos = 0; pos < s.size();) {
            const usize before = pos;
            got.push_back(utf8_decode(s, &pos));
            REQUIRE(pos > before);
        }
        CHECK(got == c.code_points);
    }
}

TEST_CASE("fonts: colour codes") {
    const auto color = [](char code) {
        std::vector<int> c(4);
        u8 out[4];
        text_color_code(code, out);
        std::copy(out, out + 4, c.begin());
        return c;
    };
    CHECK((color('1')[0] > 200 && color('1')[1] < 128));
    CHECK((color('0')[0] == 0 && color('0')[3] == 255));
    CHECK((color('7')[0] > 200 && color('7')[1] > 200 && color('7')[2] > 200));
    CHECK(color('x') == color('7'));  // invalid: white
}
