// Immediate-mode 2D drawing with batching (PROJECT_PLAN 13.4): rects, lines,
// images, text. Calls record quads into one streaming vertex buffer; the
// built-in kRenderStage2DFlush stage submits everything after the 3D stages,
// with one upload per frame and a new draw call only when the texture,
// sampler, blend mode or scissor changes (solid quads never break a batch).
//
//   // anywhere between render_begin_frame and the 2D flush (typically in a
//   // Main stage ordered before kRenderStage2DFlush, e.g. kRenderStageHud):
//   draw2d_set_canvas(640, 480, Draw2DMode::IntegerScaled);   // Classic HUD
//   draw2d_rect(8, 440, 120, 32, rgba8(0, 0, 0, 160));
//   draw2d_text(hud_font, 16, 448, "HP 100", rgba8(255, 200, 64));
//   draw2d_set_canvas_native();                               // 1 unit = 1 pixel
//
// Coordinates are canvas units with the origin at the top-left. Quads are
// drawn in the order recorded; 2D recorded outside stages (between
// render_begin_frame and render_end_frame) is drawn before (below) 2D recorded
// by stages. The canvas, blend and scissor state reset at render_begin_frame.
#pragma once

#include <string_view>

#include "engine/core/math.h"
#include "engine/core/types.h"
#include "engine/render/font.h"
#include "engine/render/texture.h"

namespace grim {

struct Rgba8 {
    u8 r = 255, g = 255, b = 255, a = 255;
    constexpr bool operator==(const Rgba8&) const = default;
};

constexpr Rgba8 rgba8(u8 r, u8 g, u8 b, u8 a = 255) { return Rgba8{r, g, b, a}; }
// From 0..1 floats (clamped).
Rgba8 rgba8f(f32 r, f32 g, f32 b, f32 a = 1.0f);
constexpr Rgba8 with_alpha(Rgba8 c, u8 a) { return Rgba8{c.r, c.g, c.b, a}; }

inline constexpr Rgba8 kRgbaWhite{255, 255, 255, 255};
inline constexpr Rgba8 kRgbaBlack{0, 0, 0, 255};

enum class Draw2DMode : u8 {
    Native,           // canvas = drawable pixels
    IntegerScaled,    // integer scale so the canvas is at least w x h; canvas grows to fill
                      // the screen (anchor HUD elements to draw2d_canvas_size())
    IntegerCentered,  // integer scale, canvas exactly w x h, centred (letterboxed)
    Stretched,        // canvas exactly w x h stretched over the whole drawable
};

enum class Blend2D : u8 { Alpha, Additive, Opaque };

// Extra text flag for draw2d_text (font.h has TEXT_COLOR_CODES).
inline constexpr u32 TEXT_SHADOW = 1u << 8;  // 1-unit black drop shadow

void draw2d_set_canvas_native();
void draw2d_set_canvas(i32 virtual_width, i32 virtual_height, Draw2DMode mode);
// Current canvas size in canvas units and pixels per canvas unit.
Vec2 draw2d_canvas_size();
f32 draw2d_canvas_scale();

void draw2d_set_blend(Blend2D blend);
// Clips subsequent primitives to a canvas-space rectangle.
void draw2d_set_scissor(f32 x, f32 y, f32 w, f32 h);
void draw2d_clear_scissor();

void draw2d_rect(f32 x, f32 y, f32 w, f32 h, Rgba8 color);
void draw2d_rect_outline(f32 x, f32 y, f32 w, f32 h, f32 thickness, Rgba8 color);
void draw2d_line(f32 x0, f32 y0, f32 x1, f32 y1, f32 thickness, Rgba8 color);
// Vertical gradient.
void draw2d_rect_gradient(f32 x, f32 y, f32 w, f32 h, Rgba8 top, Rgba8 bottom);
void draw2d_image(TextureHandle texture, f32 x, f32 y, f32 w, f32 h, Rgba8 color = kRgbaWhite, f32 u0 = 0.0f,
                  f32 v0 = 0.0f, f32 u1 = 1.0f, f32 v1 = 1.0f, SamplerKind sampler = SamplerKind::LinearClamp);
// Arbitrary textured quad (positions and UVs in winding order 0-1-2-3).
void draw2d_quad(TextureHandle texture, const Vec2 positions[4], const Vec2 uvs[4], const Rgba8 colors[4],
                 SamplerKind sampler = SamplerKind::LinearClamp);

// Draws one line of text with its top at y. Returns the pen x after the
// text. flags: TEXT_COLOR_CODES (^0..^9), TEXT_SHADOW.
f32 draw2d_text(FontHandle font, f32 x, f32 y, std::string_view text, Rgba8 color, f32 scale = 1.0f,
                u32 flags = TEXT_COLOR_CODES);

// Submits everything recorded so far (the built-in stage calls this; call it
// yourself only to interleave 2D with later 3D work in the same frame, up to
// 4 times per frame). Must run inside the swapchain pass.
void draw2d_flush();

struct Draw2DStats {
    u32 quads = 0;
    u32 batches = 0;
    u32 flushes = 0;
    u32 dropped_quads = 0;  // over capacity
};
// Counters of the last completed frame.
Draw2DStats draw2d_stats();

inline constexpr u32 kDraw2DMaxQuads = 16384;   // per flush (u16 indices)
inline constexpr u32 kDraw2DMaxBatches = 2048;  // per flush

}  // namespace grim
