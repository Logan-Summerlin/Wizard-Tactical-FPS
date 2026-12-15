// Sunder's pure rules (game/shared/sunder.h) against the tables of
// docs/design/sunder-rules.md and economy.md: round evaluation (Seal,
// eliminations, timers and their same-tick edge cases), match flow (MR12,
// MR8, overtime MR3), the economy (win payouts, loss ladder, cap), the Seal
// checkpoint and the HUD config string.
#include <doctest.h>

#include <cstring>

#include "game/shared/sunder.h"

using namespace game;

namespace {

RoundEvalResult eval(MatchPhase phase, bool cov, bool war, bool seal = false, u32 tick = 100, u32 live_end = 1000,
                     u32 rift_end = 0) {
    RoundEvalInput in;
    in.phase = phase;
    in.tick = tick;
    in.live_end_tick = live_end;
    in.rift_end_tick = rift_end;
    in.seal_completed = seal;
    in.covenant_alive = cov;
    in.wardens_alive = war;
    return sunder_evaluate_round(in);
}

SunderState state_after(u32 round, u8 cov, u8 war, u8 overtime = 0, u8 base_cov = 0, u8 base_war = 0) {
    SunderState s;
    s.round_number = static_cast<u16>(round);
    s.score[kTeamCovenant] = cov;
    s.score[kTeamWardens] = war;
    s.overtime_index = overtime;
    s.overtime_base[kTeamCovenant] = base_cov;
    s.overtime_base[kTeamWardens] = base_war;
    return s;
}

MatchFlow flow(const SunderRules& r, const SunderState& s, u8* winner = nullptr) {
    u8 w = 0;
    const MatchFlow f = sunder_after_round(r, s, &w);
    if (winner) *winner = w;
    return f;
}

}  // namespace

TEST_CASE("sunder: rule timers round up to whole ticks (sunder-rules.md 3.1)") {
    CHECK(sunder_ticks(3.2f) == 205);
    CHECK(sunder_ticks(10.0f) == 640);
    CHECK(sunder_ticks(5.0f) == 320);
    CHECK(sunder_ticks(40.0f) == 2560);
    CHECK(sunder_ticks(115.0f) == 7360);
    CHECK(sunder_ticks(0.1f) == 7);  // 6.4 -> 7
    CHECK(sunder_ticks(0.0f) == 0);
    CHECK(sunder_ticks(-1.0f) == 0);
}

TEST_CASE("sunder: round evaluation, the table of sunder-rules.md 5.1 and 6") {
    SUBCASE("nothing ends a round while both teams live and the clock runs") {
        CHECK(eval(MatchPhase::Live, true, true).reason == RoundEndReason::None);
        CHECK(eval(MatchPhase::RiftPlanted, true, true, false, 100, 0, 2000).reason == RoundEndReason::None);
    }
    SUBCASE("other phases never end a round") {
        for (MatchPhase p : {MatchPhase::Warmup, MatchPhase::Countdown, MatchPhase::FreezeTime, MatchPhase::RoundEnd,
                             MatchPhase::Halftime, MatchPhase::MatchEnd}) {
            CHECK(eval(p, false, false, true, 5000, 10, 10).reason == RoundEndReason::None);
        }
    }
    SUBCASE("eliminations before a plant") {
        RoundEvalResult r = eval(MatchPhase::Live, true, false);
        CHECK(r.reason == RoundEndReason::Elimination);
        CHECK(r.winner == kTeamCovenant);
        r = eval(MatchPhase::Live, false, true);
        CHECK(r.reason == RoundEndReason::Elimination);
        CHECK(r.winner == kTeamWardens);
    }
    SUBCASE("both teams die on the same tick without a plant: the Wardens win") {
        const RoundEvalResult r = eval(MatchPhase::Live, false, false);
        CHECK(r.reason == RoundEndReason::Elimination);
        CHECK(r.winner == kTeamWardens);
    }
    SUBCASE("after a plant the Covenant dying does not end the round") {
        CHECK(eval(MatchPhase::RiftPlanted, false, true, false, 100, 0, 2000).reason == RoundEndReason::None);
    }
    SUBCASE("after a plant the Wardens dying (even with the Covenant) gives the Covenant the round") {
        RoundEvalResult r = eval(MatchPhase::RiftPlanted, true, false, false, 100, 0, 2000);
        CHECK(r.reason == RoundEndReason::Elimination);
        CHECK(r.winner == kTeamCovenant);
        r = eval(MatchPhase::RiftPlanted, false, false, false, 100, 0, 2000);
        CHECK(r.winner == kTeamCovenant);
    }
    SUBCASE("the round timer: the Wardens win when no plant happened") {
        RoundEvalResult r = eval(MatchPhase::Live, true, true, false, 999, 1000);
        CHECK(r.reason == RoundEndReason::None);
        r = eval(MatchPhase::Live, true, true, false, 1000, 1000);
        CHECK(r.reason == RoundEndReason::Time);
        CHECK(r.winner == kTeamWardens);
    }
    SUBCASE("the Rift timer: the eruption gives the Covenant the round") {
        const RoundEvalResult r = eval(MatchPhase::RiftPlanted, true, true, false, 2000, 0, 2000);
        CHECK(r.reason == RoundEndReason::Eruption);
        CHECK(r.winner == kTeamCovenant);
    }
    SUBCASE("the Seal completing on the eruption tick wins (step 5 before step 7)") {
        const RoundEvalResult r = eval(MatchPhase::RiftPlanted, true, true, true, 2000, 0, 2000);
        CHECK(r.reason == RoundEndReason::Seal);
        CHECK(r.winner == kTeamWardens);
    }
    SUBCASE("the Seal completing on the tick the last Warden dies wins (step 5 before step 6)") {
        const RoundEvalResult r = eval(MatchPhase::RiftPlanted, true, false, true, 100, 0, 2000);
        CHECK(r.reason == RoundEndReason::Seal);
        CHECK(r.winner == kTeamWardens);
    }
    SUBCASE("the last Warden dying on the eruption tick: elimination first (step 6 before 7)") {
        const RoundEvalResult r = eval(MatchPhase::RiftPlanted, true, false, false, 2000, 0, 2000);
        CHECK(r.reason == RoundEndReason::Elimination);
        CHECK(r.winner == kTeamCovenant);
    }
    SUBCASE("the last Covenant dying on the timer tick: elimination first") {
        const RoundEvalResult r = eval(MatchPhase::Live, false, true, false, 1000, 1000);
        CHECK(r.reason == RoundEndReason::Elimination);
        CHECK(r.winner == kTeamWardens);
    }
    SUBCASE("a Seal flag outside the planted phase means nothing") {
        CHECK(eval(MatchPhase::Live, true, true, true).reason == RoundEndReason::None);
    }
}

TEST_CASE("sunder: match flow MR12 (sunder-rules.md 2, 7)") {
    const SunderRules r;  // max_rounds 24, overtime MR3
    REQUIRE(r.max_rounds == 24);
    CHECK(sunder_half_rounds(r) == 12);
    CHECK(sunder_rounds_to_win(r) == 13);
    CHECK(sunder_overtime_half_rounds(r) == 3);
    CHECK(sunder_overtime_rounds_to_win(r) == 4);

    CHECK(flow(r, state_after(1, 1, 0)) == MatchFlow::NextRound);
    CHECK(flow(r, state_after(11, 6, 5)) == MatchFlow::NextRound);
    CHECK(flow(r, state_after(12, 6, 6)) == MatchFlow::Halftime);
    CHECK(flow(r, state_after(12, 12, 0)) == MatchFlow::Halftime);
    CHECK(flow(r, state_after(13, 12, 1)) == MatchFlow::NextRound);
    u8 winner = 0;
    CHECK(flow(r, state_after(13, 13, 0), &winner) == MatchFlow::MatchEnd);
    CHECK(winner == kTeamCovenant);
    CHECK(flow(r, state_after(20, 7, 13), &winner) == MatchFlow::MatchEnd);
    CHECK(winner == kTeamWardens);
    CHECK(flow(r, state_after(24, 12, 12)) == MatchFlow::OvertimeStart);

    SUBCASE("without clinching the regulation is played out") {
        SunderRules nc = r;
        nc.match_can_clinch = 0;
        CHECK(flow(nc, state_after(13, 13, 0)) == MatchFlow::NextRound);
        CHECK(flow(nc, state_after(24, 20, 4), &winner) == MatchFlow::MatchEnd);
        CHECK(winner == kTeamCovenant);
    }
    SUBCASE("a draw without overtime ends the match with no winner") {
        SunderRules no = r;
        no.overtime_enable = 0;
        CHECK(flow(no, state_after(24, 12, 12), &winner) == MatchFlow::MatchEnd);
        CHECK(winner == kTeamNone);
    }
}

TEST_CASE("sunder: match flow, short format MR8 (mp_maxrounds 16)") {
    SunderRules r;
    r.max_rounds = 16;
    CHECK(sunder_half_rounds(r) == 8);
    CHECK(sunder_rounds_to_win(r) == 9);
    CHECK(flow(r, state_after(8, 4, 4)) == MatchFlow::Halftime);
    u8 winner = 0;
    CHECK(flow(r, state_after(9, 9, 0), &winner) == MatchFlow::MatchEnd);
    CHECK(winner == kTeamCovenant);
    CHECK(flow(r, state_after(16, 8, 8)) == MatchFlow::OvertimeStart);
}

TEST_CASE("sunder: overtime MR3 (sunder-rules.md 7)") {
    const SunderRules r;
    u8 winner = 0;
    // First overtime (index 1) started at 12-12.
    CHECK(flow(r, state_after(25, 13, 12, 1, 12, 12)) == MatchFlow::NextRound);
    CHECK(flow(r, state_after(27, 14, 13, 1, 12, 12)) == MatchFlow::Halftime);  // side swap after 3
    CHECK(flow(r, state_after(28, 15, 13, 1, 12, 12)) == MatchFlow::NextRound);
    CHECK(flow(r, state_after(28, 16, 12, 1, 12, 12), &winner) == MatchFlow::MatchEnd);  // 4-0
    CHECK(winner == kTeamCovenant);
    CHECK(flow(r, state_after(30, 14, 16, 1, 12, 12), &winner) == MatchFlow::MatchEnd);  // 2-4
    CHECK(winner == kTeamWardens);
    CHECK(flow(r, state_after(30, 15, 15, 1, 12, 12)) == MatchFlow::OvertimeStart);  // 3-3: again
    // Second overtime (index 2) started at 15-15.
    CHECK(flow(r, state_after(33, 17, 16, 2, 15, 15)) == MatchFlow::Halftime);
    CHECK(flow(r, state_after(36, 18, 18, 2, 15, 15)) == MatchFlow::OvertimeStart);
    CHECK(flow(r, state_after(35, 19, 16, 2, 15, 15), &winner) == MatchFlow::MatchEnd);
    CHECK(winner == kTeamCovenant);
}

TEST_CASE("sunder: round income and the loss ladder (economy.md 2.2, 2.3)") {
    const SunderRules r;
    CHECK(sunder_round_income(r, true, RoundEndReason::Elimination, 0, false) == 3250);
    CHECK(sunder_round_income(r, true, RoundEndReason::Time, 4, false) == 3250);
    CHECK(sunder_round_income(r, true, RoundEndReason::Eruption, 0, false) == 3500);
    CHECK(sunder_round_income(r, true, RoundEndReason::Seal, 0, false) == 3500);
    const u32 ladder[5] = {1400, 1900, 2400, 2900, 3400};
    for (u8 l = 0; l < 5; ++l) {
        CHECK(sunder_round_income(r, false, RoundEndReason::Time, l, false) == ladder[l]);
        CHECK(sunder_round_income(r, false, RoundEndReason::Seal, l, true) == ladder[l] + 800);
    }
    CHECK(sunder_round_income(r, false, RoundEndReason::Time, 9, false) == 3400);  // out of range: the top

    // Loss climbs one level per loss (max 4); a win steps down one.
    u8 level = 0;
    for (u32 i = 0; i < 6; ++i) level = sunder_loss_level_after(level, false);
    CHECK(level == 4);
    level = sunder_loss_level_after(level, true);
    CHECK(level == 3);
    CHECK(sunder_loss_level_after(0, true) == 0);
    CHECK(sunder_loss_level_after(1, false) == 2);

    CHECK(sunder_add_gold(800, 300, 16000) == 1100);
    CHECK(sunder_add_gold(15900, 300, 16000) == 16000);
    CHECK(sunder_add_gold(200, -300, 16000) == 0);
    CHECK(sunder_add_gold(16000, -300, 16000) == 15700);
}

TEST_CASE("sunder: the Seal and its 50% checkpoint (sunder-rules.md 4.7)") {
    SunderRules r;
    CHECK(sunder_seal_total(r) == 640);
    CHECK(sunder_seal_rate(r, false) == 1);
    CHECK(sunder_seal_rate(r, true) == 2);
    CHECK(sunder_seal_checkpoint(r) == 320);
    CHECK(sunder_seal_after_cancel(r, 0) == 0);
    CHECK(sunder_seal_after_cancel(r, 319) == 0);
    CHECK(sunder_seal_after_cancel(r, 320) == 320);
    CHECK(sunder_seal_after_cancel(r, 600) == 320);
    // A fresh Seal takes 10 s alone and 5 s with a Sigil: 640 and 320 ticks.
    CHECK(sunder_seal_total(r) / sunder_seal_rate(r, false) == 640);
    CHECK(sunder_seal_total(r) / sunder_seal_rate(r, true) == 320);
    r.seal_checkpoint = 0.0f;
    CHECK(sunder_seal_after_cancel(r, 600) == 0);
}

TEST_CASE("sunder: the HUD config string round-trips and rejects garbage") {
    SunderRules r;
    SunderState s;
    s.phase = MatchPhase::RiftPlanted;
    s.round_number = 7;
    s.score[kTeamCovenant] = 4;
    s.score[kTeamWardens] = 2;
    s.loss_level[kTeamWardens] = 3;
    s.rift_end_tick = 12345;
    s.rift_site = 'B';
    s.sealer = 3;
    s.seal_start_tick = 12000;
    s.seal_progress_base = 320;
    s.seal_rate = 2;
    char buf[256];
    REQUIRE(sunder_hud_encode(s, r, kTeamNone, buf, sizeof(buf)));
    SunderHud h;
    REQUIRE(sunder_hud_decode(buf, &h));
    CHECK(h.phase == MatchPhase::RiftPlanted);
    CHECK(h.round_number == 7);
    CHECK(h.score[kTeamCovenant] == 4);
    CHECK(h.score[kTeamWardens] == 2);
    CHECK(h.loss_level[kTeamWardens] == 3);
    CHECK(h.rift_end_tick == 12345);
    CHECK(h.rift_site == 'B');
    CHECK(h.sealer == 3);
    CHECK(h.seal_total == 640);
    CHECK(h.plant_ticks == 205);
    CHECK(h.max_rounds == 24);
    CHECK(sunder_hud_seal_progress(h, 12000) == 320);
    CHECK(sunder_hud_seal_progress(h, 12100) == 520);
    CHECK(sunder_hud_seal_progress(h, 20000) == 640);

    char small[8];
    CHECK_FALSE(sunder_hud_encode(s, r, kTeamNone, small, sizeof(small)));
    SunderHud untouched;
    untouched.round_number = 99;
    for (const char* bad : {"", "1 2 3", "x", "1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20 21 22 23 24 -1",
                            "99 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0",
                            "0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 99999999999"}) {
        INFO(bad);
        CHECK_FALSE(sunder_hud_decode(bad, &untouched));
        CHECK(untouched.round_number == 99);
    }
}

TEST_CASE("sunder: names cover every enum value") {
    for (u32 i = 0; i < static_cast<u32>(MatchPhase::Count); ++i) {
        CHECK(std::strcmp(match_phase_name(static_cast<MatchPhase>(i)), "?") != 0);
    }
    for (u32 i = 0; i < static_cast<u32>(ModeEventKind::Count); ++i) {
        CHECK(std::strcmp(mode_event_name(static_cast<ModeEventKind>(i)), "?") != 0);
    }
    for (u32 i = 1; i < static_cast<u32>(BuyRefusal::Count); ++i) {
        CHECK(buy_refusal_text(static_cast<BuyRefusal>(i))[0] != '\0');
    }
}
