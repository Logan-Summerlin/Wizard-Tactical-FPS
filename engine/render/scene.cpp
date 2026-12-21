// Scene binding, quality settings and lifetime of the model/effects family
// (see scene.h).
#include "engine/render/scene.h"

#include "engine/collision/collision.h"
#include "engine/core/log.h"
#include "engine/core/string_util.h"
#include "engine/render/draw2d.h"
#include "engine/render/font.h"
#include "engine/render/fx.h"
#include "engine/render/render.h"
#include "engine/render/scene_internal.h"
#include "engine/render/sprite.h"
#include "engine/render/sprite_batch.h"

namespace grim {

Cvar r_model_lighting("r_model_lighting", "-1", CVAR_ARCHIVE,
                      "Model lighting: -1 preset, 0 per-vertex, 1 per-pixel, 2 per-pixel + specular", -1.0f, 2.0f);
Cvar r_shadows("r_shadows", "-1", CVAR_ARCHIVE, "Character shadows: -1 preset, 0 blob, 1 planar", -1.0f, 1.0f);
Cvar r_drawshadows("r_drawshadows", "1", CVAR_ARCHIVE, "Character shadows: 0 off, 1 on (r_shadows picks the kind)",
                   0.0f, 1.0f);
Cvar r_model_dlights("r_model_dlights", "-1", CVAR_ARCHIVE,
                     "Dynamic lights per model when r_dlights_max does not exist (-1 = preset 2/4/6/8)", -1.0f, 8.0f);
Cvar r_particle_density("r_particle_density", "-1", CVAR_ARCHIVE,
                        "Cosmetic particle density: -1 preset (0.5 Classic/Low, 1 Medium/High), else 0..1", -1.0f,
                        1.0f);
Cvar r_decals("r_decals", "1", CVAR_ARCHIVE, "Decals (scorch marks): 0 off, 1 on", 0.0f, 1.0f);
Cvar r_decal_time("r_decal_time", "-1", CVAR_ARCHIVE, "Decal lifetime in seconds (-1 = preset 15/15/30/60)", -1.0f,
                  3600.0f);
Cvar r_model_lod_scale("r_model_lod_scale", "1", CVAR_ARCHIVE,
                       "Multiplies every model's LOD switch heights (above 1 = coarser LODs sooner)", 0.25f, 4.0f);
Cvar r_model_lod_bias("r_model_lod_bias", "0", CVAR_ARCHIVE,
                      "Model LOD steps added after the choice (Low preset: 1, never LOD 0)", 0.0f, 2.0f);
Cvar r_character_light_floor("r_character_light_floor", "0.45", CVAR_ARCHIVE,
                             "Least light of characters (MODEL_MIN_LIGHT), a fraction of full light", 0.0f, 1.0f);
Cvar r_character_rim("r_character_rim", "1", CVAR_ARCHIVE, "Strength of the characters' rim light (0 = off)", 0.0f,
                     2.0f);
Cvar r_character_rim_exponent("r_character_rim_exponent", "2", CVAR_ARCHIVE,
                              "Fresnel exponent of the rim light (higher = thinner edge)", 0.5f, 8.0f);
Cvar r_drawmodels("r_drawmodels", "1", CVAR_CHEAT, "Draw models (developer)", 0.0f, 1.0f);
Cvar r_draweffects("r_draweffects", "1", CVAR_CHEAT, "Draw sprites, particles, beams, trails and glows (developer)",
                   0.0f, 1.0f);
Cvar viewmodel_fov("viewmodel_fov", "68", CVAR_ARCHIVE, "Horizontal field of view of the first-person viewmodel", 54.0f,
                   110.0f);

namespace {

struct SceneState {
    bool initialized = false;
    const BspMap* map = nullptr;
    const CollisionWorld* collision = nullptr;
    u32 map_generation = 0;
    SceneStats current;
    SceneStats last;
    u64 stats_frame = ~0ull;
    RenderStageId overlay_stage = 0;
};

SceneState& ss() {
    static SceneState s;
    return s;
}

// r_speeds companion box: the family's own counters in the bottom-right
// corner (the core overlay owns the top-right corner).
void stage_overlay(const RenderFrame& frame, void* user) {
    GRIM_UNUSED(user);
    if (r_speeds.i() < 1) return;
    const SceneStats& st = scene_detail::stats();
    char lines[6][96];
    u32 n = 0;
    str_format(lines[n++], sizeof(lines[0]), "models %3u  draws %4u  tris %6u  props %3u  culled %3u", st.models,
               st.model_draws, st.model_tris, st.props, st.culled);
    str_format(lines[n++], sizeof(lines[0]), "fx %3u  sprites %4u  parts %4u/%4u  beams %3u  trails %3u", st.effects,
               st.sprites, st.particles, st.particles_alive, st.beams, st.trails);
    str_format(lines[n++], sizeof(lines[0]), "decals %3u  glows %3u  shadows %3u  dlights %2u", st.decals, st.glows,
               st.shadows, st.dlights);
    str_format(lines[n++], sizeof(lines[0]), "fxquads %5u  fxbatches %3u", st.quads, st.batches);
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
    const f32 y = static_cast<f32>(frame.height) - lh * static_cast<f32>(n) - pad * 2.0f;
    draw2d_rect(x - pad, y - pad * 0.5f, width + pad * 2.0f, lh * static_cast<f32>(n) + pad, rgba8(0, 0, 0, 170));
    for (u32 i = 0; i < n; ++i) {
        draw2d_text(font, x, y + lh * static_cast<f32>(i), lines[i], rgba8(200, 230, 255), scale, TEXT_NONE);
    }
}

}  // namespace

// ---------------------------------------------------------------------------
// Statistics
// ---------------------------------------------------------------------------

namespace scene_detail {

SceneStats& stats() {
    touch_frame();
    return ss().current;
}

void touch_frame() {
    SceneState& s = ss();
    const u64 frame = render_frame_index();
    if (s.stats_frame != frame) {
        s.last = s.current;
        s.current = SceneStats{};
        s.stats_frame = frame;
    }
}

}  // namespace scene_detail

const SceneStats& render_scene_stats() {
    scene_detail::touch_frame();
    return ss().last;
}

// ---------------------------------------------------------------------------
// Lifetime
// ---------------------------------------------------------------------------

bool render_scene_init() {
    SceneState& s = ss();
    if (s.initialized) return true;
    if (!render_initialized()) {
        log_error("render_scene_init: the render core is not initialised");
        return false;
    }
    bool ok = fx_batch::detail::init();
    ok = ok && scene_detail::models_init();
    ok = ok && scene_detail::particles_init();
    ok = ok && scene_detail::beams_init();
    ok = ok && scene_detail::trails_init();
    ok = ok && scene_detail::decals_init();
    ok = ok && scene_detail::glows_init();
    ok = ok && scene_detail::shadows_init();
    ok = ok && scene_detail::fx_init();
    if (!ok) {
        log_error("render_scene_init: cannot create the model/effects pipelines");
        s.initialized = true;  // let shutdown release whatever was created
        render_scene_shutdown();
        return false;
    }
    s.overlay_stage = render_register_stage("scene_rspeeds", kRenderStageDebugOverlay + 20, stage_overlay, nullptr);
    s.initialized = true;
    if (Status st = sprite_defs_load(); !st) log_warn("sprites: %s", st.error().message);
    if (Status st = fx_defs_load(); !st) log_warn("fx: %s", st.error().message);
    log_info("render: models and effects ready (%u sprites, %u effects)", sprite_def_count(), fx_def_count());
    return true;
}

void render_scene_shutdown() {
    SceneState& s = ss();
    if (!s.initialized) return;
    if (s.overlay_stage) render_unregister_stage(s.overlay_stage);
    s.overlay_stage = 0;
    scene_detail::fx_shutdown();
    fx_defs_clear();
    scene_detail::shadows_shutdown();
    scene_detail::glows_shutdown();
    scene_detail::decals_shutdown();
    scene_detail::trails_shutdown();
    scene_detail::beams_shutdown();
    scene_detail::particles_shutdown();
    scene_detail::models_shutdown();
    sprite_defs_clear();
    fx_batch::detail::shutdown();
    s.map = nullptr;
    s.collision = nullptr;
    s.initialized = false;
}

// ---------------------------------------------------------------------------
// Map binding
// ---------------------------------------------------------------------------

void render_scene_set_map(const BspMap* map, const CollisionWorld* collision) {
    SceneState& s = ss();
    s.map = (map && map->loaded()) ? map : nullptr;
    s.collision = (collision && collision->built()) ? collision : nullptr;
    ++s.map_generation;
    if (s.initialized) {
        scene_detail::decals_clear();
        scene_detail::glows_clear();
    }
}

const BspMap* render_scene_map() { return ss().map; }
const CollisionWorld* render_scene_collision() { return ss().collision; }
u32 render_scene_map_generation() { return ss().map_generation; }

LightSample render_scene_light_at(Vec3 p) {
    const BspMap* map = ss().map;
    if (!map || !map->has_light_grid() || !is_finite(p)) return kNeutralLightSample;
    return map->sample_light_grid(p);
}

SceneTrace render_scene_trace(Vec3 from, Vec3 to) {
    SceneTrace out;
    out.end_pos = to;
    const CollisionWorld* cw = ss().collision;
    if (!cw) return out;
    const TraceResult tr = cw->trace(from, to, Vec3(), Vec3(), gbsp::kMaskShot);
    out.fraction = tr.fraction;
    out.end_pos = tr.end_pos;
    out.normal = tr.normal;
    out.hit = tr.hit() || tr.all_solid;
    return out;
}

bool render_scene_visible(Vec3 from, Vec3 to) {
    const CollisionWorld* cw = ss().collision;
    if (!cw) return true;
    const TraceResult tr = cw->trace(from, to, Vec3(), Vec3(), gbsp::kMaskShot);
    return !tr.hit() && !tr.start_solid;
}

// ---------------------------------------------------------------------------
// Quality settings
// ---------------------------------------------------------------------------

ScenePreset render_scene_preset() {
    const Cvar* c = cvar_find("r_preset");
    if (!c) return ScenePreset::Medium;
    const std::string_view v = c->view();
    if (str_iequal(v, "classic") || str_equal(v, "0")) return ScenePreset::Classic;
    if (str_iequal(v, "low") || str_equal(v, "1")) return ScenePreset::Low;
    if (str_iequal(v, "high") || str_equal(v, "3")) return ScenePreset::High;
    return ScenePreset::Medium;
}

ModelLighting render_scene_model_lighting() {
    const i32 v = r_model_lighting.i();
    if (v >= 0) return static_cast<ModelLighting>(v > 2 ? 2 : v);
    switch (render_scene_preset()) {
        case ScenePreset::Classic:
        case ScenePreset::Low: return ModelLighting::PerVertex;
        case ScenePreset::Medium: return ModelLighting::PerPixel;
        case ScenePreset::High: return ModelLighting::PerPixelSpecular;
    }
    return ModelLighting::PerPixel;
}

ShadowMode render_scene_shadow_mode() {
    if (!r_drawshadows.b()) return ShadowMode::Off;
    const i32 v = r_shadows.i();
    if (v == 0) return ShadowMode::Blob;
    if (v >= 1) return ShadowMode::Planar;
    switch (render_scene_preset()) {
        case ScenePreset::Classic:
        case ScenePreset::Low: return ShadowMode::Blob;
        default: return ShadowMode::Planar;
    }
}

u32 render_scene_model_dlights() {
    i32 v = -1;
    if (const Cvar* c = cvar_find("r_dlights_max"); c && c->is_numeric()) v = c->i();
    if (v < 0) v = r_model_dlights.i();
    if (v < 0) {
        switch (render_scene_preset()) {
            case ScenePreset::Classic: v = 2; break;
            case ScenePreset::Low: v = 4; break;
            case ScenePreset::Medium: v = 6; break;
            case ScenePreset::High: v = 8; break;
        }
    }
    return static_cast<u32>(clamp(v, 0, static_cast<i32>(kMaxModelDlights)));
}

f32 render_scene_particle_density() {
    const f32 v = r_particle_density.f();
    if (v >= 0.0f) return clamp(v, 0.0f, 1.0f);
    switch (render_scene_preset()) {
        case ScenePreset::Classic:
        case ScenePreset::Low: return 0.5f;
        default: return 1.0f;
    }
}

f32 render_scene_decal_lifetime() {
    const f32 v = r_decal_time.f();
    if (v >= 0.0f) return v;
    switch (render_scene_preset()) {
        case ScenePreset::Classic:
        case ScenePreset::Low: return 15.0f;
        case ScenePreset::Medium: return 30.0f;
        case ScenePreset::High: return 60.0f;
    }
    return 30.0f;
}

}  // namespace grim
