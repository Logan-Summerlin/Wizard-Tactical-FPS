// Sprite definitions (sprites.gdf), flipbook helpers and per-frame sprite
// quads (see sprite.h).
#include "engine/render/sprite.h"

#include <cmath>
#include <cstring>

#include "engine/core/gdf.h"
#include "engine/core/log.h"
#include "engine/core/string_util.h"
#include "engine/fs/fs.h"
#include "engine/render/render.h"
#include "engine/render/scene.h"
#include "engine/render/scene_internal.h"
#include "engine/render/sprite_batch.h"

namespace grim {
namespace {

inline constexpr u32 kMaxSpritesPerFrame = 2048;

struct SpriteRecord {
    Vec3 origin;
    Vec3 axis;
    Vec4 color;
    f32 half_w;
    f32 half_h;
    f32 rotation;  // radians
    f32 min_pixels;
    u32 flags;
    u16 frame;
    SpriteId sprite;
};

struct SpriteTable {
    SpriteDef defs[kMaxSpriteDefs];
    u32 count = 0;
    SpriteRecord records[kMaxSpritesPerFrame];
    u32 record_count = 0;
    u64 record_frame = ~0ull;
    bool dropped_logged = false;
};

SpriteTable& st() {
    static SpriteTable s;
    return s;
}

bool parse_render(std::string_view v, SpriteRender* out) {
    if (str_iequal(v, "additive")) *out = SpriteRender::Additive;
    else if (str_iequal(v, "alpha")) *out = SpriteRender::Alpha;
    else if (str_iequal(v, "alphatest")) *out = SpriteRender::AlphaTest;
    else if (str_iequal(v, "glow")) *out = SpriteRender::Glow;
    else return false;
    return true;
}

bool parse_orientation(std::string_view v, SpriteOrientation* out) {
    if (str_iequal(v, "facing")) *out = SpriteOrientation::Facing;
    else if (str_iequal(v, "axial")) *out = SpriteOrientation::Axial;
    else return false;
    return true;
}

bool parse_usage(std::string_view v, SpriteUsage* out) {
    if (str_iequal(v, "effect")) *out = SpriteUsage::Effect;
    else if (str_iequal(v, "particle")) *out = SpriteUsage::Particle;
    else if (str_iequal(v, "beam")) *out = SpriteUsage::Beam;
    else if (str_iequal(v, "decal")) *out = SpriteUsage::Decal;
    else if (str_iequal(v, "hud")) *out = SpriteUsage::Hud;
    else return false;
    return true;
}

u16 to_u16(i32 v, i32 lo, i32 hi) { return static_cast<u16>(clamp(v, lo, hi)); }

void release_textures() {
    SpriteTable& s = st();
    for (u32 i = 0; i < s.count; ++i) {
        if (s.defs[i].texture_handle.valid()) texture_release(s.defs[i].texture_handle);
        s.defs[i].texture_handle = TextureHandle{};
    }
}

}  // namespace

// ---------------------------------------------------------------------------
// Definitions
// ---------------------------------------------------------------------------

Status sprite_defs_parse(std::string_view text, const char* source_name, bool load_textures, u32* warnings) {
    GdfDocument doc(MemTag::Temp);
    GRIM_TRY(gdf_parse(text, source_name, doc));
    release_textures();
    SpriteTable& s = st();
    s.count = 0;
    u32 warn = 0;
    for (const GdfNode& node : doc.root().children()) {
        if (node.key != "sprite") {
            log_warn("%s:%u: unknown statement '%.*s'", source_name, node.line, static_cast<int>(node.key.size()),
                     node.key.data());
            ++warn;
            continue;
        }
        const std::string_view name = node.value(0);
        if (name.empty() || name.size() >= sizeof(SpriteDef::name)) {
            log_warn("%s:%u: sprite without a valid name", source_name, node.line);
            ++warn;
            continue;
        }
        SpriteDef d;
        str_copy(d.name, sizeof(d.name), name);
        bool ok = true;
        for (const GdfNode& k : node.children()) {
            if (k.key == "texture") {
                if (k.value(0).empty() || k.value(0).size() >= sizeof(d.texture)) ok = false;
                str_copy(d.texture, sizeof(d.texture), k.value(0));
            } else if (k.key == "frames") {
                d.frames = to_u16(k.value_i32(0, 0), 0, 4096);
            } else if (k.key == "columns") {
                d.columns = to_u16(k.value_i32(0, 0), 0, 4096);
            } else if (k.key == "rows") {
                d.rows = to_u16(k.value_i32(0, 0), 0, 4096);
            } else if (k.key == "frame_size") {
                d.frame_width = to_u16(k.value_i32(0, 0), 0, 8192);
                d.frame_height = to_u16(k.value_i32(1, 0), 0, 8192);
            } else if (k.key == "fps") {
                d.fps = k.value_f32(0, 0.0f);
                if (!(d.fps >= 0.0f && d.fps <= 1000.0f)) d.fps = 0.0f;
            } else if (k.key == "loop") {
                d.loop = k.value_bool(0, false);
            } else if (k.key == "render") {
                if (!parse_render(k.value(0), &d.render)) {
                    log_warn("%s:%u: unknown render mode", source_name, k.line);
                    ++warn;
                }
            } else if (k.key == "orientation") {
                if (!parse_orientation(k.value(0), &d.orientation)) {
                    log_warn("%s:%u: unknown orientation", source_name, k.line);
                    ++warn;
                }
            } else if (k.key == "usage") {
                if (!parse_usage(k.value(0), &d.usage)) {
                    log_warn("%s:%u: unknown usage", source_name, k.line);
                    ++warn;
                }
            } else {
                log_warn("%s:%u: unknown sprite key '%.*s'", source_name, k.line, static_cast<int>(k.key.size()),
                         k.key.data());
                ++warn;
            }
        }
        if (!ok || d.texture[0] == 0 || d.frames == 0 || d.columns == 0 || d.rows == 0 ||
            static_cast<u32>(d.columns) * d.rows < d.frames || d.frame_width == 0 || d.frame_height == 0) {
            log_warn("%s:%u: sprite '%s' has an invalid texture, frame count or grid; skipped", source_name, node.line,
                     d.name);
            ++warn;
            continue;
        }
        // Later definitions replace earlier ones of the same name.
        u32 slot = s.count;
        for (u32 i = 0; i < s.count; ++i) {
            if (str_iequal(s.defs[i].name, d.name)) slot = i;
        }
        if (slot == s.count) {
            if (s.count >= kMaxSpriteDefs) {
                log_warn("%s:%u: more than %u sprites; '%s' ignored", source_name, node.line, kMaxSpriteDefs, d.name);
                ++warn;
                continue;
            }
            ++s.count;
        }
        s.defs[slot] = d;
    }
    if (load_textures) {
        for (u32 i = 0; i < s.count; ++i)
            s.defs[i].texture_handle = texture_load(s.defs[i].texture, TEX_NONE, MemTag::Effects);
    }
    if (warnings) *warnings = warn;
    return {};
}

Status sprite_defs_load(std::string_view path) {
    Result<Blob> blob = fs_read_text(path, MemTag::Temp);
    if (!blob) return error_with_context(blob.error(), "loading sprite definitions");
    char name[128];
    str_copy(name, sizeof(name), path);
    const Blob& b = blob.value();
    return sprite_defs_parse(std::string_view(reinterpret_cast<const char*>(b.data()), b.size()), name,
                             render_initialized());
}

void sprite_defs_clear() {
    release_textures();
    st().count = 0;
}

u32 sprite_def_count() { return st().count; }

SpriteId sprite_find(std::string_view name) {
    const SpriteTable& s = st();
    for (u32 i = 0; i < s.count; ++i) {
        if (str_iequal(s.defs[i].name, name)) return static_cast<SpriteId>(i);
    }
    return kSpriteNone;
}

const SpriteDef* sprite_def(SpriteId id) { return id < st().count ? &st().defs[id] : nullptr; }

SpriteId SpriteByName::get() {
    if (looked_up_at_count_ != sprite_def_count()) {
        id_ = sprite_find(name_);
        looked_up_at_count_ = sprite_def_count();
    }
    return id_;
}

// ---------------------------------------------------------------------------
// Flipbooks
// ---------------------------------------------------------------------------

u32 sprite_frame_at(const SpriteDef& def, f32 time_seconds) {
    if (def.frames <= 1 || !(def.fps > 0.0f) || !(time_seconds > 0.0f)) return 0;
    const f64 f = std::floor(static_cast<f64>(time_seconds) * static_cast<f64>(def.fps));
    if (!(f < 4.0e9)) return def.loop ? 0 : def.frames - 1u;
    const u32 frame = static_cast<u32>(f);
    return def.loop ? frame % def.frames : (frame < def.frames ? frame : def.frames - 1u);
}

f32 sprite_duration(const SpriteDef& def) {
    if (def.loop || def.frames <= 1 || !(def.fps > 0.0f)) return 0.0f;
    return static_cast<f32>(def.frames) / def.fps;
}

void sprite_frame_uv(const SpriteDef& def, u32 frame, Vec2* uv0, Vec2* uv1) {
    const u32 cols = def.columns > 0 ? def.columns : 1u;
    const u32 rows = def.rows > 0 ? def.rows : 1u;
    if (def.frames > 0 && frame >= def.frames) frame = def.frames - 1u;
    const u32 cx = frame % cols;
    const u32 cy = (frame / cols) % rows;
    const f32 fw = 1.0f / static_cast<f32>(cols);
    const f32 fh = 1.0f / static_cast<f32>(rows);
    // Half a texel of the full sheet.
    const f32 iu = 0.5f / (static_cast<f32>(cols) * static_cast<f32>(def.frame_width > 0 ? def.frame_width : 1));
    const f32 iv = 0.5f / (static_cast<f32>(rows) * static_cast<f32>(def.frame_height > 0 ? def.frame_height : 1));
    *uv0 = Vec2(static_cast<f32>(cx) * fw + iu, static_cast<f32>(cy) * fh + iv);
    *uv1 = Vec2(static_cast<f32>(cx + 1) * fw - iu, static_cast<f32>(cy + 1) * fh - iv);
}

// ---------------------------------------------------------------------------
// Per-frame sprites
// ---------------------------------------------------------------------------

namespace scene_detail {
void sprites_reset_frame() {
    st().record_count = 0;
    st().record_frame = render_frame_index();
}
}  // namespace scene_detail

bool sprite_add(const SpriteDrawDesc& desc) {
    SpriteTable& s = st();
    const SpriteDef* def = sprite_def(desc.sprite);
    if (!def || !is_finite(desc.origin) || !(desc.scale > 0.0f) || !(desc.color.w > 0.0f)) return false;
    if (s.record_frame != render_frame_index()) scene_detail::sprites_reset_frame();
    if (s.record_count >= kMaxSpritesPerFrame) {
        if (!s.dropped_logged) {
            log_warn("sprites: more than %u sprites in one frame; dropping", kMaxSpritesPerFrame);
            s.dropped_logged = true;
        }
        return false;
    }
    SpriteRecord& r = s.records[s.record_count++];
    r.origin = desc.origin;
    r.axis = normalize_or(desc.axis, Vec3(0.0f, 0.0f, 1.0f));
    r.color = desc.color;
    r.half_w = static_cast<f32>(def->frame_width) * desc.scale * 0.5f;
    r.half_h = static_cast<f32>(def->frame_height) * desc.scale * 0.5f;
    r.rotation = desc.rotation * kDegToRad;
    r.min_pixels = desc.min_pixels;
    r.flags = desc.flags;
    u32 frame = 0;
    if (desc.frame >= 0) {
        frame = static_cast<u32>(desc.frame) % (def->frames > 0 ? def->frames : 1u);
    } else if ((desc.flags & SPRITE_RANDOM_FRAME) && def->frames > 1) {
        frame = (desc.seed * 2654435761u >> 8) % def->frames;
    } else {
        frame = sprite_frame_at(*def, desc.time);
    }
    r.frame = static_cast<u16>(frame);
    r.sprite = desc.sprite;
    return true;
}

namespace fx_batch {

void build_sprites(const Camera& cam) {
    SpriteTable& s = st();
    if (s.record_frame != cam.frame) return;
    u32 drawn = 0;
    for (u32 i = 0; i < s.record_count; ++i) {
        const SpriteRecord& r = s.records[i];
        const SpriteDef* def = sprite_def(r.sprite);
        if (!def) continue;
        const bool vm = (r.flags & SPRITE_VIEWMODEL) != 0;
        const f32 z = cam.depth(r.origin);
        if (z < -64.0f && !vm) continue;  // well behind the camera
        Layer layer = Layer::Additive;
        Blend blend = Blend::Additive;
        switch (def->render) {
            case SpriteRender::Additive: break;
            case SpriteRender::Alpha:
                layer = Layer::Alpha;
                blend = Blend::Alpha;
                break;
            case SpriteRender::AlphaTest:
                layer = Layer::Beams;
                blend = Blend::AlphaTest;
                break;
            case SpriteRender::Glow: layer = Layer::Glow; break;
        }
        if (r.flags & SPRITE_NO_DEPTH) layer = Layer::Glow;
        if (vm) layer = Layer::Viewmodel;
        f32 hw = r.half_w;
        f32 hh = r.half_h;
        if (r.min_pixels > 0.0f) {
            const f32 min_half = 0.5f * r.min_pixels * (vm ? cam.px720_vm(z) : cam.px720(z));
            const f32 m = hw < hh ? hw : hh;
            if (m < min_half && m > 0.0f) {
                const f32 k = min_half / m;
                hw *= k;
                hh *= k;
            }
        }
        Vec2 uv0, uv1;
        sprite_frame_uv(*def, r.frame, &uv0, &uv1);
        if (def->orientation == SpriteOrientation::Axial) {
            add_axial(layer, blend, def->texture_handle, z, cam, r.origin, r.axis, hw, hh, uv0, uv1, r.color);
        } else {
            add_billboard(layer, blend, def->texture_handle, z, cam, r.origin, hw, hh, r.rotation, uv0, uv1, r.color);
        }
        ++drawn;
    }
    scene_detail::stats().sprites += drawn;
}

}  // namespace fx_batch

}  // namespace grim
