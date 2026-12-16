// GameWorld: spawning from a programmatic map, movers (push, block, plats),
// triggers (hurt, push, teleport), breakables, lights, zones, +use, state
// replication structs and extension hooks.
#include <doctest.h>

#include <cmath>
#include <cstring>
#include <string>

#include "game/server/game_system.h"
#include "game/shared/demo.h"
#include "game_test_util.h"

using namespace game;
using grim::gbsp::kContentsBuyZone;
using grim::gbsp::kContentsNexus;
using grim::gbsp::kContentsTrigger;
using gtest::MapBuilder;

namespace {

struct SandboxMap {
    u32 door = 0, plat = 0, hurt = 0, push = 0, teleport = 0, breakable = 0, buyzone = 0, nexus = 0, gate = 0, kill = 0;
    std::vector<grim::u8> bytes;
};

// One room with an example of every entity the game spawns.
SandboxMap build_sandbox(bool door_blocked = false) {
    SandboxMap m;
    MapBuilder b;
    b.room(Vec3(-2048, -2048, 0), Vec3(2048, 2048, 512));
    if (door_blocked) b.world_box(Vec3(170, 940, 0), Vec3(200, 1080, 200));  // wall behind the pushed player
    m.door = b.model_box(Vec3(0, 1000, 0), Vec3(128, 1016, 128));
    m.plat = b.model_box(Vec3(-600, 0, 8), Vec3(-472, 128, 192));
    m.hurt = b.model_box(Vec3(600, -200, 0), Vec3(800, 0, 128), kContentsTrigger);
    m.push = b.model_box(Vec3(600, 400, 0), Vec3(800, 600, 64), kContentsTrigger);
    m.teleport = b.model_box(Vec3(-200, -800, 0), Vec3(0, -600, 128), kContentsTrigger);
    m.breakable = b.model_box(Vec3(1200, -100, 0), Vec3(1232, 100, 128));
    m.buyzone = b.model_box(Vec3(-2000, -2000, 0), Vec3(-1500, -1500, 128), kContentsBuyZone);
    m.nexus = b.model_box(Vec3(1500, 1500, 0), Vec3(2000, 2000, 128), kContentsNexus);
    m.gate = b.model_box(Vec3(-1000, -100, 0), Vec3(-984, 100, 128));
    m.kill = b.model_box(Vec3(1500, -2000, 0), Vec3(2000, -1500, 64), kContentsTrigger);
    using K = MapBuilder;
    b.entity(K::kv("classname", "info_player_start") + K::kv("origin", "-1800 -1800 40") + K::kv("angle", "45"));
    b.entity(K::kv("classname", "info_player_start") + K::kv("origin", "-1700 -1800 40"));
    b.entity(K::kv("classname", "info_player_covenant") + K::kv("origin", "1800 1800 40") + K::kv("angle", "180"));
    b.entity(K::kv("classname", "func_door") + K::kv("model", K::model(m.door)) + K::kv("angle", "0") +
             K::kv("speed", "200") + K::kv("lip", "8") + K::kv("wait", "1") + K::kv("dmg", "5") + K::kv("sounds", "1"));
    b.entity(K::kv("classname", "func_plat") + K::kv("model", K::model(m.plat)) + K::kv("height", "184") +
             K::kv("speed", "150") + K::kv("wait", "1") + K::kv("sounds", "1"));
    b.entity(K::kv("classname", "trigger_hurt") + K::kv("model", K::model(m.hurt)) + K::kv("dmg", "40"));
    b.entity(K::kv("classname", "trigger_push") + K::kv("model", K::model(m.push)) + K::kv("angle", "-1") +
             K::kv("speed", "600"));
    b.entity(K::kv("classname", "trigger_teleport") + K::kv("model", K::model(m.teleport)) + K::kv("target", "dest"));
    b.entity(K::kv("classname", "info_teleport_destination") + K::kv("origin", "-1500 1500 40") + K::kv("angle", "90") +
             K::kv("targetname", "dest"));
    b.entity(K::kv("classname", "func_breakable") + K::kv("model", K::model(m.breakable)) + K::kv("health", "50") +
             K::kv("target", "lamp"));
    b.entity(K::kv("classname", "func_buyzone") + K::kv("model", K::model(m.buyzone)) + K::kv("team", "1"));
    b.entity(K::kv("classname", "func_nexus") + K::kv("model", K::model(m.nexus)) + K::kv("site", "B"));
    b.entity(K::kv("classname", "func_door") + K::kv("model", K::model(m.gate)) + K::kv("angle", "-1") +
             K::kv("speed", "100") + K::kv("wait", "-1") + K::kv("targetname", "gate"));
    b.entity(K::kv("classname", "trigger_hurt") + K::kv("model", K::model(m.kill)) + K::kv("damagetype", "5"));
    b.entity(K::kv("classname", "light") + K::kv("origin", "0 0 300") + K::kv("targetname", "lamp"));
    b.entity(K::kv("classname", "light") + K::kv("origin", "100 0 300"));  // baked: no entity
    b.entity(K::kv("classname", "light") + K::kv("origin", "200 0 300") + K::kv("targetname", "lamp2") +
             K::kv("spawnflags", "1"));
    b.entity(K::kv("classname", "light_style_controller") + K::kv("origin", "0 0 0") + K::kv("targetname", "ctl") +
             K::kv("style", "40") + K::kv("pattern", "aaz"));
    b.entity(K::kv("classname", "info_target_dummy") + K::kv("origin", "1000 1000 40") + K::kv("angle", "270") +
             K::kv("spawnflags", "1"));
    b.entity(K::kv("classname", "info_map_params") + K::kv("origin", "0 0 0") + K::kv("skyname", "sky_test") +
             K::kv("fog_color", "1 2 3"));
    b.entity(K::kv("classname", "ambient_sound") + K::kv("origin", "0 500 64") + K::kv("noise", "world/torch_loop") +
             K::kv("targetname", "music"));
    b.entity(K::kv("classname", "env_glow") + K::kv("origin", "0 600 64") + K::kv("model", "sprites/glow_soft"));
    b.entity(K::kv("classname", "monster_army") + K::kv("origin", "0 0 40"));
    b.entity(K::kv("classname", "monster_army") + K::kv("origin", "0 0 40"));
    m.bytes = b.build("sandbox_test", 0xABCDEF);
    return m;
}

EntityHandle entity_of_model(GameWorld& w, u32 model) { return w.entity_for_model(static_cast<i32>(model)); }

}  // namespace

TEST_CASE("world: spawning a programmatic map") {
    const SandboxMap m = build_sandbox();
    auto w = gtest::make_world(m.bytes);
    CHECK(w->map_name() == "testmap");
    CHECK(w->map_checksum() == 0xABCDEF);
    CHECK(w->spawn_point_count() == 3);
    CHECK(w->spawn_point(2).team == kTeamCovenant);
    CHECK(w->config_strings().get(kCsMapName) == "testmap");
    CHECK(w->config_strings().get(kCsMapTitle) == "test map");
    CHECK(w->config_strings().get(kCsSky) == "sky_test");
    CHECK(w->config_strings().get(kCsFog) == "1 2 3 1536 6000");
    CHECK(w->config_strings().find_model("*1") != 0);
    CHECK(w->config_strings().find_sound("world/door_move") != 0);
    CHECK(w->config_strings().find_sound("world/torch_loop") != 0);
    CHECK(w->config_strings().find_model("sprites/glow_soft") != 0);
    CHECK(w->movers().size() == 3);    // door, plat, gate
    CHECK(w->triggers().size() == 6);  // hurt, push, teleport, buyzone, nexus, kill
    CHECK(w->dummies().size() == 1);
    CHECK(w->breakables().size() == 1);
    CHECK(w->lights().size() == 3);  // lamp, lamp2, controller (the baked light has none)
    // Brush entity lookup.
    const EntityHandle door = entity_of_model(*w, m.door);
    REQUIRE(door.valid());
    CHECK(w->entity(door)->type == EntityType::Mover);
    CHECK(std::strcmp(w->entity(door)->classname, "func_door") == 0);
    CHECK_FALSE(w->entity_for_model(0).valid());
    // Switchable light styles: first targetname -> 32, next -> 33; start-off lights are 'a'.
    for (u32 i = 0; i < w->entities().high_water(); ++i) {
        const LightComponent* l = w->lights().get(i);
        if (!l) continue;
        if (l->controller) {
            CHECK(l->style == 40);
            CHECK(w->config_strings().get(kCsLightStyles + 40) == "aaz");
        } else if (w->entities().at(i).targetname == w->find_name("lamp")) {
            CHECK(l->style == 32);
        } else {
            CHECK(l->style == 33);
            CHECK_FALSE(l->on);
            CHECK(w->config_strings().get(kCsLightStyles + 33) == "a");
        }
    }
    // Dummy dropped to the floor: hull centre 36 + 1/32 above z = 0.
    for (u32 i = 0; i < w->entities().high_water(); ++i) {
        if (!w->dummies().has(i)) continue;
        CHECK(w->entities().at(i).origin.z == doctest::Approx(36.03125f));
    }
    // Zones.
    CHECK(w->in_buy_zone(grim::Bounds(Vec3(-1800, -1800, 0), Vec3(-1780, -1780, 72)), kTeamCovenant));
    CHECK_FALSE(w->in_buy_zone(grim::Bounds(Vec3(-1800, -1800, 0), Vec3(-1780, -1780, 72)), kTeamWardens));
    CHECK_FALSE(w->in_buy_zone(grim::Bounds(Vec3(0, 0, 0), Vec3(10, 10, 72)), kTeamNone));
    CHECK(w->nexus_site_at(grim::Bounds(Vec3(1600, 1600, 0), Vec3(1610, 1610, 72))) == 'B');
    CHECK(w->nexus_site_at(grim::Bounds(Vec3(0, 0, 0), Vec3(10, 10, 72))) == 0);
}

TEST_CASE("world: players spawn on spawn points (hull centre convention) and skip occupied ones") {
    const SandboxMap m = build_sandbox();
    auto w = gtest::make_world(m.bytes);
    REQUIRE(w->add_player("a", kTeamNone, false) == 0);
    REQUIRE(w->add_player("b", kTeamNone, false) == 1);
    REQUIRE(w->add_player("c", kTeamCovenant, true) == 2);
    const PlayerComponent* a = w->player(0);
    const PlayerComponent* b = w->player(1);
    const PlayerComponent* c = w->player(2);
    // Spawn origins are 40 above the floor; players rest 36 + 1/32 above it.
    CHECK(a->pm.origin.x == -1800.0f);
    CHECK(a->pm.origin.z == doctest::Approx(36.03125f));
    CHECK(pmove_on_ground(a->pm));
    CHECK(a->forced_angles.yaw == 45.0f);
    CHECK(b->pm.origin.x == -1700.0f);  // the first start was occupied
    CHECK(c->pm.origin.x == 1800.0f);   // team spawn
    CHECK(c->bot);
    CHECK(a->health == 100.0f);
    CHECK(a->inventory_count == 4);  // fireball, stormcaller, hex wand, dagger (built-in items)
    CHECK(w->held_item(0)->name == "fireball_staff");
    CHECK(w->player_max_speed(*a) == 215.0f);
    CHECK(w->config_strings().get(kCsPlayers + 2) == "c\\covenant\\1");
    // A team change rewrites the info with no extra fields (an empty view: no null %.*s argument).
    w->set_player_team(2, kTeamWardens);
    CHECK(w->config_strings().get(kCsPlayers + 2) == "c\\wardens\\1");
    w->set_player_team(2, kTeamCovenant);
    CHECK(w->config_strings().get(kCsPlayers + 2) == "c\\covenant\\1");
    // Item switching through UserCmd::item_select.
    UserCmd sel = gtest::cmd(0.0f);
    sel.item_select = 4;
    w->set_player_cmd(0, sel);
    w->run_tick();
    CHECK(w->held_item(0)->name == "dagger");
    CHECK(w->events().count_of(GameEventType::ItemSwitch) == 1);
    sel.item_select = kItemSelectLast;
    w->set_player_cmd(0, sel);
    w->run_tick();
    CHECK(w->held_item(0)->name == "fireball_staff");
    sel.item_select = kItemSelectPrev;
    w->set_player_cmd(0, sel);
    w->run_tick();
    CHECK(w->held_item(0)->name == "dagger");
    sel.item_select = 9;  // out of range: ignored
    w->set_player_cmd(0, sel);
    w->run_tick();
    CHECK(w->held_item(0)->name == "dagger");
    // Remove and re-add reuses the slot with a new generation.
    const EntityHandle old = w->player_handle(1);
    CHECK(w->remove_player(1));
    CHECK_FALSE(w->entities().valid(old));
    CHECK(w->add_player("d", kTeamNone, false) == 1);
    CHECK(w->player_handle(1) != old);
    CHECK(w->add_player("x", kTeamNone, false, 1) == -1);  // slot taken
}

TEST_CASE("world: a sliding door opens on touch, pushes a player in its way and closes after its wait") {
    const SandboxMap m = build_sandbox();
    auto w = gtest::make_world(m.bytes);
    REQUIRE(w->add_player("toucher", kTeamNone, false) == 0);
    REQUIRE(w->add_player("pushed", kTeamNone, false) == 1);
    gtest::place(*w, 0, Vec3(64, 1100, 40));   // north of the door
    gtest::place(*w, 1, Vec3(150, 1008, 40));  // in the door's path (+X)
    const EntityHandle door = entity_of_model(*w, m.door);
    const MoverComponent* mv = w->movers().get(door.index());
    REQUIRE(mv);
    CHECK(mv->pos2.x == doctest::Approx(120.0f));  // 128 - lip 8
    CHECK(mv->state == MoverState::Closed);
    // Walk south into the door.
    bool started = false;
    for (u32 i = 0; i < 40; ++i) {
        w->set_player_cmd(0, gtest::cmd(270.0f, 0.0f, 127));
        w->set_player_cmd(1, gtest::cmd(0.0f));
        w->run_tick();
        started |= w->events().count_of(GameEventType::MoverStart) > 0;
        if (mv->state != MoverState::Closed) break;
    }
    CHECK(started);
    CHECK(mv->state == MoverState::Opening);
    const f32 x0 = w->player(1)->pm.origin.x;
    gtest::run(*w, -1, UserCmd{}, 60);  // 120 units at 200 u/s = 38 ticks
    CHECK(mv->state == MoverState::Open);
    CHECK(w->collision().model_offset(m.door).x == doctest::Approx(120.0f));
    // The player in the path was pushed along +X by the overlap.
    CHECK(w->player(1)->pm.origin.x > x0 + 100.0f);
    CHECK(w->player(1)->health == 100.0f);
    // Touching an open door keeps it open (the wait restarts) and a player in
    // the doorway blocks it closing: both step away.
    gtest::place(*w, 0, Vec3(64, 1200, 40));
    gtest::place(*w, 1, Vec3(64, 1300, 40));
    gtest::run(*w, -1, UserCmd{}, 30);
    CHECK(mv->state == MoverState::Open);
    // Closes after wait (1 s), back to 0.
    gtest::run(*w, -1, UserCmd{}, 64 + 40);
    CHECK(mv->state == MoverState::Closed);
    CHECK(w->collision().model_offset(m.door).x == 0.0f);
}

TEST_CASE("world: a blocked door crushes and reverses") {
    const SandboxMap m = build_sandbox(true);
    auto w = gtest::make_world(m.bytes);
    REQUIRE(w->add_player("victim", kTeamNone, false) == 0);
    gtest::place(*w, 0, Vec3(150, 1008, 40));  // between the door and a wall
    const EntityHandle door = entity_of_model(*w, m.door);
    const MoverComponent* mv = w->movers().get(door.index());
    w->mover_open(door, kNullEntity);
    bool reversed = false;
    for (u32 i = 0; i < 40 && !reversed; ++i) {
        w->set_player_cmd(0, gtest::cmd(0.0f));
        w->run_tick();
        reversed = mv->state == MoverState::Closing;
    }
    CHECK(reversed);
    CHECK(w->player(0)->health == 95.0f);  // one tick of crush damage (dmg 5)
    // The player never ended inside solid.
    const grim::TraceResult t = w->collision().trace(w->player(0)->pm.origin, w->player(0)->pm.origin, kHullStandMins,
                                                     kHullStandMaxs, grim::gbsp::kMaskPlayerSolid);
    CHECK_FALSE(t.start_solid);
}

TEST_CASE("world: a plat carries its rider up and returns") {
    const SandboxMap m = build_sandbox();
    auto w = gtest::make_world(m.bytes);
    REQUIRE(w->add_player("rider", kTeamNone, false) == 0);
    const EntityHandle plat = entity_of_model(*w, m.plat);
    const MoverComponent* mv = w->movers().get(plat.index());
    REQUIRE(mv);
    CHECK(w->collision().model_offset(m.plat).z == doctest::Approx(-184.0f));  // starts lowered: top at z = 8
    gtest::place(*w, 0, Vec3(-536, 64, 60));
    CHECK(w->player(0)->pm.origin.z == doctest::Approx(8.0f + 36.03125f));
    // Standing on it starts it; 184 units at 150 u/s = 79 ticks.
    gtest::run(*w, 0, gtest::cmd(0.0f), 90);
    CHECK(mv->state == MoverState::Open);
    CHECK(w->collision().model_offset(m.plat).z == 0.0f);
    CHECK(w->player(0)->pm.origin.z == doctest::Approx(192.0f + 36.03125f).epsilon(0.001));
    CHECK(pmove_on_ground(w->player(0)->pm));
    // Step off; it returns down after its wait.
    gtest::place(*w, 0, Vec3(-300, 64, 40));
    gtest::run(*w, 0, gtest::cmd(0.0f), 64 + 120);
    CHECK(mv->state == MoverState::Closed);
}

TEST_CASE("world: trigger_hurt, trigger_push, trigger_teleport and out-of-bounds") {
    const SandboxMap m = build_sandbox();
    auto w = gtest::make_world(m.bytes);
    REQUIRE(w->add_player("p", kTeamNone, false) == 0);
    REQUIRE(w->add_player("q", kTeamNone, false) == 1);

    SUBCASE("hurt: 40 dps in 0.25 s chunks, no ward") {
        gtest::place(*w, 0, Vec3(700, -100, 40));
        w->player(0)->ward = 100.0f;
        gtest::run(*w, 0, gtest::cmd(0.0f), 64);
        CHECK(w->player(0)->health == doctest::Approx(60.0f));  // 4 chunks of 10
        CHECK(w->player(0)->ward == 100.0f);
    }
    SUBCASE("push: launched upward") {
        gtest::place(*w, 0, Vec3(700, 500, 40));
        w->run_tick();
        CHECK(w->player(0)->pm.velocity.z > 100.0f);
        CHECK_FALSE(pmove_on_ground(w->player(0)->pm));
        gtest::run(*w, 0, gtest::cmd(0.0f), 20);
        CHECK(w->player(0)->pm.origin.z > 100.0f);
    }
    SUBCASE("teleport: destination, facing, telefrag") {
        gtest::place(*w, 1, Vec3(-1500, 1500, 40));  // standing on the destination
        gtest::place(*w, 0, Vec3(-100, -700, 40));
        w->player(0)->pm.velocity = Vec3(200, 0, 0);
        const u32 seq = w->player(0)->forced_angles_seq;
        w->set_player_cmd(0, gtest::cmd(0.0f));
        w->run_tick();
        CHECK(w->player(0)->pm.origin.x == -1500.0f);
        CHECK(w->player(0)->pm.origin.y == 1500.0f);
        CHECK(w->player(0)->pm.origin.z == doctest::Approx(36.03125f));
        CHECK(w->player(0)->pm.velocity.x == 0.0f);  // no "keep momentum" flag
        CHECK(w->player(0)->forced_angles.yaw == 90.0f);
        CHECK(w->player(0)->forced_angles_seq == seq + 1);
        CHECK((w->entity(w->player_handle(0))->flags & kEntTeleported) != 0);
        CHECK(w->events().count_of(GameEventType::Teleport) == 1);
        CHECK_FALSE(w->player(1)->alive);  // telefragged
        CHECK(w->player(0)->kills == 1);
    }
    SUBCASE("out of bounds kills even in god mode") {
        GameRules r = w->rules();
        r.cheats = 1;
        w->set_rules(r);
        REQUIRE(w->set_player_cheats(0, kEntGod));
        gtest::place(*w, 0, Vec3(1700, -1700, 40));
        w->set_player_cmd(0, gtest::cmd(0.0f));
        w->run_tick();
        CHECK_FALSE(w->player(0)->alive);
    }
}

TEST_CASE("world: breakables, targets, lights, +use and toggles") {
    const SandboxMap m = build_sandbox();
    auto w = gtest::make_world(m.bytes);
    REQUIRE(w->add_player("p", kTeamNone, false) == 0);
    const EntityHandle br = entity_of_model(*w, m.breakable);
    REQUIRE(br.valid());
    DamageInfo info;
    info.amount = 30.0f;
    w->apply_damage(br, info);
    CHECK_FALSE(w->breakables().get(br.index())->broken);
    CHECK(w->collision().model_solid(m.breakable));
    w->apply_damage(br, info);
    CHECK(w->breakables().get(br.index())->broken);
    CHECK_FALSE(w->collision().model_solid(m.breakable));
    CHECK(w->events().count_of(GameEventType::Break) == 1);
    // Its target "lamp" toggled the switchable light off (style 32 -> 'a').
    CHECK(w->config_strings().get(kCsLightStyles + 32) == "a");
    CHECK(w->events().count_of(GameEventType::LightStyle) == 1);
    // The controller toggles its pattern.
    CHECK(w->fire_targets(w->find_name("ctl"), kNullEntity) == 1);
    CHECK(w->config_strings().get(kCsLightStyles + 40) == "a");
    w->fire_targets(w->find_name("ctl"), kNullEntity);
    CHECK(w->config_strings().get(kCsLightStyles + 40) == "aaz");
    // The ambient sound toggles its loop.
    const u16 music = w->find_name("music");
    EntityHandle snd;
    for (u32 i = 0; i < w->entities().high_water(); ++i) {
        if (w->entities().at(i).targetname == music) snd = w->entities().handle_of(i);
    }
    REQUIRE(snd.valid());
    CHECK(w->entity(snd)->loop_sound != 0);
    w->fire_targets(music, kNullEntity);
    CHECK(w->entity(snd)->loop_sound == 0);
    // The targeted gate door only opens when fired; +use is refused.
    const EntityHandle gate = entity_of_model(*w, m.gate);
    gtest::place(*w, 0, Vec3(-940, 0, 40));
    w->set_player_cmd(0, gtest::cmd(180.0f, 0.0f, 0, 0, kButtonUse));
    w->run_tick();
    CHECK(w->movers().get(gate.index())->state == MoverState::Closed);
    CHECK(w->fire_targets(w->find_name("gate"), w->player_handle(0)) == 1);
    CHECK(w->movers().get(gate.index())->state == MoverState::Opening);
    // +use opens the untargeted door (edge-triggered).
    const EntityHandle door = entity_of_model(*w, m.door);
    gtest::place(*w, 0, Vec3(64, 1060, 40));  // eye 44 units from the door face (use range 72)
    w->set_player_cmd(0, gtest::cmd(270.0f, 0.0f, 0, 0, 0));
    w->run_tick();
    w->set_player_cmd(0, gtest::cmd(270.0f, 0.0f, 0, 0, kButtonUse));
    w->run_tick();
    CHECK(w->movers().get(door.index())->state == MoverState::Opening);
    CHECK(w->events().count_of(GameEventType::Use) == 1);
}

TEST_CASE("world: entity and player state for replication") {
    const SandboxMap m = build_sandbox();
    auto w = gtest::make_world(m.bytes);
    REQUIRE(w->add_player("p", kTeamCovenant, false) == 0);
    w->run_tick();
    EntityState es;
    const u32 pe = GameWorld::player_entity_index(0);
    REQUIRE(w->fill_entity_state(pe, es));
    CHECK(es.number == pe);
    CHECK(es.type == static_cast<u8>(EntityType::Player));
    CHECK(es.team == kTeamCovenant);
    CHECK(es.solid == static_cast<u8>(SolidKind::Box));
    CHECK(es.mins[2] == -36);
    CHECK(es.maxs[2] == 36);
    CHECK(es.held_item != 0);
    CHECK((es.effect_bits & kEfOnGround) != 0);
    CHECK_FALSE(w->fill_entity_state(0, es));  // the world is not an entity state
    CHECK_FALSE(w->fill_entity_state(9999, es));
    // Triggers are server-only.
    const EntityHandle hurt = entity_of_model(*w, m.hurt);
    CHECK_FALSE(w->fill_entity_state(hurt.index(), es));
    // A moving door replicates a LinearStop trajectory.
    const EntityHandle door = entity_of_model(*w, m.door);
    w->mover_open(door, kNullEntity);
    w->run_tick();
    REQUIRE(w->fill_entity_state(door.index(), es));
    CHECK(es.solid == static_cast<u8>(SolidKind::BrushModel));
    CHECK(es.pos.type == TrajectoryType::LinearStop);
    CHECK(es.pos.delta.x == doctest::Approx(200.0f).epsilon(0.02));
    CHECK(es.loop_sound != 0);
    // Player state.
    PlayerState ps;
    REQUIRE(w->fill_player_state(0, ps));
    CHECK(ps.health == 100);
    CHECK(ps.alive == 1);
    CHECK(ps.inventory_count == 4);
    CHECK(ps.item_move_speed == 215.0f);
    CHECK(pmove_state_equal(ps.pm, w->player(0)->pm));
    CHECK_FALSE(w->fill_player_state(5, ps));
}

namespace {

struct HookLog {
    int map_load = 0, spawn = 0, cmd = 0, death = 0, damage = 0, tick_begin = 0, tick_end = 0, freed = 0;
};
HookLog g_log;

}  // namespace

TEST_CASE("world: setpos and setang (cheats) move and turn a living player") {
    const SandboxMap m = build_sandbox();
    auto w = gtest::make_world(m.bytes);
    REQUIRE(w->add_player("p", kTeamCovenant, false) == 0);
    w->run_tick();
    PlayerComponent* p = w->player(0);
    const Vec3 spawn = p->pm.origin;
    const Vec3 up = spawn + Vec3(0.0f, 0.0f, 48.0f);
    CHECK_FALSE(w->set_player_pose(0, kPoseOrigin, up, grim::Angles()));  // no cheats
    GameRules rules = w->rules();
    rules.cheats = 1;
    w->set_rules(rules);
    CHECK_FALSE(w->set_player_pose(3, kPoseOrigin, up, grim::Angles()));  // no such player
    CHECK_FALSE(w->set_player_pose(0, 0, up, grim::Angles()));            // nothing to set
    CHECK_FALSE(w->set_player_pose(0, 0x80, up, grim::Angles()));
    CHECK_FALSE(w->set_player_pose(0, kPoseOrigin, Vec3(std::nanf(""), 0.0f, 0.0f), grim::Angles()));
    CHECK(p->pm.origin == spawn);

    const u32 seq = p->forced_angles_seq;
    REQUIRE(w->set_player_pose(0, kPoseOrigin, up, grim::Angles(10.0f, 20.0f, 0.0f)));
    CHECK(p->pm.origin == up);
    CHECK(p->pm.velocity == Vec3());
    CHECK(p->forced_angles_seq == seq);  // origin only
    CHECK(w->entity(w->player_handle(0))->origin == up);
    for (u32 t = 0; t < 64; ++t) w->run_tick();
    CHECK(p->pm.origin.x == spawn.x);  // it falls back to the floor, straight down
    CHECK(p->pm.origin.y == spawn.y);
    CHECK(p->pm.origin.z == doctest::Approx(spawn.z).epsilon(0.001));

    REQUIRE(w->set_player_pose(0, kPoseAngles, Vec3(), grim::Angles(-20.0f, 135.0f, 0.0f)));
    CHECK(p->forced_angles_seq == seq + 1);
    CHECK(p->forced_angles.pitch == -20.0f);
    CHECK(p->forced_angles.yaw == 135.0f);
    CHECK(p->pm.origin.x == spawn.x);  // angles only

    REQUIRE(w->kill_player(0));
    CHECK_FALSE(w->set_player_pose(0, kPoseAll, up, grim::Angles()));  // dead
}

TEST_CASE("world: game log lines carry the tick and the world time") {
    const SandboxMap m = build_sandbox();
    auto w = gtest::make_world(m.bytes);
    char prefix[64];
    game_log_prefix(*w, prefix, sizeof(prefix));
    CHECK(std::string(prefix) == "[tick 0 0:00.00]");
    for (u32 t = 0; t < 64 * 75 + 29; ++t) w->run_tick();  // 75.45 s
    game_log_prefix(*w, prefix, sizeof(prefix));
    CHECK(std::string(prefix) == "[tick 4829 1:15.45]");

    struct Capture {
        std::string line;
        static void sink(grim::LogLevel, const char* line, void* user) { static_cast<Capture*>(user)->line = line; }
    } cap;
    REQUIRE(grim::log_add_sink(&Capture::sink, &cap));
    game_log(*w, grim::LogLevel::Info, "sunder: round %u to the %s", 3u, "wardens");
    grim::log_remove_sink(&Capture::sink, &cap);
    CHECK(cap.line.find("[tick 4829 1:15.45] sunder: round 3 to the wardens") != std::string::npos);
}

TEST_CASE("world: the buy menu is in the config strings while the mode is Sunder") {
    BuyMenu menu;
    menu.count = 1;
    menu.categories[0].name.assign("secondary");
    menu.categories[0].count = 1;
    menu.categories[0].items[0].assign("hex_wand");
    const SandboxMap m = build_sandbox();
    GameWorldConfig cfg;
    cfg.buy_menu = &menu;
    auto w = gtest::make_world(m.bytes, cfg);
    CHECK(w->config_strings().get(kCsBuyMenu).empty());  // sandbox: no menu

    GameRules rules = w->rules();
    rules.mode = static_cast<u32>(GameMode::Sunder);
    w->set_rules(rules);
    BuyMenu got;
    REQUIRE(buy_menu_decode(w->config_strings(), &got));
    REQUIRE(got.count == 1);
    CHECK(got.categories[0].items[0].view() == "hex_wand");

    cfg.rules = rules;
    REQUIRE(w->restart(cfg).ok());
    CHECK(!w->config_strings().get(kCsBuyMenu).empty());

    rules.mode = static_cast<u32>(GameMode::Sandbox);
    w->set_rules(rules);
    CHECK(w->config_strings().get(kCsBuyMenu).empty());
}

TEST_CASE("world: GameSystem hooks run in order with deterministic registration") {
    g_log = HookLog{};
    GameSystem s;
    s.name = "test_hooks";
    s.order = 5;
    s.on_map_load = [](GameWorld&, void*) { ++g_log.map_load; };
    s.on_player_spawn = [](GameWorld&, EntityHandle, void*) { ++g_log.spawn; };
    s.on_player_cmd = [](GameWorld&, EntityHandle, const UserCmd&, void*) { ++g_log.cmd; };
    s.on_player_death = [](GameWorld&, EntityHandle, const DamageInfo&, void*) { ++g_log.death; };
    s.on_damage = [](GameWorld&, EntityHandle, const DamageInfo&, const DamageResult&, void*) { ++g_log.damage; };
    s.on_tick_begin = [](GameWorld&, void*) { ++g_log.tick_begin; };
    s.on_tick_end = [](GameWorld& w, void*) {
        ++g_log.tick_end;
        // Systems may spawn and free entities: a projectile lives one tick.
        const EntityHandle h = w.spawn_entity(EntityType::Projectile, "test_projectile");
        if (ProjectileComponent* p = w.projectiles().add(h.index())) p->expire_tick = w.tick() + 1;
        w.free_entity(h);
    };
    s.on_entity_free = [](GameWorld&, EntityHandle, void*) { ++g_log.freed; };
    GameSystem other;
    other.name = "aaa_first";
    other.order = 5;
    REQUIRE(register_game_system(s));
    REQUIRE(register_game_system(other));
    // Same order: sorted by name.
    u32 a = 99, b = 99;
    for (u32 i = 0; i < game_system_count(); ++i) {
        if (std::strcmp(game_system(i).name, "aaa_first") == 0) a = i;
        if (std::strcmp(game_system(i).name, "test_hooks") == 0) b = i;
    }
    CHECK(a < b);
    {
        const SandboxMap m = build_sandbox();
        auto w = gtest::make_world(m.bytes);
        CHECK(g_log.map_load == 1);
        REQUIRE(w->add_player("p", kTeamNone, false) == 0);
        CHECK(g_log.spawn == 1);
        gtest::run(*w, 0, gtest::cmd(0.0f), 10);
        CHECK(g_log.cmd == 10);
        CHECK(g_log.tick_begin == 10);
        CHECK(g_log.tick_end == 10);
        CHECK(g_log.freed == 10);
        CHECK(w->projectiles().size() == 0);
        DamageInfo kill;
        w->kill(w->player_handle(0), kill);
        CHECK(g_log.death == 1);
        CHECK(g_log.damage == 1);
        gtest::run(*w, 0, gtest::cmd(0.0f), 5);
        CHECK(g_log.cmd == 10);  // dead players run no commands
    }
    CHECK(unregister_game_system("test_hooks"));
    CHECK(unregister_game_system("aaa_first"));
    CHECK_FALSE(unregister_game_system("test_hooks"));
}

TEST_CASE("world: corrupt or empty maps fail cleanly") {
    auto w = std::make_unique<GameWorld>();
    std::vector<grim::u8> junk(100, 0x5A);
    CHECK_FALSE(
        w->load_map_from_memory(grim::Span<const grim::u8>(junk.data(), junk.size()), "junk", GameWorldConfig()).ok());
    CHECK_FALSE(w->loaded());
    CHECK(w->add_player("x", kTeamNone, false) == -1);
    w->run_tick();  // no-op
    CHECK(w->tick() == 0);
    CHECK_FALSE(w->load_map("../evil", GameWorldConfig()).ok());
    // A map with entities that reference missing models and hostile values.
    MapBuilder b;
    b.room(Vec3(-512, -512, 0), Vec3(512, 512, 256));
    b.entity(MapBuilder::kv("classname", "func_door") + MapBuilder::kv("model", "*7"));
    b.entity(MapBuilder::kv("classname", "trigger_hurt"));
    b.entity(MapBuilder::kv("classname", "info_player_start") + MapBuilder::kv("origin", "1e30 nan 40"));
    b.entity(MapBuilder::kv("classname", "func_plat") + MapBuilder::kv("model", "*0"));
    b.entity(MapBuilder::kv("classname", "light_style_controller") + MapBuilder::kv("style", "900") +
             MapBuilder::kv("pattern", "A!b"));
    auto w2 = gtest::make_world(b.build());
    CHECK(w2->movers().size() == 0);
    CHECK(w2->triggers().size() == 0);
    CHECK(w2->add_player("x", kTeamNone, false) == 0);
    gtest::run(*w2, 0, gtest::cmd(0.0f, 0.0f, 127), 64);
    CHECK(grim::is_finite(w2->player(0)->pm.origin));
}
