// Internal interfaces between the Sunder module's files (sv_sunder.cpp,
// sv_sunder_objective.cpp, sv_sunder_buy.cpp). Not used outside game/server.
#pragma once

#include "game/server/sv_sunder.h"

namespace game {

// A survivor's kit carried over a round start.
struct SunderKit {
    bool valid = false;
    u8 count = 0;
    u16 items[kMaxInventory] = {};
    f32 ward = 0.0f;
    bool hood = false;
    bool sigil = false;
};

// One purchase this round (refunds).
struct SunderPurchase {
    u16 item = 0;  // id + 1
    u32 cost = 0;
    f32 old_ward = 0.0f;  // what the buyer wore before
    bool old_hood = false;
};
inline constexpr u32 kMaxPurchases = 12;

// Per-world helpers of the module that are not part of the hashed world state: the kits live within one tick (the
// round-start respawns), the purchases within a round, and the gold follows from who joined and left.
struct SunderScratch {
    SunderKit kits[kMaxPlayers];
    SunderPurchase purchases[kMaxPlayers][kMaxPurchases];
    u32 purchase_count[kMaxPlayers] = {};
    // The money of a team stays with it: a player who joins gets what the last one who left it had, so leaving and
    // coming back earns nothing.
    bool has_gold[kMaxPlayers] = {};  // the player has got their first gold of this half
    u32 left_gold[kTeamCount][kMaxPlayers] = {};
    u32 left_count[kTeamCount] = {};
    bool erupting = false;       // the eruption blast is being applied (world deaths, no rewards)
    bool round_respawn = false;  // the module itself is respawning players (round start)
    // What write_player_strings wrote last, and the state of the config strings after that.
    u64 scores_key = 0;
    u32 scores_serial = 0;
};
// The scratch of world `w` (created at map load; a static fallback if the registry is full).
SunderScratch& sunder_scratch(const GameWorld& w);

// ---- sv_sunder.cpp ----
bool sunder_is_buy_phase(const GameWorld& w);
// Adds `delta` gold (clamped to [0, max_money]) and reports it (Reward event).
void sunder_give_gold(GameWorld& w, u32 slot, i32 delta, RewardReason reason);
// Pushes a GameEventType::Mode event.
GameEvent* sunder_event(GameWorld& w, ModeEventKind kind, EntityHandle entity);
// Ends the round with `result` (step 8 of the tick order).
void sunder_end_round(GameWorld& w, RoundEndReason reason, u8 winner);
u16 sunder_seed_item(const GameWorld& w);  // ItemTable id + 1 of the Rift Seed (0 = none in the table)

// ---- sv_sunder_objective.cpp ----
// The Rift Seed and the channels.
void sunder_assign_seed(GameWorld& w);
i32 sunder_seed_carrier(const GameWorld& w);  // slot, -1 when nobody carries it
void sunder_channel_cmd(GameWorld& w, u32 slot, const UserCmd& cmd);
void sunder_cancel_channels(GameWorld& w);
void sunder_cancel_channel_of(GameWorld& w, u32 slot);
// Steps 4-5: channel progress, plant and Seal completion. Returns true when the Seal completed.
bool sunder_run_channels(GameWorld& w);
// Dropped seed: returns from hazards, safe-position sampling, pick-up announcements.
void sunder_run_seed(GameWorld& w);
// Drops what a dead or leaving player carries.
void sunder_drop_carried(GameWorld& w, u32 slot);
// Radar spotting (10 Hz): EntityCore::mode_bits kMbSpottedBy*.
void sunder_run_spotting(GameWorld& w);
// The eruption blast.
void sunder_erupt(GameWorld& w);

// ---- sv_sunder_buy.cpp ----
void sunder_buy(GameWorld& w, u32 slot, u16 item_plus_one);
void sunder_sell(GameWorld& w, u32 slot, u16 item_plus_one);
// Whether `slot` may buy right now (phase, zone, alive): kModeCanBuy.
bool sunder_can_buy(const GameWorld& w, u32 slot, BuyRefusal* why);

}  // namespace game
