// Dynamic lights and light styles (see lights.h).
#include "engine/render/lights.h"

#include <cmath>
#include <cstring>

#include "engine/core/gdf.h"
#include "engine/core/log.h"
#include "engine/fs/fs.h"
#include "engine/render/render.h"

namespace grim {

namespace {

struct LightStyle {
    char pattern[kMaxLightStyleLength + 1] = {'m', 0};
    u32 length = 1;
};

struct LightsState {
    DynamicLight dlights[kMaxDynamicLights];
    u32 dlight_count = 0;

    LightStyle styles[kMaxLightStyles];
    f32 rate_hz = 10.0f;
    bool time_set = false;
    f64 time = 0.0;
    i64 last_step = -1;
    u64 style_frame = 1;
};

LightsState& ls() {
    static LightsState s;
    return s;
}

void note_style_change() { ++ls().style_frame; }

void update_step() {
    LightsState& s = ls();
    const f64 t = s.time > 0.0 ? s.time : 0.0;
    const i64 step = static_cast<i64>(std::floor(t * static_cast<f64>(s.rate_hz)));
    if (step != s.last_step) {
        s.last_step = step;
        note_style_change();
    }
}

}  // namespace

bool render_add_dlight(const DynamicLight& light) {
    LightsState& s = ls();
    if (!(light.radius > 0.0f)) return true;
    if (light.color.x <= 0.0f && light.color.y <= 0.0f && light.color.z <= 0.0f) return true;
    if (s.dlight_count >= kMaxDynamicLights) return false;
    s.dlights[s.dlight_count++] = light;
    return true;
}

u32 render_dlight_count() { return ls().dlight_count; }
const DynamicLight* render_dlights() { return ls().dlights; }

void render_lightstyles_reset() {
    LightsState& s = ls();
    for (LightStyle& st : s.styles) st = LightStyle{};
    s.rate_hz = 10.0f;
    note_style_change();
}

void render_set_lightstyle(u32 style, std::string_view pattern) {
    if (style >= kMaxLightStyles) return;
    LightStyle& st = ls().styles[style];
    const usize n = pattern.size() < kMaxLightStyleLength ? pattern.size() : kMaxLightStyleLength;
    for (usize i = 0; i < n; ++i) {
        const char c = pattern[i];
        st.pattern[i] = (c >= 'a' && c <= 'z') ? c : 'm';
    }
    st.pattern[n] = 0;
    st.length = static_cast<u32>(n);
    note_style_change();
}

std::string_view render_lightstyle_pattern(u32 style) {
    if (style >= kMaxLightStyles) return {};
    const LightStyle& st = ls().styles[style];
    return std::string_view(st.pattern, st.length);
}

Status render_lightstyles_load(std::string_view gdf_path) {
    auto text = fs_read_text(gdf_path, MemTag::Temp);
    if (!text) return error_with_context(text.error(), "lightstyles");
    GdfDocument doc(MemTag::Temp);
    GRIM_TRY(gdf_parse(text.value().text(), "lightstyles.gdf", doc));
    LightsState& s = ls();
    u32 loaded = 0;
    for (const GdfNode& node : doc.root().children()) {
        if (node.key == "lightstyle_settings") {
            for (const GdfNode& c : node.children()) {
                if (c.key != "rate_hz") gdf_warn_unknown_key("lightstyles.gdf", c, "lightstyle_settings");
            }
            const f32 rate = node.get_f32("rate_hz", s.rate_hz);
            if (rate > 0.0f && rate <= 1000.0f) s.rate_hz = rate;
        } else if (node.key == "lightstyle") {
            for (const GdfNode& c : node.children()) {
                if (c.key != "pattern" && c.key != "name") gdf_warn_unknown_key("lightstyles.gdf", c, "lightstyle");
            }
            const i32 index = node.value_i32(0, -1);
            if (index < 0 || index >= static_cast<i32>(kMaxLightStyles)) {
                log_warn("lightstyles: style index out of range at line %u", node.line);
                continue;
            }
            render_set_lightstyle(static_cast<u32>(index), node.get_str("pattern", "m"));
            ++loaded;
        }
    }
    note_style_change();
    log_debug("lightstyles: %u styles loaded from %.*s", loaded, static_cast<int>(gdf_path.size()), gdf_path.data());
    return {};
}

void render_set_lightstyle_time(f64 seconds) {
    LightsState& s = ls();
    s.time_set = true;
    f64 frozen = 0.0;
    s.time = render_time_frozen(&frozen) ? frozen : seconds;  // r_fixed_time pins every render clock
    update_step();
}

f64 render_lightstyle_time() { return ls().time; }

f32 render_lightstyle_value(u32 style) {
    LightsState& s = ls();
    if (style >= kMaxLightStyles) return 1.0f;
    const LightStyle& st = s.styles[style];
    if (st.length == 0) return 1.0f;
    const f64 t = s.time > 0.0 ? s.time : 0.0;
    const i64 step = static_cast<i64>(std::floor(t * static_cast<f64>(s.rate_hz)));
    const char c = st.pattern[static_cast<u64>(step) % st.length];
    return static_cast<f32>(c - 'a') / 12.0f;
}

u64 render_lightstyle_frame() { return ls().style_frame; }

void lights_begin_frame(f64 frame_time) {
    LightsState& s = ls();
    s.dlight_count = 0;
    // frame_time is r_fixed_time while the render clock is frozen, which
    // also wins over a time set by the game.
    if (!s.time_set || render_time_frozen(nullptr)) s.time = frame_time;
    update_step();
}

}  // namespace grim
