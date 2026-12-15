// Materials of the loaded world (see material.h).
#include "engine/render/material.h"

#include <cmath>

#include "engine/bsp/bsp_map.h"
#include "engine/core/array.h"
#include "engine/core/fixed_string.h"
#include "engine/core/gdf.h"
#include "engine/core/log.h"
#include "engine/core/string_util.h"
#include "engine/fs/fs.h"
#include "engine/formats/gbsp.h"

namespace grim {
namespace {

struct MaterialState {
    MaterialLibrary library{MemTag::Map};
    Array<WorldMaterial> materials{MemTag::Map};
    FixedString<32> surfaces[kMaxSurfaceTypes];
    u32 surface_count = 0;
    bool surfaces_from_gdf = false;
};

MaterialState& ms() {
    static MaterialState s;
    return s;
}

u32 intern_surface(std::string_view name) {
    MaterialState& s = ms();
    for (u32 i = 0; i < s.surface_count; ++i) {
        if (s.surfaces[i].view() == name) return i;
    }
    if (s.surface_count >= kMaxSurfaceTypes) {
        log_warn("materials: more than %u surface types; '%.*s' maps to '%s'", kMaxSurfaceTypes,
                 static_cast<int>(name.size()), name.data(), s.surfaces[0].c_str());
        return 0;
    }
    s.surfaces[s.surface_count].assign(name);
    return s.surface_count++;
}

// Surface ids follow surfaces.gdf order, so they are stable across maps.
void load_surface_table() {
    MaterialState& s = ms();
    if (s.surfaces_from_gdf) return;
    s.surface_count = 0;
    intern_surface("stone");  // id 0: the fallback for solid world materials
    auto text = fs_read_text("defs/surfaces.gdf", MemTag::Temp);
    if (!text) return;
    GdfDocument doc(MemTag::Temp);
    if (Status st = gdf_parse(text.value().text(), "surfaces.gdf", doc); !st) {
        log_warn("materials: %s", st.error().message);
        return;
    }
    for (const GdfNode& node : doc.root().children()) {
        if (node.key == "surface" && !node.value(0).empty()) intern_surface(node.value(0));
    }
    s.surfaces_from_gdf = true;
}

void load_library() {
    MaterialState& s = ms();
    s.library.clear();
    auto text = fs_read_text("defs/materials.gdf", MemTag::Temp);
    if (!text) {
        if (text.error().code != ErrorCode::NotFound) log_warn("materials: %s", text.error().message);
        return;
    }
    if (Status st = s.library.parse(text.value().text(), "materials.gdf"); !st) {
        log_warn("materials: %s (name rules only)", st.error().message);
    }
}

void load_textures(WorldMaterial& m, std::string_view name) {
    const u32 flags = m.desc.flags;
    // Sky (cube map drawn by the sky stage) and nodraw materials need no albedo.
    if (flags & (gbsp::kMatSky | gbsp::kMatNoDraw)) {
        m.frames[0] = texture_white();
        m.frame_count = 1;
        return;
    }
    m.frames[0] = texture_load(m.desc.albedo.view());
    m.frame_count = 1;
    if (const TextureInfo* info = texture_info(m.frames[0])) m.albedo_missing = info->placeholder;

    // '+N' sequences: load every frame +0..+9 present (contiguous from +0).
    // Only for albedos that follow the name rule (an explicit GDF albedo is
    // a single texture).
    FixedString<128> default_albedo;
    material_default_albedo(name, &default_albedo);
    if (m.desc.anim_frame >= 0 && m.desc.albedo.view() == default_albedo.view()) {
        FixedString<64> frame_name;
        TextureHandle seq[kMaxMaterialFrames];
        u32 count = 0;
        i32 own = -1;
        for (u32 f = 0; f < kMaxMaterialFrames; ++f) {
            if (!material_anim_frame_name(name, f, &frame_name)) break;
            FixedString<128> path;
            material_default_albedo(frame_name.view(), &path);
            if (static_cast<i32>(f) == m.desc.anim_frame) {
                own = static_cast<i32>(count);
                texture_load(path.view());  // one reference per slot (released in unload)
                seq[count++] = m.frames[0];
                continue;
            }
            const TextureHandle h = texture_load(path.view(), TEX_NO_PLACEHOLDER);
            if (!h.valid()) break;
            seq[count++] = h;
        }
        if (own >= 0 && count > 1) {
            texture_release(m.frames[0]);  // seq holds its own reference
            for (u32 i = 0; i < count; ++i) m.frames[i] = seq[i];
            m.frame_count = count;
            m.frame_base = static_cast<u32>(own);
        } else {
            for (u32 i = 0; i < count; ++i) texture_release(seq[i]);
        }
    }
    if (!m.desc.detail.empty() && m.desc.detail_scale > 0.0f) {
        m.detail = texture_load(m.desc.detail.view(), TEX_LINEAR_DATA | TEX_NO_PLACEHOLDER);
        if (!m.detail.valid()) {
            log_warn("materials: detail texture '%s' of '%.*s' not found", m.desc.detail.c_str(),
                     static_cast<int>(name.size()), name.data());
        }
    }
}

}  // namespace

Status materials_load(const BspMap& map) {
    materials_unload();
    MaterialState& s = ms();
    load_surface_table();
    load_library();
    const auto mats = map.materials();
    s.materials.resize(mats.size());
    u32 missing = 0;
    for (u32 i = 0; i < mats.size(); ++i) {
        const gbsp::Material& gm = mats[i];
        usize len = 0;
        while (len < sizeof(gm.name) && gm.name[len]) ++len;
        const std::string_view name(gm.name, len);
        WorldMaterial& m = s.materials[i];
        material_resolve(&s.library, name, gm.flags, &m.desc);
        m.surface = intern_surface(m.desc.surface.view());
        load_textures(m, name);
        if (m.albedo_missing) ++missing;
    }
    log_info("world: %zu materials (%u from materials.gdf, %u missing textures), %u surface types", mats.size(),
             [&] {
                 u32 n = 0;
                 for (const WorldMaterial& m : s.materials) n += m.desc.from_gdf ? 1u : 0u;
                 return n;
             }(),
             missing, s.surface_count);
    return {};
}

void materials_unload() {
    MaterialState& s = ms();
    for (WorldMaterial& m : s.materials) {
        for (u32 f = 0; f < m.frame_count; ++f) texture_release(m.frames[f]);
        if (m.detail.valid()) texture_release(m.detail);
    }
    s.materials.clear();
}

u32 material_count() { return static_cast<u32>(ms().materials.size()); }

const WorldMaterial* material_get(u32 index) {
    MaterialState& s = ms();
    return index < s.materials.size() ? &s.materials[index] : nullptr;
}

u32 material_flags(u32 index) {
    const WorldMaterial* m = material_get(index);
    return m ? m->desc.flags : 0u;
}

TextureHandle material_albedo(u32 index, f64 time) {
    const WorldMaterial* m = material_get(index);
    if (!m) return texture_placeholder();
    if (m->frame_count <= 1) return m->frames[0];
    const f64 t = time > 0.0 ? time : 0.0;
    const u64 step = static_cast<u64>(std::floor(t * 10.0));
    return m->frames[(m->frame_base + step) % m->frame_count];
}

Vec2 material_uv_offset(u32 index, f64 time) {
    const WorldMaterial* m = material_get(index);
    if (!m || (m->desc.scroll.x == 0.0f && m->desc.scroll.y == 0.0f)) return Vec2();
    // fract() keeps the offset small so UV precision does not degrade over time.
    const f64 u = static_cast<f64>(m->desc.scroll.x) * time;
    const f64 v = static_cast<f64>(m->desc.scroll.y) * time;
    return Vec2(static_cast<f32>(u - std::floor(u)), static_cast<f32>(v - std::floor(v)));
}

u32 material_surface(u32 index) {
    const WorldMaterial* m = material_get(index);
    return m ? m->surface : kSurfaceInvalid;
}

std::string_view material_surface_name(u32 surface) {
    MaterialState& s = ms();
    return surface < s.surface_count ? s.surfaces[surface].view() : std::string_view();
}

u32 material_surface_find(std::string_view name) {
    MaterialState& s = ms();
    for (u32 i = 0; i < s.surface_count; ++i) {
        if (s.surfaces[i].view() == name) return i;
    }
    return kSurfaceInvalid;
}

u32 material_surface_count() { return ms().surface_count; }

const MaterialLibrary& material_library() { return ms().library; }

}  // namespace grim
