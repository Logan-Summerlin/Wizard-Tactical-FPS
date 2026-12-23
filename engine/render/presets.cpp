// Graphics presets (see presets.h).
#include "engine/render/presets.h"

#include "engine/core/log.h"
#include "engine/core/string_util.h"

namespace grim {

namespace {
void on_preset_change(Cvar& cvar);
}  // namespace

Cvar r_preset("r_preset", "medium", CVAR_NONE,
              "Graphics preset: classic | low | medium | high | auto (sets the PROJECT_PLAN 6.10 cvars)");
Cvar r_detail("r_detail", "1", CVAR_ARCHIVE, "Detail textures on world surfaces (Medium preset and up)", 0.0f, 1.0f);
Cvar r_dlights_max("r_dlights_max", "6", CVAR_ARCHIVE, "Dynamic lights per surface batch (2/4/6/8 by preset)", 0.0f,
                   8.0f);

namespace {

struct PresetRow {
    const char* cvar;
    const char* values[static_cast<int>(GraphicsPreset::Count)];
};

// PROJECT_PLAN 6.10. Cvars owned by modules that do not exist yet are only
// set when registered.
constexpr PresetRow kRows[] = {
    {"r_texture_filter", {"nearest", "bilinear", "trilinear", "trilinear"}},
    {"r_anisotropy", {"1", "1", "1", "16"}},
    {"r_lightmap_filter", {"0", "1", "1", "1"}},
    {"r_detail", {"0", "0", "1", "1"}},
    {"r_dlights_max", {"2", "4", "6", "8"}},
    {"r_msaa", {"0", "0", "2", "4"}},
    {"r_max_texture_size", {"128", "256", "512", "0"}},
    {"r_sky_size", {"256", "256", "0", "0"}},
    {"r_model_lod_bias", {"1", "1", "0", "0"}},
    {"r_model_lighting", {"0", "0", "1", "2"}},
    {"r_env_reflections", {"0", "0", "1", "1"}},
    {"r_normal_maps", {"0", "0", "0", "1"}},
    {"r_shadows", {"0", "0", "1", "1"}},
    {"r_particle_density", {"0.5", "0.5", "1", "1"}},
    {"r_soft_particles", {"0", "0", "1", "1"}},
    {"r_glow", {"0", "0", "0", "1"}},
    {"r_palette_mode", {"1", "0", "0", "0"}},
};

constexpr const char* kNames[] = {"classic", "low", "medium", "high"};

void on_preset_change(Cvar& cvar) {
    GraphicsPreset p;
    if (!preset_from_name(cvar.view(), &p)) {
        log_warn("r_preset: unknown preset '%s' (classic, low, medium, high, auto)", cvar.str());
        return;
    }
    preset_apply(p);
    if (str_iequal(cvar.view(), "auto")) log_info("r_preset auto -> %s", preset_name(p));
}

// Installs the change hook during static initialisation of this file (before
// any config runs). presets_init() references this object, so the linker
// keeps the translation unit.
struct PresetHook {
    PresetHook() { r_preset.set_on_change(on_preset_change); }
};
PresetHook g_preset_hook;

}  // namespace

void presets_init() { r_preset.set_on_change(on_preset_change); }

bool preset_from_name(std::string_view name, GraphicsPreset* out) {
    const std::string_view n = trim(name);
    if (str_iequal(n, "auto")) {
        // Hardware detection is future work (hardware lab, PROJECT_PLAN 18.2).
        *out = GraphicsPreset::Medium;
        return true;
    }
    for (int i = 0; i < static_cast<int>(GraphicsPreset::Count); ++i) {
        if (str_iequal(n, kNames[i])) {
            *out = static_cast<GraphicsPreset>(i);
            return true;
        }
    }
    i32 v = -1;
    if (parse_i32(n, &v) && v >= 0 && v < static_cast<i32>(GraphicsPreset::Count)) {
        *out = static_cast<GraphicsPreset>(v);
        return true;
    }
    return false;
}

const char* preset_name(GraphicsPreset preset) {
    const int i = static_cast<int>(preset);
    return (i >= 0 && i < static_cast<int>(GraphicsPreset::Count)) ? kNames[i] : "?";
}

void preset_apply(GraphicsPreset preset) {
    const int i = static_cast<int>(preset);
    if (i < 0 || i >= static_cast<int>(GraphicsPreset::Count)) return;
    u32 applied = 0;
    for (const PresetRow& row : kRows) {
        Cvar* c = cvar_find(row.cvar);
        // Skip names nobody registered (user-created cvars from configs are
        // set too: a later module may read them by name).
        if (!c) continue;
        c->set(row.values[i]);
        ++applied;
    }
    log_debug("r_preset %s: %u cvars set", kNames[i], applied);
}

bool preset_matching(GraphicsPreset* out) {
    for (int i = 0; i < static_cast<int>(GraphicsPreset::Count); ++i) {
        bool all = true;
        for (const PresetRow& row : kRows) {
            const Cvar* c = cvar_find(row.cvar);
            if (!c) continue;
            // Numeric cvars compare by value ("1" and "1.0" are the same setting).
            f32 want = 0.0f;
            const bool same = c->is_numeric() && parse_f32(row.values[i], &want) ? c->f() == want
                                                                                 : str_iequal(c->view(), row.values[i]);
            if (!same) {
                all = false;
                break;
            }
        }
        if (all) {
            *out = static_cast<GraphicsPreset>(i);
            return true;
        }
    }
    return false;
}

}  // namespace grim
