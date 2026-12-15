// Fonts: TrueType faces baked with stb_truetype into R8 coverage atlases at a
// fixed pixel size (PROJECT_PLAN 13.4), plus a built-in fallback font so the
// console always works even without any content.
//
//   FontHandle con = font_load("fonts/ShareTechMono-Regular.ttf", 16.0f);
//   FontHandle hud = font_load("fonts/PressStart2P-Regular.ttf", 8.0f, FONT_PIXEL);
//   draw2d_text(con, x, y, "^3warning^7 text", rgba8(255, 255, 255));  // draw2d.h
//   f32 w = font_text_width(con, "hello");
//
// * Glyphs: printable ASCII (32..126) and Latin-1 (160..255). Text is UTF-8;
//   code points without a glyph draw as '?'.
// * FONT_PIXEL: coverage is thresholded (no anti-aliasing) and sampled with
//   nearest filtering, for pixel fonts drawn at integer scales (Classic HUD).
// * A missing or broken TTF logs a warning and yields the built-in font (an
//   original 5x7 glyph set in 6x9 cells), scaled to roughly the requested
//   size, so font_load never returns an invalid handle after render_init.
// * Colour codes (TEXT_COLOR_CODES): "^0".."^9" switch the colour (Quake 3
//   style palette, see text_color_code); "^^" prints a literal '^'.
//
// TrueType parsing trusts the file (stb_truetype is not hardened against
// malicious fonts); fonts ship in our packs (sv_pure covers them).
#pragma once

#include <string_view>

#include "engine/core/array.h"
#include "engine/core/types.h"
#include "engine/render/texture.h"

namespace grim {

struct FontHandle {
    u32 id = 0;  // index + 1; 0 = invalid
    constexpr bool valid() const { return id != 0; }
    constexpr explicit operator bool() const { return id != 0; }
    constexpr bool operator==(const FontHandle&) const = default;
};

enum FontFlags : u32 {
    FONT_NONE = 0,
    FONT_PIXEL = 1u << 0,  // threshold coverage, nearest sampling
};

enum TextFlags : u32 {
    TEXT_NONE = 0,
    TEXT_COLOR_CODES = 1u << 0,  // interpret ^0..^9
};

inline constexpr u32 kFontMaxFonts = 16;
inline constexpr u32 kFontGlyphTableSize = 256;  // code points 0..255

struct FontGlyph {
    u16 x = 0, y = 0;          // atlas rectangle (pixels)
    u16 w = 0, h = 0;
    f32 xoff = 0.0f;           // offset of the bitmap's top-left from the pen (baseline)
    f32 yoff = 0.0f;
    f32 advance = 0.0f;        // pen advance
    bool present = false;
};

struct FontMetrics {
    f32 pixel_height = 0.0f;   // size the font was baked at
    f32 ascent = 0.0f;         // baseline offset from the top of a line
    f32 descent = 0.0f;        // negative
    f32 line_height = 0.0f;    // recommended distance between baselines
    f32 max_advance = 0.0f;    // widest glyph advance (column width of monospace fonts)
};

// CPU result of baking a font (also used directly by tests).
struct BakedFont {
    Array<u8> pixels;          // R8 coverage, atlas_width * atlas_height
    i32 atlas_width = 0;
    i32 atlas_height = 0;
    FontMetrics metrics;
    FontGlyph glyphs[kFontGlyphTableSize];
    bool pixel = false;
};

// Bakes a TrueType font into an atlas (power-of-two sides, 128..2048).
// Returns false for invalid font data or when the glyphs do not fit.
bool font_bake_ttf(const void* ttf, usize size, f32 pixel_height, u32 flags, BakedFont* out);
// Bakes the built-in 5x7 font (atlas 128x64, line height 9, advance 6).
bool font_bake_builtin(BakedFont* out);

// --- GPU fonts (after render_init) ------------------------------------------

// Loads a TTF through the VFS and bakes it at `pixel_height`. Cached by
// (path, size, flags). Falls back to the built-in font on any error.
FontHandle font_load(std::string_view path, f32 pixel_height, u32 flags = FONT_NONE);
// The built-in font (1x: 9 px lines). Valid after render_init.
FontHandle font_builtin();
// True when `font` is the built-in fallback (callers may want to scale it).
bool font_is_builtin(FontHandle font);

const FontMetrics& font_metrics(FontHandle font);
// Glyph for a code point (falls back to '?' and then to an empty glyph).
const FontGlyph& font_glyph(FontHandle font, u32 codepoint);
// Atlas texture / pixel flag for drawing (draw2d).
TextureHandle font_texture(FontHandle font);
bool font_is_pixel(FontHandle font);
i32 font_atlas_width(FontHandle font);
i32 font_atlas_height(FontHandle font);

// Width in pixels of `text` (single line; '\n' is not special) at `scale`.
f32 font_text_width(FontHandle font, std::string_view text, f32 scale = 1.0f, u32 text_flags = TEXT_COLOR_CODES);
// Line height in pixels at `scale`.
f32 font_line_height(FontHandle font, f32 scale = 1.0f);

// Decodes one UTF-8 code point at text[*pos] and advances *pos (invalid
// bytes yield U+FFFD and advance by one).
u32 utf8_decode(std::string_view text, usize* pos);

// RGBA of colour code '0'..'9' (Quake 3 palette with ^8 orange, ^9 grey).
void text_color_code(char digit, u8 rgba_out[4]);

}  // namespace grim
