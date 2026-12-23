// Status effects (PROJECT_PLAN 9.10 "Status effects", 10.3 ApplyStatus;
// docs/design/spells.md 5.5).
//
// A status is an expiry tick per StatusEffect (PlayerComponent /
// PlayerState::status_end_tick, 0 = inactive), so every effect is a pure
// function of (end tick, current tick): the client predicts and draws them
// from the replicated PlayerState without extra state.
//
// | Status | Effect (Phase 1) | Stacking |
// |--------|------------------|----------|
// | Burn   | 1 damage every 16 ticks after the hit (4 per second: 12 over 3 s); applied by the server | refreshes the expiry, keeps the cadence |
// | Chill  | speed x (1 - kChillSlow) | refreshes; a Chill on a Chilled character also applies Rime for kChillDeepenSeconds (arsenal-v2 2.12) |
// | Rime   | speed x (1 - kRimeSlow)  | refreshes; the stronger of Chill and Rime applies, they do not multiply |
// | Shock  | aim punch: the view and casts flinch up by up to kShockFlinchDegrees, fading over kShockFlinchTicks | refreshes |
// | Blind  | whiteout on the client, fading over the last kBlindFadeSeconds (Sunburst Rune, M6) | max of the expiries |
// | Grounded | the jump button does nothing (PmoveInput::no_jump; the client predicts it from the replicated expiry) | refreshes |
// | Marked, Revealed | timers only (later phases) | refreshes |
#pragma once

#include <string_view>

#include "game/shared/entity_state.h"
#include "game/shared/game_types.h"

namespace game {

inline constexpr u32 kBurnTickInterval = 16;      // ticks between burn damage applications (0.25 s)
inline constexpr f32 kBurnDamagePerTick = 1.0f;   // -> 4 damage per second (PROJECT_PLAN 9.10)
inline constexpr f32 kChillSlow = 0.20f;          // -20 % speed
inline constexpr f32 kRimeSlow = 0.45f;           // -45 % speed inside a Rime field
inline constexpr f32 kChillDeepenSeconds = 1.0f;  // a Chill on a Chilled character: Rime for this long
inline constexpr f32 kShockFlinchDegrees = 2.0f;  // aim punch upward at the hit
inline constexpr u32 kShockFlinchTicks = 8;       // fades linearly over this many ticks
inline constexpr f32 kBlindFadeSeconds = 1.0f;    // a Blind's whiteout fades out over its last second

// Strength 0..1 of a Blind's whiteout at `time` (in ticks, fractional for the client's frame):
// 1 until the last kBlindFadeSeconds, then fading linearly to 0 at the expiry.
f32 status_blind_whiteout(const u32* end_ticks, f32 time);

const char* status_name(u32 status);
// -1 when unknown.
i32 status_from_name(std::string_view name);

inline bool status_active(const u32* end_ticks, u32 status, u32 tick) {
    return status < kStatusCount && end_ticks[status] > tick;
}

// Starts or refreshes a status: the expiry becomes max(current, tick + duration). A Chill on a
// character that is still Chilled deepens: Rime for kChillDeepenSeconds as well (status_deepens).
// Returns the new expiry tick (0 when the duration rounds to 0 ticks).
u32 status_apply(u32* end_ticks, u32 status, u32 tick, f32 seconds);
// Whether applying `status` now deepens it (a Chill on a Chilled character: arsenal-v2 2.12).
inline bool status_deepens(const u32* end_ticks, u32 status, u32 tick) {
    return status == kStatusChill && status_active(end_ticks, kStatusChill, tick);
}

// Movement multiplier of the active statuses (PmoveInput::speed_scale): the strongest slow.
f32 status_speed_scale(const u32* end_ticks, u32 tick);

// Shock aim punch in degrees of pitch (negative = up), 0 when not shocked.
f32 status_flinch_pitch(const u32* end_ticks, u32 tick);

}  // namespace game
