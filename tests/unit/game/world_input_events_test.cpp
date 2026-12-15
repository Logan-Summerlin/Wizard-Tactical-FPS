// Regression test (QA-2a replay work): events pushed by inputs applied
// between ticks (console kill, ent_fire, a player joining) must reach the
// event list of the tick they belong to. GameWorld::run_tick() used to clear
// the list first, so a console kill produced no Kill event, an ent_fire'd
// door no MoverStart, a toggled light no LightStyle event and a joining
// player no Spawn event for clients (found by the replay scenario coverage).
#include <doctest.h>

#include "game_test_util.h"

using namespace game;
using gtest::MapBuilder;

namespace {

std::vector<grim::u8> build_events_map(u32* door_model) {
    MapBuilder b;
    b.room(Vec3(-512, -512, 0), Vec3(512, 512, 256));
    *door_model = b.model_box(Vec3(200, -64, 0), Vec3(216, 64, 128));
    using K = MapBuilder;
    b.entity(K::kv("classname", "info_player_start") + K::kv("origin", "-200 0 40"));
    b.entity(K::kv("classname", "info_player_start") + K::kv("origin", "-200 200 40"));
    b.entity(K::kv("classname", "func_door") + K::kv("model", K::model(*door_model)) + K::kv("angle", "-1") +
             K::kv("targetname", "gate") + K::kv("wait", "-1"));
    b.entity(K::kv("classname", "light") + K::kv("origin", "0 0 200") + K::kv("targetname", "lamp"));
    return b.build("events_test", 0xE7E7);
}

}  // namespace

TEST_CASE("world: events of inputs applied between ticks reach that tick's event list") {
    u32 door_model = 0;
    const auto bytes = build_events_map(&door_model);
    auto w = gtest::make_world(bytes);
    REQUIRE(w->add_player("a", kTeamNone, false) == 0);
    gtest::run(*w, 0, gtest::cmd(0.0f), 10);
    REQUIRE(w->events().count_of(GameEventType::Spawn) == 0);  // tick 9 had no spawn

    // Inputs of tick 10, applied before it runs (the dedicated server's console
    // and network hook do exactly this between sv_frame calls).
    REQUIRE(w->add_player("b", kTeamNone, false) == 1);
    REQUIRE(w->console_fire("gate") == 1);
    REQUIRE(w->console_fire("lamp") == 1);
    REQUIRE(w->kill_player(0));
    const u32 tick = w->tick();
    w->set_player_cmd(1, gtest::cmd(0.0f));
    w->run_tick();
    CHECK(w->events().count_of(GameEventType::Spawn) == 1);       // b joined
    CHECK(w->events().count_of(GameEventType::MoverStart) == 1);  // ent_fire gate
    CHECK(w->events().count_of(GameEventType::LightStyle) == 1);  // ent_fire lamp
    CHECK(w->events().count_of(GameEventType::Kill) == 1);        // console kill
    for (const GameEvent& e : w->events()) CHECK(e.tick == tick);

    // The next tick starts with an empty list again.
    w->set_player_cmd(1, gtest::cmd(0.0f));
    w->run_tick();
    CHECK(w->events().count_of(GameEventType::Kill) == 0);
    CHECK(w->events().count_of(GameEventType::Spawn) == 0);
    CHECK(w->events().count_of(GameEventType::MoverStart) == 0);
    for (const GameEvent& e : w->events()) CHECK(e.tick == tick + 1);

    // Inputs between ticks add to the list (tagged with the next tick) until
    // that tick runs, which drops the earlier tick's events and keeps them.
    const u32 before = w->events().size();
    REQUIRE(w->console_fire("lamp") == 1);
    CHECK(w->events().size() == before + 1);
    CHECK(w->events()[before].tick == w->tick());
    w->set_player_cmd(1, gtest::cmd(0.0f));
    w->run_tick();
    CHECK(w->events().count_of(GameEventType::LightStyle) == 1);
    for (const GameEvent& e : w->events()) CHECK(e.tick == tick + 2);
}
