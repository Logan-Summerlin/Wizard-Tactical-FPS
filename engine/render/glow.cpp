// Glow sprites and flares with occlusion fading (see glow.h).
#include "engine/render/glow.h"

#include <cmath>

#include "engine/core/log.h"
#include "engine/render/render.h"
#include "engine/render/scene.h"
#include "engine/render/scene_internal.h"
#include "engine/render/sprite_batch.h"

namespace grim {
namespace {

constexpr f64 kGlowEvictSeconds = 2.0;
constexpr u32 kMaxProbe = 64;

struct GlowEntry {
    u32 id = 0;         // 0 = never used
    f32 fade = 0.0f;
    f32 target = 1.0f;
    f64 last_seen = -1e9;
    u64 traced_frame = 0;
};

struct GlowState {
    GlowDesc glows[kMaxGlowsPerFrame];
    u32 count = 0;
    u64 frame = ~0ull;
    GlowEntry cache[kMaxGlowCacheEntries];
    u32 trace_cursor = 0;
    SpriteId default_sprite = kSpriteNone;
    u32 default_lookup_defs = 0xFFFFFFFFu;
    bool logged_full = false;
};

GlowState& gs() {
    static GlowState s;
    return s;
}

static_assert((kMaxGlowCacheEntries & (kMaxGlowCacheEntries - 1)) == 0, "power of two");

u32 hash_id(u32 id) {
    u32 x = id * 0x9E3779B1u;
    x ^= x >> 16;
    return x & (kMaxGlowCacheEntries - 1);
}

// Finds the entry of `id` or claims one (a never-used or stale slot within
// the probe window, else the stalest one). Never fails.
GlowEntry& find_or_claim(u32 id, f64 now, bool* fresh) {
    GlowState& s = gs();
    const u32 h = hash_id(id);
    for (u32 k = 0; k < kMaxProbe; ++k) {
        GlowEntry& e = s.cache[(h + k) & (kMaxGlowCacheEntries - 1)];
        if (e.id == id) {
            *fresh = false;
            return e;
        }
        if (e.id == 0) break;
    }
    GlowEntry* best = nullptr;
    for (u32 k = 0; k < kMaxProbe; ++k) {
        GlowEntry& e = s.cache[(h + k) & (kMaxGlowCacheEntries - 1)];
        if (e.id == 0 || now - e.last_seen > kGlowEvictSeconds) {
            best = &e;
            break;
        }
        if (!best || e.last_seen < best->last_seen) best = &e;
    }
    *best = GlowEntry{};
    best->id = id;
    *fresh = true;
    return *best;
}

SpriteId default_sprite() {
    GlowState& s = gs();
    if (s.default_lookup_defs != sprite_def_count()) {
        s.default_sprite = sprite_find("glow_soft");
        s.default_lookup_defs = sprite_def_count();
    }
    return s.default_sprite;
}

}  // namespace

bool glow_add(const GlowDesc& desc) {
    GlowState& s = gs();
    if (!is_finite(desc.origin) || !(desc.color.w > 0.0f)) return false;
    if (s.frame != render_frame_index()) {
        s.frame = render_frame_index();
        s.count = 0;
    }
    if (s.count >= kMaxGlowsPerFrame) {
        if (!s.logged_full) log_warn("glows: more than %u glows in one frame", kMaxGlowsPerFrame);
        s.logged_full = true;
        return false;
    }
    s.glows[s.count++] = desc;
    return true;
}

u32 glow_make_id(u32 a, u32 b) {
    u32 x = a * 0x85EBCA6Bu ^ (b + 0x632BE59Bu) * 0xC2B2AE35u;
    x ^= x >> 15;
    return x != 0 ? x : 1u;
}

f32 glow_pixel_size(f32 size, f32 depth, f32 tan_half_fovy, i32 viewport_height, f32 min_pixels_720) {
    if (viewport_height <= 0) return 0.0f;
    const f32 h = static_cast<f32>(viewport_height);
    const f32 z = depth > 1.0f ? depth : 1.0f;
    const f32 world_per_px = 2.0f * z * (tan_half_fovy > 1e-4f ? tan_half_fovy : 1e-4f) / h;
    const f32 px = size / world_per_px;
    const f32 min_px = min_pixels_720 * h / 720.0f;
    return px > min_px ? px : min_px;
}

f32 glow_fade_step(f32 current, f32 target, f32 dt) {
    if (!(dt > 0.0f)) return current;
    const f32 step = dt / kGlowFadeSeconds;
    if (current < target) return current + step < target ? current + step : target;
    return current - step > target ? current - step : target;
}

namespace fx_batch {

void build_glows(const Camera& cam) {
    GlowState& s = gs();
    if (s.frame != cam.frame || s.count == 0) return;
    const SpriteId fallback = default_sprite();
    u32 traces = 0;
    u32 drawn = 0;
    const f32 dt = cam.dt > 0.0f ? cam.dt : 0.0f;
    for (u32 n = 0; n < s.count; ++n) {
        const GlowDesc& g = s.glows[(n + s.trace_cursor) % s.count];   // rotate who gets the trace budget
        const bool vm = (g.flags & GLOW_VIEWMODEL) != 0;
        const f32 z = cam.depth(g.origin);
        if (!vm && z < 1.0f) continue;
        const SpriteId sid = g.sprite != kSpriteNone ? g.sprite : fallback;
        const SpriteDef* def = sprite_def(sid);
        if (!def) continue;
        f32 alpha = g.color.w;
        const f32 dist = length(g.origin - cam.origin);
        if (g.fade_distance > 0.0f) alpha *= saturate(1.0f - dist / g.fade_distance);
        // Occlusion.
        if (!vm && !(g.flags & GLOW_NO_OCCLUSION) && render_scene_collision()) {
            const Vec3 to = dist > 4.0f ? g.origin - (g.origin - cam.origin) * (4.0f / dist) : cam.origin;
            if (g.id != 0) {
                bool fresh = false;
                GlowEntry& e = find_or_claim(g.id, cam.time, &fresh);
                if (traces < kMaxGlowTracesPerFrame || fresh) {
                    e.target = render_scene_visible(cam.origin, to) ? 1.0f : 0.0f;
                    e.traced_frame = cam.frame;
                    ++traces;
                }
                e.fade = fresh ? e.target : glow_fade_step(e.fade, e.target, dt);
                e.last_seen = cam.time;
                alpha *= e.fade;
            } else if (traces < kMaxGlowTracesPerFrame) {
                ++traces;
                if (!render_scene_visible(cam.origin, to)) continue;
            }
        }
        if (!(alpha > 0.002f)) continue;
        f32 half = 0.0f;
        const f32 px = vm ? cam.px720_vm(z) : cam.px720(z);
        if (g.screen_size > 0.0f) {
            half = 0.5f * g.screen_size * px;
        } else {
            half = 0.5f * g.size;
            const f32 min_half = 0.5f * g.min_pixels * px;
            if (half < min_half) half = min_half;
        }
        Vec2 uv0, uv1;
        sprite_frame_uv(*def, 0, &uv0, &uv1);
        const Vec4 c(g.color.x, g.color.y, g.color.z, alpha);
        add_billboard(vm ? Layer::Viewmodel : Layer::Glow, Blend::Additive, def->texture_handle, 0.0f, cam, g.origin, half,
                      half, g.rotation * kDegToRad, uv0, uv1, c);
        ++drawn;
    }
    s.trace_cursor = s.count > 0 ? (s.trace_cursor + traces) % s.count : 0;
    scene_detail::stats().glows += drawn;
}

}  // namespace fx_batch

namespace scene_detail {
bool glows_init() {
    glows_clear();
    return true;
}
void glows_shutdown() { glows_clear(); }
void glows_clear() {
    GlowState& s = gs();
    for (GlowEntry& e : s.cache) e = GlowEntry{};
    s.count = 0;
    s.trace_cursor = 0;
}
}  // namespace scene_detail

}  // namespace grim
