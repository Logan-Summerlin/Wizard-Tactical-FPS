// Sunder round state and pure rules (see sunder.h).
#include "game/shared/sunder.h"

#include <cstdio>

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

const char* mode_event_name(ModeEventKind kind) {
    switch (kind) {
        case ModeEventKind::None: return "none";
        case ModeEventKind::MatchStart: return "match_start";
        case ModeEventKind::RoundStart: return "round_start";
        case ModeEventKind::RoundLive: return "round_live";
        case ModeEventKind::RoundEnd: return "round_end";
        case ModeEventKind::Planted: return "planted";
        case ModeEventKind::Sealed: return "sealed";
        case ModeEventKind::Erupted: return "erupted";
        case ModeEventKind::PlantStart: return "plant_start";
        case ModeEventKind::PlantCancel: return "plant_cancel";
        case ModeEventKind::SealStart: return "seal_start";
        case ModeEventKind::SealCancel: return "seal_cancel";
        case ModeEventKind::SeedDropped: return "seed_dropped";
        case ModeEventKind::SeedTaken: return "seed_taken";
        case ModeEventKind::SeedReturned: return "seed_returned";
        case ModeEventKind::Halftime: return "halftime";
        case ModeEventKind::OvertimeStart: return "overtime_start";
        case ModeEventKind::MatchEnd: return "match_end";
        case ModeEventKind::Bought: return "bought";
        case ModeEventKind::Sold: return "sold";
        case ModeEventKind::BuyRefused: return "buy_refused";
        case ModeEventKind::Reward: return "reward";
        case ModeEventKind::Count: break;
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

const char* match_flow_name(MatchFlow flow) {
    switch (flow) {
        case MatchFlow::NextRound: return "next round";
        case MatchFlow::Halftime: return "halftime";
        case MatchFlow::OvertimeStart: return "overtime";
        case MatchFlow::MatchEnd: return "match end";
    }
    return "?";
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

// ---- Format ---------------------------------------------------------------------------------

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

// ---- End of round -------------------------------------------------------------------------------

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

// ---- Economy ----------------------------------------------------------------------------------------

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

// ---- The Seal ------------------------------------------------------------------------------------------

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

// ---- Mode config string ---------------------------------------------------------------------------------

bool sunder_hud_encode(const SunderState& s, const SunderRules& r, u8 match_winner, char* out, usize capacity) {
    const int n = std::snprintf(
        out, capacity, "%u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u",
        static_cast<u32>(s.phase), static_cast<u32>(s.result), static_cast<u32>(s.winner),
        static_cast<u32>(s.overtime_index), static_cast<u32>(s.round_number), static_cast<u32>(s.score[kTeamCovenant]),
        static_cast<u32>(s.score[kTeamWardens]), static_cast<u32>(s.loss_level[kTeamCovenant]),
        static_cast<u32>(s.loss_level[kTeamWardens]), s.phase_end_tick, s.live_end_tick, s.buy_end_tick,
        s.rift_end_tick, static_cast<u32>(static_cast<u8>(s.rift_site)), static_cast<u32>(s.planter),
        s.plant_start_tick, sunder_ticks(r.plant_time), static_cast<u32>(s.sealer), s.seal_start_tick,
        s.seal_progress_base, s.seal_rate, sunder_seal_total(r), r.max_rounds, r.rift_timer_hud,
        static_cast<u32>(match_winner));
    return n > 0 && static_cast<usize>(n) < capacity;
}

bool sunder_hud_decode(std::string_view text, SunderHud* out) {
    constexpr u32 kFields = 25;
    u32 v[kFields] = {};
    u32 count = 0;
    usize i = 0;
    while (i < text.size() && count < kFields) {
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
    if (count != kFields) return false;
    if (v[0] >= static_cast<u32>(MatchPhase::Count) || v[1] >= static_cast<u32>(RoundEndReason::Count) ||
        v[2] >= kTeamCount) {
        return false;
    }
    SunderHud h;
    h.phase = static_cast<MatchPhase>(v[0]);
    h.result = static_cast<RoundEndReason>(v[1]);
    h.winner = static_cast<u8>(v[2]);
    h.overtime_index = static_cast<u8>(v[3] > 255 ? 255 : v[3]);
    h.round_number = static_cast<u16>(v[4] > 65535 ? 65535 : v[4]);
    h.score[kTeamCovenant] = static_cast<u8>(v[5] > 255 ? 255 : v[5]);
    h.score[kTeamWardens] = static_cast<u8>(v[6] > 255 ? 255 : v[6]);
    h.loss_level[kTeamCovenant] = static_cast<u8>(v[7] < kLossBonusLevels ? v[7] : 0);
    h.loss_level[kTeamWardens] = static_cast<u8>(v[8] < kLossBonusLevels ? v[8] : 0);
    h.phase_end_tick = v[9];
    h.live_end_tick = v[10];
    h.buy_end_tick = v[11];
    h.rift_end_tick = v[12];
    h.rift_site = (v[13] == 'A' || v[13] == 'B') ? static_cast<char>(v[13]) : 0;
    h.planter = static_cast<u8>(v[14] <= kMaxPlayers ? v[14] : 0);
    h.plant_start_tick = v[15];
    h.plant_ticks = v[16];
    h.sealer = static_cast<u8>(v[17] <= kMaxPlayers ? v[17] : 0);
    h.seal_start_tick = v[18];
    h.seal_progress_base = v[19];
    h.seal_rate = v[20];
    h.seal_total = v[21];
    h.max_rounds = v[22];
    h.rift_timer_hud = v[23] ? 1 : 0;
    h.match_winner = static_cast<u8>(v[24] < kTeamCount ? v[24] : 0);
    *out = h;
    return true;
}

u32 sunder_hud_seal_progress(const SunderHud& h, u32 tick) {
    if (h.seal_total == 0) return 0;
    u32 p = h.seal_progress_base;
    if (h.sealer && tick > h.seal_start_tick) p += (tick - h.seal_start_tick) * h.seal_rate;
    return p < h.seal_total ? p : h.seal_total;
}

}  // namespace game
