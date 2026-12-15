// Game systems: the extension table of the server simulation
// (docs/design/game.md 9).
//
// The spell system (Spike D), game modes and other gameplay modules plug
// into every GameWorld through a GameSystem: a fixed set of optional hooks
// called at well-defined points of the tick. They need no edits to the
// world's files.
//
//   static void spells_on_cmd(GameWorld& w, EntityHandle player, const UserCmd& cmd, void* user) { ... }
//   static GameSystem g_spells = [] {
//       GameSystem s;
//       s.name = "spells";
//       s.order = 100;
//       s.on_player_cmd = spells_on_cmd;
//       return s;
//   }();
//   game::register_game_system(g_spells);   // from your init code (not a static constructor)
//
// Hooks run in ascending `order`, ties broken by name (strcmp), so the
// sequence never depends on registration order. Registration is global (all
// worlds in the process share the table) and allowed only between ticks;
// at most kMaxGameSystems systems.
//
// Call points (docs/design/game.md 5.1):
//   on_map_load       after map entities are spawned, before any player:
//                     register config strings (models/sounds/fx), create
//                     map-dependent state. Also after GameWorld::restart().
//   on_map_unload     before the world is unloaded or restarted.
//   on_tick_begin     step 1 of run_tick (events already cleared).
//   on_player_spawn   after a player (re)spawned: reset per-life state
//                     (PlayerComponent::spell, charges, cooldowns).
//   on_player_cmd     once per executed UserCmd of an ALIVE player, after
//                     pmove, touching triggers and +use: casting happens here.
//   on_player_death   after a character died (players; dummies too).
//   on_damage         after apply_damage changed a target (result.applied).
//   on_tick_end       step 6, after movers, players and thinks: move
//                     projectiles, expire fields.
//   on_entity_free    before an entity is freed (free_entity / remove_player).
//   on_player_action  a recorded player action the world does not handle
//                     itself (buy, sell, ready, unready: game modes).
//   on_item_added     an item entered a player's inventory (give, buy,
//                     pick-up): `fresh` items get their full charges.
#pragma once

#include "game/server/game_world.h"

namespace game {

inline constexpr u32 kMaxGameSystems = 16;

struct GameSystem {
    const char* name = "";  // static string, unique
    i32 order = 0;          // lower runs first
    void* user = nullptr;
    void (*on_map_load)(GameWorld& world, void* user) = nullptr;
    void (*on_map_unload)(GameWorld& world, void* user) = nullptr;
    void (*on_tick_begin)(GameWorld& world, void* user) = nullptr;
    void (*on_player_spawn)(GameWorld& world, EntityHandle player, void* user) = nullptr;
    void (*on_player_cmd)(GameWorld& world, EntityHandle player, const UserCmd& cmd, void* user) = nullptr;
    void (*on_player_death)(GameWorld& world, EntityHandle victim, const DamageInfo& info, void* user) = nullptr;
    void (*on_damage)(GameWorld& world, EntityHandle target, const DamageInfo& info, const DamageResult& result,
                      void* user) = nullptr;
    void (*on_tick_end)(GameWorld& world, void* user) = nullptr;
    void (*on_entity_free)(GameWorld& world, EntityHandle entity, void* user) = nullptr;
    void (*on_player_action)(GameWorld& world, EntityHandle player, PlayerAction action, u16 arg, void* user) = nullptr;
    void (*on_item_added)(GameWorld& world, EntityHandle player, u32 inventory_index, bool fresh, void* user) = nullptr;
};

// Registers (or replaces, by name) a system. Returns false when the table is full or the name is empty.
bool register_game_system(const GameSystem& system);
bool unregister_game_system(const char* name);
u32 game_system_count();
const GameSystem& game_system(u32 index);  // in call order

}  // namespace game
