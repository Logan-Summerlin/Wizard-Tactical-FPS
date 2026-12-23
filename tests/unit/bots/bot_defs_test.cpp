// Bot definitions (content/defs/bots.gdf): the compiled-in copy says the same, skill grows with difficulty, unknown
// items are dropped and bad text keeps the built-ins.
#include <doctest.h>

#include "game/server/bot_defs.h"
#include "test_support.h"

using namespace game;
using grim_test::read_source_text;

namespace {

void check_list_equal(const BotItemList& a, const BotItemList& b) {
    REQUIRE(a.count == b.count);
    for (u32 i = 0; i < a.count; ++i) CHECK(a.ids[i] == b.ids[i]);
}

struct Defs {
    ItemTable items;
    BotDefs builtin;
    Defs() {
        REQUIRE(items.load_gdf(read_source_text("content/defs/items.gdf"), "items.gdf").ok());
        builtin.load_builtin(items);
    }
};

}  // namespace

TEST_CASE("bot defs: the shipped bots.gdf and the built-in copy agree") {
    const Defs d;
    BotDefs file;
    REQUIRE(file.load(read_source_text("content/defs/bots.gdf"), "bots.gdf", d.items).ok());
    for (u32 i = 0; i < static_cast<u32>(BotDifficulty::Count); ++i) {
        const auto diff = static_cast<BotDifficulty>(i);
        CAPTURE(std::string(bot_difficulty_name(diff)));
        const BotSkill& a = file.skill(diff);
        const BotSkill& b = d.builtin.skill(diff);
        for (const f32 BotSkill::*field : {&BotSkill::reaction, &BotSkill::aim_error, &BotSkill::turn_rate,
                                           &BotSkill::overshoot, &BotSkill::head_chance, &BotSkill::stop_chance,
                                           &BotSkill::aim_floor, &BotSkill::track_lag, &BotSkill::tap_interval}) {
            CHECK(a.*field == b.*field);
        }
        check_list_equal(a.utility, b.utility);
    }
    for (const u8 team : {kTeamCovenant, kTeamWardens}) {
        CAPTURE(team);
        const BotBuyList& a = file.buy(team);
        const BotBuyList& b = d.builtin.buy(team);
        check_list_equal(a.primary, b.primary);
        check_list_equal(a.force, b.force);
        check_list_equal(a.armour, b.armour);
        check_list_equal(a.utility, b.utility);
        check_list_equal(a.sigil, b.sigil);
        CHECK(a.primary.count > 0);
    }
    REQUIRE(file.name_count() == d.builtin.name_count());
    for (u32 i = 0; i < file.name_count(); ++i) CHECK(file.name(i) == d.builtin.name(i));
    CHECK(file.name_count() >= 10);  // a full server of bots
}

TEST_CASE("bot defs: harder bots react faster, aim closer and turn quicker; none is faster than a person") {
    const Defs d;
    const BotSkill& easy = d.builtin.skill(BotDifficulty::Easy);
    const BotSkill& normal = d.builtin.skill(BotDifficulty::Normal);
    const BotSkill& hard = d.builtin.skill(BotDifficulty::Hard);
    for (const f32 BotSkill::*falls : {&BotSkill::reaction, &BotSkill::aim_error, &BotSkill::aim_floor,
                                       &BotSkill::track_lag, &BotSkill::tap_interval}) {
        CHECK(easy.*falls > normal.*falls);
        CHECK(normal.*falls > hard.*falls);
    }
    CHECK(easy.turn_rate < normal.turn_rate);
    CHECK(normal.turn_rate < hard.turn_rate);
    CHECK(easy.head_chance < hard.head_chance);
    CHECK(hard.reaction >= 0.25f);
    CHECK(hard.aim_floor > 0.0f);
    CHECK(hard.track_lag > 0.0f);
    CHECK(hard.tap_interval >= 0.2f);
}

TEST_CASE("bot defs: unknown items are dropped, a syntax error keeps the built-ins") {
    const Defs d;
    BotDefs defs;
    defs.load_builtin(d.items);
    CHECK_FALSE(defs.load("skill normal { reaction 0.9 ", "broken.gdf", d.items).ok());
    CHECK(defs.skill(BotDifficulty::Normal).reaction == d.builtin.skill(BotDifficulty::Normal).reaction);
    REQUIRE(defs.load("skill hard { reaction 0.05 utility [ no_such_item ] }\n"
                      "buy covenant { primary [ no_such_item ] }\n",
                      "partial.gdf", d.items)
                .ok());
    CHECK(defs.skill(BotDifficulty::Hard).reaction == doctest::Approx(0.05f));
    CHECK(defs.skill(BotDifficulty::Hard).utility.count == 0);
    CHECK(defs.buy(kTeamCovenant).primary.count == 0);
}
