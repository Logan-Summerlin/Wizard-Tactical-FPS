// Particles (PROJECT_PLAN 6.7, 5.6): a fixed pool of 4096 CPU-simulated
// particles drawn through the effects batcher.
//
// Two kinds:
//   Sprite   Half-Life style: a camera-facing quad of any sprite (frames
//            fixed, random variant or animated over the particle's life),
//            world-sized.
//   Pixel    Quake II style: a small square from the `pixel` sprite whose
//            projected size is clamped to [pixel_min, pixel_max] pixels
//            (at 720p, scaled with the resolution), so sparks stay crisp
//            1-3 px squares at any distance.
//
// Simulation per particle (main thread, no allocation):
//   v.z -= gravity * 800 * dt;  v *= 1 / (1 + drag * dt);  p += v * dt
//   size, colour and alpha interpolate linearly from start to end over life.
// Particles live in a dense array (swap-remove), so iteration touches only
// live particles. When the pool is full a cosmetic spawn is dropped; a
// gameplay spawn reclaims the oldest cosmetic particle.
//
// Draw order: alpha particles are sorted back to front by their emitter's
// origin (coarse), additive ones are unsorted.
#pragma once

#include "engine/core/math.h"
#include "engine/core/types.h"
#include "engine/render/sprite.h"

namespace grim {

inline constexpr u32 kMaxParticles = 4096;
inline constexpr f32 kParticleGravity = 800.0f;  // u/s^2 at gravity scale 1 (sv_gravity default)

enum class ParticleKind : u8 { Sprite, Pixel };

enum ParticleFlags : u8 {
    PARTICLE_NONE = 0,
    PARTICLE_GAMEPLAY = 1u << 0,     // may reclaim cosmetic particles when the pool is full
    PARTICLE_ANIMATE = 1u << 1,      // play the sprite's frames over the particle's life
    PARTICLE_VIEWMODEL = 1u << 2,    // drawn in the viewmodel layer
    PARTICLE_ADDITIVE = 1u << 3,     // force additive blending (else the sprite's render mode)
    PARTICLE_ALPHA = 1u << 4,        // force alpha blending
    PARTICLE_NEAR_FADE = 1u << 5,    // the local player's own effect: fades within ~80 units of the camera
};

struct ParticleSpawn {
    Vec3 origin;
    Vec3 velocity;
    Vec3 sort_origin;                 // emitter origin for coarse sorting (alpha)
    f32 life = 1.0f;                  // seconds (> 0)
    f32 size_start = 4.0f;            // world units (full width)
    f32 size_end = 4.0f;
    Vec4 color_start = Vec4(1.0f, 1.0f, 1.0f, 1.0f);   // rgb + alpha
    Vec4 color_end = Vec4(1.0f, 1.0f, 1.0f, 0.0f);
    f32 gravity = 0.0f;               // multiple of kParticleGravity (negative rises)
    f32 drag = 0.0f;                  // 1/s
    f32 rotation = 0.0f;              // degrees
    f32 rotation_speed = 0.0f;        // degrees/s
    f32 pixel_min = 1.0f;             // Pixel kind: projected size clamp (pixels at 720p)
    f32 pixel_max = 3.0f;
    SpriteId sprite = kSpriteNone;    // Pixel kind: kSpriteNone uses the "pixel" sprite
    u16 frame = 0;                    // fixed frame (random variants chosen by the emitter)
    ParticleKind kind = ParticleKind::Sprite;
    u8 flags = PARTICLE_NONE;
};

// Allocates the pool (MemTag::Effects); idempotent. render_scene_init calls it.
bool particles_init_pool();
// Spawns one particle. Returns false when it was dropped (pool full and not
// gameplay, invalid input, pool not initialised).
bool particle_spawn(const ParticleSpawn& spawn);
// Advances every live particle by dt and frees expired ones (fx_update calls it).
void particles_update(f32 dt);
// Removes every particle.
void particles_clear_all();

struct ParticlePoolStats {
    u32 alive = 0;
    u32 capacity = 0;
    u32 spawned = 0;      // since the last clear
    u32 dropped = 0;      // cosmetic spawns refused because the pool was full
    u32 reclaimed = 0;    // cosmetic particles replaced by gameplay spawns
};
ParticlePoolStats particle_pool_stats();

// Read-only view of live particle i (0 <= i < alive), for tests and debugging.
struct ParticleView {
    Vec3 position;
    Vec3 velocity;
    f32 age;
    f32 life;
    u8 flags;
};
bool particle_get(u32 i, ParticleView* out);

}  // namespace grim
