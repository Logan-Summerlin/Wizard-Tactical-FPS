// r_speeds overlay (a Quake homage): frame time, sokol draw/bind counters, triangles, streamed bytes, effects counters,
// texture memory and (r_speeds 2) the CPU time of every render stage and profile counter and the GPU time of the stages. Drawn with the built-in font
// in the top-right corner.
#include "engine/core/profile.h"
#include "engine/core/string_util.h"
#include "engine/render/draw2d.h"
#include "engine/render/render.h"
#include "engine/render/render_internal.h"
#include "engine/render/texture.h"

namespace grim::render_detail {
namespace {

constexpr u32 kMaxLines = 80;
f64 g_avg_frame_ms = 0.0;

}  // namespace

void rspeeds_draw_overlay(const RenderFrame& frame) {
    const f64 dt_ms = static_cast<f64>(frame.dt) * 1000.0;
    g_avg_frame_ms = g_avg_frame_ms <= 0.0 ? dt_ms : g_avg_frame_ms + (dt_ms - g_avg_frame_ms) * 0.05;
    const RenderStats& st = render_stats_last();
    const Draw2DStats d2 = draw2d_stats();

    char lines[kMaxLines][96];
    u32 n = 0;
#define GRIM_RSPEEDS_LINE(...)                                                    \
    do {                                                                          \
        if (n < kMaxLines) str_format(lines[n++], sizeof(lines[0]), __VA_ARGS__); \
    } while (0)
    GRIM_RSPEEDS_LINE("%s", render_backend_name());
    GRIM_RSPEEDS_LINE("fps %6.1f  %6.2f ms  cpu %5.2f ms", g_avg_frame_ms > 0.0 ? 1000.0 / g_avg_frame_ms : 0.0,
                      g_avg_frame_ms, st.cpu_ms);
    GRIM_RSPEEDS_LINE("draws %4u  tris %7u  passes %u", st.draw_calls, st.triangles, st.passes);
    GRIM_RSPEEDS_LINE("pipes %4u  binds %4u  tex %4u  ubo %4u", st.pipeline_binds, st.bindings, st.texture_binds,
                      st.uniform_updates);
    GRIM_RSPEEDS_LINE("stream %6.1f KB  upload %7.1f KB", st.streamed_bytes / 1024.0, st.uploaded_bytes / 1024.0);
    GRIM_RSPEEDS_LINE("surfs %5u  dlights %3u  parts %5u", st.surfaces, st.dlights, st.particles);
    GRIM_RSPEEDS_LINE("textures %4u  %7.2f MB", texture_count(),
                      static_cast<f64>(texture_total_bytes()) / (1024.0 * 1024.0));
    GRIM_RSPEEDS_LINE("2d %5u quads  %3u batches", d2.quads, d2.batches);
    if (r_speeds.i() >= 2) {
        GRIM_RSPEEDS_LINE("-- cpu ms (last / avg) --");
        for (ProfileCounter* c = profile_counter_first(); c; c = c->next()) {
            if (c->last_calls() == 0 && c->average_ms() < 0.001) continue;
            GRIM_RSPEEDS_LINE("%-18.18s %6.3f %6.3f", c->name(), c->last_ms(), c->average_ms());
        }
        GRIM_RSPEEDS_LINE("-- gpu ms (all %.2f) --", st.gpu_ms);
        for (const RenderStageTime& t : render_gpu_times()) {
            if (t.ms >= 0.001) GRIM_RSPEEDS_LINE("%-18.18s %6.3f", t.name, t.ms);
        }
    }
#undef GRIM_RSPEEDS_LINE

    const f32 scale = frame.height >= 1000 ? 2.0f : 1.0f;
    const FontHandle font = font_builtin();
    const f32 lh = font_line_height(font, scale);
    f32 width = 0.0f;
    for (u32 i = 0; i < n; ++i) {
        const f32 w = font_text_width(font, lines[i], scale, TEXT_NONE);
        if (w > width) width = w;
    }
    draw2d_set_canvas_native();
    const f32 pad = 4.0f * scale;
    const f32 x = static_cast<f32>(frame.width) - width - pad * 3.0f;
    const f32 y = pad;
    draw2d_rect(x - pad, y - pad * 0.5f, width + pad * 2.0f, lh * static_cast<f32>(n) + pad, rgba8(0, 0, 0, 170));
    for (u32 i = 0; i < n; ++i) {
        const Rgba8 color = i == 0 ? rgba8(255, 200, 80) : rgba8(220, 230, 220);
        draw2d_text(font, x, y + lh * static_cast<f32>(i), lines[i], color, scale, TEXT_NONE);
    }
}

}  // namespace grim::render_detail
