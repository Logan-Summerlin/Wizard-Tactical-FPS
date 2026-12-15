// Particle pool, simulation and quad building (see particle.h).
#include "engine/render/particle.h"

#include <cmath>
#include <cstring>

#include "engine/core/log.h"
#include "engine/core/memory.h"
#include "engine/render/render.h"
#include "engine/render/scene.h"
#include "engine/render/scene_internal.h"
#include "engine/render/sprite_batch.h"

namespace grim {
namespace {

struct Particle {
    Vec3 pos;
    f32 age;
    Vec3 vel;
    f32 life;
    Vec3 sort_origin;
    f32 inv_life;
    Vec4 c0;
    Vec4 c1;
    f32 size0, size1;
    f32 rot, rot_speed;  // radians, radians/s
    f32 gravity, drag;
    f32 pix_min, pix_max;
    SpriteId sprite;
    u16 frame;
    ParticleKind kind;
    u8 flags;
    u16 pad;
};

struct ParticleState {
    Particle* parts = nullptr;  // dense: [0, alive)
    u32 alive = 0;
    ParticlePoolStats stats;
    SpriteId pixel_sprite = kSpriteNone;
    u32 pixel_sprite_lookup_defs = 0xFFFFFFFFu;
};

ParticleState& ps() {
    static ParticleState s;
    return s;
}

SpriteId pixel_sprite() {
    ParticleState& s = ps();
    // Re-resolve when the sprite table changes size (reload).
    if (s.pixel_sprite_lookup_defs != sprite_def_count()) {
        s.pixel_sprite = sprite_find("pixel");
        s.pixel_sprite_lookup_defs = sprite_def_count();
    }
    return s.pixel_sprite;
}

// Index of the cosmetic particle closest to its death, or ~0.
u32 oldest_cosmetic() {
    ParticleState& s = ps();
    u32 best = ~0u;
    f32 best_t = -1.0f;
    for (u32 i = 0; i < s.alive; ++i) {
        const Particle& p = s.parts[i];
        if (p.flags & PARTICLE_GAMEPLAY) continue;
        const f32 t = p.age * p.inv_life;
        if (t > best_t) {
            best_t = t;
            best = i;
        }
    }
    return best;
}

}  // namespace

bool particles_init_pool() {
    ParticleState& s = ps();
    if (s.parts) return true;
    s.parts = static_cast<Particle*>(mem_alloc(sizeof(Particle) * kMaxParticles, 16, MemTag::Effects));
    if (!s.parts) return false;
    s.alive = 0;
    s.stats = ParticlePoolStats{};
    s.stats.capacity = kMaxParticles;
    return true;
}

bool particle_spawn(const ParticleSpawn& spawn) {
    ParticleState& s = ps();
    if (!s.parts) return false;
    if (!(spawn.life > 0.0f) || !is_finite(spawn.origin) || !is_finite(spawn.velocity)) return false;
    u32 slot = s.alive;
    if (s.alive >= kMaxParticles) {
        if (!(spawn.flags & PARTICLE_GAMEPLAY)) {
            ++s.stats.dropped;
            return false;
        }
        slot = oldest_cosmetic();
        if (slot == ~0u) {
            ++s.stats.dropped;
            return false;
        }
        ++s.stats.reclaimed;
    } else {
        ++s.alive;
    }
    Particle& p = s.parts[slot];
    p.pos = spawn.origin;
    p.vel = spawn.velocity;
    p.sort_origin = spawn.sort_origin;
    p.age = 0.0f;
    p.life = spawn.life;
    p.inv_life = 1.0f / spawn.life;
    p.c0 = spawn.color_start;
    p.c1 = spawn.color_end;
    p.size0 = spawn.size_start > 0.0f ? spawn.size_start : 0.0f;
    p.size1 = spawn.size_end > 0.0f ? spawn.size_end : 0.0f;
    p.rot = spawn.rotation * kDegToRad;
    p.rot_speed = spawn.rotation_speed * kDegToRad;
    p.gravity = is_finite(spawn.gravity) ? spawn.gravity : 0.0f;
    p.drag = spawn.drag > 0.0f ? spawn.drag : 0.0f;
    p.pix_min = spawn.pixel_min;
    p.pix_max = spawn.pixel_max > spawn.pixel_min ? spawn.pixel_max : spawn.pixel_min;
    p.sprite = spawn.sprite;
    p.frame = spawn.frame;
    p.kind = spawn.kind;
    p.flags = spawn.flags;
    p.pad = 0;
    ++s.stats.spawned;
    return true;
}

void particles_update(f32 dt) {
    ParticleState& s = ps();
    if (!s.parts || !(dt > 0.0f)) return;
    if (dt > 0.25f) dt = 0.25f;
    const f32 g = kParticleGravity * dt;
    u32 i = 0;
    while (i < s.alive) {
        Particle& p = s.parts[i];
        p.age += dt;
        if (p.age >= p.life) {
            p = s.parts[--s.alive];  // swap-remove; re-test slot i
            continue;
        }
        p.vel.z -= p.gravity * g;
        if (p.drag > 0.0f) p.vel *= 1.0f / (1.0f + p.drag * dt);
        p.pos += p.vel * dt;
        p.rot += p.rot_speed * dt;
        ++i;
    }
}

void particles_clear_all() {
    ParticleState& s = ps();
    s.alive = 0;
    const u32 cap = s.stats.capacity;
    s.stats = ParticlePoolStats{};
    s.stats.capacity = cap;
}

ParticlePoolStats particle_pool_stats() {
    ParticlePoolStats st = ps().stats;
    st.alive = ps().alive;
    return st;
}

bool particle_get(u32 i, ParticleView* out) {
    const ParticleState& s = ps();
    if (!s.parts || i >= s.alive || !out) return false;
    const Particle& p = s.parts[i];
    out->position = p.pos;
    out->velocity = p.vel;
    out->age = p.age;
    out->life = p.life;
    out->flags = p.flags;
    return true;
}

namespace fx_batch {

void build_particles(const Camera& cam) {
    ParticleState& s = ps();
    if (!s.parts || s.alive == 0) return;
    const SpriteId pixel = pixel_sprite();
    u32 drawn = 0;
    for (u32 i = 0; i < s.alive; ++i) {
        const Particle& p = s.parts[i];
        const bool vm = (p.flags & PARTICLE_VIEWMODEL) != 0;
        const f32 z = cam.depth(p.pos);
        if (!vm && (z < 1.0f || !cam.frustum.test_sphere(p.pos, (p.size0 > p.size1 ? p.size0 : p.size1) + 1.0f)))
            continue;
        const SpriteId sid = p.kind == ParticleKind::Pixel ? (p.sprite != kSpriteNone ? p.sprite : pixel) : p.sprite;
        const SpriteDef* def = sprite_def(sid);
        if (!def) continue;
        const f32 t = p.age * p.inv_life;
        Vec4 c = lerp(p.c0, p.c1, t);
        if (p.flags & PARTICLE_NEAR_FADE) {
            const f32 d = length(p.pos - cam.origin);
            c.w *= saturate((d - 16.0f) * (1.0f / 64.0f));
        }
        if (!(c.w > 0.004f)) continue;
        f32 size = p.size0 + (p.size1 - p.size0) * t;
        if (p.kind == ParticleKind::Pixel) {
            const f32 px = vm ? cam.px720_vm(z) : cam.px720(z);
            size = clamp(size, p.pix_min * px, p.pix_max * px);
        }
        if (!(size > 0.0f)) continue;
        u32 frame = p.frame;
        if ((p.flags & PARTICLE_ANIMATE) && def->frames > 1) {
            frame = static_cast<u32>(t * static_cast<f32>(def->frames));
            if (frame >= def->frames) frame = def->frames - 1u;
        }
        Vec2 uv0, uv1;
        sprite_frame_uv(*def, frame, &uv0, &uv1);
        Layer layer = Layer::Additive;
        Blend blend = Blend::Additive;
        const bool alpha = (p.flags & PARTICLE_ALPHA) ||
                           (!(p.flags & PARTICLE_ADDITIVE) &&
                            (def->render == SpriteRender::Alpha || def->render == SpriteRender::AlphaTest));
        if (alpha) {
            layer = Layer::Alpha;
            blend = Blend::Alpha;
        }
        if (vm) layer = Layer::Viewmodel;
        const f32 sort = alpha ? cam.depth(p.sort_origin) : 0.0f;
        add_billboard(layer, blend, def->texture_handle, sort, cam, p.pos, size * 0.5f, size * 0.5f, p.rot, uv0, uv1,
                      c);
        ++drawn;
    }
    SceneStats& st = scene_detail::stats();
    st.particles += drawn;
    st.particles_alive = s.alive;
    render_stats().particles += drawn;
}

}  // namespace fx_batch

namespace scene_detail {

bool particles_init() { return particles_init_pool(); }

void particles_shutdown() {
    ParticleState& s = ps();
    mem_free(s.parts);
    s.parts = nullptr;
    s.alive = 0;
}

}  // namespace scene_detail

}  // namespace grim
