// Status effects (docs/design/spells.md 5.5).
#include "game/shared/status.h"

namespace game {

const char* status_name(u32 status) {
    switch (status) {
        case kStatusBurn: return "burn";
        case kStatusChill: return "chill";
        case kStatusShock: return "shock";
        case kStatusMarked: return "marked";
        case kStatusBlind: return "blind";
        case kStatusRime: return "rime";
        case kStatusRevealed: return "revealed";
        case kStatusGrounded: return "grounded";
        default: break;
    }
    return "?";
}

i32 status_from_name(std::string_view name) {
    for (u32 s = 0; s < kStatusCount; ++s) {
        if (name == status_name(s)) return static_cast<i32>(s);
    }
    return -1;
}

u32 status_apply(u32* end_ticks, u32 status, u32 tick, f32 seconds) {
    if (status >= kStatusCount) return 0;
    const u32 ticks = seconds_to_ticks(seconds);
    if (ticks == 0) return end_ticks[status];
    if (status_deepens(end_ticks, status, tick)) status_apply(end_ticks, kStatusRime, tick, kChillDeepenSeconds);
    const u32 end = tick + ticks;
    if (end > end_ticks[status]) end_ticks[status] = end;
    return end_ticks[status];
}

f32 status_speed_scale(const u32* end_ticks, u32 tick) {
    // The strongest slow applies: a Rime (from a deepened Chill or a field) is not added to a Chill.
    f32 scale = 1.0f;
    if (status_active(end_ticks, kStatusChill, tick)) scale = 1.0f - kChillSlow;
    if (status_active(end_ticks, kStatusRime, tick)) scale = grim::min(scale, 1.0f - kRimeSlow);
    return scale;
}

f32 status_flinch_pitch(const u32* end_ticks, u32 tick) {
    if (!status_active(end_ticks, kStatusShock, tick)) return 0.0f;
    const u32 left = end_ticks[kStatusShock] - tick;
    const u32 t = left < kShockFlinchTicks ? left : kShockFlinchTicks;
    return -kShockFlinchDegrees * static_cast<f32>(t) / static_cast<f32>(kShockFlinchTicks);
}

f32 status_blind_whiteout(const u32* end_ticks, f32 time) {
    const f32 left = (static_cast<f32>(end_ticks[kStatusBlind]) - time) * grim::kTickSecondsF;
    if (end_ticks[kStatusBlind] == 0 || left <= 0.0f) return 0.0f;
    return left >= kBlindFadeSeconds ? 1.0f : left / kBlindFadeSeconds;
}

}  // namespace game
