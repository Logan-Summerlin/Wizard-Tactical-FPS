// Bootstrap test scene (see app_scene.h).
#include "apps/spellstrike/app_scene.h"

#include <cmath>
#include <cstring>
#include <initializer_list>

#include "engine/core/cvar.h"
#include "engine/core/fixed_array.h"
#include "engine/core/fixed_string.h"
#include "engine/core/log.h"
#include "engine/core/memory.h"
#include "engine/core/string_util.h"
#include "engine/fs/fs.h"
#include "engine/render/debug_draw.h"
#include "engine/render/draw2d.h"
#include "engine/render/render.h"
#include "engine/render/texture.h"
#include "engine/render/view.h"

namespace app {
namespace {

using namespace grim;

constexpr u32 kMaxSceneTextures = 48;

Cvar scene_textures("scene_textures", "1", CVAR_NONE, "Bootstrap scene: show the texture grid (0 = 3D reference only)",
                    0.0f, 1.0f);

struct SceneTexture {
    TextureHandle handle;
    FixedString<64> label;
};

struct SceneState {
    SceneFonts fonts;
    FixedArray<SceneTexture, kMaxSceneTextures> textures;
    u32 limit = 24;
};

SceneState& sc() {
    static SceneState s;
    return s;
}

// fs_list callback: collects "textures/<name>" stems (no extension, no dupes
// between .gtex and .png of the same name; the loader picks the best one).
void collect_texture(const char* path, void* user) {
    GRIM_UNUSED(user);
    SceneState& s = sc();
    if (s.textures.size() >= s.limit || s.textures.full()) return;
    std::string_view p(path);
    const usize dot = p.rfind('.');
    if (dot == std::string_view::npos) return;
    const std::string_view stem = p.substr(0, dot);
    // Skip tool textures and sub-directories (sky faces are loaded as cubes).
    const std::string_view name = stem.substr(stem.rfind('/') + 1);
    if (stem.substr(0, 9) != "textures/" || stem.find('/', 9) != std::string_view::npos) return;
    static const char* const kSkip[] = {"clip", "skip", "hint", "trigger", "origin", "nodraw", "_preview_sheet"};
    for (const char* skip : kSkip) {
        if (name == skip) return;
    }
    for (const SceneTexture& t : s.textures) {
        if (t.label.view() == name) return;
    }
    SceneTexture t;
    t.handle = texture_load(stem);
    t.label.assign(name);
    s.textures.push_back(t);
}

}  // namespace

void scene_init(const SceneFonts& fonts, u32 max_textures) {
    SceneState& s = sc();
    s.fonts = fonts;
    s.limit = max_textures < kMaxSceneTextures ? max_textures : kMaxSceneTextures;
    s.textures.clear();
    fs_list("textures", "gtex", collect_texture, nullptr);
    fs_list("textures", "png", collect_texture, nullptr);
    // Cube maps cannot be shown by the 2D shader; load them to exercise the
    // loader (compiled .gtex cube first, then the six source faces).
    for (const char* cube : {"textures/sky/sky_dusk", "textures/test_cube"}) {
        // test_cube is an optional developer asset (absent from the shipping content).
        const TextureHandle h = texture_load(cube, TEX_CUBEMAP | TEX_OPTIONAL);
        if (const TextureInfo* info = texture_info(h)) {
            log_info("scene: cube map %s: %dx%d, %d mips, %zu KiB", cube, info->width, info->height, info->mip_count,
                     info->gpu_bytes / 1024);
        }
        texture_release(h);
    }
    if (s.textures.empty()) {
        // Nothing in the VFS: show the missing-texture checker on purpose.
        SceneTexture t;
        t.handle = texture_load("textures/does_not_exist");
        t.label.assign("(no textures)");
        s.textures.push_back(t);
    }
}

void scene_shutdown() {
    for (SceneTexture& t : sc().textures) texture_release(t.handle);
    sc().textures.clear();
}

namespace {

// Reference 3D scene behind the 2D: an orbiting camera over a grid, the
// engine axes (+X red forward, +Y green left, +Z blue up) and a few boxes.
// It validates the view/projection conventions and depth testing on the GPU.
void scene_draw_3d(i32 width, i32 height, f64 time) {
    RenderView view;
    const f32 yaw = static_cast<f32>(std::fmod(time * 12.0, 360.0));  // degrees, slow orbit
    const f32 rad = yaw * kDegToRad;
    view.origin = Vec3(-std::cos(rad) * 420.0f, -std::sin(rad) * 420.0f, 220.0f);
    view.angles = vec_to_angles(Vec3(0.0f, 0.0f, 40.0f) - view.origin);
    view.fov_x_deg = render_fov_x(90.0f, static_cast<f32>(width) / static_cast<f32>(height));
    render_set_view(view);

    debug_grid(Vec3(0.0f, 0.0f, 0.0f), 512.0f, 64.0f, rgba8(70, 64, 96, 255));
    debug_axes(Vec3(0.0f, 0.0f, 0.5f), 128.0f);
    // Player-sized box (32 x 32 x 72) at the origin, crate-sized boxes around.
    debug_box(Bounds(Vec3(-16.0f, -16.0f, 0.0f), Vec3(16.0f, 16.0f, 72.0f)), rgba8(255, 200, 60));
    for (int i = 0; i < 6; ++i) {
        const f32 a = static_cast<f32>(i) * (kPi / 3.0f);
        const Vec3 c(std::cos(a) * 220.0f, std::sin(a) * 220.0f, 0.0f);
        debug_box(Bounds(c - Vec3(24.0f, 24.0f, 0.0f), c + Vec3(24.0f, 24.0f, 48.0f + 16.0f * static_cast<f32>(i))),
                  rgba8(120, 200, 255));
    }
    debug_circle(Vec3(0.0f, 0.0f, 1.0f), Vec3(0.0f, 0.0f, 1.0f), 300.0f, rgba8(226, 150, 52), 64);
    // Always-on-top marker over the origin box.
    debug_cross(Vec3(0.0f, 0.0f, 96.0f), 12.0f, rgba8(255, 255, 255), DEBUG_NO_DEPTH);
}

}  // namespace

void scene_draw(i32 width, i32 height, f64 time, f64 frame_ms) {
    SceneState& s = sc();
    if (width <= 0 || height <= 0) return;
    scene_draw_3d(width, height, time);
    const FontHandle ui = s.fonts.ui;
    const f32 us = s.fonts.ui_scale;
    const f32 lh = font_line_height(ui, us);
    draw2d_set_canvas_native();

    // Header.
    char line[256];
    draw2d_rect_gradient(0.0f, 0.0f, static_cast<f32>(width), lh * 3.5f, rgba8(30, 22, 44, 230),
                         rgba8(12, 10, 18, 200));
    draw2d_text(ui, 12.0f, 6.0f, "^8SPELLSTRIKE^7  bootstrap client  ^9(Grimoire / sokol_gfx)", kRgbaWhite, us,
                TEXT_COLOR_CODES | TEXT_SHADOW);
    str_format(line, sizeof(line), "%s", render_description());
    draw2d_text(ui, 12.0f, 6.0f + lh, line, rgba8(170, 210, 255), us, TEXT_NONE);
    str_format(line, sizeof(line), "%dx%d  %.2f ms  %.0f fps  |  textures %u (%.1f MB)  |  heap %.1f MB  |  ` console",
               width, height, frame_ms, frame_ms > 0.0 ? 1000.0 / frame_ms : 0.0, texture_count(),
               static_cast<f64>(texture_total_bytes()) / (1024.0 * 1024.0),
               static_cast<f64>(mem_total_current()) / (1024.0 * 1024.0));
    draw2d_text(ui, 12.0f, 6.0f + lh * 2.0f, line, rgba8(200, 200, 190), us, TEXT_NONE);

    // Texture grid.
    const f32 top = lh * 3.5f + 12.0f;
    const f32 tile = std::floor(std::fmin(128.0f, std::fmax(48.0f, static_cast<f32>(height) / 6.0f)));
    const f32 gap = 10.0f;
    const f32 cell_h = tile + lh + gap;
    const i32 cols = static_cast<i32>((static_cast<f32>(width) - gap) / (tile + gap));
    i32 i = 0;
    for (const SceneTexture& t : s.textures) {
        if (!scene_textures.b()) break;
        const i32 col = cols > 0 ? i % cols : 0;
        const i32 row = cols > 0 ? i / cols : i;
        const f32 x = gap + static_cast<f32>(col) * (tile + gap);
        const f32 y = top + static_cast<f32>(row) * cell_h;
        if (y + tile > static_cast<f32>(height) - 140.0f) break;
        draw2d_rect(x - 2.0f, y - 2.0f, tile + 4.0f, tile + 4.0f, rgba8(0, 0, 0, 200));
        draw2d_image(t.handle, x, y, tile, tile, kRgbaWhite, 0.0f, 0.0f, 1.0f, 1.0f, SamplerKind::World);
        draw2d_text(ui, x, y + tile + 2.0f, t.label.view(), rgba8(220, 220, 210), us * 0.75f >= 1.0f ? us * 0.75f : us,
                    TEXT_NONE);
        ++i;
    }

    // Primitive test strip (animated so a frozen frame is obvious).
    const f32 strip_y = static_cast<f32>(height) - 130.0f;
    const f32 phase = static_cast<f32>(std::fmod(time, 6.283185307179586));
    for (i32 k = 0; k < 16; ++k) {
        const f32 a = phase + static_cast<f32>(k) * 0.3926991f;
        const f32 cx = static_cast<f32>(width) - 60.0f;
        const f32 cy = strip_y + 20.0f;
        draw2d_line(cx, cy, cx + std::cos(a) * 26.0f, cy + std::sin(a) * 26.0f, 2.0f,
                    rgba8(static_cast<u8>(128 + k * 8), static_cast<u8>(60 + k * 10), 220, 220));
    }
    draw2d_rect_outline(static_cast<f32>(width) - 100.0f, strip_y - 20.0f, 80.0f, 80.0f, 2.0f, rgba8(226, 150, 52));
    draw2d_set_blend(Blend2D::Additive);
    draw2d_rect(static_cast<f32>(width) - 160.0f, strip_y, 40.0f, 40.0f, rgba8(80, 40, 160, 200));
    draw2d_set_blend(Blend2D::Alpha);

    // Classic HUD sample on the integer-scaled 640x480 canvas.
    draw2d_set_canvas(640, 480, Draw2DMode::IntegerScaled);
    const Vec2 canvas = draw2d_canvas_size();
    const f32 hy = canvas.y - 22.0f;
    draw2d_rect(6.0f, hy - 4.0f, 200.0f, 18.0f, rgba8(0, 0, 0, 140));
    draw2d_text(s.fonts.classic, 10.0f, hy, "HP 100  WARD 85", rgba8(255, 190, 60), 1.0f, TEXT_NONE);
    draw2d_text(s.fonts.classic, canvas.x - 110.0f, hy, "27 / 90", rgba8(255, 190, 60), 1.0f, TEXT_NONE);
    draw2d_set_canvas_native();
}

}  // namespace app
