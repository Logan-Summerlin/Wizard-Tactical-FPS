// What the client keeps about the world it shows: looping sounds and the ambient_sound entities of the map
// (cl_ambient.h), the archetype pick that is sent once per world, and a cast held while the buy menu opens.
#include <string>
#include <vector>

#include "doctest.h"

#include "engine/core/cmd.h"
#include "engine/core/cvar.h"
#include "game/client/cl_ambient.h"
#include "game/client/cl_binds.h"
#include "game/client/cl_clock.h"
#include "game/client/cl_debug.h"
#include "game/client/cl_demo.h"
#include "game/client/cl_input.h"
#include "game/client/cl_local.h"
#include "game/shared/buy_menu.h"
#include "tests/client/audio/audio_test_util.h"

using namespace game;
using doctest::Approx;

namespace {

constexpr f32 kFrame = 1.0f / 60.0f;

grim::PlayParams torch(f32 radius) {
    grim::PlayParams p = grim::PlayParams::at(Vec3(1000.0f, 0.0f, 0.0f));
    p.radius = radius;
    return p;
}

}  // namespace

TEST_CASE("ambient: the loops of a map, as the mapper set them") {
    AmbientLoop loops[4];
    const char* const entities = R"({ "classname" "worldspawn" }
        { "classname" "ambient_sound" "origin" "10 20 30" "noise" "world/fire_loop" "volume" "0.6" "radius" "448"
          "pitch" "80" }
        { "classname" "ambient_sound" "noise" "world/wind_loop" }
        { "classname" "ambient_sound" "noise" "world/bell" "spawnflags" "2" }
        { "classname" "ambient_sound" "noise" "world/fire_loop" "spawnflags" "1" }
        { "classname" "ambient_sound" "noise" "world/fire_loop" "spawnflags" "1" "targetname" "forge" })";
    REQUIRE(ambient_parse(entities, loops, 4) == 3);  // not the one played once, not the one nobody can switch on
    CHECK(loops[0].origin == Vec3(10, 20, 30));
    CHECK(loops[0].sound == "world/fire_loop");
    const grim::PlayParams p = ambient_params(loops[0]);
    CHECK((p.positional && p.volume == Approx(0.6f) && p.radius == Approx(448.0f) && p.pitch == Approx(0.8f)));
    CHECK((loops[1].volume == 1.0f && loops[1].radius == 512.0f && loops[1].pitch == 1.0f));
    CHECK_FALSE(loops[1].server_driven);
    CHECK(loops[2].server_driven);
    CHECK(ambient_parse(entities, loops, 1) == 1);
}

TEST_CASE("ambient: a loop takes a voice within its radius only, and comes back after its voice was stolen") {
    const audio_test::AudioFixture fx(audio_test::offline_config(2));
    fx.add_text("sounds.gdf",
                "sound \"loop\" { file \"sounds/tone.wav\" loop true audible 600 priority 2 }\n"
                "sound \"bang\" { file \"sounds/tone.wav\" audible 0 priority 9 }\n");
    REQUIRE(grim::sound_defs_load("sounds.gdf").ok());
    const grim::SoundDefId loop = grim::sound_def_find("loop"), bang = grim::sound_def_find("bang");
    LoopVoice voice;
    const auto at = [&](f32 x) {
        voice.update(loop, torch(448.0f), Vec3(x, 0.0f, 0.0f), kFrame);
        grim::audio_update(grim::audio_listener_from_angles(Vec3(x, 0.0f, 0.0f), grim::Angles()));
        fx.mix(800);
        return grim::audio_stats().voices_active;
    };
    CHECK(at(0.0f) == 0);  // 1,000 u away
    CHECK(at(540.0f) == 0);
    CHECK(at(600.0f) == 1);
    CHECK(at(700.0f) == 1);
    CHECK(at(545.0f) == 1);  // a little beyond: it does not flicker at the edge
    CHECK(at(500.0f) == 0);
    CHECK(at(900.0f) == 1);
    // Two louder sounds take both voices; once they are over, the loop sounds again.
    REQUIRE((grim::sound_play(bang).valid() && grim::sound_play(bang).valid()));
    bool silent = false;
    for (int i = 0; i < 60; ++i) {
        at(900.0f);
        silent = silent || !voice.playing();
    }
    CHECK(silent);
    CHECK(voice.playing());
    CHECK(grim::audio_stats().voices_active == 1);
    voice.stop();
}

TEST_CASE("archetype pick: sent once per world, again to the next one") {
    ConfigStrings strings;
    strings.set(kCsArchetypes, "00");
    ClientFrame frame;
    frame.cs = &strings;  // the client keeps one table for all its worlds
    frame.has_player = true;
    grim::cbuf_clear();
    const auto sends = [&] {
        archetype_frame(frame);
        const bool sent = !grim::cbuf_empty();
        grim::cbuf_clear();
        return sent;
    };
    hud_reset();
    CHECK(sends());
    CHECK_FALSE(sends());
    hud_reset();
    CHECK(sends());
}

TEST_CASE("buy menu: takes key presses, never a release: a cast held while it opened must end") {
    ItemTable items;
    items.load_builtin();
    ConfigStrings strings;
    for (u32 i = 0; i < items.count() && i + 1 < kCsMaxItems; ++i) {
        strings.set(kCsItems + i + 1, items.at(i).name.view());
    }
    BuyMenu menu;
    menu.count = 1;
    menu.categories[0].name.assign("melee");
    menu.categories[0].items[menu.categories[0].count++].assign(items.at(0).name.view());
    buy_menu_write(&menu, items, strings);
    ClientFrame frame;
    frame.cs = &strings;
    frame.items = &items;
    frame.has_player = true;
    frame.player.alive = 1;
    frame.player.mode_flags = kModeCanBuy;
    buymenu_init();
    grim::cbuf_add_text("buymenu\n");
    grim::cbuf_execute();
    buymenu_draw(frame, 480.0f, 1.0f);
    REQUIRE(buymenu_is_open());
    CHECK_FALSE(buymenu_key(grim::KEY_MOUSE1, false, 0.0f, 0.0f));
    CHECK(buymenu_key(grim::KEY_MOUSE1, true, 0.0f, 0.0f));
    CHECK(buymenu_key(grim::KEY_ESCAPE, true, 0.0f, 0.0f));
    CHECK_FALSE(buymenu_is_open());
    CHECK_FALSE(buymenu_key(grim::KEY_ESCAPE, false, 0.0f, 0.0f));
}

TEST_CASE("world clock: slow motion, a held world and single ticks") {
    WorldClock clock;
    CHECK(clock.advance(0.02, 1.0) == 0.02);
    CHECK(clock.advance(0.02, 0.25) == 0.005);
    clock.step(2);
    clock.hold(true);  // starts without steps from before
    CHECK(clock.advance(0.02, 1.0) == 0.0);
    clock.step(2);
    CHECK(clock.advance(0.02, 0.25) == grim::kTickSeconds);  // whole ticks, whatever the speed
    CHECK(clock.advance(0.02, 0.25) == grim::kTickSeconds);
    CHECK(clock.advance(0.02, 0.25) == 0.0);
    clock.hold(false);
    CHECK(clock.advance(0.02, 1.0) == 0.02);

    // Without cheats and outside a demo the world runs on, also when it was held.
    CHECK(clock_advance(0.02, true) == 0.02);
    CHECK(clock_advance(0.02, false) == 0.02);
    CHECK(std::string_view(clock_status()).empty());
}

TEST_CASE("cl_debug: names of views") {
    std::string_view unknown;
    CHECK(debug_views_of("", &unknown) == 0u);
    CHECK(debug_views_of("hitboxes, Navmesh  bots", &unknown) == (kDebugHitboxes | kDebugNavmesh | kDebugBots));
    CHECK(unknown.empty());
    CHECK(debug_views_of("shots foo bar", &unknown) == kDebugShots);
    CHECK(unknown == "foo");
}

TEST_CASE("demo_jump: absolute and relative times") {
    struct Case {
        const char* text;
        u32 target;  // from tick 640 (10 s); 0: refused
    };
    for (const Case& c : {Case{"90", 5760}, Case{"0", 1}, Case{"+2.5", 800}, Case{"-4", 384}, Case{"-60", 1},
                          Case{"", 0}, Case{"+", 0}, Case{"soon", 0}, Case{"--1", 0}, Case{"1e9", 0}}) {
        CAPTURE(c.text);
        u32 target = 0;
        CHECK(demo_jump_target(c.text, 640, &target) == (c.target != 0));
        CHECK(target == c.target);
    }
}
