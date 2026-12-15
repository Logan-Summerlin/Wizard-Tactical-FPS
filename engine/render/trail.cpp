// Trails: ribbons following a moving point (see trail.h).
#include "engine/render/trail.h"

#include <cstring>

#include "engine/core/log.h"
#include "engine/render/scene.h"
#include "engine/render/scene_internal.h"
#include "engine/render/sprite_batch.h"

namespace grim {
namespace {

struct TrailPoint {
    Vec3 pos;
    f32 age;
};

struct Trail {
    TrailDesc desc;
    TrailPoint points[kMaxTrailPoints];   // ring: oldest at `first`
    u32 first = 0;
    u32 count = 0;
    u32 generation = 0;
    bool used = false;
    bool attached = false;
};

struct TrailState {
    Trail trails[kMaxTrails];
    u32 next_generation = 1;
    SpriteId default_sprite = kSpriteNone;
    u32 default_lookup_defs = 0xFFFFFFFFu;
};

TrailState& tst() {
    static TrailState s;
    return s;
}

Trail* get(TrailHandle h) {
    if (!h.valid() || h.index >= kMaxTrails) return nullptr;
    Trail& t = tst().trails[h.index];
    return (t.used && t.generation == h.generation) ? &t : nullptr;
}

TrailPoint& at(Trail& t, u32 i) { return t.points[(t.first + i) % kMaxTrailPoints]; }

void push(Trail& t, Vec3 p) {
    const u32 cap = t.desc.max_points;
    if (t.count >= cap) {
        t.first = (t.first + 1) % kMaxTrailPoints;
        --t.count;
    }
    TrailPoint& np = t.points[(t.first + t.count) % kMaxTrailPoints];
    np.pos = p;
    np.age = 0.0f;
    ++t.count;
}

SpriteId default_sprite() {
    TrailState& s = tst();
    if (s.default_lookup_defs != sprite_def_count()) {
        s.default_sprite = sprite_find("glow_soft");
        s.default_lookup_defs = sprite_def_count();
    }
    return s.default_sprite;
}

}  // namespace

TrailHandle trail_create(const TrailDesc& desc, Vec3 start) {
    TrailState& s = tst();
    if (!is_finite(start) || !(desc.life > 0.0f)) return TrailHandle{};
    for (u32 i = 0; i < kMaxTrails; ++i) {
        Trail& t = s.trails[i];
        if (t.used) continue;
        t.desc = desc;
        if (t.desc.max_points < 2) t.desc.max_points = 2;
        if (t.desc.max_points > kMaxTrailPoints) t.desc.max_points = kMaxTrailPoints;
        if (!(t.desc.min_distance > 0.5f)) t.desc.min_distance = 0.5f;
        t.first = 0;
        t.count = 0;
        t.used = true;
        t.attached = true;
        t.generation = s.next_generation++;
        if (s.next_generation == 0) s.next_generation = 1;
        push(t, start);
        return TrailHandle{i, t.generation};
    }
    return TrailHandle{};
}

void trail_set_head(TrailHandle h, Vec3 p) {
    Trail* t = get(h);
    if (!t || !t->attached || !is_finite(p)) return;
    if (t->count < 2) {
        push(*t, p);
        return;
    }
    // The newest point follows the head; once it is min_distance away from
    // the previous fixed point a new head point starts.
    TrailPoint& head = at(*t, t->count - 1);
    const TrailPoint& prev = at(*t, t->count - 2);
    if (length_sq(p - prev.pos) >= t->desc.min_distance * t->desc.min_distance) {
        head.age = 0.0f;
        push(*t, p);
    } else {
        head.pos = p;
        head.age = 0.0f;
    }
}

void trail_release(TrailHandle h) {
    if (Trail* t = get(h)) t->attached = false;
}

void trail_destroy(TrailHandle h) {
    if (Trail* t = get(h)) {
        t->used = false;
        t->count = 0;
    }
}

bool trail_alive(TrailHandle h) { return get(h) != nullptr; }

u32 trail_point_count(TrailHandle h) {
    const Trail* t = get(h);
    return t ? t->count : 0;
}

u32 trail_count() {
    u32 n = 0;
    for (const Trail& t : tst().trails) n += t.used ? 1u : 0u;
    return n;
}

void trails_update(f32 dt) {
    if (!(dt > 0.0f)) return;
    if (dt > 0.25f) dt = 0.25f;
    for (Trail& t : tst().trails) {
        if (!t.used) continue;
        for (u32 i = 0; i < t.count; ++i) at(t, i).age += dt;
        if (t.attached && t.count > 0) at(t, t.count - 1).age = 0.0f;  // the head stays fresh
        while (t.count > 0 && at(t, 0).age >= t.desc.life) {
            t.first = (t.first + 1) % kMaxTrailPoints;
            --t.count;
        }
        if (t.count == 0 && !t.attached) t.used = false;
        // An attached trail keeps at least its head.
    }
}

namespace fx_batch {

void build_trails(const Camera& cam) {
    u32 drawn = 0;
    Vec3 pts[kMaxTrailPoints];
    f32 widths[kMaxTrailPoints];
    Vec4 colors[kMaxTrailPoints];
    for (Trail& t : tst().trails) {
        if (!t.used || t.count < 2) continue;
        const SpriteId sid = t.desc.sprite != kSpriteNone ? t.desc.sprite : default_sprite();
        const SpriteDef* def = sprite_def(sid);
        if (!def) continue;
        Bounds bb;
        for (u32 i = 0; i < t.count; ++i) {
            const TrailPoint& p = at(t, i);
            pts[i] = p.pos;
            const f32 k = clamp(p.age / t.desc.life, 0.0f, 1.0f);
            widths[i] = 0.5f * (t.desc.width_start + (t.desc.width_end - t.desc.width_start) * k);
            colors[i] = lerp(t.desc.color_start, t.desc.color_end, k);
            bb.add_point(p.pos);
        }
        if (!t.desc.viewmodel && !cam.frustum.test_bounds(bb.expanded(t.desc.width_start))) continue;
        const Layer layer = t.desc.viewmodel ? Layer::Viewmodel : (t.desc.additive ? Layer::Additive : Layer::Alpha);
        const Blend blend = t.desc.additive ? Blend::Additive : Blend::Alpha;
        const f32 sort = t.desc.additive ? 0.0f : cam.depth(pts[t.count - 1]);
        // Texture u runs over the whole trail once (head at u = 0).
        f32 total = 0.0f;
        for (u32 i = 1; i < t.count; ++i) total += length(pts[i] - pts[i - 1]);
        const f32 per_unit = total > 1e-3f ? 1.0f / total : 0.0f;
        add_ribbon(layer, blend, def->texture_handle, sort, cam, pts, widths, colors, Vec4(), t.count, 0.0f, per_unit,
                   t.desc.min_pixels);
        ++drawn;
    }
    scene_detail::stats().trails += drawn;
}

}  // namespace fx_batch

namespace scene_detail {
bool trails_init() { return true; }
void trails_shutdown() { trails_clear(); }
void trails_clear() {
    for (Trail& t : tst().trails) {
        t.used = false;
        t.count = 0;
    }
}
}  // namespace scene_detail

}  // namespace grim
