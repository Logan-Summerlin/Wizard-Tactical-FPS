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
//       Hitscan / Cone pellets / Melee -> combat_hitscan (lag compensated)
//       Projectile                      -> combat_spawn_projectile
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
    bool unlag = true;             // sv_unlag
    f32 max_unlag = 0.2f;          // sv_maxunlag (seconds)
    bool log_hits = false;         // sv_spell_log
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
    u32 end_tick = 0;              // 0 = not burning
    u32 next_tick = 0;
    EntityHandle attacker;
    u16 item = 0;                  // ItemTable id + 1
    f32 ward_pen = 0.0f;
};

struct SpellWorld {
    GameWorld* world = nullptr;
    SpellTable spells;
    PenetrationTable penetration;
    const CharacterHitboxModel* hitboxes = nullptr;   // process-wide (sv_spell)
    LagCompHistory history;
    LagCompensator lagcomp;
    ServerSpellTraceWorld trace;
    bool live_dirty = true;        // the live character table must be rebuilt
    BurnState burns[kMaxEntities];
    CombatSettings settings;
    CombatStats stats;
};

// Executes the shots of one spell_step result for the player in `slot`.
void combat_execute_cast(SpellWorld& sw, u32 slot, const UserCmd& cmd, const SpellStepResult& step);
// Moves all projectiles one tick (in entity index order) and resolves impacts.
void combat_run_projectiles(SpellWorld& sw);
// Burn damage and status speed scales for the current tick.
void combat_run_statuses(SpellWorld& sw);
// Records this tick's lag compensation frame (time stamp world.tick() + 1).
void combat_record_history(SpellWorld& sw);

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
