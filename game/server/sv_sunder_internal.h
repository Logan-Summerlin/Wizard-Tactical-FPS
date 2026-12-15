// Internal interfaces between the Sunder module's files (sv_sunder.cpp,
// sv_sunder_objective.cpp, sv_sunder_buy.cpp). Not used outside game/server.
#pragma once

#include "game/server/sv_sunder.h"

namespace game {

// A survivor's kit carried over a round start (sunder-rules.md 2.1 / economy.md 2.4).
struct SunderKit {
    bool valid = false;
    u8 count = 0;
    u16 items[kMaxInventory] = {};
    f32 ward = 0.0f;
    bool hood = false;
    bool sigil = false;
};

// One purchase this round (refunds, sunder-rules.md 3.2).
struct SunderPurchase {
    u16 item = 0;  // id + 1
    u32 cost = 0;
};
inline constexpr u32 kMaxPurchases = 12;

// Transient per-world helpers of the module: filled and consumed within one
// tick (kits during the round-start respawns) or per round (purchases), so
// they need no place in the hashed world state.
struct SunderScratch {
    SunderKit kits[kMaxPlayers];
    SunderPurchase purchases[kMaxPlayers][kMaxPurchases];
    u32 purchase_count[kMaxPlayers] = {};
    bool erupting = false;       // the eruption blast is being applied (world deaths, no rewards)
    bool round_respawn = false;  // the module itself is respawning players (round start)
};
// The scratch of world `w` (created at map load; a static fallback if the registry is full).
SunderScratch& sunder_scratch(const GameWorld& w);

// ---- sv_sunder.cpp ----------------------------------------------------------------------------
bool sunder_is_buy_phase(const GameWorld& w);
// Adds `delta` gold (clamped to [0, max_money]) and reports it (Reward event).
void sunder_give_gold(GameWorld& w, u32 slot, i32 delta, RewardReason reason);
// Pushes a GameEventType::Mode event.
GameEvent* sunder_event(GameWorld& w, ModeEventKind kind, EntityHandle entity);
// Ends the round with `result` (step 8 of the tick order).
void sunder_end_round(GameWorld& w, RoundEndReason reason, u8 winner);
u16 sunder_seed_item(const GameWorld& w);  // ItemTable id + 1 of the Rift Seed (0 = none in the table)

// ---- sv_sunder_objective.cpp -------------------------------------------------------------------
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
// Drops what a dead or leaving player carries (sunder-rules.md 4.2, 9.1).
void sunder_drop_carried(GameWorld& w, u32 slot);
// Radar spotting (10 Hz): EntityCore::mode_bits kMbSpottedBy*.
void sunder_run_spotting(GameWorld& w);
// The eruption blast (sunder-rules.md 4.6).
void sunder_erupt(GameWorld& w);

// ---- sv_sunder_buy.cpp -------------------------------------------------------------------------
void sunder_buy(GameWorld& w, u32 slot, u16 item_plus_one);
void sunder_sell(GameWorld& w, u32 slot, u16 item_plus_one);
// Whether `slot` may buy right now (phase, zone, alive): kModeCanBuy.
bool sunder_can_buy(const GameWorld& w, u32 slot, BuyRefusal* why);

}  // namespace game
