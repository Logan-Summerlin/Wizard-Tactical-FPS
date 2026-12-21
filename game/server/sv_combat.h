// Server execution of spell shots (PROJECT_PLAN 9.6, 9.9, 10.3-10.4;
// docs/design/spells.md 5).
//
// SpellWorld is the spell system's state for one GameWorld: the definitions
// resolved against the world's ItemTable and config strings, the surface
// penetration table, the lag compensation history, burn timers and scratch
// hit box tables. It is created by sv_spell at map load (one allocation) and
// never allocates afterwards.
//
// The combat functions turn the shots of spell_step() into world changes:
//   * combat_execute_cast: emits the cast's events, then per shot
//       Hitscan / Beam / Cone pellets / Melee -> hitscan, chain jumps (lag compensated)
//       Stream                                -> every character in the cone (lag compensated)
//       Projectile                            -> a projectile entity (ricochet, aura, field)
//   * combat_run_projectiles (GameSystem::on_tick_end): moves every
//     projectile one tick along its trajectory, impacts -> direct damage,
//     on_hit statuses, splash (GameWorld::apply_radius_damage: falloff, line
//     of sight, self-damage scale, knockback incl. self-knockback), breakables.
//   * combat_run_statuses (on_tick_begin): burn damage, status speed scales.
//   * combat_record_history (on_tick_end): the lag compensation frame.
#pragma once

#include "game/server/game_world.h"
#include "game/server/sv_lagcomp.h"
#include "game/shared/spell_cast.h"
#include "game/shared/spell_trace.h"

namespace game {

struct SpellWorld;

// SpellTraceWorld over a GameWorld: brushes from its CollisionWorld,
// characters either live (alive players and dummies, posed now) or the
// rewound set of a LagCompensator.
class ServerSpellTraceWorld final : public SpellTraceWorld {
public:
    void bind(const GameWorld* world, const CharacterHitboxModel* model) {
        world_ = world;
        model_ = model;
    }
    // Rebuilds the live character table (every alive character).
    void use_live();
    // Traces the rewound boxes of `lc` (must stay active while tracing).
    void use_rewound(const LagCompensator* lc) { rewound_ = lc; }
    void stop_rewound() { rewound_ = nullptr; }

    grim::TraceResult trace_brushes(Vec3 start, Vec3 end, Vec3 mins, Vec3 maxs, u32 mask) const override;
    u32 point_contents(Vec3 p) const override;
    u8 brush_surface(i32 brush) const override;
    u32 character_count() const override;
    const CharacterHitboxSet& character_boxes(u32 i) const override;
    u32 character_entity(u32 i) const override;

    // Live hit boxes of one character (false when not a live character).
    static bool live_boxes(const GameWorld& w, const CharacterHitboxModel& model, u32 entity, CharacterHitboxSet& out,
                           LagCompRecord* record = nullptr);

private:
    const GameWorld* world_ = nullptr;
    const CharacterHitboxModel* model_ = nullptr;
    const LagCompensator* rewound_ = nullptr;
    u32 count_ = 0;
    u32 entities_[kLagCompMaxCharacters] = {};
    CharacterHitboxSet sets_[kLagCompMaxCharacters];
};

struct CombatSettings {
    bool unlag = true;      // sv_unlag
    f32 max_unlag = 0.2f;   // sv_maxunlag (seconds)
    bool log_hits = false;  // sv_spell_log
};

struct CombatStats {
    u32 casts = 0;
    u32 shots = 0;
    u32 character_hits = 0;
    u32 world_hits = 0;
    u32 projectiles = 0;
    u32 explosions = 0;
    u32 rewinds = 0;
    u32 penetrations = 0;
};

// Burn damage over time of one character: 1 damage at next_tick, then every
// kBurnTickInterval ticks while next_tick <= end_tick (12 hits for 3 s).
struct BurnState {
    u32 end_tick = 0;  // 0 = not burning
    u32 next_tick = 0;
    EntityHandle attacker;
    u16 item = 0;  // ItemTable id + 1
    f32 ward_pen = 0.0f;
};

// ProjectileComponent::user[] words of a spell projectile: [0] the shot index, [1] the cast time,
// then the ricochets so far and the tick of the next aura pulse (arsenal-v2 2.5, 2.6).
inline constexpr u32 kProjectileBounces = 2;
inline constexpr u32 kProjectileNextAura = 3;
// ProjectileComponent::flags bit of a thrown item (bit 0 is the cast index). Its user[] words:
// [0] the tick it goes off (a proximity glyph: the end of its lifetime), [1] bounces, [2] 1 while
// at rest, [3] and [4] the throw direction, [5] and [6] the glyph's arming (sv_glyph.cpp).
inline constexpr u32 kProjectileThrown = 1u << 4;
// A proximity glyph's user[] words (sv_glyph.cpp): the tick it arms (0: not settled), 1 once armed.
inline constexpr u32 kGlyphArmTick = 5;
inline constexpr u32 kGlyphArmed = 6;
// ProjectileComponent::flags bit of a signature bolt (the Hex Mark; sv_archetypes.cpp moves it,
// not combat_run_projectiles). user[0] = the signature index + 1.
inline constexpr u32 kProjectileSignature = 1u << 5;

// An area field (fog, fire pool; docs/design/utilities.md 3). One AreaField entity each.
inline constexpr u32 kMaxFields = 32;
inline constexpr u32 kFieldDamageInterval = 16;  // ticks between field damage applications (0.25 s)
struct FieldState {
    EntityHandle entity;  // invalid: a free slot
    EntityHandle owner;   // the thrower (kill credit)
    Vec3 center;          // fog: the cloud's centre; fire: the pool on the floor
    f32 radius = 0.0f;
    f32 dps = 0.0f;
    f32 touch_seconds = 0.0f;
    u32 end_tick = 0;
    u32 parted_until = 0;  // fog: blocks no sight before this tick (Thunder)
    u32 next_damage_tick = 0;
    u16 item = 0;         // ItemTable id + 1
    u8 tag = 0;           // FieldTag
    u8 extinguishes = 0;  // FieldTag mask of fields it puts out
    u8 touch_status = 0;
    bool blocks_vision = false;
    bool slow = false;     // Rime for those inside (arsenal-v2 2.8)
    bool no_jump = false;  // Grounded for those inside
    f32 heal = 0.0f;       // health per second for the owner's team inside (their Burn ends)
    u32 healed = 0;        // player slots this field has healed (bit per slot: a Heal event on the first)
};

struct SpellWorld {
    GameWorld* world = nullptr;
    SpellTable spells;
    PenetrationTable penetration;
    const CharacterHitboxModel* hitboxes = nullptr;  // process-wide (sv_spell)
    LagCompHistory history;
    LagCompensator lagcomp;
    ServerSpellTraceWorld trace;
    bool live_dirty = true;  // the live character table must be rebuilt
    BurnState burns[kMaxEntities];
    FieldState fields[kMaxFields];
    CombatSettings settings;
    CombatStats stats;
};

// Event helpers shared by the combat code (sv_combat.cpp, sv_thrown.cpp).
GameEvent* combat_spell_event(GameWorld& w, u8 kind, bool alt, EntityHandle entity, u16 item_id);
void combat_fx_event(GameWorld& w, EntityHandle source, u16 fx, Vec3 pos, Vec3 dir, f32 scale);
// flags 1 = the distant layer (played beyond the near sound's audible range).
void combat_sound_event(GameWorld& w, EntityHandle source, u16 sound, Vec3 pos, u8 flags = 0);

// Executes the shots of one spell_step result for the player in `slot`.
void combat_execute_cast(SpellWorld& sw, u32 slot, const UserCmd& cmd, const SpellStepResult& step);
// The barrier and leap deliveries (sv_deliveries.cpp; arsenal-v2 2.10, 2.11). An item barrier
// rises where `shot` aims (false: refused, nothing spawned; the caster's older barrier of the
// same item dissolves); a refused cast gives its charges back with a DryFire event; a leap adds
// the cast's self_impulse opposite to the aim and takes the caster off the ground.
bool combat_cast_barrier(SpellWorld& sw, u32 slot, const ItemSpellDef& def, const SpellShot& shot);
void combat_refuse_cast(SpellWorld& sw, u32 slot, const ItemSpellDef& def, const SpellShot& shot);
void combat_cast_leap(SpellWorld& sw, u32 slot, const CastDef& cd, const SpellShot& shot);
// Moves all projectiles one tick (in entity index order) and resolves impacts.
void combat_run_projectiles(SpellWorld& sw);
// Burn damage and status speed scales for the current tick.
void combat_run_statuses(SpellWorld& sw);
// Records this tick's lag compensation frame (time stamp world.tick() + 1).
void combat_record_history(SpellWorld& sw);

// Thrown items (sv_thrown.cpp; docs/design/utilities.md): spawns one from a Thrown shot, moves
// one (entity index `index`) a tick: bounces, rest, its fuse; it goes off with its field, flash or
// blast.
void combat_spawn_thrown(SpellWorld& sw, EntityHandle caster, const ItemSpellDef& def, const SpellShot& shot);
void combat_run_thrown(SpellWorld& sw, u32 index);
// A Thrown item of `def` goes off at `at` on a surface of normal `normal`: its field, its flash,
// its blast (parting fog), then the explosion's events and breakables. `inflictor` is the
// thrown entity (kNullEntity for none).
void combat_go_off(SpellWorld& sw, EntityHandle owner, EntityHandle inflictor, const ItemSpellDef& def, Vec3 at,
                   Vec3 normal);
// The proximity fuse (sv_glyph.cpp; arsenal-v2 2.9). One tick of glyph `index` (`settled`: it came
// to rest or stuck this tick): it arms arm_time after settling (the oldest armed glyph of its team
// fizzles past three) and goes off when an enemy is within trigger_radius with a clear line.
void combat_run_glyph(SpellWorld& sw, u32 index, const ItemSpellDef& def, bool settled);
// Thrown item `index` fizzles (a Fizzle event) and is removed.
void combat_fizzle_thrown(SpellWorld& sw, u32 index);
// A blast or splash of `radius` at `center` destroys the settled glyphs it reaches (clear line),
// except `inflictor`.
void combat_clear_glyphs(SpellWorld& sw, EntityHandle inflictor, Vec3 center, f32 radius);
// The `on_blast` statuses of thrown cast `cd`, for every enemy of `owner` its splash at `center` reaches.
void combat_on_blast(SpellWorld& sw, EntityHandle owner, const ItemSpellDef& def, const CastDef& cd, Vec3 center);
// The field of cast `cd` (its `field` block) appears at `burst`, the point it burst at (a pool drops to the
// floor under it; a field that one already there extinguishes fizzles): thrown items, and
// projectiles that carry a field (the Flame Carpet, arsenal-v2 2.7).
void combat_spawn_field(SpellWorld& sw, EntityHandle owner, const ItemSpellDef& def, const CastDef& cd, Vec3 burst);
// Fields for the current tick: fire damage and statuses, parted fog, expiry.
void combat_run_fields(SpellWorld& sw);
// Whether something a spell made hides `b` from `a`: an Arcane Barrier on the segment, or fog (a
// field that blocks vision and is not parted) the segment runs at least kFogBlockLength through.
inline constexpr f32 kFogBlockLength = 48.0f;
bool combat_vision_blocked(const SpellWorld& sw, Vec3 a, Vec3 b);
// The fog field containing `p` (nullptr when none).
const FieldState* combat_fog_at(const SpellWorld& sw, Vec3 p);

// Applies one status to `target` (players: status_end_tick; burns: SpellWorld::burns) and emits
// a Status event.
void combat_apply_status(SpellWorld& sw, EntityHandle target, EntityHandle attacker, const ItemSpellDef& def, u8 status,
                         f32 seconds, f32 ward_pen);
// Applies a cast's on_hit statuses to `target` (players: status_end_tick;
// burns: SpellWorld::burns) and emits Status events.
void combat_apply_statuses(SpellWorld& sw, EntityHandle target, EntityHandle attacker, const ItemSpellDef& def,
                           const CastDef& cast);
// Explosion of a projectile (or any splash): splash damage + knockback,
// breakables, events. `direct` = the entity already hit directly (still
// takes splash, PROJECT_PLAN 9.8 "65 direct + up to 55 splash").
void combat_explode(SpellWorld& sw, EntityHandle attacker, EntityHandle inflictor, const ItemSpellDef& def,
                    const CastDef& cast, Vec3 center, Vec3 normal, bool hit_world);

}  // namespace game
