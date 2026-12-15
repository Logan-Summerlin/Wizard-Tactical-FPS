// materials.gdf parsing and material name rules (see material_defs.h).
#include "engine/render/material_defs.h"

#include "engine/core/gdf.h"
#include "engine/core/log.h"
#include "engine/core/string_util.h"
#include "engine/formats/gbsp.h"

namespace grim {
namespace {

struct FlagName {
    const char* name;
    u32 flag;
};
constexpr FlagName kFlagNames[] = {
    {"sky", gbsp::kMatSky},
    {"liquid", gbsp::kMatLiquid},
    {"alphatest", gbsp::kMatAlphaTest},
    {"alpha_test", gbsp::kMatAlphaTest},
    {"nodraw", gbsp::kMatNoDraw},
    {"fullbright", gbsp::kMatFullbright},
    {"animated", gbsp::kMatAnimated},
};

constexpr const char* kToolNames[] = {"clip", "skip", "hint", "trigger", "origin", "nodraw"};

u32 parse_flag(std::string_view word) {
    for (const FlagName& f : kFlagNames) {
        if (str_iequal(word, f.name)) return f.flag;
    }
    return 0;
}

void parse_material_block(const GdfNode& node, MaterialDef* def) {
    for (const GdfNode& st : node.children()) {
        const std::string_view key = st.key;
        if (key == "albedo") {
            def->albedo.assign(st.value(0));
        } else if (key == "detail") {
            def->detail.assign(st.value(0));
            // PROJECT_PLAN 6.5 one-line form: detail "<file>" scale <n>.
            for (usize i = 1; i + 1 < st.value_count(); ++i) {
                if (st.value(i) == "scale") def->detail_scale = st.value_f32(i + 1, def->detail_scale);
            }
        } else if (key == "detail_scale") {
            def->detail_scale = st.value_f32(0, def->detail_scale);
        } else if (key == "surface") {
            def->surface.assign(st.value(0));
        } else if (key == "skybox") {
            def->skybox.assign(st.value(0));
        } else if (key == "flags") {
            for (usize i = 0; i < st.value_count(); ++i) {
                const u32 f = parse_flag(st.value(i));
                if (!f)
                    log_warn("materials: unknown flag '%.*s' at line %u", static_cast<int>(st.value(i).size()),
                             st.value(i).data(), st.line);
                def->flags |= f;
            }
            for (const std::string_view item : st.list) def->flags |= parse_flag(item);
        } else if (key == "scroll") {
            def->scroll = Vec2(st.value_f32(0, 0.0f), st.value_f32(1, 0.0f));
        } else if (key == "alpha") {
            const f32 a = st.value_f32(0, -1.0f);
            def->alpha = a >= 0.0f ? (a > 1.0f ? 1.0f : a) : -1.0f;
        } else if (key == "warp") {
            def->warp = st.value_bool(0, true);
        } else if (key == "fog_color") {
            def->has_fog_color = st.value_count() >= 3;
            def->fog_color = Vec3(st.value_f32(0, 0.0f), st.value_f32(1, 0.0f), st.value_f32(2, 0.0f));
        }
        // lightmap_scale, contents, normal, multipurpose, ...: compiler or later presets.
    }
    if (!(def->detail_scale > 0.0f) || def->detail_scale > 1024.0f)
        def->detail_scale = def->detail.empty() ? 0.0f : 1.0f;
}

bool is_tool_name(std::string_view name) {
    for (const char* t : kToolNames) {
        if (name == t) return true;
    }
    return false;
}

}  // namespace

Status MaterialLibrary::parse(std::string_view text, const char* source_name) {
    defs_.clear();
    GdfDocument doc(MemTag::Temp);
    GRIM_TRY(gdf_parse(text, source_name ? source_name : "materials.gdf", doc));
    for (const GdfNode& node : doc.root().children()) {
        if (node.key != "material") continue;
        const std::string_view name = node.value(0);
        if (name.empty() || name.size() >= 64) {
            log_warn("%s:%u: material without a valid name, skipped", source_name ? source_name : "materials.gdf",
                     node.line);
            continue;
        }
        MaterialDef def;
        def.name.assign(name);
        parse_material_block(node, &def);
        // Later duplicates replace earlier ones (like cvars in configs).
        bool replaced = false;
        for (MaterialDef& d : defs_) {
            if (d.name.view() == name) {
                d = def;
                replaced = true;
                break;
            }
        }
        if (!replaced) defs_.push_back(def);
    }
    return {};
}

namespace {

// Liquid names compare without their '*' / '!' prefix (the bridge alias).
std::string_view liquid_stem(std::string_view name, bool* is_liquid) {
    *is_liquid = !name.empty() && (name[0] == '*' || name[0] == '!');
    return *is_liquid ? name.substr(1) : name;
}

}  // namespace

const MaterialDef* MaterialLibrary::find(std::string_view name) const {
    for (const MaterialDef& d : defs_) {
        if (d.name.view() == name) return &d;
    }
    // Liquid alias: "*water1", "!water1" and "water1" name the same liquid
    // when at least one side carries a liquid prefix.
    bool name_liquid = false;
    const std::string_view stem = liquid_stem(name, &name_liquid);
    for (const MaterialDef& d : defs_) {
        bool def_liquid = false;
        const std::string_view def_stem = liquid_stem(d.name.view(), &def_liquid);
        if ((name_liquid || def_liquid) && def_stem == stem && !stem.empty()) return &d;
    }
    return nullptr;
}

u32 material_prefix_flags(std::string_view name) {
    u32 f = 0;
    if (name.empty()) return f;
    if (str_starts_with(name, "sky")) f |= gbsp::kMatSky;
    if (name[0] == '*' || name[0] == '!') f |= gbsp::kMatLiquid;
    if (name[0] == '{') f |= gbsp::kMatAlphaTest;
    if (name.size() >= 2 && name[0] == '+' && is_digit_ascii(name[1])) f |= gbsp::kMatAnimated;
    if (is_tool_name(name)) f |= gbsp::kMatNoDraw;
    return f;
}

void material_default_albedo(std::string_view name, FixedString<128>* out) {
    out->assign("textures/");
    if (!name.empty() && name[0] == '*') name = name.substr(1);
    out->append(name);
}

bool material_anim_frame_name(std::string_view name, u32 frame, FixedString<64>* out) {
    if (name.size() < 3 || name[0] != '+' || !is_digit_ascii(name[1]) || frame > 9) return false;
    out->clear();
    out->append_char('+');
    out->append_char(static_cast<char>('0' + frame));
    out->append(name.substr(2));
    return true;
}

void material_resolve(const MaterialLibrary* library, std::string_view name, u32 gbsp_flags, MaterialResolved* out) {
    *out = MaterialResolved{};
    const MaterialDef* def = library ? library->find(name) : nullptr;
    out->from_gdf = def != nullptr;
    out->flags = gbsp_flags | material_prefix_flags(name);
    if (def) {
        out->flags |= def->flags;
        if (!def->albedo.empty()) {
            out->albedo = def->albedo;
        } else {
            material_default_albedo(name, &out->albedo);
        }
        out->detail = def->detail;
        out->detail_scale = def->detail.empty() ? 0.0f : def->detail_scale;
        out->surface = def->surface;
        out->skybox = def->skybox;
        out->scroll = def->scroll;
        if (def->alpha >= 0.0f) out->alpha = def->alpha;
        out->warp = def->warp;
        out->has_fog_color = def->has_fog_color;
        out->fog_color = def->fog_color;
    } else {
        material_default_albedo(name, &out->albedo);
    }
    if (name.size() >= 2 && name[0] == '+' && is_digit_ascii(name[1])) {
        out->anim_frame = name[1] - '0';
        out->flags |= gbsp::kMatAnimated;
    }
    if (out->surface.empty()) {
        if (out->flags & gbsp::kMatLiquid) {
            out->surface.assign("water");
        } else if (out->flags & gbsp::kMatSky) {
            out->surface.assign("sky");
        } else if (out->flags & gbsp::kMatNoDraw) {
            out->surface.assign("none");
        } else {
            out->surface.assign("stone");
        }
    }
}

}  // namespace grim
