// Font baking (stb_truetype + stb_rect_pack), the built-in fallback font and
// the GPU font table (see font.h).
#include "engine/render/font.h"

#include <cmath>
#include <cstring>

#include "engine/core/hash.h"
#include "engine/core/log.h"
#include "engine/core/string_util.h"
#include "engine/fs/fs.h"
#include "engine/render/render_internal.h"
#include "engine/render/texture.h"

#include "stb_rect_pack.h"
#include "stb_truetype.h"

namespace grim {
namespace {

// ---------------------------------------------------------------------------
// Built-in font: an original 5x7 dot-matrix glyph set drawn for Grimoire
// (ASCII 32..126). Each glyph is seven rows of five columns, '#' = ink.
// ---------------------------------------------------------------------------

struct BuiltinGlyph {
    char ch;
    const char* rows[7];
};

// clang-format off
constexpr BuiltinGlyph kBuiltinGlyphs[] = {
    {' ',  {".....", ".....", ".....", ".....", ".....", ".....", "....."}},
    {'!',  {"..#..", "..#..", "..#..", "..#..", "..#..", ".....", "..#.."}},
    {'"',  {".#.#.", ".#.#.", ".....", ".....", ".....", ".....", "....."}},
    {'#',  {".#.#.", "#####", ".#.#.", ".#.#.", ".#.#.", "#####", ".#.#."}},
    {'$',  {"..#..", ".####", "#.#..", ".###.", "..#.#", "####.", "..#.."}},
    {'%',  {"##...", "##..#", "...#.", "..#..", ".#...", "#..##", "...##"}},
    {'&',  {".##..", "#..#.", "#.#..", ".#...", "#.#.#", "#..#.", ".##.#"}},
    {'\'', {"..#..", "..#..", ".....", ".....", ".....", ".....", "....."}},
    {'(',  {"...#.", "..#..", ".#...", ".#...", ".#...", "..#..", "...#."}},
    {')',  {".#...", "..#..", "...#.", "...#.", "...#.", "..#..", ".#..."}},
    {'*',  {".....", "..#..", "#.#.#", ".###.", "#.#.#", "..#..", "....."}},
    {'+',  {".....", "..#..", "..#..", "#####", "..#..", "..#..", "....."}},
    {',',  {".....", ".....", ".....", ".....", "..##.", "..#..", ".#..."}},
    {'-',  {".....", ".....", ".....", "#####", ".....", ".....", "....."}},
    {'.',  {".....", ".....", ".....", ".....", ".....", ".##..", ".##.."}},
    {'/',  {".....", "....#", "...#.", "..#..", ".#...", "#....", "....."}},
    {'0',  {".###.", "#...#", "#..##", "#.#.#", "##..#", "#...#", ".###."}},
    {'1',  {"..#..", ".##..", "..#..", "..#..", "..#..", "..#..", ".###."}},
    {'2',  {".###.", "#...#", "....#", "...#.", "..#..", ".#...", "#####"}},
    {'3',  {"#####", "...#.", "..#..", "...#.", "....#", "#...#", ".###."}},
    {'4',  {"...#.", "..##.", ".#.#.", "#..#.", "#####", "...#.", "...#."}},
    {'5',  {"#####", "#....", "####.", "....#", "....#", "#...#", ".###."}},
    {'6',  {"..##.", ".#...", "#....", "####.", "#...#", "#...#", ".###."}},
    {'7',  {"#####", "....#", "...#.", "..#..", ".#...", ".#...", ".#..."}},
    {'8',  {".###.", "#...#", "#...#", ".###.", "#...#", "#...#", ".###."}},
    {'9',  {".###.", "#...#", "#...#", ".####", "....#", "...#.", ".##.."}},
    {':',  {".....", ".##..", ".##..", ".....", ".##..", ".##..", "....."}},
    {';',  {".....", ".##..", ".##..", ".....", ".##..", "..#..", ".#..."}},
    {'<',  {"...#.", "..#..", ".#...", "#....", ".#...", "..#..", "...#."}},
    {'=',  {".....", ".....", "#####", ".....", "#####", ".....", "....."}},
    {'>',  {".#...", "..#..", "...#.", "....#", "...#.", "..#..", ".#..."}},
    {'?',  {".###.", "#...#", "....#", "...#.", "..#..", ".....", "..#.."}},
    {'@',  {".###.", "#...#", "....#", ".##.#", "#.#.#", "#.#.#", ".###."}},
    {'A',  {".###.", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"}},
    {'B',  {"####.", "#...#", "#...#", "####.", "#...#", "#...#", "####."}},
    {'C',  {".###.", "#...#", "#....", "#....", "#....", "#...#", ".###."}},
    {'D',  {"###..", "#..#.", "#...#", "#...#", "#...#", "#..#.", "###.."}},
    {'E',  {"#####", "#....", "#....", "####.", "#....", "#....", "#####"}},
    {'F',  {"#####", "#....", "#....", "####.", "#....", "#....", "#...."}},
    {'G',  {".###.", "#...#", "#....", "#.###", "#...#", "#...#", ".####"}},
    {'H',  {"#...#", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"}},
    {'I',  {".###.", "..#..", "..#..", "..#..", "..#..", "..#..", ".###."}},
    {'J',  {"..###", "...#.", "...#.", "...#.", "...#.", "#..#.", ".##.."}},
    {'K',  {"#...#", "#..#.", "#.#..", "##...", "#.#..", "#..#.", "#...#"}},
    {'L',  {"#....", "#....", "#....", "#....", "#....", "#....", "#####"}},
    {'M',  {"#...#", "##.##", "#.#.#", "#.#.#", "#...#", "#...#", "#...#"}},
    {'N',  {"#...#", "#...#", "##..#", "#.#.#", "#..##", "#...#", "#...#"}},
    {'O',  {".###.", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."}},
    {'P',  {"####.", "#...#", "#...#", "####.", "#....", "#....", "#...."}},
    {'Q',  {".###.", "#...#", "#...#", "#...#", "#.#.#", "#..#.", ".##.#"}},
    {'R',  {"####.", "#...#", "#...#", "####.", "#.#..", "#..#.", "#...#"}},
    {'S',  {".####", "#....", "#....", ".###.", "....#", "....#", "####."}},
    {'T',  {"#####", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.."}},
    {'U',  {"#...#", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."}},
    {'V',  {"#...#", "#...#", "#...#", "#...#", "#...#", ".#.#.", "..#.."}},
    {'W',  {"#...#", "#...#", "#...#", "#.#.#", "#.#.#", "#.#.#", ".#.#."}},
    {'X',  {"#...#", "#...#", ".#.#.", "..#..", ".#.#.", "#...#", "#...#"}},
    {'Y',  {"#...#", "#...#", ".#.#.", "..#..", "..#..", "..#..", "..#.."}},
    {'Z',  {"#####", "....#", "...#.", "..#..", ".#...", "#....", "#####"}},
    {'[',  {".###.", ".#...", ".#...", ".#...", ".#...", ".#...", ".###."}},
    {'\\', {".....", "#....", ".#...", "..#..", "...#.", "....#", "....."}},
    {']',  {".###.", "...#.", "...#.", "...#.", "...#.", "...#.", ".###."}},
    {'^',  {"..#..", ".#.#.", "#...#", ".....", ".....", ".....", "....."}},
    {'_',  {".....", ".....", ".....", ".....", ".....", ".....", "#####"}},
    {'`',  {".#...", "..#..", ".....", ".....", ".....", ".....", "....."}},
    {'a',  {".....", ".....", ".###.", "....#", ".####", "#...#", ".####"}},
    {'b',  {"#....", "#....", "#.##.", "##..#", "#...#", "#...#", "####."}},
    {'c',  {".....", ".....", ".###.", "#....", "#....", "#...#", ".###."}},
    {'d',  {"....#", "....#", ".##.#", "#..##", "#...#", "#...#", ".####"}},
    {'e',  {".....", ".....", ".###.", "#...#", "#####", "#....", ".###."}},
    {'f',  {"..##.", ".#..#", ".#...", "###..", ".#...", ".#...", ".#..."}},
    {'g',  {".....", ".####", "#...#", "#...#", ".####", "....#", ".###."}},
    {'h',  {"#....", "#....", "#.##.", "##..#", "#...#", "#...#", "#...#"}},
    {'i',  {"..#..", ".....", ".##..", "..#..", "..#..", "..#..", ".###."}},
    {'j',  {"...#.", ".....", "..##.", "...#.", "...#.", "#..#.", ".##.."}},
    {'k',  {"#....", "#....", "#..#.", "#.#..", "##...", "#.#..", "#..#."}},
    {'l',  {".##..", "..#..", "..#..", "..#..", "..#..", "..#..", ".###."}},
    {'m',  {".....", ".....", "##.#.", "#.#.#", "#.#.#", "#...#", "#...#"}},
    {'n',  {".....", ".....", "#.##.", "##..#", "#...#", "#...#", "#...#"}},
    {'o',  {".....", ".....", ".###.", "#...#", "#...#", "#...#", ".###."}},
    {'p',  {".....", ".....", "####.", "#...#", "####.", "#....", "#...."}},
    {'q',  {".....", ".....", ".##.#", "#..##", ".####", "....#", "....#"}},
    {'r',  {".....", ".....", "#.##.", "##..#", "#....", "#....", "#...."}},
    {'s',  {".....", ".....", ".###.", "#....", ".###.", "....#", "####."}},
    {'t',  {".#...", ".#...", "###..", ".#...", ".#...", ".#..#", "..##."}},
    {'u',  {".....", ".....", "#...#", "#...#", "#...#", "#..##", ".##.#"}},
    {'v',  {".....", ".....", "#...#", "#...#", "#...#", ".#.#.", "..#.."}},
    {'w',  {".....", ".....", "#...#", "#...#", "#.#.#", "#.#.#", ".#.#."}},
    {'x',  {".....", ".....", "#...#", ".#.#.", "..#..", ".#.#.", "#...#"}},
    {'y',  {".....", ".....", "#...#", "#...#", ".####", "....#", ".###."}},
    {'z',  {".....", ".....", "#####", "...#.", "..#..", ".#...", "#####"}},
    {'{',  {"...#.", "..#..", "..#..", ".#...", "..#..", "..#..", "...#."}},
    {'|',  {"..#..", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.."}},
    {'}',  {".#...", "..#..", "..#..", "...#.", "..#..", "..#..", ".#..."}},
    {'~',  {".....", ".....", ".#...", "#.#.#", "...#.", ".....", "....."}},
};
// clang-format on

static_assert(GRIM_ARRAY_COUNT(kBuiltinGlyphs) == 95, "built-in font covers ASCII 32..126");

constexpr i32 kBuiltinCell = 8;     // atlas cell (glyph 5x7 + padding)
constexpr i32 kBuiltinAdvance = 6;  // 5 columns + 1 spacing
constexpr i32 kBuiltinAscent = 7;
constexpr i32 kBuiltinLineHeight = 9;

// ---------------------------------------------------------------------------
// GPU font table
// ---------------------------------------------------------------------------

struct FontRecord {
    bool live = false;
    bool builtin = false;
    u64 key = 0;
    TextureHandle texture;
    i32 atlas_width = 0;
    i32 atlas_height = 0;
    bool pixel = false;
    FontMetrics metrics;
    FontGlyph glyphs[kFontGlyphTableSize];
};

struct FontState {
    bool initialized = false;
    FontRecord fonts[kFontMaxFonts];
    u32 builtin_id = 0;
};

FontState& fstate() {
    static FontState s;
    return s;
}

const FontRecord* get(FontHandle font) {
    FontState& s = fstate();
    if (font.id == 0 || font.id > kFontMaxFonts) return nullptr;
    const FontRecord& r = s.fonts[font.id - 1];
    return r.live ? &r : nullptr;
}

const FontRecord* get_or_builtin(FontHandle font) {
    const FontRecord* r = get(font);
    if (r) return r;
    return get(FontHandle{fstate().builtin_id});
}

u32 upload_font(const BakedFont& baked, u64 key, bool builtin, const char* label) {
    FontState& s = fstate();
    for (u32 i = 0; i < kFontMaxFonts; ++i) {
        FontRecord& r = s.fonts[i];
        if (r.live) continue;
        TextureCreateDesc desc;
        desc.name = nullptr;  // fonts are not in the texture cache
        desc.width = baked.atlas_width;
        desc.height = baked.atlas_height;
        desc.format = TexturePixelFormat::R8;
        desc.data = baked.pixels.data();
        desc.data_size = baked.pixels.size();
        desc.mip_count = 1;
        desc.tag = MemTag::UI;
        desc.flags = TEX_NO_MIPS;
        r.texture = texture_create(desc);
        if (!r.texture) {
            log_error("render: cannot create the atlas of font '%s'", label);
            return 0;
        }
        r.live = true;
        r.builtin = builtin;
        r.key = key;
        r.atlas_width = baked.atlas_width;
        r.atlas_height = baked.atlas_height;
        r.pixel = baked.pixel;
        r.metrics = baked.metrics;
        std::memcpy(r.glyphs, baked.glyphs, sizeof(r.glyphs));
        return i + 1;
    }
    log_error("render: font table full (%u), cannot load '%s'", kFontMaxFonts, label);
    return 0;
}

// Built-in font scaled by an integer factor (pixel replication).
bool bake_builtin_scaled(i32 scale, BakedFont* out) {
    if (!font_bake_builtin(out)) return false;
    if (scale <= 1) return true;
    BakedFont big;
    big.atlas_width = out->atlas_width * scale;
    big.atlas_height = out->atlas_height * scale;
    big.pixels = Array<u8>(MemTag::Temp);
    big.pixels.resize(static_cast<usize>(big.atlas_width) * static_cast<usize>(big.atlas_height));
    const usize big_w = static_cast<usize>(big.atlas_width);
    const usize src_w = static_cast<usize>(out->atlas_width);
    for (i32 y = 0; y < big.atlas_height; ++y) {
        for (i32 x = 0; x < big.atlas_width; ++x) {
            big.pixels[static_cast<usize>(y) * big_w + static_cast<usize>(x)] =
                out->pixels[static_cast<usize>(y / scale) * src_w + static_cast<usize>(x / scale)];
        }
    }
    const f32 fs = static_cast<f32>(scale);
    big.pixel = true;
    big.metrics.pixel_height = out->metrics.pixel_height * fs;
    big.metrics.ascent = out->metrics.ascent * fs;
    big.metrics.descent = out->metrics.descent * fs;
    big.metrics.line_height = out->metrics.line_height * fs;
    big.metrics.max_advance = out->metrics.max_advance * fs;
    for (u32 i = 0; i < kFontGlyphTableSize; ++i) {
        FontGlyph g = out->glyphs[i];
        g.x = static_cast<u16>(g.x * scale);
        g.y = static_cast<u16>(g.y * scale);
        g.w = static_cast<u16>(g.w * scale);
        g.h = static_cast<u16>(g.h * scale);
        g.xoff *= fs;
        g.yoff *= fs;
        g.advance *= fs;
        big.glyphs[i] = g;
    }
    *out = std::move(big);
    return true;
}

bool glyph_in_set(u32 cp) { return (cp >= 32 && cp <= 126) || (cp >= 160 && cp <= 255); }

}  // namespace

// ---------------------------------------------------------------------------
// Baking
// ---------------------------------------------------------------------------

bool font_bake_builtin(BakedFont* out) {
    if (!out) return false;
    *out = BakedFont{};
    out->atlas_width = 128;
    out->atlas_height = 64;
    out->pixels = Array<u8>(MemTag::Temp);
    out->pixels.resize(static_cast<usize>(out->atlas_width) * static_cast<usize>(out->atlas_height));  // zeroed
    out->pixel = true;
    const usize atlas_w = static_cast<usize>(out->atlas_width);
    for (usize i = 0; i < GRIM_ARRAY_COUNT(kBuiltinGlyphs); ++i) {
        const BuiltinGlyph& bg = kBuiltinGlyphs[i];
        const i32 cell = static_cast<i32>(i);
        const i32 cx = (cell % 16) * kBuiltinCell + 1;  // 1 px padding in the cell
        const i32 cy = (cell / 16) * kBuiltinCell;
        for (i32 row = 0; row < 7; ++row) {
            const char* bits = bg.rows[row];
            for (i32 col = 0; col < 5; ++col) {
                if (bits[col] != '#') continue;
                out->pixels[static_cast<usize>(cy + row) * atlas_w + static_cast<usize>(cx + col)] = 255;
            }
        }
        FontGlyph& g = out->glyphs[static_cast<u8>(bg.ch)];
        g.x = static_cast<u16>(cx);
        g.y = static_cast<u16>(cy);
        g.w = 5;
        g.h = 7;
        g.xoff = 0.0f;
        g.yoff = -static_cast<f32>(kBuiltinAscent);
        g.advance = static_cast<f32>(kBuiltinAdvance);
        g.present = true;
    }
    out->metrics.pixel_height = static_cast<f32>(kBuiltinLineHeight);
    out->metrics.ascent = static_cast<f32>(kBuiltinAscent);
    out->metrics.descent = -2.0f;
    out->metrics.line_height = static_cast<f32>(kBuiltinLineHeight);
    out->metrics.max_advance = static_cast<f32>(kBuiltinAdvance);
    return true;
}

bool font_bake_ttf(const void* ttf, usize size, f32 pixel_height, u32 flags, BakedFont* out) {
    if (!out || !ttf || size < 12 || size > 0x7FFFFFFF) return false;
    *out = BakedFont{};
    if (!(pixel_height >= 4.0f)) pixel_height = 4.0f;
    if (pixel_height > 256.0f) pixel_height = 256.0f;
    const unsigned char* data = static_cast<const unsigned char*>(ttf);
    const int offset = stbtt_GetFontOffsetForIndex(data, 0);
    if (offset < 0 || static_cast<usize>(offset) >= size) return false;
    stbtt_fontinfo info;
    if (!stbtt_InitFont(&info, data, offset)) return false;

    const f32 scale = stbtt_ScaleForPixelHeight(&info, pixel_height);
    int ascent = 0, descent = 0, line_gap = 0;
    stbtt_GetFontVMetrics(&info, &ascent, &descent, &line_gap);
    out->metrics.pixel_height = pixel_height;
    out->metrics.ascent = std::round(static_cast<f32>(ascent) * scale);
    out->metrics.descent = std::round(static_cast<f32>(descent) * scale);
    out->metrics.line_height = std::round(static_cast<f32>(ascent - descent + line_gap) * scale);
    if (out->metrics.line_height < 1.0f) out->metrics.line_height = pixel_height;
    out->pixel = (flags & FONT_PIXEL) != 0;

    // Gather glyph boxes.
    struct Pending {
        u32 codepoint;
        int glyph;
        int x0, y0, x1, y1;
        f32 advance;
    };
    Array<Pending> pending(MemTag::Temp);
    pending.reserve(192);
    for (u32 cp = 32; cp < kFontGlyphTableSize; ++cp) {
        if (!glyph_in_set(cp)) continue;
        const int glyph = stbtt_FindGlyphIndex(&info, static_cast<int>(cp));
        if (glyph == 0 && cp != 32) continue;  // not in the font
        int adv = 0, lsb = 0;
        stbtt_GetGlyphHMetrics(&info, glyph, &adv, &lsb);
        Pending p{cp, glyph, 0, 0, 0, 0, static_cast<f32>(adv) * scale};
        stbtt_GetGlyphBitmapBox(&info, glyph, scale, scale, &p.x0, &p.y0, &p.x1, &p.y1);
        if (p.x1 < p.x0 || p.y1 < p.y0 || p.x1 - p.x0 > 1024 || p.y1 - p.y0 > 1024) {
            p.x0 = p.y0 = p.x1 = p.y1 = 0;  // degenerate box: advance only
        }
        if (out->pixel) p.advance = std::round(p.advance);
        pending.push_back(p);
    }
    if (pending.empty()) return false;

    // Pack with 1 px padding; grow the atlas until everything fits.
    constexpr int kPad = 1;
    Array<stbrp_rect> rects(MemTag::Temp);
    rects.resize(pending.size());
    i32 aw = 128, ah = 128;
    bool packed = false;
    Array<stbrp_node> nodes(MemTag::Temp);
    while (!packed && aw <= 2048) {
        for (usize i = 0; i < pending.size(); ++i) {
            rects[i] = stbrp_rect{};
            rects[i].id = static_cast<int>(i);
            rects[i].w = pending[i].x1 - pending[i].x0 + kPad;
            rects[i].h = pending[i].y1 - pending[i].y0 + kPad;
        }
        nodes.resize(static_cast<usize>(aw));
        stbrp_context ctx;
        stbrp_init_target(&ctx, aw - kPad, ah - kPad, nodes.data(), static_cast<int>(nodes.size()));
        packed = stbrp_pack_rects(&ctx, rects.data(), static_cast<int>(rects.size())) != 0;
        if (!packed) {
            if (ah < aw) {
                ah *= 2;
            } else {
                aw *= 2;
            }
        }
    }
    if (!packed) return false;

    out->atlas_width = aw;
    out->atlas_height = ah;
    out->pixels = Array<u8>(MemTag::Temp);
    out->pixels.resize(static_cast<usize>(aw) * static_cast<usize>(ah));
    f32 max_advance = 0.0f;
    for (usize i = 0; i < pending.size(); ++i) {
        const Pending& p = pending[i];
        const stbrp_rect& r = rects[i];
        FontGlyph& g = out->glyphs[p.codepoint];
        const int gw = p.x1 - p.x0;
        const int gh = p.y1 - p.y0;
        g.x = static_cast<u16>(r.x + kPad);
        g.y = static_cast<u16>(r.y + kPad);
        g.w = static_cast<u16>(gw);
        g.h = static_cast<u16>(gh);
        g.xoff = static_cast<f32>(p.x0);
        g.yoff = static_cast<f32>(p.y0);
        g.advance = p.advance;
        g.present = true;
        if (p.advance > max_advance) max_advance = p.advance;
        if (gw > 0 && gh > 0) {
            unsigned char* dst = out->pixels.data() + static_cast<usize>(g.y) * static_cast<usize>(aw) + g.x;
            stbtt_MakeGlyphBitmap(&info, dst, gw, gh, aw, scale, scale, p.glyph);
            if (out->pixel) {
                for (int y = 0; y < gh; ++y) {
                    for (int x = 0; x < gw; ++x) {
                        u8& v = dst[static_cast<usize>(y) * static_cast<usize>(aw) + static_cast<usize>(x)];
                        v = v >= 128 ? 255 : 0;
                    }
                }
            }
        }
    }
    out->metrics.max_advance = max_advance;
    return true;
}

// ---------------------------------------------------------------------------
// GPU fonts
// ---------------------------------------------------------------------------

namespace render_detail {

bool fonts_init() {
    FontState& s = fstate();
    if (s.initialized) return true;
    BakedFont baked;
    if (!font_bake_builtin(&baked)) return false;
    s.builtin_id = upload_font(baked, 0, true, "builtin");
    if (s.builtin_id == 0) return false;
    s.initialized = true;
    return true;
}

void fonts_shutdown() {
    FontState& s = fstate();
    for (FontRecord& r : s.fonts) {
        if (r.live) texture_release(r.texture);
        r = FontRecord{};
    }
    s.builtin_id = 0;
    s.initialized = false;
}

}  // namespace render_detail

FontHandle font_load(std::string_view path, f32 pixel_height, u32 flags) {
    FontState& s = fstate();
    if (!s.initialized) return FontHandle{};
    Hasher64 hasher;
    hasher.update(path);
    const u32 size_bits = static_cast<u32>(pixel_height * 16.0f);
    hasher.update(&size_bits, sizeof(size_bits));
    hasher.update(&flags, sizeof(flags));
    const u64 key = hasher.digest() | 1u;  // never 0 (0 marks the builtin)
    for (u32 i = 0; i < kFontMaxFonts; ++i) {
        if (s.fonts[i].live && s.fonts[i].key == key) return FontHandle{i + 1};
    }

    // Fallback: the built-in font scaled to roughly the requested size.
    auto fallback = [&](const char* why) -> FontHandle {
        log_warn("render: font '%.*s': %s; using the built-in font", static_cast<int>(path.size()), path.data(), why);
        const i32 scale = static_cast<i32>(std::lround(pixel_height / static_cast<f32>(kBuiltinLineHeight)));
        if (scale <= 1) return FontHandle{s.builtin_id};
        BakedFont baked;
        if (!bake_builtin_scaled(scale > 8 ? 8 : scale, &baked)) return FontHandle{s.builtin_id};
        const u32 id = upload_font(baked, key, true, "builtin-scaled");
        return FontHandle{id ? id : s.builtin_id};
    };

    Result<Blob> blob = fs_read(path, MemTag::Temp);
    if (!blob) return fallback(blob.error().message);
    BakedFont baked;
    if (!font_bake_ttf(blob->data(), blob->size(), pixel_height, flags, &baked)) {
        return fallback("not a usable TrueType font");
    }
    char label[128];
    str_format(label, sizeof(label), "%.*s@%g", static_cast<int>(path.size()), path.data(),
               static_cast<f64>(pixel_height));
    const u32 id = upload_font(baked, key, false, label);
    if (id == 0) return FontHandle{s.builtin_id};
    log_info("render: font %s (atlas %dx%d, line %.0f px)", label, baked.atlas_width, baked.atlas_height,
             static_cast<f64>(baked.metrics.line_height));
    return FontHandle{id};
}

FontHandle font_builtin() { return FontHandle{fstate().builtin_id}; }

bool font_is_builtin(FontHandle font) {
    const FontRecord* r = get(font);
    return r && r->builtin;
}

const FontMetrics& font_metrics(FontHandle font) {
    static const FontMetrics kEmpty{};
    const FontRecord* r = get_or_builtin(font);
    return r ? r->metrics : kEmpty;
}

const FontGlyph& font_glyph(FontHandle font, u32 codepoint) {
    static const FontGlyph kEmpty{};
    const FontRecord* r = get_or_builtin(font);
    if (!r) return kEmpty;
    if (codepoint < kFontGlyphTableSize && r->glyphs[codepoint].present) return r->glyphs[codepoint];
    if (r->glyphs['?'].present) return r->glyphs['?'];
    return kEmpty;
}

TextureHandle font_texture(FontHandle font) {
    const FontRecord* r = get_or_builtin(font);
    return r ? r->texture : TextureHandle{};
}

bool font_is_pixel(FontHandle font) {
    const FontRecord* r = get_or_builtin(font);
    return r && r->pixel;
}

i32 font_atlas_width(FontHandle font) {
    const FontRecord* r = get_or_builtin(font);
    return r ? r->atlas_width : 1;
}

i32 font_atlas_height(FontHandle font) {
    const FontRecord* r = get_or_builtin(font);
    return r ? r->atlas_height : 1;
}

f32 font_line_height(FontHandle font, f32 scale) { return font_metrics(font).line_height * scale; }

f32 font_text_width(FontHandle font, std::string_view text, f32 scale, u32 text_flags) {
    f32 width = 0.0f;
    usize pos = 0;
    while (pos < text.size()) {
        if ((text_flags & TEXT_COLOR_CODES) && text[pos] == '^' && pos + 1 < text.size()) {
            const char next = text[pos + 1];
            if (next >= '0' && next <= '9') {
                pos += 2;
                continue;
            }
            if (next == '^') ++pos;  // "^^" -> one '^'
        }
        const u32 cp = utf8_decode(text, &pos);
        width += font_glyph(font, cp).advance * scale;
    }
    return width;
}

u32 utf8_decode(std::string_view text, usize* pos) {
    const usize i = *pos;
    if (i >= text.size()) return 0;
    const u8 c0 = static_cast<u8>(text[i]);
    if (c0 < 0x80) {
        *pos = i + 1;
        return c0;
    }
    int extra = 0;
    u32 cp = 0;
    u32 min = 0;
    if ((c0 & 0xE0u) == 0xC0u) {
        extra = 1;
        cp = c0 & 0x1Fu;
        min = 0x80;
    } else if ((c0 & 0xF0u) == 0xE0u) {
        extra = 2;
        cp = c0 & 0x0Fu;
        min = 0x800;
    } else if ((c0 & 0xF8u) == 0xF0u) {
        extra = 3;
        cp = c0 & 0x07u;
        min = 0x10000;
    } else {
        *pos = i + 1;
        return 0xFFFD;
    }
    if (i + static_cast<usize>(extra) >= text.size()) {  // truncated sequence
        *pos = i + 1;
        return 0xFFFD;
    }
    for (int k = 1; k <= extra; ++k) {
        const u8 c = static_cast<u8>(text[i + static_cast<usize>(k)]);
        if ((c & 0xC0u) != 0x80u) {
            *pos = i + 1;
            return 0xFFFD;
        }
        cp = (cp << 6) | (c & 0x3Fu);
    }
    *pos = i + 1 + static_cast<usize>(extra);
    if (cp < min || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return 0xFFFD;
    return cp;
}

void text_color_code(char digit, u8 rgba_out[4]) {
    static const u8 kPalette[10][3] = {
        {0, 0, 0},        // ^0 black
        {255, 72, 72},    // ^1 red
        {96, 230, 96},    // ^2 green
        {255, 224, 64},   // ^3 yellow
        {96, 128, 255},   // ^4 blue
        {80, 224, 240},   // ^5 cyan
        {240, 96, 240},   // ^6 magenta
        {240, 240, 240},  // ^7 white
        {255, 160, 48},   // ^8 orange
        {150, 150, 150},  // ^9 grey
    };
    const int i = (digit >= '0' && digit <= '9') ? digit - '0' : 7;
    rgba_out[0] = kPalette[i][0];
    rgba_out[1] = kPalette[i][1];
    rgba_out[2] = kPalette[i][2];
    rgba_out[3] = 255;
}

}  // namespace grim
