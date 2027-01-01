// GameWorld implementation helpers shared by the gw_*.cpp files. Not part of
// the public API: include game/server/game_world.h instead.
#pragma once

#include "game/server/game_system.h"
#include "game/server/game_world.h"

namespace game {

// Friend of GameWorld: the per-feature translation units reach private data
// through it (one definition, functions defined in several .cpp files).
struct WorldAccess {
    static grim::Array<i16>& model_entity(GameWorld& w) { return w.model_entity_; }
    static grim::FixedArray<SpawnPoint, kMaxSpawnPoints>& spawn_points(GameWorld& w) { return w.spawn_points_; }
    static u16 intern(GameWorld& w, std::string_view s) { return w.intern_name(s); }
    static GameWorld::TickStats& stats(GameWorld& w) { return w.stats_; }
    static WorldInputRecorder* recorder(GameWorld& w) { return w.recorder_; }
    static void note_input(GameWorld& w) { w.note_input(); }

    // gw_spawn.cpp: creates every map entity from the entity lump.
    static void spawn_map(GameWorld& w);

    // gw_movers.cpp
    static void run_mover(GameWorld& w, u32 index);
    static void door_touch(GameWorld& w, EntityHandle self, EntityHandle other);
    static void door_use(GameWorld& w, EntityHandle self, EntityHandle activator);
    static void plat_rider(GameWorld& w, EntityHandle self, EntityHandle other);
    static void plat_use(GameWorld& w, EntityHandle self, EntityHandle activator);
    static void portcullis_use(GameWorld& w, EntityHandle self, EntityHandle activator);
    static void mover_damaged(GameWorld& w, EntityHandle self, EntityHandle attacker);
    static void link_doors(GameWorld& w);
    static void start_move(GameWorld& w, u32 index, MoverComponent& m, MoverState state, EntityHandle activator);

    // gw_triggers.cpp
    static void trigger_touch(GameWorld& w, EntityHandle self, EntityHandle other);
    static void trigger_use(GameWorld& w, EntityHandle self, EntityHandle activator);
    static void light_use(GameWorld& w, EntityHandle self, EntityHandle activator);
    static void toggle_use(GameWorld& w, EntityHandle self, EntityHandle activator);
    static void breakable_touch(GameWorld& w, EntityHandle self, EntityHandle other);
    static void breakable_break(GameWorld& w, EntityHandle self, EntityHandle attacker);
    static void teleport_player(GameWorld& w, u32 slot, EntityHandle trigger, Vec3 dest_origin, f32 dest_yaw,
                                bool keep_momentum, bool silent);

    // gw_players.cpp
    static void dummy_think(GameWorld& w, u32 index);
    static void character_died(GameWorld& w, EntityHandle victim, const DamageInfo& info);
    // Whether the death of player `victim` waits for the end of the tick's commands (GameWorld::cast_deaths_).
    static bool death_waits(GameWorld& w, EntityHandle victim, const DamageInfo& info);
    // An Arcane Barrier takes damage at face value (no ward, no hit groups); at 0 it breaks: it
    // stops blocking at once and sv_archetypes removes it.
    static DamageResult damage_barrier(GameWorld& w, EntityHandle target, BarrierComponent& b, const DamageInfo& info);

    // System hooks (gw_world.cpp).
    static void systems_player_spawn(GameWorld& w, EntityHandle player);
    static void systems_player_death(GameWorld& w, EntityHandle victim, const DamageInfo& info);
    static void systems_damage(GameWorld& w, EntityHandle target, const DamageInfo& info, const DamageResult& r);
};

// Unit direction for a Quake "angle" key: -1 up, -2 down, else the yaw.
Vec3 movedir_from_angle(f32 angle);

}  // namespace game
