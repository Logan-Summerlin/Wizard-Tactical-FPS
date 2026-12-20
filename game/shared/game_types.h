// Game-wide constants and small shared enums (docs/design/game.md).
//
// Everything here is plain data shared by the server simulation, the
// predicting client, demos and the netcode. Capacities are hard caps
// (PROJECT_PLAN 5.6): pools never grow after a map has loaded.
#pragma once

#include "engine/core/types.h"
#include "engine/formats/gmdl.h"

namespace game {

using grim::f32;
using grim::f64;
using grim::i16;
using grim::i32;
using grim::i64;
using grim::i8;
using grim::u16;
using grim::u32;
using grim::u64;
using grim::u8;
using grim::usize;

// Bumped whenever simulation behaviour changes in a way that makes old demos
// (command streams) re-simulate differently. Written into every demo header
// and into the "version" config string.
inline constexpr u32 kGameSimVersion = 1;

// ---- Capacities (PROJECT_PLAN 5.6) ------------------------------------------------
inline constexpr u32 kMaxEntities = 2048;  // EntityHandle index is 11 bits
inline constexpr u32 kMaxPlayers = 32;     // humans + bots (player slots 0..31)
inline constexpr u32 kMaxMovers = 128;     // func_door / func_plat / func_portcullis
inline constexpr u32 kMaxTriggers = 256;   // trigger_*, func_buyzone, func_nexus, func_water
inline constexpr u32 kMaxDummies = 64;     // info_target_dummy
inline constexpr u32 kMaxMinions = 16;     // skeletons (Grave Bell; PROJECT_PLAN 9.11: at most 10 alive)
inline constexpr u32 kMaxBarriers = 16;    // Arcane Barriers (archetypes.md 2)
inline constexpr u32 kMaxCharacters = kMaxPlayers + kMaxDummies + kMaxMinions;  // hit boxes and hulls
inline constexpr u32 kMaxBreakables = 128;       // func_breakable (and other health brushes)
inline constexpr u32 kMaxProjectiles = 512;      // Spike D projectiles
inline constexpr u32 kMaxLights = 256;           // switchable lights + light_style_controller
inline constexpr u32 kMaxSpawnPoints = 64;       // info_player_* (all teams)
inline constexpr u32 kMaxDroppedItems = 96;      // items lying on the ground (drops, the Rift Seed)
inline constexpr u32 kMaxInventory = 8;          // items carried by one player
inline constexpr u32 kMaxNames = 512;            // distinct targetname/target strings per map
inline constexpr u32 kMaxNameLength = 64;        // including the terminator
inline constexpr u32 kMaxPlayerNameLength = 32;  // including the terminator
inline constexpr u32 kMaxCmdQueue = 32;          // queued UserCmds per player
inline constexpr u32 kMaxCmdsPerTick = 8;        // commands one player may run in one server tick
inline constexpr u32 kMaxEventsPerTick = 512;    // GameEvents per tick (overflow is dropped + counted)

// ---- Teams ----------------------------------------------------------------------
// Values match the FGD "team" key (func_buyzone, info_nav_hint).
enum Team : u8 {
    kTeamNone = 0,      // sandbox / free-for-all / spectators
    kTeamCovenant = 1,  // Ashen Covenant (attackers)
    kTeamWardens = 2,   // Lantern Wardens (defenders)
    kTeamCount = 3,
};

const char* team_name(u8 team);  // "none", "covenant", "wardens", "?"
// The other side of a two-team mode (Covenant <-> Wardens; kTeamNone stays).
constexpr u8 team_opponent(u8 team) {
    return team == kTeamCovenant ? kTeamWardens : (team == kTeamWardens ? kTeamCovenant : kTeamNone);
}

// ---- Player actions ---------------------------------------------------------------
// Inputs of a player that are not part of a UserCmd: console commands sent
// reliably by the client (`give`, `drop`, `buy`, `sell`, `ready`), applied by
// GameWorld::player_action and recorded in demos (op PlayerAction).
enum class PlayerAction : u8 {
    None = 0,
    Give,       // arg = item id + 1 (cheat: needs sv_cheats)
    Drop,       // drops the held item (arg unused)
    Buy,        // arg = item id + 1 (the mode validates and charges)
    Sell,       // arg = item id + 1 (refund, sunder-rules.md 3.2)
    Ready,      // warmup ready-up
    Unready,    //
    Archetype,  // arg = ArchetypeTable id + 1 (0 = a random one; docs/design/archetypes.md 1)
    JoinTeam,   // arg is a resolved team id
    Count,
};
const char* player_action_name(u8 action);  // "give", "drop", ... "?"

// ---- Hit groups (PROJECT_PLAN 9.6) -------------------------------------------------
// Same numbering as gmdl::HitGroup (model hitboxes) so lag-compensated
// hitboxes from engine/anim map 1:1.
enum HitGroup : u8 {
    kHitGeneric = grim::gmdl::kHitGeneric,  // area damage, world hazards: multiplier 1, ward applies (no head rule)
    kHitHead = grim::gmdl::kHitHead,
    kHitChest = grim::gmdl::kHitChest,
    kHitStomach = grim::gmdl::kHitStomach,
    kHitArm = grim::gmdl::kHitArm,
    kHitLeg = grim::gmdl::kHitLeg,
    kHitGroupCount = 6,
};

const char* hit_group_name(u8 group);  // "generic", "head", ...

// Ticks <-> seconds helpers (64 Hz, grim::kTickRate). Durations in game data
// are seconds; the simulation stores ticks (integers, deterministic).
constexpr u32 seconds_to_ticks(f32 seconds) {
    if (!(seconds > 0.0f)) return 0;
    const f32 t = seconds * static_cast<f32>(grim::kTickRate) + 0.5f;
    return t >= 4294967040.0f ? 0xFFFFFF00u : static_cast<u32>(t);
}

}  // namespace game
