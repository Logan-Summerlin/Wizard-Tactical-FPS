// World fog settings and shader packing (see fog.h).
#include "engine/render/fog.h"

#include <cstring>

#include "engine/bsp/bsp_map.h"
#include "engine/bsp/entity_list.h"
#include "engine/core/log.h"
#include "engine/core/string_util.h"

namespace grim {

bool fog_parse_color(std::string_view text, Vec3* out) {
    f32 c[3] = {};
    u32 n = 0;
    usize i = 0;
    while (i < text.size() && n < 3) {
        while (i < text.size() && is_space_ascii(text[i])) ++i;
        usize j = i;
        while (j < text.size() && !is_space_ascii(text[j])) ++j;
        if (j == i) break;
        if (!parse_f32(text.substr(i, j - i), &c[n])) return false;
        ++n;
        i = j;
    }
    if (n != 3) return false;
    const bool unit = c[0] <= 1.0f && c[1] <= 1.0f && c[2] <= 1.0f;
    const f32 s = unit ? 1.0f : 1.0f / 255.0f;
    *out = Vec3(clamp(c[0] * s, 0.0f, 1.0f), clamp(c[1] * s, 0.0f, 1.0f), clamp(c[2] * s, 0.0f, 1.0f));
    return true;
}

namespace {

bool read_linear_fog(const EntityList& ents, u32 e, WorldFog* out) {
    if (!ents.has(e, "fog_end") && !ents.has(e, "fog_color")) return false;
    Vec3 color(48.0f / 255.0f, 52.0f / 255.0f, 72.0f / 255.0f);
    if (ents.has(e, "fog_color")) fog_parse_color(ents.value(e, "fog_color"), &color);
    const f32 start = ents.value_f32(e, "fog_start", 1536.0f);
    const f32 end = ents.value_f32(e, "fog_end", 6000.0f);
    if (!(end > start) || !is_finite(start) || !is_finite(end) || end <= 0.0f) {
        log_warn("world: fog_start %g / fog_end %g ignored (need end > start >= 0)", static_cast<f64>(start),
                 static_cast<f64>(end));
        return false;
    }
    out->linear = true;
    out->color = color;
    out->start = start > 0.0f ? start : 0.0f;
    out->end = end;
    out->max_opacity = 1.0f;
    return true;
}

}  // namespace

void fog_parse(const EntityList& entities, const BspMap* map, WorldFog* out) {
    *out = WorldFog{};
    // Linear fog: worldspawn first, then info_map_params.
    const i32 world = entities.find_first("worldspawn");
    if (!(world >= 0 && read_linear_fog(entities, static_cast<u32>(world), out))) {
        const i32 params = entities.find_first("info_map_params");
        if (params >= 0) read_linear_fog(entities, static_cast<u32>(params), out);
    }
    for (u32 e = 0; e < entities.count(); ++e) {
        const std::string_view cls = entities.classname(e);
        if (cls == "env_fog_plane") {
            if (out->planes.full()) {
                log_warn("world: more than %u env_fog_plane entities; extra ones ignored", kMaxFogPlanes);
                continue;
            }
            FogPlane p;
            const Vec3 o = entities.origin(e);
            const f32 height = entities.value_f32(e, "fog_height", 48.0f);
            p.center = Vec2(o.x, o.y);
            p.top = o.z;
            p.bottom = o.z - (height > 1.0f ? height : 1.0f);
            p.density = clamp(entities.value_f32(e, "fog_density", 0.01f), 0.0f, 10.0f);
            p.radius = clamp(entities.value_f32(e, "radius", 0.0f), 0.0f, 1e6f);
            p.max_opacity = clamp(entities.value_f32(e, "fog_max", 1.0f), 0.0f, 1.0f);
            if (entities.has(e, "fog_color")) fog_parse_color(entities.value(e, "fog_color"), &p.color);
            out->planes.push_back(p);
        } else if (cls == "env_fog_volume") {
            if (!map) continue;
            const i32 model = entities.model_index(e);
            if (model <= 0 || static_cast<u32>(model) >= map->model_count()) continue;
            if (out->volumes.full()) {
                log_warn("world: more than %u env_fog_volume entities; extra ones ignored", kMaxFogVolumes);
                continue;
            }
            FogVolume v;
            v.bounds = map->model_bounds(static_cast<u32>(model));
            if (v.bounds.empty()) continue;
            v.model = static_cast<u32>(model);
            v.density = clamp(entities.value_f32(e, "fog_density", 0.002f), 0.0f, 10.0f);
            v.max_opacity = clamp(entities.value_f32(e, "fog_max", 0.85f), 0.0f, 1.0f);
            if (entities.has(e, "fog_color")) fog_parse_color(entities.value(e, "fog_color"), &v.color);
            out->volumes.push_back(v);
        }
    }
}

void fog_pack(const WorldFog& fog, Vec3 eye, bool enabled, FogShaderBlock* out) {
    std::memset(out, 0, sizeof(*out));
    out->eye[0] = eye.x;
    out->eye[1] = eye.y;
    out->eye[2] = eye.z;
    if (!enabled) return;
    if (fog.linear) {
        out->eye[3] = 1.0f;
        out->fog_color[0] = fog.color.x;
        out->fog_color[1] = fog.color.y;
        out->fog_color[2] = fog.color.z;
        out->fog_color[3] = fog.max_opacity;
        out->fog_range[0] = fog.start;
        out->fog_range[1] = fog.end > fog.start ? 1.0f / (fog.end - fog.start) : 0.0f;
    }
    out->fog_range[2] = static_cast<f32>(fog.planes.size());
    out->fog_range[3] = static_cast<f32>(fog.volumes.size());
    for (u32 i = 0; i < fog.planes.size(); ++i) {
        const FogPlane& p = fog.planes[i];
        out->fog_plane[i][0] = p.center.x;
        out->fog_plane[i][1] = p.center.y;
        out->fog_plane[i][2] = p.top;
        out->fog_plane[i][3] = p.bottom;
        out->fog_plane_p[i][0] = p.density;
        out->fog_plane_p[i][1] = p.radius;
        out->fog_plane_p[i][2] = p.max_opacity;
        out->fog_plane_c[i][0] = p.color.x;
        out->fog_plane_c[i][1] = p.color.y;
        out->fog_plane_c[i][2] = p.color.z;
    }
    for (u32 i = 0; i < fog.volumes.size(); ++i) {
        const FogVolume& v = fog.volumes[i];
        out->fog_vol_min[i][0] = v.bounds.mins.x;
        out->fog_vol_min[i][1] = v.bounds.mins.y;
        out->fog_vol_min[i][2] = v.bounds.mins.z;
        out->fog_vol_min[i][3] = v.density;
        out->fog_vol_max[i][0] = v.bounds.maxs.x;
        out->fog_vol_max[i][1] = v.bounds.maxs.y;
        out->fog_vol_max[i][2] = v.bounds.maxs.z;
        out->fog_vol_max[i][3] = v.max_opacity;
        out->fog_vol_c[i][0] = v.color.x;
        out->fog_vol_c[i][1] = v.color.y;
        out->fog_vol_c[i][2] = v.color.z;
    }
}

}  // namespace grim
