// fx.gdf parsing (see fx_defs.h and docs/design/render-models-fx.md).
#include "engine/render/fx_defs.h"

#include <cstring>

#include "engine/core/gdf.h"
#include "engine/core/log.h"
#include "engine/core/memory.h"
#include "engine/core/string_util.h"
#include "engine/fs/fs.h"
#include "engine/render/lights.h"

namespace grim {
namespace {

struct FxTable {
    FxDef defs[kMaxFxDefs];
    u32 count = 0;
    FxComponentDef* components = nullptr;  // kMaxFxComponents (heap, MemTag::Effects)
    u32 component_count = 0;
};

FxTable& ft() {
    static FxTable s;
    return s;
}

const char* const kTypeNames[] = {"sprite", "glow", "particles", "beam", "trail", "decal", "dlight", "shake", "sound"};
static_assert(GRIM_ARRAY_COUNT(kTypeNames) == static_cast<usize>(FxComponentType::Count), "component names");

bool parse_type(std::string_view key, FxComponentType* out) {
    for (u32 i = 0; i < GRIM_ARRAY_COUNT(kTypeNames); ++i) {
        if (key == kTypeNames[i]) {
            *out = static_cast<FxComponentType>(i);
            return true;
        }
    }
    return false;
}

struct Ctx {
    const char* source;
    u32 warnings = 0;
    const char* effect = "";
};

void warn(Ctx& c, u32 line, const char* what, std::string_view detail) {
    log_warn("%s:%u: effect '%s': %s '%.*s'", c.source, line, c.effect, what, static_cast<int>(detail.size()),
             detail.data());
    ++c.warnings;
}

Vec3 vec3_of(const GdfNode& n, Vec3 fallback) {
    if (n.value_count() < 3) return fallback;
    return Vec3(n.value_f32(0, fallback.x), n.value_f32(1, fallback.y), n.value_f32(2, fallback.z));
}

f32 finite_or(f32 v, f32 fallback) { return is_finite(v) ? v : fallback; }

SpriteId resolve_sprite(Ctx& c, const GdfNode& n) {
    const SpriteId id = sprite_find(n.value(0));
    if (id == kSpriteNone) warn(c, n.line, "unknown sprite", n.value(0));
    return id;
}

// Reads the numbers of one key: f(i, fallback) is value `i` of the key, or
// `fallback` when it is missing or not finite.
struct FiniteValues {
    const GdfNode& k;
    f32 operator()(usize i, f32 fallback) const { return finite_or(k.value_f32(i, fallback), fallback); }
};

// The parse_*_key functions below each know one group of component keys.
// They return false when the key is not one of theirs.

// Keys shared by the component types: timing, placement, sprite, colour and blending.
bool parse_common_key(Ctx& c, const GdfNode& k, FxComponentDef& d) {
    const std::string_view key = k.key;
    const FiniteValues f{k};
    if (key == "delay") d.delay = max(f(0, 0.0f), 0.0f);
    else if (key == "duration") d.duration = max(f(0, 0.0f), 0.0f);
    else if (key == "fade_out") d.fade_out = max(f(0, 0.0f), 0.0f);
    else if (key == "offset") d.offset = vec3_of(k, Vec3());
    else if (key == "normal_offset") d.normal_offset = f(0, 0.0f);
    else if (key == "direction_offset") d.direction_offset = f(0, 0.0f);
    else if (key == "sprite") d.sprite = resolve_sprite(c, k);
    else if (key == "color") d.color = vec3_of(k, Vec3(1.0f));
    else if (key == "color_end") d.color_end = vec3_of(k, Vec3(-1.0f));
    else if (key == "alpha") {
        d.alpha = f(0, 1.0f);
        if (k.value_count() > 1) d.alpha_end = f(1, -1.0f);
    } else if (key == "alpha_end") d.alpha_end = f(0, -1.0f);
    else if (key == "tint") d.tint = k.value_bool(0, true);
    else if (key == "scale_with_spawn") d.scale_with_spawn = k.value_bool(0, true);
    else if (key == "blend") {
        const std::string_view v = k.value(0);
        if (v == "additive") d.blend = FxBlendOverride::Additive;
        else if (v == "alpha") d.blend = FxBlendOverride::Alpha;
        else if (v == "sprite") d.blend = FxBlendOverride::Sprite;
        else warn(c, k.line, "unknown blend", v);
    } else return false;
    return true;
}

// Sprite and glow keys (`size` is also the decal size and the particle size).
bool parse_sprite_glow_key(const GdfNode& k, FxComponentDef& d) {
    const std::string_view key = k.key;
    const FiniteValues f{k};
    if (key == "scale") {
        d.scale = max(f(0, 1.0f), 0.0f);
        if (k.value_count() > 1) d.scale_end = f(1, -1.0f);
    } else if (key == "scale_end") d.scale_end = f(0, -1.0f);
    else if (key == "rotation") d.rotation = f(0, 0.0f);
    else if (key == "random_rotation") d.random_rotation = k.value_bool(0, true);
    else if (key == "min_pixels") d.min_pixels = max(f(0, 0.0f), 0.0f);
    else if (key == "axial") d.axial = k.value_bool(0, true);
    else if (key == "size") {
        // glow / decal: world size; particles: start [end]
        d.size = max(f(0, 32.0f), 0.0f);
        d.size_start = d.size;
        if (k.value_count() > 1) d.size_end = max(f(1, 0.0f), 0.0f);
    } else if (key == "screen_size") d.screen_size = max(f(0, 0.0f), 0.0f);
    else if (key == "fade_distance") d.fade_distance = max(f(0, 0.0f), 0.0f);
    else if (key == "occlusion") d.occlusion = k.value_bool(0, true);
    else if (key == "pulse") {
        d.pulse_hz = max(f(0, 0.0f), 0.0f);
        d.pulse_amount = clamp(f(1, 0.5f), 0.0f, 1.0f);
    } else return false;
    return true;
}

// Particle emitter keys (`radius` is also the dynamic light radius, `life` the trail point life).
bool parse_particle_key(Ctx& c, const GdfNode& k, FxComponentDef& d) {
    const std::string_view key = k.key;
    const FiniteValues f{k};
    if (key == "count") d.count = static_cast<u16>(clamp(k.value_i32(0, 0), 0, 1024));
    else if (key == "rate") d.rate = clamp(f(0, 0.0f), 0.0f, 4096.0f);
    else if (key == "shape") {
        const std::string_view v = k.value(0);
        if (v == "point") d.shape = FxShape::Point;
        else if (v == "sphere") d.shape = FxShape::Sphere;
        else if (v == "box") d.shape = FxShape::Box;
        else if (v == "cone") d.shape = FxShape::Cone;
        else if (v == "ring") d.shape = FxShape::Ring;
        else warn(c, k.line, "unknown shape", v);
    } else if (key == "radius") {
        d.radius = max(f(0, 0.0f), 0.0f);
        d.light_radius = d.radius;
        if (k.value_count() > 1) d.light_radius_end = max(f(1, 0.0f), 0.0f);
    } else if (key == "extents") d.extents = vec3_of(k, Vec3());
    else if (key == "cone_angle") d.cone_angle = clamp(f(0, 30.0f), 0.0f, 180.0f);
    else if (key == "axis") {
        const std::string_view v = k.value(0);
        if (v == "normal") d.axis = FxAxis::Normal;
        else if (v == "direction") d.axis = FxAxis::Direction;
        else if (v == "back") d.axis = FxAxis::Back;
        else if (v == "up") d.axis = FxAxis::Up;
        else if (v == "random") d.axis = FxAxis::Random;
        else if (v == "outward") d.axis = FxAxis::Outward;
        else warn(c, k.line, "unknown axis", v);
    } else if (key == "speed") {
        d.speed_min = max(f(0, 0.0f), 0.0f);
        d.speed_max = max(f(1, d.speed_min), d.speed_min);
    } else if (key == "life") {
        d.life_min = max(f(0, 0.5f), 0.01f);
        d.life_max = max(f(1, d.life_min), d.life_min);
        d.life = d.life_min;  // trails: point life
    } else if (key == "gravity") d.gravity = f(0, 0.0f);
    else if (key == "drag") d.drag = max(f(0, 0.0f), 0.0f);
    else if (key == "spin") {
        d.spin_min = f(0, 0.0f);
        d.spin_max = f(1, d.spin_min);
    } else if (key == "random_frame") d.random_frame = k.value_bool(0, true);
    else if (key == "animate") d.animate = k.value_bool(0, true);
    else if (key == "pixel") d.pixel = k.value_bool(0, true);
    else if (key == "pixel_size") {
        d.pixel_min = max(f(0, 1.0f), 0.5f);
        d.pixel_max = max(f(1, d.pixel_min), d.pixel_min);
    } else if (key == "inherit_velocity") d.inherit_velocity = f(0, 0.0f);
    else if (key == "along_path") d.along_path = k.value_bool(0, true);
    else if (key == "gameplay") d.gameplay = k.value_bool(0, true);
    else if (key == "cosmetic") d.cosmetic = k.value_bool(0, true);
    else return false;
    return true;
}

// Beam and trail keys.
bool parse_beam_trail_key(const GdfNode& k, FxComponentDef& d) {
    const std::string_view key = k.key;
    const FiniteValues f{k};
    // Beam
    if (key == "width") {
        d.width = max(f(0, 8.0f), 0.0f);
        if (k.value_count() > 1) d.width_end = max(f(1, 0.0f), 0.0f);
    } else if (key == "segments") d.segments = static_cast<u16>(clamp(k.value_i32(0, 12), 1, 64));
    else if (key == "noise") d.noise = max(f(0, 0.0f), 0.0f);
    else if (key == "noise_rate") d.noise_rate = max(f(0, 20.0f), 0.0f);
    else if (key == "scroll") d.scroll = f(0, 0.0f);
    else if (key == "tile_length") d.tile_length = max(f(0, 128.0f), 1.0f);
    else if (key == "branches") d.branches = static_cast<u8>(clamp(k.value_i32(0, 0), 0, 4));
    else if (key == "branch_length") d.branch_length = clamp(f(0, 0.4f), 0.05f, 1.0f);
    // Trail
    else if (key == "min_distance") d.min_distance = max(f(0, 12.0f), 0.5f);
    else if (key == "max_points") d.max_points = static_cast<u16>(clamp(k.value_i32(0, 32), 2, 32));
    else return false;
    return true;
}

// Decal and dynamic light keys.
bool parse_decal_dlight_key(Ctx& c, const GdfNode& k, FxComponentDef& d) {
    const std::string_view key = k.key;
    const FiniteValues f{k};
    // Decal
    if (key == "depth") d.depth = max(f(0, 0.0f), 0.0f);
    else if (key == "lifetime") d.lifetime = f(0, -1.0f);
    // DLight
    else if (key == "intensity") d.intensity = max(f(0, 1.0f), 0.0f);
    else if (key == "flicker") d.flicker = clamp(f(0, 0.0f), 0.0f, 1.0f);
    else if (key == "flags") {
        const std::span<const std::string_view> items = k.has_list ? k.list : k.values;
        for (std::string_view v : items) {
            if (v == "viewmodel") d.dlight_flags |= kDLightViewmodel;
            else if (v == "no_world") d.dlight_flags |= kDLightNoWorld;
            else if (v == "no_models") d.dlight_flags |= kDLightNoModels;
            else warn(c, k.line, "unknown dlight flag", v);
        }
    } else return false;
    return true;
}

// Camera shake and sound keys.
bool parse_shake_sound_key(const GdfNode& k, FxComponentDef& d) {
    const std::string_view key = k.key;
    const FiniteValues f{k};
    // Shake
    if (key == "amplitude") d.amplitude = max(f(0, 0.0f), 0.0f);
    else if (key == "frequency") d.frequency = max(f(0, 20.0f), 0.0f);
    // Sound
    else if (key == "name") str_copy(d.sound, sizeof(d.sound), k.value(0));
    else return false;
    return true;
}

// One key of a component block. Returns false for an unknown key.
bool parse_key(Ctx& c, const GdfNode& k, FxComponentDef& d) {
    return parse_common_key(c, k, d) || parse_sprite_glow_key(k, d) || parse_particle_key(c, k, d) ||
           parse_beam_trail_key(k, d) || parse_decal_dlight_key(c, k, d) || parse_shake_sound_key(k, d);
}

// Effective duration rules (see fx_defs.h).
bool component_persistent(const FxComponentDef& d) {
    switch (d.type) {
        case FxComponentType::Sprite: {
            if (d.duration > 0.0f) return false;
            const SpriteDef* s = sprite_def(d.sprite);
            return !s || sprite_duration(*s) <= 0.0f;
        }
        case FxComponentType::Particles: return d.rate > 0.0f && d.duration <= 0.0f;
        case FxComponentType::Glow:
        case FxComponentType::Beam:
        case FxComponentType::Trail:
        case FxComponentType::DLight: return d.duration <= 0.0f;
        case FxComponentType::Decal:
        case FxComponentType::Shake:
        case FxComponentType::Sound:
        case FxComponentType::Count: break;
    }
    return false;
}

f32 component_length(const FxComponentDef& d) {
    f32 len = d.duration;
    if (d.type == FxComponentType::Sprite && len <= 0.0f) {
        if (const SpriteDef* s = sprite_def(d.sprite)) len = sprite_duration(*s);
    }
    return d.delay + len + d.fade_out;
}

bool needs_sprite(FxComponentType t) {
    return t == FxComponentType::Sprite || t == FxComponentType::Particles || t == FxComponentType::Decal;
}

}  // namespace

Status fx_defs_parse(std::string_view text, const char* source_name, u32* warnings) {
    GdfDocument doc(MemTag::Temp);
    GRIM_TRY(gdf_parse(text, source_name, doc));
    FxTable& t = ft();
    if (!t.components) {
        t.components =
            static_cast<FxComponentDef*>(mem_alloc(sizeof(FxComponentDef) * kMaxFxComponents, 16, MemTag::Effects));
        if (!t.components) return make_error(ErrorCode::OutOfMemory, "fx: cannot allocate the component table");
    }
    t.count = 0;
    t.component_count = 0;
    Ctx c;
    c.source = source_name;
    for (const GdfNode& node : doc.root().children()) {
        if (node.key != "effect") {
            log_warn("%s:%u: unknown statement '%.*s'", source_name, node.line, static_cast<int>(node.key.size()),
                     node.key.data());
            ++c.warnings;
            continue;
        }
        const std::string_view name = node.value(0);
        if (name.empty() || name.size() >= sizeof(FxDef::name)) {
            log_warn("%s:%u: effect without a valid name", source_name, node.line);
            ++c.warnings;
            continue;
        }
        if (t.count >= kMaxFxDefs) {
            log_warn("%s:%u: more than %u effects", source_name, node.line, kMaxFxDefs);
            ++c.warnings;
            break;
        }
        FxDef def;
        str_copy(def.name, sizeof(def.name), name);
        c.effect = def.name;
        def.first_component = static_cast<u16>(t.component_count);
        for (const GdfNode& k : node.children()) {
            if (k.key == "gameplay") {
                def.gameplay = k.value_bool(0, true);
                continue;
            }
            if (k.key == "placeholder") {
                def.placeholder = k.value_bool(0, true);
                continue;
            }
            if (k.key == "max_lifetime") {
                def.max_lifetime = clamp(finite_or(k.value_f32(0, 30.0f), 30.0f), 0.1f, 600.0f);
                continue;
            }
            FxComponentType type;
            if (!parse_type(k.key, &type)) {
                warn(c, k.line, "unknown key", k.key);
                continue;
            }
            if (def.component_count >= kMaxFxComponentsPerEffect || t.component_count >= kMaxFxComponents) {
                warn(c, k.line, "too many components; ignored", k.key);
                continue;
            }
            FxComponentDef d;
            d.type = type;
            if (type == FxComponentType::Sound && !k.has_block) {
                str_copy(d.sound, sizeof(d.sound), k.value(0));
            }
            for (const GdfNode& kk : k.children()) {
                if (!parse_key(c, kk, d)) warn(c, kk.line, "unknown component key", kk.key);
            }
            if (needs_sprite(type) && d.sprite == kSpriteNone && !(type == FxComponentType::Particles && d.pixel)) {
                warn(c, k.line, "component needs a valid sprite; ignored", k.key);
                continue;
            }
            if (type == FxComponentType::Sound && d.sound[0] == 0) {
                warn(c, k.line, "sound without a name; ignored", k.key);
                continue;
            }
            if (type == FxComponentType::DLight && !(d.light_radius > 0.0f)) {
                warn(c, k.line, "dlight without a radius; ignored", k.key);
                continue;
            }
            if (type == FxComponentType::Particles && d.count == 0 && d.rate <= 0.0f) {
                warn(c, k.line, "particles without count or rate; ignored", k.key);
                continue;
            }
            t.components[t.component_count++] = d;
            ++def.component_count;
        }
        // Gameplay effects propagate the flag to their emitters.
        for (u32 i = 0; i < def.component_count; ++i) {
            FxComponentDef& d = t.components[def.first_component + i];
            if (def.gameplay && !d.cosmetic) d.gameplay = true;
            if (d.cosmetic) d.gameplay = false;
            if (component_persistent(d)) def.persistent = true;
            const f32 len = component_length(d);
            if (len > def.duration) def.duration = len;
        }
        if (def.component_count == 0) {
            warn(c, node.line, "effect has no valid component", def.name);
        }
        // Later definitions of a name replace earlier ones (lookup is linear,
        // last match wins).
        t.defs[t.count++] = def;
    }
    if (warnings) *warnings = c.warnings;
    return {};
}

Status fx_defs_load(std::string_view path) {
    Result<Blob> blob = fs_read_text(path, MemTag::Temp);
    if (!blob) return error_with_context(blob.error(), "loading effect definitions");
    char name[128];
    str_copy(name, sizeof(name), path);
    const Blob& b = blob.value();
    u32 warnings = 0;
    Status st = fx_defs_parse(std::string_view(reinterpret_cast<const char*>(b.data()), b.size()), name, &warnings);
    if (st && warnings > 0) log_warn("%s: %u warning(s)", name, warnings);
    return st;
}

void fx_defs_clear() {
    FxTable& t = ft();
    mem_free(t.components);
    t.components = nullptr;
    t.count = 0;
    t.component_count = 0;
}

u32 fx_def_count() { return ft().count; }

FxId fx_find(std::string_view name) {
    const FxTable& t = ft();
    for (u32 i = t.count; i-- > 0;) {
        if (str_iequal(t.defs[i].name, name)) return static_cast<FxId>(i);
    }
    return kFxNone;
}

const FxDef* fx_def(FxId id) { return id < ft().count ? &ft().defs[id] : nullptr; }

const FxComponentDef* fx_component(u32 index) {
    const FxTable& t = ft();
    return (t.components && index < t.component_count) ? &t.components[index] : nullptr;
}

const char* fx_component_type_name(FxComponentType type) {
    const u32 i = static_cast<u32>(type);
    return i < GRIM_ARRAY_COUNT(kTypeNames) ? kTypeNames[i] : "?";
}

}  // namespace grim
