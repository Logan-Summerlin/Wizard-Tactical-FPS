// Effect instances: spawning, timing, emission and hints (see fx.h).
#include "engine/render/fx.h"

#include <cmath>
#include <cstring>

#include "engine/core/log.h"
#include "engine/core/memory.h"
#include "engine/core/rng.h"
#include "engine/render/beam.h"
#include "engine/render/decal.h"
#include "engine/render/glow.h"
#include "engine/render/lights.h"
#include "engine/render/particle.h"
#include "engine/render/render.h"
#include "engine/render/scene.h"
#include "engine/render/scene_internal.h"
#include "engine/render/sprite.h"
#include "engine/render/trail.h"
#include "engine/render/view.h"

namespace grim {
namespace {

constexpr u32 kMaxShakesPerFrame = 64;
constexpr u32 kMaxParticlesPerEmitStep = 512;

struct CompState {
    f32 emit_accum = 0.0f;
    Vec3 last_origin;
    TrailHandle trail;
    bool started = false;
    bool done = false;
    f32 rotation = 0.0f;  // degrees, random_rotation
};

struct Instance {
    FxId def = kFxNone;
    u32 generation = 0;
    bool used = false;
    bool stopping = false;
    bool updated = false;  // first fx_update ran (age starts advancing after it)
    f32 age = 0.0f;
    f32 stop_age = 0.0f;
    u64 order = 0;
    u32 seed = 0;
    FxSpawnParams params;
    Vec3 start;  // beam start (fx_set_endpoints) = origin by default
    CompState comps[kMaxFxComponentsPerEffect];
};

struct Shake {
    Vec3 origin;
    f32 amplitude;
    f32 radius;
};

struct FxState {
    bool initialized = false;
    Instance* instances = nullptr;  // kMaxFxInstances
    u32 next_generation = 1;
    u64 spawn_counter = 0;
    u32 seed_counter = 0x1234567u;
    u32 active = 0;
    Rng rng{0xF00DFACEull, 7};
    FxSoundEvent sounds[kMaxFxSoundEvents];
    u32 sound_head = 0;  // oldest
    u32 sound_count = 0;
    Shake shakes[kMaxShakesPerFrame];
    u32 shake_count = 0;
    u32 dlights_this_frame = 0;
};

FxState& fs() {
    static FxState s;
    return s;
}

Instance* get(FxHandle h) {
    FxState& s = fs();
    if (!s.instances || !h.valid() || h.index >= kMaxFxInstances) return nullptr;
    Instance& i = s.instances[h.index];
    return (i.used && i.generation == h.generation) ? &i : nullptr;
}

void free_instance(Instance& inst, bool destroy_trails) {
    const FxDef* def = fx_def(inst.def);
    if (def) {
        for (u32 c = 0; c < def->component_count && c < kMaxFxComponentsPerEffect; ++c) {
            CompState& cs = inst.comps[c];
            if (cs.trail.valid()) {
                if (destroy_trails) trail_destroy(cs.trail);
                else trail_release(cs.trail);
            }
            cs.trail = TrailHandle{};
        }
    }
    inst.used = false;
    inst.generation = 0;
    FxState& s = fs();
    if (s.active > 0) --s.active;
}

void push_sound(const char* sound, Vec3 origin, i32 owner, FxId id) {
    FxState& s = fs();
    if (s.sound_count == kMaxFxSoundEvents) {  // drop the oldest
        s.sound_head = (s.sound_head + 1) % kMaxFxSoundEvents;
        --s.sound_count;
    }
    FxSoundEvent& e = s.sounds[(s.sound_head + s.sound_count) % kMaxFxSoundEvents];
    e.sound = sound;
    e.origin = origin;
    e.owner_key = owner;
    e.fx = id;
    ++s.sound_count;
}

Vec3 random_unit(Rng& rng) {
    // Uniform on the sphere.
    const f32 z = rng.range_f32(-1.0f, 1.0f);
    const f32 a = rng.range_f32(0.0f, kTwoPi);
    const f32 r = std::sqrt(max(0.0f, 1.0f - z * z));
    return Vec3(r * std::cos(a), r * std::sin(a), z);
}

// Uniform direction in the cone of half angle `angle_deg` around `axis`.
Vec3 random_in_cone(Rng& rng, Vec3 axis, f32 angle_deg) {
    const f32 cos_max = std::cos(clamp(angle_deg, 0.0f, 180.0f) * kDegToRad);
    const f32 c = lerp(1.0f, cos_max, rng.next_f32());
    const f32 sn = std::sqrt(max(0.0f, 1.0f - c * c));
    const f32 phi = rng.range_f32(0.0f, kTwoPi);
    Vec3 u, v;
    perpendicular_basis(axis, &u, &v);
    return axis * c + (u * std::cos(phi) + v * std::sin(phi)) * sn;
}

Vec3 axis_vector(const FxComponentDef& d, const Instance& inst, Rng& rng) {
    switch (d.axis) {
        case FxAxis::Normal: return normalize_or(inst.params.normal, Vec3(0.0f, 0.0f, 1.0f));
        case FxAxis::Direction: return normalize_or(inst.params.direction, Vec3(1.0f, 0.0f, 0.0f));
        case FxAxis::Back: return -normalize_or(inst.params.direction, Vec3(1.0f, 0.0f, 0.0f));
        case FxAxis::Up: return Vec3(0.0f, 0.0f, 1.0f);
        case FxAxis::Random: return random_unit(rng);
        case FxAxis::Outward: break;  // per particle (emit_particles); the normal stands in
    }
    return normalize_or(inst.params.normal, Vec3(0.0f, 0.0f, 1.0f));
}

// The axis a cone's disc or a ring lies about: the emission axis, or the spawn normal for an
// outward emitter (a ring on the floor spreading across it).
Vec3 plane_axis(const FxComponentDef& d, const Instance& inst, Rng& rng) {
    return d.axis == FxAxis::Outward ? normalize_or(inst.params.normal, Vec3(0.0f, 0.0f, 1.0f))
                                     : axis_vector(d, inst, rng);
}

Vec3 component_origin(const FxComponentDef& d, const Instance& inst) {
    const f32 sc = d.scale_with_spawn ? inst.params.scale : 1.0f;
    return inst.params.origin + d.offset * sc +
           normalize_or(inst.params.normal, Vec3(0.0f, 0.0f, 1.0f)) * (d.normal_offset * sc) +
           normalize_or(inst.params.direction, Vec3(1.0f, 0.0f, 0.0f)) * (d.direction_offset * sc);
}

Vec3 component_color(const FxComponentDef& d, const Instance& inst, f32 t) {
    Vec3 c = d.color;
    if (d.color_end.x >= 0.0f) c = lerp(d.color, d.color_end, t);
    if (d.tint) c *= inst.params.tint;
    return c;
}

f32 component_alpha(const FxComponentDef& d, const Instance& inst, f32 t) {
    const f32 a = d.alpha_end >= 0.0f ? lerp(d.alpha, d.alpha_end, t) : d.alpha;
    return a * inst.params.alpha;
}

// sqrt keeps light radii from growing as fast as sprite sizes with spawn scale.
f32 sqrt_scale(f32 v) { return v > 0.0f ? std::sqrt(v) : 0.0f; }

f32 pulse(const FxComponentDef& d, f32 time) {
    if (!(d.pulse_hz > 0.0f) || !(d.pulse_amount > 0.0f)) return 1.0f;
    return 1.0f - d.pulse_amount * (0.5f + 0.5f * std::sin(time * d.pulse_hz * kTwoPi));
}

void emit_particles(const FxComponentDef& d, const Instance& inst, u32 count, Vec3 from, Vec3 to, Rng& rng) {
    const bool gameplay = d.gameplay;
    const f32 sc = d.scale_with_spawn ? inst.params.scale : 1.0f;
    const SpriteDef* sdef = sprite_def(d.sprite);
    const u32 frames = sdef ? sdef->frames : 1u;
    for (u32 i = 0; i < count; ++i) {
        const f32 along = count > 1 ? static_cast<f32>(i) / static_cast<f32>(count) : 0.0f;
        const Vec3 base = lerp(from, to, along);
        Vec3 p = base;
        switch (d.shape) {
            case FxShape::Point: break;
            case FxShape::Sphere: p += random_unit(rng) * (d.radius * sc * std::cbrt(rng.next_f32())); break;
            case FxShape::Box:
                p += Vec3(rng.range_f32(-d.extents.x, d.extents.x), rng.range_f32(-d.extents.y, d.extents.y),
                          rng.range_f32(-d.extents.z, d.extents.z)) *
                     sc;
                break;
            case FxShape::Cone:
            case FxShape::Ring: {
                Vec3 u, v;
                perpendicular_basis(plane_axis(d, inst, rng), &u, &v);
                const f32 r = d.radius * sc * (d.shape == FxShape::Ring ? 1.0f : std::sqrt(rng.next_f32()));
                const f32 a = rng.range_f32(0.0f, kTwoPi);
                p += (u * std::cos(a) + v * std::sin(a)) * r;
                break;
            }
        }
        const Vec3 axis =
            d.axis == FxAxis::Outward ? normalize_or(p - base, axis_vector(d, inst, rng)) : axis_vector(d, inst, rng);
        const Vec3 dir = d.axis == FxAxis::Random ? axis : random_in_cone(rng, axis, d.cone_angle);
        const f32 speed =
            rng.range_f32(d.speed_min, d.speed_max > d.speed_min ? d.speed_max : d.speed_min + 1e-6f) * sc;
        ParticleSpawn ps;
        ps.origin = p;
        ps.velocity = dir * speed + inst.params.velocity * d.inherit_velocity;
        ps.sort_origin = inst.params.origin;
        ps.life = rng.range_f32(d.life_min, d.life_max > d.life_min ? d.life_max : d.life_min + 1e-6f);
        ps.size_start = d.size_start * sc;
        ps.size_end = (d.size_end >= 0.0f ? d.size_end : d.size_start) * sc;
        const Vec3 c0 = component_color(d, inst, 0.0f);
        const Vec3 c1 = component_color(d, inst, 1.0f);
        ps.color_start = Vec4(c0, component_alpha(d, inst, 0.0f));
        ps.color_end = Vec4(c1, d.alpha_end >= 0.0f ? component_alpha(d, inst, 1.0f) : 0.0f);
        ps.gravity = d.gravity;
        ps.drag = d.drag;
        ps.rotation = d.random_rotation ? rng.range_f32(0.0f, 360.0f) : d.rotation;
        ps.rotation_speed = rng.range_f32(d.spin_min, d.spin_max > d.spin_min ? d.spin_max : d.spin_min + 1e-6f);
        ps.pixel_min = d.pixel_min;
        ps.pixel_max = d.pixel_max;
        ps.sprite = d.sprite;
        ps.frame = d.random_frame && frames > 1 ? static_cast<u16>(rng.next_below(frames)) : 0;
        ps.kind = d.pixel ? ParticleKind::Pixel : ParticleKind::Sprite;
        u8 flags = PARTICLE_NONE;
        if (gameplay) flags |= PARTICLE_GAMEPLAY;
        if (d.animate) flags |= PARTICLE_ANIMATE;
        if (inst.params.flags & FX_SPAWN_VIEWMODEL) flags |= PARTICLE_VIEWMODEL;
        if (inst.params.flags & FX_SPAWN_OWNER) flags |= PARTICLE_NEAR_FADE;
        if (d.blend == FxBlendOverride::Additive) flags |= PARTICLE_ADDITIVE;
        if (d.blend == FxBlendOverride::Alpha) flags |= PARTICLE_ALPHA;
        ps.flags = flags;
        particle_spawn(ps);
    }
}

// What the component types need to know about one update of one component
// (filled by update_component).
struct ComponentStep {
    u32 index = 0;        // component index within the effect
    Vec3 origin;          // world position this frame
    f32 local = 0.0f;     // seconds since the component started
    f32 dt = 0.0f;        // frame time
    f32 t = 0.0f;         // 0..1 through the active phase (0 when it has no fixed length)
    f32 fade = 1.0f;      // 1 while active, falling to 0 over fade_out
    f32 sc = 1.0f;        // spawn scale for sizes (1 unless scale_with_spawn)
    bool first = false;   // first update of this component
    bool active = false;  // still in its active phase
    bool vm = false;      // drawn with the viewmodel
};

// The update_* functions below draw or advance one component type for this
// frame. Like update_component they return false when the component is
// finished.

bool update_sprite(const FxComponentDef& d, const Instance& inst, const CompState& cs, const ComponentStep& step) {
    SpriteDrawDesc sd;
    sd.sprite = d.sprite;
    sd.origin = step.origin;
    const f32 se = d.scale_end >= 0.0f ? d.scale_end : d.scale;
    sd.scale = lerp(d.scale, se, step.t) * step.sc;
    sd.rotation = cs.rotation;
    sd.color =
        Vec4(component_color(d, inst, step.t), component_alpha(d, inst, step.t) * step.fade * pulse(d, inst.age));
    sd.time = step.local;
    sd.axis = normalize_or(inst.params.direction, Vec3(1.0f, 0.0f, 0.0f));
    sd.min_pixels = d.min_pixels;
    sd.flags = step.vm ? SPRITE_VIEWMODEL : SPRITE_NONE;
    if (d.axial) {
        // Axial: the sprite def's own orientation decides; force via axis only.
    }
    if (sd.color.w > 0.0f) sprite_add(sd);
    return true;
}

bool update_glow(const FxComponentDef& d, const Instance& inst, const CompState& cs, const ComponentStep& step) {
    GlowDesc g;
    g.id = d.occlusion ? glow_make_id(inst.seed, step.index + 1) : 0u;
    g.origin = step.origin;
    g.sprite = d.sprite;
    g.color = Vec4(component_color(d, inst, step.t), component_alpha(d, inst, step.t) * step.fade * pulse(d, inst.age));
    g.size = d.size * step.sc;
    // Readability floor (6.11): glows never shrink below 2 px at 720p unless asked.
    g.min_pixels = d.min_pixels > 0.0f ? d.min_pixels : 2.0f;
    g.screen_size = d.screen_size;
    g.fade_distance = d.fade_distance;
    g.rotation = cs.rotation;
    g.flags = (d.occlusion ? GLOW_NONE : GLOW_NO_OCCLUSION) | (step.vm ? GLOW_VIEWMODEL : GLOW_NONE);
    if (g.color.w > 0.0f) glow_add(g);
    return true;
}

// Emits the burst (`count`, on the first update) and the continuous stream
// (`rate`, while active). Finished at once when there is no stream.
bool update_particles(const FxComponentDef& d, const Instance& inst, CompState& cs, const ComponentStep& step,
                      FxState& s) {
    const f32 density = d.gameplay ? 1.0f : render_scene_particle_density();
    if (step.first && d.count > 0) {
        const f32 n = static_cast<f32>(d.count) * density;
        u32 count = static_cast<u32>(n);
        if (s.rng.next_f32() < n - static_cast<f32>(count)) ++count;
        emit_particles(d, inst, count, step.origin, step.origin, s.rng);
    }
    if (d.rate > 0.0f && step.active && step.fade >= 1.0f) {
        cs.emit_accum += d.rate * density * step.dt;
        u32 n = static_cast<u32>(cs.emit_accum);
        cs.emit_accum -= static_cast<f32>(n);
        if (n > kMaxParticlesPerEmitStep) n = kMaxParticlesPerEmitStep;
        if (n > 0) emit_particles(d, inst, n, d.along_path ? cs.last_origin : step.origin, step.origin, s.rng);
    }
    cs.last_origin = step.origin;
    return d.rate > 0.0f;
}

bool update_beam(const FxComponentDef& d, const Instance& inst, const ComponentStep& step) {
    BeamDesc b;
    b.start = inst.start + (step.origin - inst.params.origin);
    b.end = inst.params.has_end ? inst.params.end
                                : b.start + normalize_or(inst.params.direction, Vec3(1.0f, 0.0f, 0.0f)) * 512.0f;
    b.sprite = d.sprite;
    b.width = d.width * step.sc;
    b.color = Vec4(component_color(d, inst, step.t), component_alpha(d, inst, step.t) * step.fade * pulse(d, inst.age));
    b.segments = d.segments;
    b.noise = d.noise * step.sc;
    b.noise_rate = d.noise_rate;
    b.scroll = d.scroll;
    b.tile_length = d.tile_length;
    b.branches = d.branches;
    b.branch_length = d.branch_length;
    b.min_pixels = d.min_pixels > 0.0f ? d.min_pixels : 2.0f;
    b.seed = inst.seed * 31u + step.index;
    b.time = inst.age;
    b.flags = step.vm ? BEAM_VIEWMODEL : BEAM_NONE;
    if (d.blend == FxBlendOverride::Alpha) b.flags |= BEAM_ALPHA;
    if (b.color.w > 0.0f) beam_add(b);
    return true;
}

// Creates the trail on the first update, moves its head while the component
// is active, then releases it and waits for its points to fade.
bool update_trail(const FxComponentDef& d, const Instance& inst, CompState& cs, const ComponentStep& step) {
    if (step.first) {
        TrailDesc td;
        td.sprite = d.sprite;
        td.width_start = d.width * step.sc;
        td.width_end = d.width_end * step.sc;
        const Vec3 c0 = component_color(d, inst, 0.0f);
        const Vec3 c1 = component_color(d, inst, 1.0f);
        td.color_start = Vec4(c0, component_alpha(d, inst, 0.0f));
        td.color_end = Vec4(c1, d.alpha_end >= 0.0f ? component_alpha(d, inst, 1.0f) : 0.0f);
        td.life = d.life > 0.0f ? d.life : 0.4f;
        td.min_distance = d.min_distance;
        td.max_points = d.max_points;
        td.min_pixels = d.min_pixels > 0.0f ? d.min_pixels : 1.5f;
        const SpriteDef* sdef = sprite_def(d.sprite);
        td.additive = d.blend == FxBlendOverride::Additive ||
                      (d.blend == FxBlendOverride::Sprite &&
                       (!sdef || sdef->render == SpriteRender::Additive || sdef->render == SpriteRender::Glow));
        td.viewmodel = step.vm;
        cs.trail = trail_create(td, step.origin);
    }
    if (!cs.trail.valid()) return false;
    if (step.active) {
        trail_set_head(cs.trail, step.origin);
        return true;
    }
    trail_release(cs.trail);
    const bool alive = trail_alive(cs.trail);
    if (!alive) cs.trail = TrailHandle{};
    return alive;
}

// One-shot: places the decal on the first update.
bool update_decal(const FxComponentDef& d, const Instance& inst, const CompState& cs, const ComponentStep& step) {
    if (step.first && !(inst.params.flags & FX_SPAWN_NO_DECAL)) {
        DecalDesc dd;
        dd.sprite = d.sprite;
        dd.origin = inst.params.origin;
        dd.normal = inst.params.normal;
        dd.size = d.size * step.sc;
        dd.depth = d.depth > 0.0f ? d.depth * step.sc : 0.0f;
        dd.rotation = cs.rotation;
        dd.color = Vec4(component_color(d, inst, 0.0f), component_alpha(d, inst, 0.0f));
        dd.lifetime = d.lifetime;
        decal_add(dd);
    }
    return false;
}

bool update_dlight(const FxComponentDef& d, const Instance& inst, const ComponentStep& step, FxState& s) {
    if (inst.params.flags & FX_SPAWN_NO_DLIGHT) return step.active;
    f32 k = step.fade * pulse(d, inst.age);
    if (d.flicker > 0.0f) k *= 1.0f - d.flicker * s.rng.next_f32();
    if (k > 0.0f) {
        DynamicLight l;
        l.origin = step.origin;
        const f32 re = d.light_radius_end >= 0.0f ? d.light_radius_end : d.light_radius;
        l.radius = lerp(d.light_radius, re, step.t) * (d.scale_with_spawn ? sqrt_scale(inst.params.scale) : 1.0f);
        l.color = component_color(d, inst, step.t) * (d.intensity * k);
        l.flags = d.dlight_flags | (step.vm ? kDLightViewmodel : 0u);
        l.key = inst.params.owner_key;
        if (render_add_dlight(l)) ++s.dlights_this_frame;
    }
    return true;
}

// Per-component update. `local` = seconds since the component started,
// `fade` = 1 while active, falling to 0 over fade_out. Returns false when
// the component is finished.
bool update_component(Instance& inst, u32 index, const FxComponentDef& d, f32 local, f32 dt, f32 fade, bool active,
                      f32 length, FxState& s) {
    CompState& cs = inst.comps[index];
    const u32 spawn_flags = inst.params.flags;
    ComponentStep step;
    step.index = index;
    step.local = local;
    step.dt = dt;
    step.fade = fade;
    step.active = active;
    step.vm = (spawn_flags & FX_SPAWN_VIEWMODEL) != 0;
    step.sc = d.scale_with_spawn ? inst.params.scale : 1.0f;
    step.t = length > 0.0f ? clamp(local / length, 0.0f, 1.0f) : 0.0f;
    step.origin = component_origin(d, inst);
    step.first = !cs.started;
    if (step.first) {
        cs.started = true;
        cs.last_origin = step.origin;
        cs.rotation = d.random_rotation ? s.rng.range_f32(0.0f, 360.0f) : d.rotation;
    }
    switch (d.type) {
        case FxComponentType::Sprite: return update_sprite(d, inst, cs, step);
        case FxComponentType::Glow: return update_glow(d, inst, cs, step);
        case FxComponentType::Particles: return update_particles(d, inst, cs, step, s);
        case FxComponentType::Beam: return update_beam(d, inst, step);
        case FxComponentType::Trail: return update_trail(d, inst, cs, step);
        case FxComponentType::Decal: return update_decal(d, inst, cs, step);
        case FxComponentType::DLight: return update_dlight(d, inst, step, s);
        case FxComponentType::Shake: {
            if (s.shake_count < kMaxShakesPerFrame && d.amplitude > 0.0f) {
                s.shakes[s.shake_count++] =
                    Shake{step.origin, d.amplitude * (1.0f - step.t) * step.fade, d.radius > 0.0f ? d.radius : 512.0f};
            }
            return true;
        }
        case FxComponentType::Sound: {
            if (step.first && !(spawn_flags & FX_SPAWN_NO_SOUND))
                push_sound(d.sound, step.origin, inst.params.owner_key, inst.def);
            return false;
        }
        case FxComponentType::Count: break;
    }
    return false;
}

}  // namespace

FxHandle fx_spawn(FxId id, const FxSpawnParams& params) {
    FxState& s = fs();
    const FxDef* def = fx_def(id);
    if (!s.instances || !def || def->component_count == 0) return FxHandle{};
    if (!is_finite(params.origin)) return FxHandle{};
    // Free slot, else the oldest cosmetic effect.
    u32 slot = kMaxFxInstances;
    for (u32 i = 0; i < kMaxFxInstances; ++i) {
        if (!s.instances[i].used) {
            slot = i;
            break;
        }
    }
    if (slot == kMaxFxInstances) {
        u64 oldest = ~0ull;
        for (u32 i = 0; i < kMaxFxInstances; ++i) {
            const Instance& in = s.instances[i];
            const FxDef* d = fx_def(in.def);
            if (d && d->gameplay) continue;
            if (in.order < oldest) {
                oldest = in.order;
                slot = i;
            }
        }
        if (slot == kMaxFxInstances) return FxHandle{};
        free_instance(s.instances[slot], true);
    }
    Instance& inst = s.instances[slot];
    inst = Instance{};
    inst.def = id;
    inst.used = true;
    inst.generation = s.next_generation++;
    if (s.next_generation == 0) s.next_generation = 1;
    inst.order = s.spawn_counter++;
    inst.params = params;
    if (!is_finite(inst.params.scale) || !(inst.params.scale > 0.0f)) inst.params.scale = 1.0f;
    inst.params.normal = normalize_or(params.normal, Vec3(0.0f, 0.0f, 1.0f));
    inst.params.direction = normalize_or(params.direction, Vec3(1.0f, 0.0f, 0.0f));
    inst.start = params.origin;
    inst.seed = params.seed != 0 ? params.seed : (s.seed_counter = s.seed_counter * 1664525u + 1013904223u);
    ++s.active;
    return FxHandle{slot, inst.generation};
}

FxHandle fx_spawn(std::string_view name, const FxSpawnParams& params) { return fx_spawn(fx_find(name), params); }

void fx_set_origin(FxHandle h, Vec3 origin) {
    Instance* inst = get(h);
    if (!inst || !is_finite(origin)) return;
    const Vec3 delta = origin - inst->params.origin;
    inst->params.origin = origin;
    inst->start += delta;
}

void fx_set_motion(FxHandle h, Vec3 origin, Vec3 direction, Vec3 velocity) {
    Instance* inst = get(h);
    if (!inst) return;
    fx_set_origin(h, origin);
    if (length_sq(direction) > 1e-8f && is_finite(direction)) inst->params.direction = normalize(direction);
    if (length_sq(velocity) > 0.0f && is_finite(velocity)) inst->params.velocity = velocity;
}

void fx_set_endpoints(FxHandle h, Vec3 start, Vec3 end) {
    Instance* inst = get(h);
    if (!inst || !is_finite(start) || !is_finite(end)) return;
    inst->params.origin = start;
    inst->start = start;
    inst->params.end = end;
    inst->params.has_end = true;
    if (length_sq(end - start) > 1e-6f) inst->params.direction = normalize(end - start);
}

void fx_stop(FxHandle h, bool immediate) {
    Instance* inst = get(h);
    if (!inst) return;
    if (immediate) {
        free_instance(*inst, true);
        return;
    }
    if (!inst->stopping) {
        inst->stopping = true;
        inst->stop_age = inst->age;
    }
}

bool fx_alive(FxHandle h) { return get(h) != nullptr; }

void fx_stop_all() {
    FxState& s = fs();
    if (!s.instances) return;
    for (u32 i = 0; i < kMaxFxInstances; ++i) {
        if (s.instances[i].used) free_instance(s.instances[i], true);
    }
    s.active = 0;
    s.shake_count = 0;
}

u32 fx_active_count() { return fs().active; }

void fx_update(f32 dt, const RenderView& view) {
    FxState& s = fs();
    GRIM_UNUSED(view);
    if (!s.instances) return;
    if (!(dt >= 0.0f) || !is_finite(dt)) dt = 0.0f;
    if (dt > 0.25f) dt = 0.25f;
    s.shake_count = 0;
    s.dlights_this_frame = 0;
    for (u32 i = 0; i < kMaxFxInstances; ++i) {
        Instance& inst = s.instances[i];
        if (!inst.used) continue;
        const FxDef* def = fx_def(inst.def);
        if (!def) {
            free_instance(inst, true);
            continue;
        }
        if (inst.updated) inst.age += dt;
        inst.updated = true;
        if (def->persistent && !inst.stopping && inst.age > def->max_lifetime) {
            inst.stopping = true;
            inst.stop_age = inst.age;
        }
        bool alive = false;
        for (u32 c = 0; c < def->component_count && c < kMaxFxComponentsPerEffect; ++c) {
            const FxComponentDef* d = fx_component(def->first_component + c);
            CompState& cs = inst.comps[c];
            if (!d || cs.done) continue;
            const f32 local = inst.age - d->delay;
            if (local < 0.0f) {
                // Not started yet; a stopped effect never starts it.
                if (inst.stopping) cs.done = true;
                else alive = true;
                continue;
            }
            const bool one_shot = d->type == FxComponentType::Decal || d->type == FxComponentType::Sound;
            if (one_shot) {
                if (!cs.started) update_component(inst, c, *d, local, dt, 1.0f, true, 0.0f, s);
                cs.done = true;
                continue;
            }
            // Active phase length (0 = until stopped).
            f32 length = d->duration;
            if (d->type == FxComponentType::Sprite && length <= 0.0f) {
                if (const SpriteDef* sd = sprite_def(d->sprite)) length = sprite_duration(*sd);
            }
            if (d->type == FxComponentType::Shake && length <= 0.0f) length = 0.3f;
            f32 end_local = length > 0.0f ? length : 1.0e30f;
            if (inst.stopping) end_local = min(end_local, max(inst.stop_age - d->delay, 0.0f));
            const bool active = local < end_local;
            f32 fade = 1.0f;
            if (!active) fade = d->fade_out > 0.0f ? 1.0f - (local - end_local) / d->fade_out : 0.0f;
            if (!active && fade <= 0.0f && cs.started) {
                // Finished. A released trail keeps fading on its own.
                if (cs.trail.valid()) {
                    trail_release(cs.trail);
                    if (trail_alive(cs.trail)) {
                        alive = true;
                        continue;
                    }
                    cs.trail = TrailHandle{};
                }
                cs.done = true;
                continue;
            }
            fade = clamp(fade, 0.0f, 1.0f);
            if (!update_component(inst, c, *d, local, dt, fade, active, length, s)) {
                cs.done = true;
                continue;
            }
            alive = true;
        }
        if (!alive) free_instance(inst, false);
    }
    particles_update(dt);
    trails_update(dt);
    SceneStats& st = scene_detail::stats();
    st.effects = s.active;
    st.dlights += s.dlights_this_frame;
    RenderStats& rs = render_stats();
    if (render_dlight_count() > rs.dlights) rs.dlights = render_dlight_count();
}

u32 fx_drain_sound_events(FxSoundEvent* out, u32 max) {
    FxState& s = fs();
    u32 n = 0;
    while (n < max && s.sound_count > 0 && out) {
        out[n++] = s.sounds[s.sound_head];
        s.sound_head = (s.sound_head + 1) % kMaxFxSoundEvents;
        --s.sound_count;
    }
    return n;
}

f32 fx_shake_at(Vec3 point) {
    const FxState& s = fs();
    f32 sum = 0.0f;
    for (u32 i = 0; i < s.shake_count; ++i) {
        const Shake& k = s.shakes[i];
        const f32 d = length(point - k.origin);
        if (d < k.radius) sum += k.amplitude * (1.0f - d / k.radius);
    }
    return sum;
}

namespace scene_detail {

bool fx_init() {
    FxState& s = fs();
    if (s.initialized) return true;
    s.instances = static_cast<Instance*>(mem_alloc(sizeof(Instance) * kMaxFxInstances, 16, MemTag::Effects));
    if (!s.instances) return false;
    for (u32 i = 0; i < kMaxFxInstances; ++i) new (&s.instances[i]) Instance();
    s.active = 0;
    s.initialized = true;
    return true;
}

void fx_shutdown() {
    FxState& s = fs();
    if (s.instances) fx_stop_all();
    mem_free(s.instances);
    s.instances = nullptr;
    s.initialized = false;
    s.sound_count = 0;
}

}  // namespace scene_detail

}  // namespace grim
