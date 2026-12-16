// The crosshair of both HUDs and of the settings preview (see cl_local.h):
// style, size, gap, thickness, colour and outline from archived cl_crosshair_*
// cvars (PROJECT_PLAN 13.3; MVP_PLAN M4). Sizes are HUD canvas units, so the
// crosshair follows the HUD scale. The defaults draw the crosshair of HUD v0.
#include "engine/core/cvar.h"
#include "engine/core/string_util.h"
#include "game/client/cl_local.h"

namespace game {

namespace {

grim::Cvar cl_crosshair_style("cl_crosshair_style", "0", grim::CVAR_ARCHIVE,
                              "Crosshair: 0 cross, 1 cross and dot, 2 dot, 3 T (no top arm)", 0.0f, 3.0f);
grim::Cvar cl_crosshair_size("cl_crosshair_size", "4", grim::CVAR_ARCHIVE, "Crosshair arm length (HUD units)", 1.0f,
                             16.0f);
grim::Cvar cl_crosshair_gap("cl_crosshair_gap", "2", grim::CVAR_ARCHIVE,
                            "Crosshair gap from the centre to the arms (HUD units)", 0.0f, 10.0f);
grim::Cvar cl_crosshair_thickness("cl_crosshair_thickness", "1", grim::CVAR_ARCHIVE,
                                  "Crosshair line thickness (HUD units)", 1.0f, 4.0f);
grim::Cvar cl_crosshair_color("cl_crosshair_color", "120 255 140", grim::CVAR_ARCHIVE,
                              "Crosshair colour \"r g b\" or \"r g b a\" (0..255)");
grim::Cvar cl_crosshair_outline("cl_crosshair_outline", "0", grim::CVAR_ARCHIVE,
                                "Black outline around the crosshair (1 HUD unit)", 0.0f, 1.0f);

constexpr grim::Rgba8 kDefaultColor = grim::rgba8(120, 255, 140, 230);

struct Rect {
    f32 x, y, w, h;
};

// The crosshair's rectangles (at most 5); returns how many.
u32 crosshair_rects(const Crosshair& c, f32 cx, f32 cy, Rect* out) {
    const f32 t = c.thickness;
    const f32 h = t * 0.5f;
    u32 n = 0;
    if (c.style != kCrosshairDot) {
        out[n++] = Rect{cx - c.gap - c.size, cy - h, c.size, t};                              // left
        out[n++] = Rect{cx + c.gap, cy - h, c.size, t};                                       // right
        if (c.style != kCrosshairT) out[n++] = Rect{cx - h, cy - c.gap - c.size, t, c.size};  // top
        out[n++] = Rect{cx - h, cy + c.gap, t, c.size};                                       // bottom
    }
    if (c.style == kCrosshairCrossDot || c.style == kCrosshairDot) out[n++] = Rect{cx - h, cy - h, t, t};
    return n;
}

}  // namespace

bool crosshair_parse_color(std::string_view text, grim::Rgba8* out) {
    u32 v[4] = {0, 0, 0, kDefaultColor.a};
    u32 n = 0;
    text = grim::trim(text);
    while (!text.empty()) {
        const usize end = grim::min(text.find(' '), text.size());
        if (n >= 4 || !grim::parse_u32(text.substr(0, end), &v[n]) || v[n] > 255u) return false;
        ++n;
        text = grim::trim(text.substr(end));
    }
    if (n < 3) return false;
    *out = grim::rgba8(static_cast<u8>(v[0]), static_cast<u8>(v[1]), static_cast<u8>(v[2]), static_cast<u8>(v[3]));
    return true;
}

Crosshair crosshair_from_cvars() {
    Crosshair c;
    c.style = static_cast<u8>(cl_crosshair_style.i());
    c.size = static_cast<f32>(cl_crosshair_size.i());
    c.gap = static_cast<f32>(cl_crosshair_gap.i());
    c.thickness = static_cast<f32>(cl_crosshair_thickness.i());
    if (!crosshair_parse_color(cl_crosshair_color.view(), &c.color)) c.color = kDefaultColor;
    c.outline = cl_crosshair_outline.b();
    return c;
}

void crosshair_draw(const Crosshair& c, f32 cx, f32 cy) {
    Rect rects[5];
    const u32 n = crosshair_rects(c, cx, cy, rects);
    // Every outline first, so no outline covers another arm.
    if (c.outline) {
        for (u32 i = 0; i < n; ++i) {
            const Rect& r = rects[i];
            grim::draw2d_rect(r.x - 1.0f, r.y - 1.0f, r.w + 2.0f, r.h + 2.0f, grim::rgba8(0, 0, 0, c.color.a));
        }
    }
    for (u32 i = 0; i < n; ++i) grim::draw2d_rect(rects[i].x, rects[i].y, rects[i].w, rects[i].h, c.color);
}

}  // namespace game
