// Bot definitions (content/defs/bots.gdf): the compiled-in copy says the same, skill grows with difficulty, unknown
// items are dropped and bad text keeps the built-ins.
#include <doctest.h>

#include "game/server/bot_defs.h"
#include "test_support.h"
#include "unit/core/core_test_util.h"

using namespace game;
using grim_test::read_source_text;

namespace {

struct Defs {
    ItemTable items;
    BotDefs builtin;
    Defs() {
        REQUIRE(items.load_gdf(read_source_text("content/defs/items.gdf"), "items.gdf").ok());
        builtin.load_builtin(items);
    }
};

}  // namespace

TEST_CASE("bot defs: both sides have buy lists, and there are names for a full server of bots") {
    const Defs d;
    for (const u8 team : {kTeamCovenant, kTeamWardens}) {
        CAPTURE(team);
        CHECK(d.builtin.buy(team).primary.count > 0);
        CHECK(d.builtin.buy(team).utility.count > 0);
    }
    CHECK(d.builtin.name_count() >= 10);
}

TEST_CASE("bot defs: an unknown key of a skill level, a buy list or the names warns") {
    const Defs d;
    BotDefs defs;
    const grim_test::LogCapture log;
    REQUIRE(defs.load("skill hard {\n reacton 0.05\n aim_error x\n}\nbuy covenant {\n primry [ dagger ]\n}\n"
                      "names default {\n lst [ A ]\n}\n",
                      "typo.gdf", d.items)
                .ok());
    CHECK(log.contains("typo.gdf:2: skill: unknown key 'reacton'"));
    CHECK(log.contains("typo.gdf:3: 'aim_error' needs a number"));
    CHECK(log.contains("typo.gdf:6: buy: unknown key 'primry'"));
    CHECK(log.contains("typo.gdf:9: names: unknown key 'lst'"));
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
