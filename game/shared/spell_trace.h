// Spell traces shared by the server and a predicting client
// (PROJECT_PLAN 8.5, 9.9, 10.3 Hitscan/Projectile; docs/design/spells.md 5).
//
// SpellTraceWorld is the read-only view a spell trace needs: brush
// collision (world + brush models), point contents, the surface of a brush
// and the hit boxes of the characters that can be hit. The server implements
// it over GameWorld (live or lag-compensated hit boxes, sv_combat.h); a
// client implements it over its predicted world. Everything here is
// deterministic and allocation free.
//
//   SpellTraceWorld& tw = ...;
//   HitscanResult r;
//   hitscan_resolve(tw, cast, eye, dir, shooter_index, penetration_table, &r);   // impacts in order
//   SpellHit h = spell_trace(tw, from, to, radius, mask, owner_index);         // projectile sweep
#pragma once

#include "engine/collision/collision.h"
#include "engine/core/math.h"
#include "game/shared/hitbox.h"
#include "game/shared/spell_defs.h"

namespace game {

inline constexpr u32 kSpellTraceMask = grim::gbsp::kMaskShot | grim::gbsp::kContentsSky;
inline constexpr u32 kMaxHitscanImpacts = 6;  // wall layers + the final hit
inline constexpr u32 kMaxPenetrationLayers = 4;
inline constexpr u32 kNoEntity = 0xFFFFFFFFu;
// TraceResult::model of a solid that is not a brush (an Arcane Barrier, archetypes.md 2): bolts
// never penetrate it.
inline constexpr i32 kTraceModelBarrier = -2;

class SpellTraceWorld {
public:
    virtual ~SpellTraceWorld() = default;
    // Brush trace (world and solid brush models) as grim::CollisionWorld::trace.
    virtual grim::TraceResult trace_brushes(Vec3 start, Vec3 end, Vec3 mins, Vec3 maxs, u32 mask) const = 0;
    virtual u32 point_contents(Vec3 p) const = 0;
    // Surface id (surfaces.gdf, 1-based; 0 unknown) of a collision brush (TraceResult::brush).
    virtual u8 brush_surface(i32 /*brush*/) const { return 0; }
    // Characters that can be hit: count, and the i-th one's entity index and hit boxes.
    virtual u32 character_count() const = 0;
    virtual const CharacterHitboxSet& character_boxes(u32 i) const = 0;
    virtual u32 character_entity(u32 i) const = 0;
};

// One trace result: the nearest of a brush hit and a character hit box.
struct SpellHit {
    bool hit = false;
    bool character = false;  // hit a character's box (entity = its index)
    bool sky = false;        // hit a sky brush (projectiles vanish)
    bool start_solid = false;
    f32 fraction = 1.0f;
    Vec3 end;  // position at the hit (projectile centre / ray point)
    Vec3 normal;
    u32 entity = kNoEntity;  // character entity index; kNoEntity for brushes
    u8 hit_group = kHitGeneric;
    u32 contents = 0;
    i32 model = -1;  // brush model (0 world) for brush hits
    i32 brush = -1;
};

// Sweeps a cube of half-size `radius` (0 = ray) from start to end against
// the brushes (mask) and the characters' hit boxes grown by `radius`,
// ignoring character `ignore_entity`. Brush hits win ties.
SpellHit spell_trace(const SpellTraceWorld& world, Vec3 start, Vec3 end, f32 radius, u32 mask, u32 ignore_entity);
// The same sweep against the brushes only (characters do not stop it).
SpellHit spell_trace_brushes(const SpellTraceWorld& world, Vec3 start, Vec3 end, f32 radius, u32 mask);

// ---- Hitscan with wall penetration (PROJECT_PLAN 9.9) --------------------------------------------
struct HitscanImpact {
    Vec3 point;
    Vec3 normal;
    f32 distance = 0.0f;      // path length from the origin (falloff)
    f32 damage_scale = 1.0f;  // penetration loss so far (multiplies the falloff damage)
    u32 entity = kNoEntity;   // character entity index (character hits)
    bool character = false;
    u8 hit_group = kHitGeneric;
    u8 surface = 0;           // brush hits
    bool penetrated = false;  // the bolt went through this layer
    i32 model = -1;           // brush hits: 0 world, N brush model
    i32 brush = -1;
    f32 thickness = 0.0f;  // penetrated layers
};

struct HitscanResult {
    u32 count = 0;
    HitscanImpact impacts[kMaxHitscanImpacts];
    Vec3 end;  // where the bolt stopped (tracer end)
    bool hit_character = false;
    bool penetrated = false;
    bool water = false;  // crossed a liquid surface before stopping
    Vec3 water_point;
};

// Resolves a hitscan bolt from `origin` along unit `dir` up to `range`:
// characters stop it; a brush is penetrated when the cast has penetration
// power left: a layer of thickness T and surface resistance R costs
// R * T / 8 power and scales the damage by (power - cost) / power; the
// bolt stops when the cost reaches the power. Impacts are in path order.
// `max_range` <= 0 uses cast.range. `check_water` also reports the first
// liquid surface crossed (Storm electrify).
void hitscan_resolve(const SpellTraceWorld& world, const CastDef& cast, Vec3 origin, Vec3 dir, u32 ignore_entity,
                     const PenetrationTable& resistances, bool check_water, HitscanResult* out);

}  // namespace game
