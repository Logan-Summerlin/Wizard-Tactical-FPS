// Bot definitions (game/server/bot_defs.h, content/defs/bots.gdf): the
// shipped file parses, the compiled-in copy says the same, skill grows with
// difficulty, item names resolve, bad text fails and keeps the built-ins.
#include <doctest.h>

#include "bot_test_util.h"

using namespace game;
using grim_test::read_source_text;

namespace {

void check_list_equal(const BotItemList& a, const BotItemList& b) {
    REQUIRE(a.count == b.count);
    for (u32 i = 0; i < a.count; ++i) CHECK(a.ids[i] == b.ids[i]);
}

struct Defs {
    std::string item_text = read_source_text("content/defs/items.gdf");
    ItemTable items;
    Defs() { REQUIRE(items.load_gdf(item_text, "items.gdf").ok()); }
};

}  // namespace

TEST_CASE("bot defs: the shipped bots.gdf and the built-in copy agree") {
    Defs d;
    BotDefs file;
    const grim::Status st = file.load(read_source_text("content/defs/bots.gdf"), "bots.gdf", d.items);
    REQUIRE_MESSAGE(st.ok(), (st ? "" : st.error().message));
    BotDefs builtin;
    builtin.load_builtin(d.items);
    for (u32 i = 0; i < static_cast<u32>(BotDifficulty::Count); ++i) {
        const auto diff = static_cast<BotDifficulty>(i);
        CAPTURE(bot_difficulty_name(diff));
        const BotSkill& a = file.skill(diff);
        const BotSkill& b = builtin.skill(diff);
        CHECK(a.reaction == b.reaction);
        CHECK(a.aim_error == b.aim_error);
        CHECK(a.turn_rate == b.turn_rate);
        CHECK(a.overshoot == b.overshoot);
        CHECK(a.head_chance == b.head_chance);
        CHECK(a.stop_chance == b.stop_chance);
        CHECK(a.aim_floor == b.aim_floor);
        CHECK(a.track_lag == b.track_lag);
        CHECK(a.tap_interval == b.tap_interval);
        CHECK(a.burst_time == b.burst_time);
        CHECK(a.burst_pause == b.burst_pause);
        check_list_equal(a.utility, b.utility);
    }
    for (const u8 team : {kTeamCovenant, kTeamWardens}) {
        CAPTURE(team);
        check_list_equal(file.buy(team).primary, builtin.buy(team).primary);
        check_list_equal(file.buy(team).force, builtin.buy(team).force);
        check_list_equal(file.buy(team).armour, builtin.buy(team).armour);
        check_list_equal(file.buy(team).utility, builtin.buy(team).utility);
        check_list_equal(file.buy(team).sigil, builtin.buy(team).sigil);
    }
    REQUIRE(file.name_count() == builtin.name_count());
    for (u32 i = 0; i < file.name_count(); ++i) CHECK(file.name(i) == builtin.name(i));
}

TEST_CASE("bot defs: harder bots react faster, aim closer and turn quicker") {
    Defs d;
    BotDefs defs;
    defs.load_builtin(d.items);
    const BotSkill& easy = defs.skill(BotDifficulty::Easy);
    const BotSkill& normal = defs.skill(BotDifficulty::Normal);
    const BotSkill& hard = defs.skill(BotDifficulty::Hard);
    CHECK(easy.reaction > normal.reaction);
    CHECK(normal.reaction > hard.reaction);
    CHECK(easy.aim_error > normal.aim_error);
    CHECK(normal.aim_error > hard.aim_error);
    CHECK(easy.turn_rate < normal.turn_rate);
    CHECK(normal.turn_rate < hard.turn_rate);
    CHECK(hard.head_chance > easy.head_chance);
    CHECK(easy.aim_floor > normal.aim_floor);
    CHECK(normal.aim_floor > hard.aim_floor);
    CHECK(easy.track_lag > normal.track_lag);
    CHECK(normal.track_lag > hard.track_lag);
    CHECK(easy.tap_interval > normal.tap_interval);
    CHECK(normal.tap_interval > hard.tap_interval);
    // Human-like (playtest 2026-12-16): no level reacts faster than an average player, no level's
    // aim settles exactly on a target, and none presses a trigger more than about five times a second.
    for (const BotSkill* s : {&easy, &normal, &hard}) {
        CHECK(s->reaction >= 0.25f);
        CHECK(s->aim_floor > 0.0f);
        CHECK(s->track_lag > 0.0f);
        CHECK(s->tap_interval >= 0.2f);
        CHECK(s->burst_pause > 0.0f);
    }
    // Every team buys something with a full economy, and names cover a full server of bots.
    CHECK(defs.buy(kTeamCovenant).primary.count > 0);
    CHECK(defs.buy(kTeamWardens).primary.count > 0);
    CHECK(defs.name_count() >= 10);
}

TEST_CASE("bot defs: unknown items are dropped, a syntax error keeps the built-ins") {
    Defs d;
    BotDefs defs;
    defs.load_builtin(d.items);
    const f32 builtin_reaction = defs.skill(BotDifficulty::Normal).reaction;
    CHECK_FALSE(defs.load("skill normal { reaction 0.9 ", "broken.gdf", d.items).ok());
    CHECK(defs.skill(BotDifficulty::Normal).reaction == builtin_reaction);

    const grim::Status st = defs.load(
        "skill hard { reaction 0.05 utility [ no_such_item ] }\n"
        "buy covenant { primary [ no_such_item ] }\n",
        "partial.gdf", d.items);
    REQUIRE_MESSAGE(st.ok(), (st ? "" : st.error().message));
    CHECK(defs.skill(BotDifficulty::Hard).reaction == doctest::Approx(0.05f));
    CHECK(defs.skill(BotDifficulty::Hard).utility.count == 0);
    CHECK(defs.buy(kTeamCovenant).primary.count == 0);
}
