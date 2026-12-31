// Sunder round state and pure rules (see sunder.h).
#include "game/shared/sunder.h"

#include <cstdio>

#include "engine/core/string_util.h"

namespace game {

const char* match_phase_name(MatchPhase phase) {
    switch (phase) {
        case MatchPhase::Warmup: return "warmup";
        case MatchPhase::Countdown: return "countdown";
        case MatchPhase::FreezeTime: return "freeze";
        case MatchPhase::Live: return "live";
        case MatchPhase::RiftPlanted: return "planted";
        case MatchPhase::RoundEnd: return "roundend";
        case MatchPhase::Halftime: return "halftime";
        case MatchPhase::OvertimeIntro: return "overtime";
        case MatchPhase::MatchEnd: return "matchend";
        case MatchPhase::Count: break;
    }
    return "?";
}

const char* round_end_reason_name(RoundEndReason reason) {
    switch (reason) {
        case RoundEndReason::None: return "none";
        case RoundEndReason::Elimination: return "elimination";
        case RoundEndReason::Time: return "time";
        case RoundEndReason::Eruption: return "eruption";
        case RoundEndReason::Seal: return "seal";
        case RoundEndReason::Count: break;
    }
    return "?";
}

const char* buy_refusal_text(BuyRefusal reason) {
    switch (reason) {
        case BuyRefusal::None: return "";
        case BuyRefusal::NotBuyTime: return "The buy time is over";
        case BuyRefusal::NotInZone: return "You are not in your buy zone";
        case BuyRefusal::NoGold: return "Not enough gold";
        case BuyRefusal::WrongSide: return "Your side cannot buy this";
        case BuyRefusal::NotForSale: return "Not for sale";
        case BuyRefusal::Full: return "You cannot carry more";
        case BuyRefusal::AlreadyOwned: return "You already have it";
        case BuyRefusal::Dead: return "You are dead";
        case BuyRefusal::Count: break;
    }
    return "";
}

u32 sunder_ticks(f32 seconds) {
    if (!(seconds > 0.0f)) return 0;
    // ceil without floating-point drift: 3.2 s x 64 = 204.8 -> 205.
    const f64 t = static_cast<f64>(seconds) * static_cast<f64>(grim::kTickRate);
    if (t >= 4294967040.0) return 0xFFFFFF00u;
    const u32 whole = static_cast<u32>(t);
    // Values within 1e-4 of an integer are that integer (f32 seconds such as 0.1 are not exact).
    return (t - static_cast<f64>(whole)) > 1e-4 ? whole + 1 : whole;
}

// ---- Format ----

u32 sunder_half_rounds(const SunderRules& r) { return r.max_rounds / 2u; }
u32 sunder_rounds_to_win(const SunderRules& r) { return r.max_rounds / 2u + 1u; }
u32 sunder_overtime_half_rounds(const SunderRules& r) { return r.overtime_max_rounds / 2u; }
u32 sunder_overtime_rounds_to_win(const SunderRules& r) { return r.overtime_max_rounds / 2u + 1u; }

MatchFlow sunder_after_round(const SunderRules& r, const SunderState& s, u8* match_winner) {
    *match_winner = kTeamNone;
    const u32 played = s.round_number;
    const u32 cov = s.score[kTeamCovenant];
    const u32 war = s.score[kTeamWardens];
    if (s.overtime_index == 0) {
        const u32 target = sunder_rounds_to_win(r);
        if (cov >= target || war >= target) {
            // Clinched: without mp_match_can_clinch the regulation is played out.
            if (r.match_can_clinch || played >= r.max_rounds) {
                *match_winner = cov > war ? kTeamCovenant : kTeamWardens;
                return MatchFlow::MatchEnd;
            }
        }
        if (played >= r.max_rounds) {
            if (cov != war) {
                *match_winner = cov > war ? kTeamCovenant : kTeamWardens;
                return MatchFlow::MatchEnd;
            }
            return r.overtime_enable ? MatchFlow::OvertimeStart : MatchFlow::MatchEnd;  // draw without overtime
        }
        return played == sunder_half_rounds(r) ? MatchFlow::Halftime : MatchFlow::NextRound;
    }
    // Overtime: rounds within the current overtime, wins counted from its start.
    const u32 ot_played = played - r.max_rounds - (static_cast<u32>(s.overtime_index) - 1u) * r.overtime_max_rounds;
    const u32 ot_cov = cov - s.overtime_base[kTeamCovenant];
    const u32 ot_war = war - s.overtime_base[kTeamWardens];
    const u32 target = sunder_overtime_rounds_to_win(r);
    if (ot_cov >= target || ot_war >= target) {
        *match_winner = ot_cov > ot_war ? kTeamCovenant : kTeamWardens;
        return MatchFlow::MatchEnd;
    }
    if (ot_played >= r.overtime_max_rounds) return MatchFlow::OvertimeStart;  // 3-3: another overtime
    return ot_played == sunder_overtime_half_rounds(r) ? MatchFlow::Halftime : MatchFlow::NextRound;
}

// ---- End of round ----

RoundEvalResult sunder_evaluate_round(const RoundEvalInput& in) {
    RoundEvalResult r;
    if (in.phase != MatchPhase::Live && in.phase != MatchPhase::RiftPlanted) return r;
    const bool planted = in.phase == MatchPhase::RiftPlanted;
    // Step 5: the Seal (channels resolve before eliminations and timers).
    if (planted && in.seal_completed) return {RoundEndReason::Seal, kTeamWardens};
    // Step 6: eliminations.
    if (!in.wardens_alive) {
        // Wardens all dead: the Covenant wins whether or not the Rift is planted, and when both
        // teams died together only with a plant (nobody is left to Seal).
        if (in.covenant_alive || planted) return {RoundEndReason::Elimination, kTeamCovenant};
        return {RoundEndReason::Elimination, kTeamWardens};  // traded out without a plant: the attack failed
    }
    if (!in.covenant_alive && !planted) return {RoundEndReason::Elimination, kTeamWardens};
    // Step 7: timers.
    if (!planted && in.live_end_tick != 0 && in.tick >= in.live_end_tick) return {RoundEndReason::Time, kTeamWardens};
    if (planted && in.rift_end_tick != 0 && in.tick >= in.rift_end_tick) {
        return {RoundEndReason::Eruption, kTeamCovenant};
    }
    return r;
}

// ---- Economy ----

u32 sunder_round_income(const SunderRules& r, bool won, RoundEndReason reason, u8 loss_level,
                        bool covenant_lost_after_plant) {
    if (won) {
        switch (reason) {
            case RoundEndReason::Eruption: return r.win_eruption;
            case RoundEndReason::Seal: return r.win_seal;
            case RoundEndReason::Time: return r.win_time;
            default: return r.win_elimination;
        }
    }
    const u32 level = loss_level < kLossBonusLevels ? loss_level : kLossBonusLevels - 1u;
    return r.loss_bonus[level] + (covenant_lost_after_plant ? r.loss_after_plant : 0u);
}

u8 sunder_loss_level_after(u8 level, bool won) {
    if (won) return level > 0 ? static_cast<u8>(level - 1) : u8{0};
    return level + 1u < kLossBonusLevels ? static_cast<u8>(level + 1) : static_cast<u8>(kLossBonusLevels - 1);
}

u32 sunder_add_gold(u32 gold, i32 delta, u32 max_gold) {
    const i64 v = static_cast<i64>(gold) + delta;
    if (v <= 0) return 0;
    return v >= static_cast<i64>(max_gold) ? max_gold : static_cast<u32>(v);
}

// ---- The Seal ----

u32 sunder_seal_total(const SunderRules& r) {
    const u32 t = sunder_ticks(r.seal_time);
    return t > 0 ? t : 1u;
}

u32 sunder_seal_rate(const SunderRules& r, bool sigil) {
    if (!sigil) return 1;
    const u32 fast = sunder_ticks(r.seal_time_sigil);
    const u32 total = sunder_seal_total(r);
    // Units per tick so a fresh Seal takes seal_time_sigil (10 s / 5 s = 2), rounded to the nearest unit.
    const u32 rate = fast > 0 ? (total + fast / 2u) / fast : total;
    return rate > 0 ? rate : 1u;
}

u32 sunder_seal_checkpoint(const SunderRules& r) {
    const f64 units = static_cast<f64>(sunder_seal_total(r)) * static_cast<f64>(r.seal_checkpoint);
    return static_cast<u32>(units + 1e-6);
}

u32 sunder_seal_after_cancel(const SunderRules& r, u32 progress) {
    const u32 cp = sunder_seal_checkpoint(r);
    return cp > 0 && progress >= cp ? cp : 0u;
}

// ---- Mode config string ----

namespace {

// The numbers of a kCsModeState string, in their order.
enum HudField : u32 {
    kHudPhase,
    kHudResult,
    kHudWinner,
    kHudOvertime,
    kHudRound,
    kHudScoreCovenant,
    kHudScoreWardens,
    kHudLossCovenant,
    kHudLossWardens,
    kHudPhaseEnd,
    kHudLiveEnd,
    kHudBuyEnd,
    kHudRiftEnd,
    kHudSite,
    kHudPlanter,
    kHudPlantStart,
    kHudPlantTicks,
    kHudSealer,
    kHudSealStart,
    kHudSealBase,
    kHudSealRate,
    kHudSealTotal,
    kHudMaxRounds,
    kHudRiftTimer,
    kHudMatchWinner,
    kHudFieldCount
};

bool hud_write(const u32 (&v)[kHudFieldCount], char* out, usize capacity) {
    usize used = 0;
    for (u32 i = 0; i < kHudFieldCount; ++i) {
        const int n = std::snprintf(out + used, capacity - used, i ? " %u" : "%u", v[i]);
        if (n <= 0 || static_cast<usize>(n) >= capacity - used) return false;
        used += static_cast<usize>(n);
    }
    return true;
}

bool hud_read(std::string_view text, u32 (&v)[kHudFieldCount]) {
    u32 count = 0;
    usize i = 0;
    while (i < text.size() && count < kHudFieldCount) {
        while (i < text.size() && text[i] == ' ') ++i;
        if (i >= text.size()) break;
        u64 value = 0;
        usize digits = 0;
        while (i < text.size() && text[i] >= '0' && text[i] <= '9' && digits < 10) {
            value = value * 10u + static_cast<u64>(text[i] - '0');
            ++i;
            ++digits;
        }
        if (digits == 0 || value > 0xFFFFFFFFull || (i < text.size() && text[i] != ' ')) return false;
        v[count++] = static_cast<u32>(value);
    }
    return count == kHudFieldCount && v[kHudPhase] < static_cast<u32>(MatchPhase::Count) &&
           v[kHudResult] < static_cast<u32>(RoundEndReason::Count) && v[kHudWinner] < kTeamCount;
}

u8 hud_channeller(u32 v) { return static_cast<u8>(v <= kMaxPlayers || v == kHudSomeone ? v : 0); }

}  // namespace

bool sunder_hud_encode(const SunderState& s, const SunderRules& r, u8 match_winner, char* out, usize capacity) {
    const u32 v[kHudFieldCount] = {static_cast<u32>(s.phase),
                                   static_cast<u32>(s.result),
                                   s.winner,
                                   s.overtime_index,
                                   s.round_number,
                                   s.score[kTeamCovenant],
                                   s.score[kTeamWardens],
                                   s.loss_level[kTeamCovenant],
                                   s.loss_level[kTeamWardens],
                                   s.phase_end_tick,
                                   s.live_end_tick,
                                   s.buy_end_tick,
                                   s.rift_end_tick,
                                   static_cast<u8>(s.rift_site),
                                   s.planter,
                                   s.plant_start_tick,
                                   sunder_ticks(r.plant_time),
                                   s.sealer,
                                   s.seal_start_tick,
                                   s.seal_progress_base,
                                   s.seal_rate,
                                   sunder_seal_total(r),
                                   r.max_rounds,
                                   r.rift_timer_hud,
                                   match_winner};
    return hud_write(v, out, capacity);
}

bool sunder_hud_for_team(std::string_view text, u8 team, grim::FixedString<kConfigStringLength>& out) {
    u32 v[kHudFieldCount] = {};
    if (!hud_read(text, v)) return false;
    if (team != kTeamCovenant) {
        v[kHudPlanter] = v[kHudPlanter] ? kHudSomeone : 0u;
        v[kHudPlantStart] = 0;
    }
    if (team != kTeamWardens) {
        v[kHudSealer] = v[kHudSealer] ? kHudSomeone : 0u;
        v[kHudSealStart] = v[kHudSealBase] = v[kHudSealRate] = 0;
    }
    char buffer[kConfigStringLength];
    return hud_write(v, buffer, sizeof(buffer)) && out.assign(buffer);
}

bool sunder_hud_decode(std::string_view text, SunderHud* out) {
    u32 v[kHudFieldCount] = {};
    if (!hud_read(text, v)) return false;
    SunderHud h;
    h.phase = static_cast<MatchPhase>(v[kHudPhase]);
    h.result = static_cast<RoundEndReason>(v[kHudResult]);
    h.winner = static_cast<u8>(v[kHudWinner]);
    h.overtime_index = static_cast<u8>(v[kHudOvertime] > 255 ? 255 : v[kHudOvertime]);
    h.round_number = static_cast<u16>(v[kHudRound] > 65535 ? 65535 : v[kHudRound]);
    h.score[kTeamCovenant] = static_cast<u8>(v[kHudScoreCovenant] > 255 ? 255 : v[kHudScoreCovenant]);
    h.score[kTeamWardens] = static_cast<u8>(v[kHudScoreWardens] > 255 ? 255 : v[kHudScoreWardens]);
    h.loss_level[kTeamCovenant] = static_cast<u8>(v[kHudLossCovenant] < kLossBonusLevels ? v[kHudLossCovenant] : 0);
    h.loss_level[kTeamWardens] = static_cast<u8>(v[kHudLossWardens] < kLossBonusLevels ? v[kHudLossWardens] : 0);
    h.phase_end_tick = v[kHudPhaseEnd];
    h.live_end_tick = v[kHudLiveEnd];
    h.buy_end_tick = v[kHudBuyEnd];
    h.rift_end_tick = v[kHudRiftEnd];
    h.rift_site = (v[kHudSite] == 'A' || v[kHudSite] == 'B') ? static_cast<char>(v[kHudSite]) : 0;
    h.planter = hud_channeller(v[kHudPlanter]);
    h.plant_start_tick = v[kHudPlantStart];
    h.plant_ticks = v[kHudPlantTicks];
    h.sealer = hud_channeller(v[kHudSealer]);
    h.seal_start_tick = v[kHudSealStart];
    h.seal_progress_base = v[kHudSealBase];
    h.seal_rate = v[kHudSealRate];
    h.seal_total = v[kHudSealTotal];
    h.max_rounds = v[kHudMaxRounds];
    h.rift_timer_hud = v[kHudRiftTimer] ? 1 : 0;
    h.match_winner = static_cast<u8>(v[kHudMatchWinner] < kTeamCount ? v[kHudMatchWinner] : 0);
    *out = h;
    return true;
}

u32 sunder_hud_seal_progress(const SunderHud& h, u32 tick) {
    if (h.seal_total == 0) return 0;
    u32 p = h.seal_progress_base;
    if (h.sealer && tick > h.seal_start_tick) p += (tick - h.seal_start_tick) * h.seal_rate;
    return p < h.seal_total ? p : h.seal_total;
}

void sunder_gold_append(grim::FixedString<kConfigStringLength>& text, u32 slot, u32 gold) {
    constexpr usize kEntry = 5;
    if (text.size() + kEntry >= kConfigStringLength) return;
    char entry[kEntry + 1];
    grim::str_format(entry, sizeof(entry), "%c%04x", static_cast<char>('0' + slot), gold > 0xFFFFu ? 0xFFFFu : gold);
    text.append(entry);
}

i32 sunder_gold_of(std::string_view text, u32 slot) {
    constexpr usize kEntry = 5;
    for (usize at = 0; at + kEntry <= text.size(); at += kEntry) {
        if (text[at] != static_cast<char>('0' + slot)) continue;
        i32 gold = 0;
        for (const char c : text.substr(at + 1, kEntry - 1)) {
            const i32 digit = c >= '0' && c <= '9' ? c - '0' : (c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1);
            if (digit < 0) return -1;
            gold = gold * 16 + digit;
        }
        return gold;
    }
    return -1;
}

}  // namespace game
