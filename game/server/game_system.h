// Game systems: the extension table of the server simulation. The spell system, game modes and other gameplay modules
// plug into every GameWorld through a GameSystem: a fixed set of optional hooks called at well-defined points of the
// tick. They need no edits to the world's files.
#pragma once

#include "engine/core/hash.h"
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
    // Adds the state the system keeps outside the world to GameWorld::state_hash.
    void (*on_state_hash)(const GameWorld& world, grim::Hasher64& hash, void* user) = nullptr;
};

// Registers (or replaces, by name) a system. Returns false when the table is full or the name is empty.
bool register_game_system(const GameSystem& system);
bool unregister_game_system(const char* name);
u32 game_system_count();
const GameSystem& game_system(u32 index);  // in call order

}  // namespace game
