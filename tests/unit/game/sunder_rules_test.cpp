// Sunder's pure rules (game/shared/sunder.h): round evaluation (Seal, eliminations, timers and their same-tick edge
// cases), match flow (MR12, MR8, overtime MR3), the economy (win payouts, loss ladder, cap), the Seal checkpoint and
// the HUD config string.
#include <doctest.h>

#include <cstring>
#include <limits>

#include "engine/core/entity_schema.h"
#include "game/shared/game_rules.h"
#include "game/shared/sunder.h"
#include "test_support.h"

using namespace game;

namespace {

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

TEST_CASE("sunder: rule timers round up to whole ticks") {
    CHECK(sunder_ticks(3.2f) == 205);
    CHECK(sunder_ticks(10.0f) == 640);
    CHECK(sunder_ticks(5.0f) == 320);
    CHECK(sunder_ticks(40.0f) == 2560);
    CHECK(sunder_ticks(115.0f) == 7360);
    CHECK(sunder_ticks(0.1f) == 7);  // 6.4 -> 7
    CHECK(sunder_ticks(0.0f) == 0);
    CHECK(sunder_ticks(-1.0f) == 0);
}

TEST_CASE("sunder: rules are found by their key and set within their limits") {
    SunderRules r;
    const SunderRuleIndex seal = sunder_rule_find(RuleFile::Economy, "win_seal");
    REQUIRE(seal == kSunderRule_win_seal);
    CHECK(sunder_rule_find(RuleFile::Mode, "win_seal") == kSunderRuleCount);  // a key of the other file
    CHECK(sunder_rule_find(RuleFile::Economy, "win_sael") == kSunderRuleCount);
    CHECK(sunder_rule_find(RuleFile::None, "") != kSunderRule_win_seal);
    sunder_rule_set(r, seal, 0, 100.9f);
    CHECK(r.win_seal == 100);
    sunder_rule_set(r, seal, 0, -5.0f);
    CHECK(r.win_seal == 0);
    sunder_rule_set(r, seal, 0, 1e9f);
    CHECK(r.win_seal == 65535);
    sunder_rule_set(r, kSunderRule_loss_bonus, 4, 9.0f);
    sunder_rule_set(r, kSunderRule_loss_bonus, 5, 7.0f);  // past the end: nothing
    CHECK(r.loss_bonus[4] == 9);
    CHECK(r.loss_after_plant == SunderRules().loss_after_plant);
    sunder_rule_set(r, kSunderRule_round_time, 0, std::numeric_limits<f32>::quiet_NaN());
    CHECK(r.round_time == 5.0f);
}

TEST_CASE("sunder: defschema.gdf has every rule of a definition file with the game's limits") {
    grim::EntitySchema schema(grim::MemTag::Temp);
    REQUIRE(schema.parse(grim_test::read_source_text("content/defs/defschema.gdf"), "defschema.gdf").ok());
    for (u32 i = 0; i < kSunderRuleCount; ++i) {
        const SunderRuleInfo& rule = sunder_rule_info(static_cast<SunderRuleIndex>(i));
        CAPTURE(rule.key);
        CHECK((rule.file == RuleFile::None) == (std::string_view(rule.key).empty()));
        if (rule.file == RuleFile::None) continue;
        const grim::SchemaClass* c = schema.find_class(rule.file == RuleFile::Mode ? "mode" : "economy");
        REQUIRE(c);
        const grim::SchemaField* f = schema.find_field(*c, rule.key);
        REQUIRE(f);
        CHECK(static_cast<f32>(f->min) == rule.min_value);
        CHECK(static_cast<f32>(f->max) == rule.max_value);
    }
}

TEST_CASE("sunder: hostile rules are brought into range") {
    GameRules r;
    CHECK_FALSE(game_rules_sanitize(r));  // the defaults are in range
    r.mode = 77;
    r.respawn_time = std::numeric_limits<f32>::quiet_NaN();
    r.friendly_fire_direct = 5.0f;
    r.archetype_limit = 0;
    r.sunder.max_rounds = 15;
    r.sunder.overtime_max_rounds = 7;
    r.sunder.start_money = 1000000;
    r.sunder.round_time = std::numeric_limits<f32>::quiet_NaN();
    r.sunder.buy_refund = 7;
    r.sunder.loss_bonus[4] = 1000000;
    CHECK(game_rules_sanitize(r));
    CHECK(r.sunder.round_time == SunderRules().round_time);
    CHECK(r.sunder.buy_refund == 1);
    CHECK(r.sunder.loss_bonus[4] == 65535);
    CHECK(r.mode == static_cast<u32>(GameMode::Sandbox));
    CHECK(r.respawn_time == GameRules().respawn_time);
    CHECK(r.friendly_fire_direct == 1.0f);
    CHECK(r.archetype_limit == 1);
    CHECK(r.sunder.max_rounds == 16);  // an even number: the sides swap at half
    CHECK(r.sunder.overtime_max_rounds == 8);
    CHECK(r.sunder.start_money == r.sunder.max_money);
    CHECK_FALSE(game_rules_sanitize(r));
}

TEST_CASE("sunder: round evaluation: Seal, then eliminations, then the timers") {
    constexpr MatchPhase kLive = MatchPhase::Live, kPlanted = MatchPhase::RiftPlanted;
    constexpr RoundEndReason kNone = RoundEndReason::None, kElimination = RoundEndReason::Elimination;
    constexpr u8 kCov = kTeamCovenant, kWar = kTeamWardens;
    struct Case {
        const char* what;
        MatchPhase phase;
        bool covenant, wardens, sealed;  // a player alive; the Seal completed this tick
        bool time_up;                    // the round timer (Live) or the Rift timer (planted) ran out
        RoundEndReason reason;
        u8 winner;
    };
    const Case cases[] = {
        {"live, both teams alive", kLive, true, true, false, false, kNone, 0},
        {"live, Wardens dead", kLive, true, false, false, false, kElimination, kCov},
        {"live, Covenant dead", kLive, false, true, false, false, kElimination, kWar},
        {"live, both dead on one tick", kLive, false, false, false, false, kElimination, kWar},
        {"live, time up", kLive, true, true, false, true, RoundEndReason::Time, kWar},
        {"live, Covenant dead as time is up", kLive, false, true, false, true, kElimination, kWar},
        {"live, a Seal flag means nothing", kLive, true, true, true, false, kNone, 0},
        {"planted, both alive", kPlanted, true, true, false, false, kNone, 0},
        {"planted, Covenant dead", kPlanted, false, true, false, false, kNone, 0},
        {"planted, Wardens dead", kPlanted, true, false, false, false, kElimination, kCov},
        {"planted, both dead", kPlanted, false, false, false, false, kElimination, kCov},
        {"planted, time up", kPlanted, true, true, false, true, RoundEndReason::Eruption, kCov},
        {"planted, Wardens dead as time is up", kPlanted, true, false, false, true, kElimination, kCov},
        {"sealed as time is up", kPlanted, true, true, true, true, RoundEndReason::Seal, kWar},
        {"sealed as the last Warden dies", kPlanted, true, false, true, false, RoundEndReason::Seal, kWar},
        {"warmup", MatchPhase::Warmup, false, false, true, true, kNone, 0},
        {"countdown", MatchPhase::Countdown, false, false, true, true, kNone, 0},
        {"freeze time", MatchPhase::FreezeTime, false, false, true, true, kNone, 0},
        {"round end", MatchPhase::RoundEnd, false, false, true, true, kNone, 0},
        {"halftime", MatchPhase::Halftime, false, false, true, true, kNone, 0},
        {"match end", MatchPhase::MatchEnd, false, false, true, true, kNone, 0},
    };
    for (const Case& c : cases) {
        INFO(std::string(c.what));
        RoundEvalInput in;
        in.phase = c.phase;
        in.live_end_tick = 1000;
        in.rift_end_tick = 1000;
        in.tick = c.time_up ? 1000 : 999;
        in.seal_completed = c.sealed;
        in.covenant_alive = c.covenant;
        in.wardens_alive = c.wardens;
        const RoundEvalResult r = sunder_evaluate_round(in);
        CHECK(r.reason == c.reason);
        if (c.reason != kNone) CHECK(r.winner == c.winner);
    }
}

TEST_CASE("sunder: match flow MR12") {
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

    // Without clinching the regulation is played out.
    SunderRules played_out;
    played_out.match_can_clinch = 0;
    CHECK(flow(played_out, state_after(13, 13, 0)) == MatchFlow::NextRound);
    CHECK(flow(played_out, state_after(24, 20, 4), &winner) == MatchFlow::MatchEnd);
    CHECK(winner == kTeamCovenant);
    // A draw without overtime ends the match with no winner.
    SunderRules no_overtime;
    no_overtime.overtime_enable = 0;
    CHECK(flow(no_overtime, state_after(24, 12, 12), &winner) == MatchFlow::MatchEnd);
    CHECK(winner == kTeamNone);
    // The short format, MR8.
    SunderRules mr8;
    mr8.max_rounds = 16;
    CHECK(sunder_half_rounds(mr8) == 8);
    CHECK(sunder_rounds_to_win(mr8) == 9);
    CHECK(flow(mr8, state_after(8, 4, 4)) == MatchFlow::Halftime);
    CHECK(flow(mr8, state_after(9, 9, 0), &winner) == MatchFlow::MatchEnd);
    CHECK(winner == kTeamCovenant);
    CHECK(flow(mr8, state_after(16, 8, 8)) == MatchFlow::OvertimeStart);
}

TEST_CASE("sunder: overtime MR3") {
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

TEST_CASE("sunder: round income and the loss ladder") {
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

TEST_CASE("sunder: the Seal and its 50% checkpoint") {
    SunderRules r;
    CHECK(sunder_seal_total(r) == 640);
    CHECK(sunder_seal_rate(r, false) == 1);
    CHECK(sunder_seal_rate(r, true) == 2);
    CHECK(sunder_seal_checkpoint(r) == 320);
    CHECK(sunder_seal_after_cancel(r, 0) == 0);
    CHECK(sunder_seal_after_cancel(r, 319) == 0);
    CHECK(sunder_seal_after_cancel(r, 320) == 320);
    CHECK(sunder_seal_after_cancel(r, 600) == 320);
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
        INFO(std::string(bad));
        CHECK_FALSE(sunder_hud_decode(bad, &untouched));
        CHECK(untouched.round_number == 99);
    }
}

TEST_CASE("sunder: names cover every enum value") {
    for (u32 i = 0; i < static_cast<u32>(MatchPhase::Count); ++i) {
        CHECK(std::strcmp(match_phase_name(static_cast<MatchPhase>(i)), "?") != 0);
    }
    for (u32 i = 1; i < static_cast<u32>(BuyRefusal::Count); ++i) {
        CHECK(buy_refusal_text(static_cast<BuyRefusal>(i))[0] != '\0');
    }
}
