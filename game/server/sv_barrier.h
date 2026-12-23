// Barriers on the server: the walls that rise from the floor under the crosshair, block
// movement, spells and sight, take damage and dissolve (docs/design/archetypes.md 2; arsenal-v2
// 2.10). The Wizard's Arcane Barrier (sv_archetypes.cpp) and an item's `delivery barrier` cast
// (sv_combat.cpp: the Ice Wall, the Stone Bulwark) share this code.
//
//   BarrierPlacement place;
//   if (!sv_barrier_placement(w, range, size, eye, forward, &place)) refuse();   // keeps the charge
//   BarrierSpawn s;  s.place = place;  s.health = ...;  ...
//   const EntityHandle wall = sv_barrier_spawn(w, s);                             // invalid: no room
//   sv_barriers_run(w);   // once per tick (on_tick_begin): rise, break, end, removal
#pragma once

#include "game/server/game_world.h"
#include "game/shared/archetypes.h"

namespace game {

// What a new barrier is.
struct BarrierSpawn {
    BarrierPlacement place;
    EntityHandle owner;
    u8 team = kTeamNone;
    f32 health = 0.0f;
    f32 rise_time = 0.0f;
    f32 duration = 0.0f;
    f32 dissolve_time = 0.5f;
    u16 signature = 0;     // ArchetypeTable signature index + 1 (the Wizard's), or 0
    u16 item = 0;          // ItemTable id + 1 (an item's), or 0
    u16 model_id = 0;      // config string model
    u16 end_sound = 0;     // config string sound when it goes down (items; the Wizard's comes from its signature)
    u8 weak_type = 0;      // DamageType + 1 it is weak to (0: none) ...
    f32 weak_mult = 1.0f;  // ... this much
    bool walkable = false;
    const char* classname = "arcane_barrier";
};

// The placement of a barrier of `range` and `size` (width, height, thickness) cast from `eye`
// along `forward` (barrier_placement), refused also when it would cover a living character, the
// dropped Rift Seed or the planted Rift.
bool sv_barrier_placement(const GameWorld& world, f32 range, Vec3 size, Vec3 eye, Vec3 forward, BarrierPlacement* out);
// Spawns it (rising from the floor now); invalid when there is no room for another.
EntityHandle sv_barrier_spawn(GameWorld& world, const BarrierSpawn& spawn);
// It goes down now (broken, its time over, or replaced): it stops blocking and sinks away.
void sv_barrier_down(GameWorld& world, EntityHandle barrier);
// Rise, break, end and removal of every barrier (once per tick).
void sv_barriers_run(GameWorld& world);
// The standing barrier `owner` raised with item `item_plus_one` (invalid when none): one per item.
EntityHandle sv_barrier_of(const GameWorld& world, EntityHandle owner, u16 item_plus_one);

}  // namespace game
