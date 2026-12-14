// Effect system (PROJECT_PLAN 6.7, 10.3, 15.5): data-driven effect kits
// from content/defs/fx.gdf (definitions: fx_defs.h).
//
//   FxId fb = fx_find("fireball");                        // once, at load
//   FxSpawnParams p; p.origin = staff_tip; p.direction = aim; p.owner_key = entity;
//   FxHandle h = fx_spawn(fb, p);                         // projectile: attached effect
//   ... every frame while it flies:  fx_set_origin(h, projectile_pos);
//   ... on impact:                   fx_stop(h, false);   // trail and light fade out
//                                    fx_spawn(fx_find("explosion_fire"), impact_params);
//
// Per frame (between render_begin_frame + render_set_view and render_end_frame):
//   fx_update(dt, view);   // ages effects, emits sprites/glows/beams/particles,
//                          // simulates particles and trails, adds this frame's
//                          // dynamic lights (render_add_dlight)
//
// Components (fx_defs.h): sprite, glow, particles, beam, trail, decal,
// dlight, shake (hint), sound (hint). Effects flagged `gameplay` are never
// reduced by r_particle_density (PROJECT_PLAN 6.11).
//
// Pools: kMaxFxInstances live effects; an effect spawned while the pool is
// full replaces the oldest cosmetic one (gameplay effects are never evicted;
// when every slot is gameplay the spawn fails).
//
// Main-thread only.
#pragma once

#include <string_view>

#include "engine/core/math.h"
#include "engine/core/types.h"
#include "engine/render/fx_defs.h"

namespace grim {

struct RenderView;

inline constexpr u32 kMaxFxInstances = 512;
inline constexpr u32 kMaxFxSoundEvents = 64;

struct FxHandle {
    u32 index = 0;
    u32 generation = 0;  // 0 = invalid
    constexpr bool valid() const { return generation != 0; }
    constexpr explicit operator bool() const { return generation != 0; }
    constexpr bool operator==(const FxHandle&) const = default;
};

enum FxSpawnFlags : u32 {
    FX_SPAWN_NONE = 0,
    FX_SPAWN_VIEWMODEL = 1u << 0,   // first person: sprites, glows, particles and beams use the
                                    // viewmodel layer; dlights get kDLightViewmodel
    FX_SPAWN_OWNER = 1u << 1,       // the local player's own effect: particles fade near the camera
    FX_SPAWN_NO_DECAL = 1u << 2,
    FX_SPAWN_NO_SOUND = 1u << 3,
    FX_SPAWN_NO_DLIGHT = 1u << 4,
};

struct FxSpawnParams {
    Vec3 origin;
    Vec3 normal = Vec3(0.0f, 0.0f, 1.0f);     // surface normal (impacts, decals)
    Vec3 direction = Vec3(1.0f, 0.0f, 0.0f);  // travel / aim direction
    Vec3 end;                                 // beam end point (when has_end)
    bool has_end = false;
    Vec3 velocity;                            // inherited by particles (inherit_velocity)
    f32 scale = 1.0f;
    Vec3 tint = Vec3(1.0f, 1.0f, 1.0f);       // multiplies component colours (unless tint false)
    f32 alpha = 1.0f;
    i32 owner_key = 0;                        // DynamicLight::key, sound events
    u32 flags = FX_SPAWN_NONE;
    u32 seed = 0;                             // 0 = from a running counter
};

// Spawns an effect. Returns an invalid handle for kFxNone / unknown names or
// when the pool is full of gameplay effects. One-shot effects free
// themselves; persistent ones (attached projectiles, beams) live until
// fx_stop (or their max_lifetime).
FxHandle fx_spawn(FxId id, const FxSpawnParams& params);
FxHandle fx_spawn(std::string_view name, const FxSpawnParams& params);

// Attached effects: move the effect (and its trails, beams' start, glows,
// lights). `direction`/`velocity` are optional (zero = unchanged).
void fx_set_origin(FxHandle handle, Vec3 origin);
void fx_set_motion(FxHandle handle, Vec3 origin, Vec3 direction, Vec3 velocity);
// Beams: start and end point.
void fx_set_endpoints(FxHandle handle, Vec3 start, Vec3 end);
// Stops a persistent effect: emitters stop, trails detach and fade, lights
// decay over their fade_out. `immediate` removes everything at once
// (particles already emitted keep flying either way).
void fx_stop(FxHandle handle, bool immediate);
bool fx_alive(FxHandle handle);
// Stops every effect immediately (map change, demo seek).
void fx_stop_all();
u32 fx_active_count();

// Advances every effect by dt and records this frame's drawing. Call once per
// frame after render_begin_frame and render_set_view.
void fx_update(f32 dt, const RenderView& view);

// ---------------------------------------------------------------------------
// Hints for the game
// ---------------------------------------------------------------------------

struct FxSoundEvent {
    const char* sound = "";   // sounds.gdf name from the definition (static storage)
    Vec3 origin;
    i32 owner_key = 0;
    FxId fx = kFxNone;
};
// Moves up to `max` queued sound hints (oldest first) into `out`. The queue
// holds kMaxFxSoundEvents; older events are dropped when it overflows.
u32 fx_drain_sound_events(FxSoundEvent* out, u32 max);

// Sum of the active shake components' amplitudes at `point` (each fades
// linearly with distance to 0 at its radius and over its duration).
// The game turns it into a camera offset / view punch.
f32 fx_shake_at(Vec3 point);

}  // namespace grim
