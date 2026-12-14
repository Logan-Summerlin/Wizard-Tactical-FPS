// Beams: jagged segmented ribbons (see beam.h).
#include "engine/render/beam.h"

#include <cmath>

#include "engine/core/log.h"
#include "engine/core/rng.h"
#include "engine/render/render.h"
#include "engine/render/scene.h"
#include "engine/render/scene_internal.h"
#include "engine/render/sprite_batch.h"

namespace grim {
namespace {

struct BeamState {
    BeamDesc beams[kMaxBeamsPerFrame];
    u32 count = 0;
    u64 frame = ~0ull;
    SpriteId default_sprite = kSpriteNone;
    u32 default_lookup_defs = 0xFFFFFFFFu;
    bool logged_full = false;
};

BeamState& bms() {
    static BeamState s;
    return s;
}

SpriteId default_sprite() {
    BeamState& s = bms();
    if (s.default_lookup_defs != sprite_def_count()) {
        s.default_sprite = sprite_find("beam_lightning");
        s.default_lookup_defs = sprite_def_count();
    }
    return s.default_sprite;
}

// Two unit vectors perpendicular to `dir` (unit) and to each other.
void perpendiculars(Vec3 dir, Vec3* u, Vec3* v) {
    const Vec3 helper = std::fabs(dir.z) < 0.9f ? Vec3(0.0f, 0.0f, 1.0f) : Vec3(1.0f, 0.0f, 0.0f);
    *u = normalize(cross(dir, helper));
    *v = cross(dir, *u);
}

u32 mix32(u32 a, u32 b) {
    u64 x = (static_cast<u64>(a) << 32) ^ b ^ 0x9e3779b97f4a7c15ull;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
    x ^= x >> 31;
    return static_cast<u32>(x ^ (x >> 32));
}

void emit_beam(const fx_batch::Camera& cam, const BeamDesc& b) {
    using namespace fx_batch;
    const SpriteId sid = b.sprite != kSpriteNone ? b.sprite : default_sprite();
    const SpriteDef* def = sprite_def(sid);
    if (!def) return;
    const u32 window = beam_noise_seed(b.seed, b.time, b.noise_rate);
    Vec3 pts[kMaxBeamSegments + 1];
    const u32 n = beam_generate_points(b.start, b.end, b.segments, b.noise, window, pts, kMaxBeamSegments + 1);
    if (n < 2) return;
    f32 widths[kMaxBeamSegments + 1];
    for (u32 i = 0; i < n; ++i) widths[i] = b.width * 0.5f;
    const bool vm = (b.flags & BEAM_VIEWMODEL) != 0;
    const bool alpha = (b.flags & BEAM_ALPHA) != 0;
    const Layer layer = vm ? Layer::Viewmodel : (alpha ? Layer::Alpha : Layer::Beams);
    const Blend blend = alpha ? Blend::Alpha : Blend::Additive;
    const f32 tile = b.tile_length > 1.0f ? b.tile_length : 1.0f;
    const f32 u0 = -b.scroll * b.time;
    const f32 sort = alpha ? cam.depth((b.start + b.end) * 0.5f) : 0.0f;
    add_ribbon(layer, blend, def->texture_handle, sort, cam, pts, widths, nullptr, b.color, n, u0, 1.0f / tile,
               b.min_pixels);
    // Forks: start at an interior point and bend away from the beam.
    const u32 branches = b.branches < kMaxBeamBranches ? b.branches : kMaxBeamBranches;
    if (branches == 0 || n < 4) return;
    Rng rng(window, 0xB4A7Cu);
    const Vec3 main_dir = normalize(b.end - b.start);
    Vec3 pu, pv;
    perpendiculars(main_dir, &pu, &pv);
    const f32 total = length(b.end - b.start);
    for (u32 k = 0; k < branches; ++k) {
        const u32 at = 1u + static_cast<u32>(rng.next_below(n - 2u));
        const f32 remaining = total * (1.0f - static_cast<f32>(at) / static_cast<f32>(n - 1));
        const f32 len = remaining * clamp(b.branch_length, 0.05f, 1.0f) * rng.range_f32(0.6f, 1.0f);
        if (len < 8.0f) continue;
        const f32 ang = rng.range_f32(0.0f, kTwoPi);
        const Vec3 bend = pu * std::cos(ang) + pv * std::sin(ang);
        const Vec3 dir = normalize(main_dir + bend * rng.range_f32(0.5f, 1.0f));
        const Vec3 s = pts[at];
        const Vec3 e = s + dir * len;
        const u32 segs = b.segments / 3 > 2 ? b.segments / 3 : 2;
        Vec3 bp[kMaxBeamSegments + 1];
        const u32 bn = beam_generate_points(s, e, segs, b.noise * 0.6f, mix32(window, k + 1), bp, kMaxBeamSegments + 1);
        f32 bw[kMaxBeamSegments + 1];
        for (u32 i = 0; i < bn; ++i) {
            // Taper to a point at the fork's end.
            const f32 t = static_cast<f32>(i) / static_cast<f32>(bn - 1);
            bw[i] = b.width * 0.5f * clamp(b.branch_width, 0.05f, 1.0f) * (1.0f - 0.7f * t);
        }
        Vec4 c = b.color;
        c.w *= 0.75f;
        add_ribbon(layer, blend, def->texture_handle, sort, cam, bp, bw, nullptr, c, bn, u0, 1.0f / tile,
                   b.min_pixels * 0.5f);
    }
}

}  // namespace

bool beam_add(const BeamDesc& desc) {
    BeamState& s = bms();
    if (!is_finite(desc.start) || !is_finite(desc.end) || !(desc.width > 0.0f) || !(desc.color.w > 0.0f)) return false;
    if (s.frame != render_frame_index()) {
        s.frame = render_frame_index();
        s.count = 0;
    }
    if (s.count >= kMaxBeamsPerFrame) {
        if (!s.logged_full) log_warn("beams: more than %u beams in one frame", kMaxBeamsPerFrame);
        s.logged_full = true;
        return false;
    }
    s.beams[s.count++] = desc;
    return true;
}

u32 beam_noise_seed(u32 seed, f32 time, f32 rate) {
    u32 window = 0;
    if (rate > 0.0f && time > 0.0f) {
        const f64 w = std::floor(static_cast<f64>(time) * static_cast<f64>(rate));
        window = w < 4.0e9 ? static_cast<u32>(w) : 0u;
    }
    return mix32(seed, window);
}

u32 beam_generate_points(Vec3 start, Vec3 end, u32 segments, f32 noise, u32 window_seed, Vec3* out, u32 max_out) {
    if (!out || max_out < 2) return 0;
    if (segments < 1) segments = 1;
    if (segments > kMaxBeamSegments) segments = kMaxBeamSegments;
    if (segments + 1 > max_out) segments = max_out - 1;
    const Vec3 delta = end - start;
    const f32 len = length(delta);
    out[0] = start;
    out[segments] = end;
    if (!(noise > 0.0f) || !(len > 1e-3f)) {
        for (u32 i = 1; i < segments; ++i) out[i] = start + delta * (static_cast<f32>(i) / static_cast<f32>(segments));
        return segments + 1;
    }
    Vec3 u, v;
    perpendiculars(delta / len, &u, &v);
    Rng rng(window_seed, 0x6EA3u);
    for (u32 i = 1; i < segments; ++i) {
        const f32 t = static_cast<f32>(i) / static_cast<f32>(segments);
        const f32 env = min(1.0f, 4.0f * min(t, 1.0f - t));
        const f32 a = rng.range_f32(-1.0f, 1.0f) * noise * env;
        const f32 b = rng.range_f32(-1.0f, 1.0f) * noise * env;
        out[i] = start + delta * t + u * a + v * b;
    }
    return segments + 1;
}

namespace fx_batch {

void build_beams(const Camera& cam) {
    BeamState& s = bms();
    if (s.frame != cam.frame) return;
    u32 drawn = 0;
    for (u32 i = 0; i < s.count; ++i) {
        const BeamDesc& b = s.beams[i];
        if (!(b.flags & BEAM_VIEWMODEL)) {
            Bounds bb;
            bb.add_point(b.start);
            bb.add_point(b.end);
            if (!cam.frustum.test_bounds(bb.expanded(b.noise + b.width))) continue;
        }
        emit_beam(cam, b);
        ++drawn;
    }
    scene_detail::stats().beams += drawn;
}

}  // namespace fx_batch

namespace scene_detail {
bool beams_init() { return true; }
void beams_shutdown() { bms().count = 0; }
void beams_clear() { bms().count = 0; }
}  // namespace scene_detail

}  // namespace grim
