// Sunder: the round state and the pure rules of the flagship mode
// (docs/design/sunder-rules.md, economy.md; docs/design/sunder.md).
//
// This file holds what the server's rules module (game/server/sv_sunder.cpp)
// and the client's HUD share, as plain data and pure functions so the rules
// tables of the design documents are unit-tested without a world:
//
//   * SunderState: the match and round state (sunder-rules.md 13). It lives
//     in the GameWorld (GameWorld::sunder()), is part of the state hash and
//     is reset by a map (re)start.
//   * sunder_evaluate_round: steps 5-7 of the end-of-round pipeline
//     (sunder-rules.md 5): Seal, eliminations, timers, in that order.
//   * Economy: round income, the loss-bonus ladder, the gold cap.
//   * Match flow: what follows a round (next round, halftime, overtime,
//     match end) and the format numbers (rounds to win, halves).
//   * The mode config string (kCsModeState): the HUD's view of SunderState.
//
// game/shared: no cvars, no allocation, deterministic (integers and ticks).
#pragma once

#include <string_view>
#include <type_traits>

#include "engine/core/math.h"
#include "game/shared/entity.h"
#include "game/shared/game_rules.h"

namespace game {

enum class MatchPhase : u8 {
    Warmup = 0,
    Countdown,
    FreezeTime,
    Live,
    RiftPlanted,
    RoundEnd,
    Halftime,
    OvertimeIntro,
    MatchEnd,
    Count,
};
const char* match_phase_name(MatchPhase phase);  // "warmup", "freeze", ...

enum class RoundEndReason : u8 { None = 0, Elimination, Time, Eruption, Seal, Count };
const char* round_end_reason_name(RoundEndReason reason);

// The match and round state (sunder-rules.md 13). Ticks, integers and
// handles only: it is hashed, dumped and compared bit for bit.
struct SunderState {
    MatchPhase phase = MatchPhase::Warmup;
    RoundEndReason result = RoundEndReason::None;  // of the current or last round
    u8 winner = kTeamNone;                         // of the current or last round
    u8 overtime_index = 0;                         // 0 = regulation, 1 = first overtime, ...
    u16 round_number = 0;                          // 1-based, continues through overtime (0 = warmup)
    u8 score[kTeamCount] = {};                     // per side (indexed by Team; swapped with the sides)
    u8 loss_level[kTeamCount] = {};
    u8 overtime_base[kTeamCount] = {};  // scores when the current overtime started
    u8 planter = 0;                     // slot + 1 of the player channelling a plant (0 none)
    u8 sealer = 0;                      // slot + 1 of the player channelling the Seal (0 none)
    u8 round_planter = 0;               // slot + 1 of who planted this round (0: no plant)
    char rift_site = 0;                 // 'A' / 'B' once planted
    u8 match_started = 0;               // 1 after the countdown (round 1 began)
    u8 pad[4] = {};
    u32 phase_end_tick = 0;      // the current phase ends at this tick (0 = no end)
    u32 live_end_tick = 0;       // round timer (Live)
    u32 buy_end_tick = 0;        // buying allowed before this tick (Live: freeze end + buy time)
    u32 rift_end_tick = 0;       // eruption (RiftPlanted)
    u32 result_tick = 0;         // tick the round result was decided
    u32 plant_start_tick = 0;    // the plant channel started (planter != 0)
    u32 seal_start_tick = 0;     // the current Seal channel started (sealer != 0)
    u32 seal_progress = 0;       // shared Seal progress in units (1 per tick, more with a Sigil)
    u32 seal_progress_base = 0;  // progress when the current channel started (HUD)
    u32 seal_rate = 0;           // units per tick of the current sealer (HUD)
    Vec3 channel_origin;         // where the current channel started (8 u displacement rule)
    EntityHandle seed;           // the dropped seed or the planted Rift entity (invalid while carried)
    Vec3 seed_safe_origin;       // last safe position of a carried seed (sunder-rules.md 4.4)
    u32 seed_safe_valid = 0;
    u32 next_spot_tick = 0;  // radar spotting runs at 10 Hz
};
static_assert(std::is_trivially_copyable_v<SunderState>, "SunderState must be POD");
static_assert(sizeof(SunderState) == 100, "SunderState: explicit padding only (it is hashed as bytes)");

// GameEventType::Mode kinds (GameEvent::flags). Unless noted: entity = the
// player concerned (or none), id = item id + 1, iparam = a detail.
enum class ModeEventKind : u8 {
    None = 0,
    MatchStart,     // round 1 begins (after the countdown)
    RoundStart,     // FreezeTime of a round began (iparam = round number)
    RoundLive,      // the freeze time ended
    RoundEnd,       // iparam = RoundEndReason, id = winner team
    Planted,        // entity = the planter, iparam = site ('A' / 'B'), position = the Rift
    Sealed,         // entity = the sealer
    Erupted,        // position = the Rift
    PlantStart,     // entity = the planter
    PlantCancel,    //
    SealStart,      // entity = the sealer
    SealCancel,     //
    SeedDropped,    // entity = who dropped it (or none), position
    SeedTaken,      // entity = the new carrier
    SeedReturned,   // position = where it went back to
    Halftime,       //
    OvertimeStart,  // iparam = overtime index
    MatchEnd,       // id = winner team (0 = draw)
    Bought,         // entity = the buyer, id = item id + 1, iparam = cost
    Sold,           // entity = the seller, id = item id + 1, iparam = refund
    BuyRefused,     // entity = the buyer, id = item id + 1, iparam = BuyRefusal
    Reward,         // entity = the player, iparam = gold (signed), id2 = RewardReason
    Count,
};
const char* mode_event_name(ModeEventKind kind);

enum class BuyRefusal : u8 {
    None = 0,
    NotBuyTime,    // outside the buy window
    NotInZone,     // outside the team's buy zone
    NoGold,        // too expensive
    WrongSide,     // the other side's item
    NotForSale,    // not on the buy menu / not available in this build
    Full,          // carry limit reached
    AlreadyOwned,  // e.g. a full ward with a hood
    Dead,          //
    Count,
};
const char* buy_refusal_text(BuyRefusal reason);

enum class RewardReason : u8 { None = 0, Kill, TeamKill, RoundWin, RoundLoss, Plant, Seal, Count };

// ---- Durations ----------------------------------------------------------------------------
// Rule timers in ticks: ceil(seconds x tick rate) (sunder-rules.md 3.1: 3.2 s -> 205 ticks).
u32 sunder_ticks(f32 seconds);

// ---- Format ---------------------------------------------------------------------------------
// Rounds of one regulation half (12 for MR12) and the regulation target (13).
u32 sunder_half_rounds(const SunderRules& r);
u32 sunder_rounds_to_win(const SunderRules& r);
// Overtime: rounds of one overtime half (3) and the wins needed within one overtime (4).
u32 sunder_overtime_half_rounds(const SunderRules& r);
u32 sunder_overtime_rounds_to_win(const SunderRules& r);

// What follows the round that just ended (sunder-rules.md 2, 7).
enum class MatchFlow : u8 {
    NextRound = 0,  // FreezeTime of the next round, same sides
    Halftime,       // regulation halftime (or the side swap inside an overtime): swap, reset the economy
    OvertimeStart,  // OvertimeIntro, then the first overtime half (no swap)
    MatchEnd,       // a team won (or a draw without overtime)
};
const char* match_flow_name(MatchFlow flow);
// `rounds_played` = the round that just ended (1-based); `score` is after it.
// Writes the winner (kTeamNone = draw) for MatchEnd.
MatchFlow sunder_after_round(const SunderRules& r, const SunderState& s, u8* match_winner);

// ---- End of round (sunder-rules.md 5, steps 5-7) -----------------------------------------------
struct RoundEvalInput {
    MatchPhase phase = MatchPhase::Live;  // Live or RiftPlanted (other phases never end a round)
    u32 tick = 0;
    u32 live_end_tick = 0;
    u32 rift_end_tick = 0;
    bool seal_completed = false;  // step 5: the Seal completed this tick
    bool covenant_alive = true;   // any living Covenant player (after this tick's deaths)
    bool wardens_alive = true;
};
struct RoundEvalResult {
    RoundEndReason reason = RoundEndReason::None;
    u8 winner = kTeamNone;
};
RoundEvalResult sunder_evaluate_round(const RoundEvalInput& in);

// ---- Economy (economy.md 2) ---------------------------------------------------------------------
// Round income of one player of a team: the win payout by reason, or the loss
// bonus of the team's level (+ the Covenant planted-and-lost bonus).
u32 sunder_round_income(const SunderRules& r, bool won, RoundEndReason reason, u8 loss_level,
                        bool covenant_lost_after_plant);
// The loss level after a round: a loss climbs (max 4), a win steps down one.
u8 sunder_loss_level_after(u8 level, bool won);
// gold + delta clamped to [0, max].
u32 sunder_add_gold(u32 gold, i32 delta, u32 max_gold);

// ---- The Seal (sunder-rules.md 4.7) -----------------------------------------------------------------
u32 sunder_seal_total(const SunderRules& r);             // units for a full Seal (640 at 64 Hz)
u32 sunder_seal_rate(const SunderRules& r, bool sigil);  // units per tick (1, or 2 with a Sigil)
u32 sunder_seal_checkpoint(const SunderRules& r);        // units kept after a cancelled Seal (320)
// Progress after a cancel: the checkpoint if it was reached, else 0.
u32 sunder_seal_after_cancel(const SunderRules& r, u32 progress);

// ---- Mode config string (kCsModeState) ------------------------------------------------------------
// What the HUD shows, written by the server whenever it changes (never every
// tick: the client computes the remaining time from the server tick).
struct SunderHud {
    MatchPhase phase = MatchPhase::Warmup;
    RoundEndReason result = RoundEndReason::None;
    u8 winner = kTeamNone;
    u8 overtime_index = 0;
    u16 round_number = 0;
    u8 score[kTeamCount] = {};
    u8 loss_level[kTeamCount] = {};
    u32 phase_end_tick = 0;
    u32 live_end_tick = 0;
    u32 buy_end_tick = 0;
    u32 rift_end_tick = 0;
    char rift_site = 0;
    u8 planter = 0;  // slot + 1
    u32 plant_start_tick = 0;
    u32 plant_ticks = 0;
    u8 sealer = 0;  // slot + 1
    u32 seal_start_tick = 0;
    u32 seal_progress_base = 0;
    u32 seal_rate = 0;
    u32 seal_total = 0;
    u32 max_rounds = 0;
    u8 rift_timer_hud = 0;
    u8 match_winner = kTeamNone;  // MatchEnd
};
// Writes the HUD view of `s` ("<phase> <round> ..."); returns false when it does not fit.
bool sunder_hud_encode(const SunderState& s, const SunderRules& r, u8 match_winner, char* out, usize capacity);
// Parses a kCsModeState string; false (and `out` untouched) when malformed.
bool sunder_hud_decode(std::string_view text, SunderHud* out);
// Seal progress shown at `tick` (0..total).
u32 sunder_hud_seal_progress(const SunderHud& h, u32 tick);

}  // namespace game
