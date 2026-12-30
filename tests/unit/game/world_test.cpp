// GameWorld: spawning a map, players and their items, movers (push, block, carry), triggers, breakables, lights, zones,
// +use, the replicated states, cheats, events and the extension hooks.
#include <doctest.h>

#include <cmath>
#include <cstring>
#include <string>

#include "engine/core/bit_equal.h"
#include "game/server/game_system.h"
#include "game/shared/demo.h"
#include "game_test_util.h"

using namespace game;
using gtest::cmd;
using gtest::MapBuilder;

namespace {

struct SandboxMap {
    u32 door = 0, plat = 0, hurt = 0, push = 0, teleport = 0, breakable = 0, buyzone = 0, nexus = 0, gate = 0, kill = 0;
    u32 lift = 0;
    std::vector<u8> bytes;
};

// One room with an example of every entity the game spawns.
SandboxMap build_sandbox(bool door_blocked = false) {
    using grim::gbsp::kContentsTrigger;
    SandboxMap m;
    MapBuilder b;
    b.room(Vec3(-2048, -2048, 0), Vec3(2048, 2048, 512));
    if (door_blocked) b.world_box(Vec3(170, 940, 0), Vec3(200, 1080, 200));  // a wall behind the pushed player
    m.door = b.model_box(Vec3(0, 1000, 0), Vec3(128, 1016, 128));
    m.plat = b.model_box(Vec3(-600, 0, 8), Vec3(-472, 128, 192));
    m.hurt = b.model_box(Vec3(600, -200, 0), Vec3(800, 0, 128), kContentsTrigger);
    m.push = b.model_box(Vec3(600, 400, 0), Vec3(800, 600, 64), kContentsTrigger);
    m.teleport = b.model_box(Vec3(-200, -800, 0), Vec3(0, -600, 128), kContentsTrigger);
    m.breakable = b.model_box(Vec3(1200, -100, 0), Vec3(1232, 100, 128));
    m.buyzone = b.model_box(Vec3(-2000, -2000, 0), Vec3(-1500, -1500, 128), grim::gbsp::kContentsBuyZone);
    m.nexus = b.model_box(Vec3(1500, 1500, 0), Vec3(2000, 2000, 128), grim::gbsp::kContentsNexus);
    m.gate = b.model_box(Vec3(-1000, -100, 0), Vec3(-984, 100, 128));
    m.kill = b.model_box(Vec3(1500, -2000, 0), Vec3(2000, -1500, 64), kContentsTrigger);
    m.lift = b.model_box(Vec3(-600, 600, -176), Vec3(-472, 728, 16));  // a tall slab, top at z = 16
    b.spawn(Vec3(-1800, -1800, 40), 45.0f);
    b.spawn(Vec3(-1700, -1800, 40));
    b.spawn(Vec3(1800, 1800, 40), 180.0f, "info_player_covenant");
    b.entity("func_door", m.door, "angle 0; speed 200; lip 8; wait 1; dmg 5; sounds 1");
    b.entity("func_plat", m.plat, "height 184; speed 150; wait 1; sounds 1");
    b.entity("trigger_hurt", m.hurt, "dmg 40");
    b.entity("trigger_push", m.push, "angle -1; speed 600");
    b.entity("trigger_teleport", m.teleport, "target dest");
    b.entity("info_teleport_destination", "origin -1500 1500 40; angle 90; targetname dest");
    b.entity("func_breakable", m.breakable, "health 50; target lamp");
    b.entity("func_buyzone", m.buyzone, "team 1");
    b.entity("func_nexus", m.nexus, "site B");
    b.entity("func_door", m.gate, "angle -1; speed 100; wait -1; targetname gate");
    b.entity("func_door", m.lift, "angle -1; speed 100; lip 8; spawnflags 32; targetname lift");  // a toggle
    b.entity("trigger_hurt", m.kill, "damagetype 5");
    b.entity("light", "origin 0 0 300; targetname lamp");
    b.entity("light", "origin 100 0 300");  // baked: no entity
    b.entity("light", "origin 200 0 300; targetname lamp2; spawnflags 1");
    b.entity("light_style_controller", "origin 0 0 0; targetname ctl; style 40; pattern aaz");
    b.entity("info_target_dummy", "origin 1000 1000 40; angle 270; spawnflags 1");
    b.entity("info_map_params", "origin 0 0 0; skyname sky_test; fog_color 1 2 3");
    b.entity("ambient_sound", "origin 0 500 64; noise world/torch_loop; targetname music");
    b.entity("env_glow", "origin 0 600 64; model sprites/glow_soft");
    b.entity("monster_army", "origin 0 0 40");  // unknown: ignored
    m.bytes = b.build("sandbox_test", 0xABCDEF);
    return m;
}

// The sandbox with `players` players without a team.
struct Sandbox {
    SandboxMap m;
    std::unique_ptr<GameWorld> w;
    explicit Sandbox(u32 players, bool door_blocked = false)
        : m(build_sandbox(door_blocked)), w(gtest::make_world(m.bytes)) {
        for (u32 i = 0; i < players; ++i) REQUIRE(w->add_player("p", kTeamNone, false) == static_cast<i32>(i));
    }
    EntityHandle entity(u32 model) const { return w->entity_for_model(static_cast<i32>(model)); }
    const MoverComponent& mover(u32 model) const { return *w->movers().get(entity(model).index()); }
    PlayerComponent& player(u32 slot = 0) const { return *w->player(slot); }
    void allow_cheats() const {
        GameRules r = w->rules();
        r.cheats = 1;
        w->set_rules(r);
    }
};

bool in_solid(const GameWorld& w, u32 slot) {
    const PmoveState& pm = w.player(slot)->pm;
    return w.collision()
        .trace(pm.origin, pm.origin, pmove_hull_mins(pm), pmove_hull_maxs(pm), grim::gbsp::kMaskPlayerSolid)
        .start_solid;
}

grim::Bounds box_at(f32 x, f32 y) { return grim::Bounds(Vec3(x, y, 0), Vec3(x + 10, y + 10, 72)); }

}  // namespace

TEST_CASE("world: spawning a programmatic map") {
    const Sandbox s(0);
    GameWorld& w = *s.w;
    const ConfigStrings& cs = w.config_strings();
    CHECK(w.map_name() == "testmap");
    CHECK(w.map_hash() == w.bsp().simulation_hash());
    CHECK(w.spawn_point_count() == 3);
    CHECK(w.spawn_point(2).team == kTeamCovenant);
    CHECK(cs.get(kCsMapName) == "testmap");
    CHECK(cs.get(kCsMapTitle) == "test map");
    CHECK(cs.get(kCsSky) == "sky_test");
    CHECK(cs.get(kCsFog) == "1 2 3 1536 6000");
    CHECK(cs.find_model("*1") != 0);
    CHECK(cs.find_sound("world/door_move") != 0);
    CHECK(cs.find_sound("world/torch_loop") != 0);
    CHECK(cs.find_model("sprites/glow_soft") != 0);
    CHECK(w.movers().size() == 4);
    CHECK(w.triggers().size() == 6);
    CHECK(w.dummies().size() == 1);
    CHECK(w.breakables().size() == 1);
    CHECK(w.lights().size() == 3);
    CHECK(w.entity(s.entity(s.m.door))->type == EntityType::Mover);
    CHECK_FALSE(w.entity_for_model(0).valid());
    // Switchable lights take styles from 32 on, one per target name; a light that starts off is 'a'.
    CHECK(w.lights().get(gtest::find_entity(w, "light"))->style == 32);
    const LightComponent* off = w.lights().get(gtest::find_entity(w, "light", 1));
    CHECK(off->style == 33);
    CHECK_FALSE(off->on);
    CHECK(cs.get(kCsLightStyles + 33) == "a");
    CHECK(cs.get(kCsLightStyles + 40) == "aaz");
    // The dummy dropped to the floor: hull centre 36 + 1/32 above it.
    CHECK(w.entities().at(gtest::find_entity(w, "info_target_dummy")).origin.z == doctest::Approx(36.03125f));
    CHECK(w.in_buy_zone(box_at(-1800, -1800), kTeamCovenant));
    CHECK_FALSE(w.in_buy_zone(box_at(-1800, -1800), kTeamWardens));
    CHECK_FALSE(w.in_buy_zone(box_at(0, 0), kTeamNone));
    CHECK(w.nexus_site_at(box_at(1600, 1600)) == 'B');
    CHECK(w.nexus_site_at(box_at(0, 0)) == 0);
}

TEST_CASE("world: corrupt maps fail, hostile entities are left out") {
    auto w = std::make_unique<GameWorld>();
    CHECK_FALSE(w->load_map_from_memory(gtest::as_span(std::vector<u8>(100, 0x5A)), "junk", GameWorldConfig()).ok());
    CHECK_FALSE(w->loaded());
    CHECK(w->add_player("x", kTeamNone, false) == -1);
    w->run_tick();
    CHECK(w->tick() == 0);
    CHECK_FALSE(w->load_map("../evil", GameWorldConfig()).ok());
    MapBuilder b;
    b.room(Vec3(-512, -512, 0), Vec3(512, 512, 256));
    b.entity("func_door", "model *7");
    b.entity("func_plat", "model *0");
    b.entity("trigger_hurt");
    b.entity("info_player_start", "origin 1e30 nan 40");
    b.entity("light_style_controller", "style 900; pattern A!b");
    w = gtest::make_world(b.build());
    CHECK(w->movers().size() == 0);
    CHECK(w->triggers().size() == 0);
    CHECK(w->add_player("x", kTeamNone, false) == 0);
    gtest::run(*w, 0, cmd(0.0f, 0.0f, 127), 64);
    CHECK(grim::is_finite(w->player(0)->pm.origin));
}

TEST_CASE("world: players without a team spread over the spawn points of both sides") {
    MapBuilder b;
    b.room(Vec3(-1024, -512, 0), Vec3(1024, 512, 256));
    const Vec3 points[] = {Vec3(0, 0, 40), Vec3(-900, 0, 40), Vec3(-800, 0, 40), Vec3(900, 0, 40), Vec3(800, 0, 40)};
    const char* const classes[] = {"info_player_start", "info_player_covenant", "info_player_covenant",
                                   "info_player_warden", "info_player_warden"};
    for (u32 i = 0; i < 5; ++i) b.spawn(points[i], 0.0f, classes[i]);
    const auto w = gtest::make_world(b.build());
    for (u32 i = 0; i < 5; ++i) {
        CAPTURE(i);
        REQUIRE(w->add_player("free", kTeamNone, false) == static_cast<i32>(i));
        const Vec3 at = w->player(i)->pm.origin;
        CHECK(at.x == points[i].x);
        CHECK(at.y == points[i].y);
    }
}

TEST_CASE("world: players spawn on free spawn points of their team, switch items and reuse slots") {
    const Sandbox s(2);
    GameWorld& w = *s.w;
    REQUIRE(w.add_player("c", kTeamCovenant, true) == 2);
    const PlayerComponent& a = s.player(0);
    CHECK(a.pm.origin.x == -1800.0f);
    CHECK(a.pm.origin.z == doctest::Approx(36.03125f));  // spawn origins are 40 above the floor
    CHECK(pmove_on_ground(a.pm));
    CHECK(a.forced_angles.yaw == 45.0f);
    CHECK(a.health == 100.0f);
    CHECK(a.inventory_count == 4);
    CHECK(w.player_max_speed(a) == 215.0f);
    CHECK(s.player(1).pm.origin.x == -1700.0f);  // the first start was occupied
    CHECK(s.player(2).pm.origin.x == 1800.0f);
    CHECK(s.player(2).bot);
    CHECK(w.config_strings().get(kCsPlayers + 2) == "c\\covenant\\1");
    w.set_player_team(2, kTeamWardens);
    CHECK(w.config_strings().get(kCsPlayers + 2) == "c\\wardens\\1");

    CHECK(w.held_item(0)->name == "fireball_staff");
    const std::pair<u8, const char*> selections[] = {{u8(4), "dagger"},
                                                     {kItemSelectLast, "fireball_staff"},
                                                     {kItemSelectPrev, "dagger"},
                                                     {u8(9), "dagger"}};  // out of range: ignored
    for (const auto& [select, item] : selections) {
        CAPTURE(std::string(item));
        UserCmd c = cmd(0.0f);
        c.item_select = select;
        gtest::run(w, 0, c, 1);
        CHECK(w.held_item(0)->name == item);
        CHECK(w.events().count_of(GameEventType::ItemSwitch) == (select == 9 ? 0u : 1u));
    }

    const EntityHandle old = w.player_handle(1);
    CHECK(w.remove_player(1));
    CHECK_FALSE(w.entities().valid(old));
    CHECK(w.add_player("d", kTeamNone, false) == 1);
    CHECK(w.player_handle(1) != old);
    CHECK(w.add_player("x", kTeamNone, false, 1) == -1);  // taken
}

TEST_CASE("world: a sliding door opens on touch, pushes a player in its way and closes after its wait") {
    const Sandbox s(2);
    gtest::place(*s.w, 0, Vec3(64, 1100, 40));   // north of the door
    gtest::place(*s.w, 1, Vec3(150, 1008, 40));  // in the door's path (+X)
    const MoverComponent& door = s.mover(s.m.door);
    CHECK(door.pos2.x == doctest::Approx(120.0f));  // 128 - lip 8
    for (u32 i = 0; i < 40 && door.state == MoverState::Closed; ++i) {
        gtest::run(*s.w, 0, cmd(270.0f, 0.0f, 127), 1);
    }
    CHECK(door.state == MoverState::Opening);
    CHECK(s.w->events().count_of(GameEventType::MoverStart) == 1);
    const f32 x0 = s.player(1).pm.origin.x;
    gtest::run(*s.w, -1, UserCmd{}, 60);  // 120 units at 200 u/s = 38 ticks
    CHECK(door.state == MoverState::Open);
    CHECK(s.w->collision().model_offset(s.m.door).x == doctest::Approx(120.0f));
    CHECK(s.player(1).pm.origin.x > x0 + 100.0f);
    CHECK(s.player(1).health == 100.0f);
    // A player in the doorway keeps it open: both step away.
    gtest::place(*s.w, 0, Vec3(64, 1200, 40));
    gtest::place(*s.w, 1, Vec3(64, 1300, 40));
    gtest::run(*s.w, -1, UserCmd{}, 30);
    CHECK(door.state == MoverState::Open);
    gtest::run(*s.w, -1, UserCmd{}, 64 + 40);
    CHECK(door.state == MoverState::Closed);
    CHECK(s.w->collision().model_offset(s.m.door).x == 0.0f);
}

TEST_CASE("world: a blocked door crushes and reverses") {
    const Sandbox s(1, true);
    gtest::place(*s.w, 0, Vec3(150, 1008, 40));  // between the door and a wall
    s.w->mover_open(s.entity(s.m.door), kNullEntity);
    for (u32 i = 0; i < 40 && s.mover(s.m.door).state != MoverState::Closing; ++i) s.w->run_tick();
    CHECK(s.mover(s.m.door).state == MoverState::Closing);
    CHECK(s.player().health == 95.0f);  // one tick of dmg 5
    CHECK_FALSE(in_solid(*s.w, 0));
}

TEST_CASE("world: a plat carries its rider up and returns") {
    const Sandbox s(1);
    const MoverComponent& plat = s.mover(s.m.plat);
    CHECK(s.w->collision().model_offset(s.m.plat).z == doctest::Approx(-184.0f));  // starts lowered, top at z = 8
    gtest::place(*s.w, 0, Vec3(-536, 64, 60));
    CHECK(s.player().pm.origin.z == doctest::Approx(8.0f + 36.03125f));
    gtest::run(*s.w, 0, cmd(0.0f), 90);  // 184 units at 150 u/s = 79 ticks
    CHECK(plat.state == MoverState::Open);
    CHECK(s.player().pm.origin.z == doctest::Approx(192.0f + 36.03125f).epsilon(0.001));
    CHECK(pmove_on_ground(s.player().pm));
    gtest::place(*s.w, 0, Vec3(-300, 64, 40));
    gtest::run(*s.w, 0, cmd(0.0f), 64 + 120);
    CHECK(plat.state == MoverState::Closed);
}

TEST_CASE("world: a rider sends a lowering plat up again, a low-trigger plat only from the bottom") {
    for (const bool low : {false, true}) {
        CAPTURE(low);
        MapBuilder b;
        b.room(Vec3(-512, -512, 0), Vec3(512, 512, 512));
        const u32 plat = b.model_box(Vec3(-64, -64, 8), Vec3(64, 64, 192));  // starts lowered by 184
        b.entity("func_plat", plat,
                 low ? "height 184; speed 150; wait 1; spawnflags 1" : "height 184; speed 150; wait 1");
        b.spawn(Vec3(300, 300, 40));
        const auto w = gtest::make_world(b.build());
        REQUIRE(w->add_player("rider", kTeamNone, false) == 0);
        w->run_tick();
        const EntityHandle handle = w->entity_for_model(static_cast<i32>(plat));
        const MoverComponent& m = *w->movers().get(handle.index());
        gtest::place(*w, 0, Vec3(0, 0, 60));
        for (int ride = 0; ride < 20; ++ride) {
            CAPTURE(ride);
            for (int t = 0; t < 200 && m.state != MoverState::Open; ++t) gtest::run(*w, 0, cmd(0.0f), 1);
            REQUIRE(m.state == MoverState::Open);
            w->mover_close(handle, kNullEntity);
            f32 lowest = 0.0f;
            for (int t = 0; t < 200 && (m.state == MoverState::Closing || m.state == MoverState::Closed); ++t) {
                gtest::run(*w, 0, cmd(0.0f), 1);
                lowest = grim::min(lowest, w->collision().model_offset(plat).z);
                CHECK(pmove_on_ground(w->player(0)->pm));
                CHECK_FALSE(in_solid(*w, 0));
            }
            CHECK((lowest == m.pos1.z) == low);
        }
        CHECK(w->player(0)->health == 100.0f);
    }
}

TEST_CASE("world: a rider keeps bit-exactly its place on a lift that cycles, and the lift its trajectory") {
    // Rounding of origin += delta once sank a rider 6e-5 u per cycle, until its hull blocked the lift.
    const Sandbox s(1);
    gtest::place(*s.w, 0, Vec3(-536, 664, 76));
    const MoverComponent& lift = s.mover(s.m.lift);
    Vec3 rider[2], offset[2];  // up and down, in the first cycle
    for (int cycle = 0; cycle < 50; ++cycle) {
        for (int phase = 0; phase < 2; ++phase) {
            CAPTURE(cycle);
            REQUIRE(s.w->console_fire("lift") == 1);
            const MoverState want = phase == 0 ? MoverState::Open : MoverState::Closed;
            for (u32 t = 0; t < 1000 && lift.state != want; ++t) {
                gtest::run(*s.w, 0, cmd(0.0f), 1);
                CHECK(pmove_on_ground(s.player().pm));
                CHECK_FALSE(in_solid(*s.w, 0));
            }
            REQUIRE(lift.state == want);
            gtest::run(*s.w, 0, cmd(0.0f), 2);
            const Vec3 at = s.w->collision().model_offset(s.m.lift);
            if (cycle == 0) {
                offset[phase] = at;
                rider[phase] = s.player().pm.origin;
            }
            CHECK(grim::bit_equal(at, offset[phase]));
            CHECK(grim::bit_equal(s.player().pm.origin, rider[phase]));
        }
    }
    CHECK(s.player().health == 100.0f);
}

TEST_CASE("world: trigger_hurt, trigger_push, trigger_teleport and out-of-bounds") {
    const Sandbox s(2);
    SUBCASE("hurt: 40 damage per second in 0.25 s chunks, past the ward") {
        gtest::place(*s.w, 0, Vec3(700, -100, 40));
        s.player().ward = 100.0f;
        gtest::run(*s.w, 0, cmd(0.0f), 64);
        CHECK(s.player().health == doctest::Approx(60.0f));
        CHECK(s.player().ward == 100.0f);
    }
    SUBCASE("push: launched upward") {
        gtest::place(*s.w, 0, Vec3(700, 500, 40));
        s.w->run_tick();
        CHECK(s.player().pm.velocity.z > 100.0f);
        gtest::run(*s.w, 0, cmd(0.0f), 20);
        CHECK(s.player().pm.origin.z > 100.0f);
    }
    SUBCASE("teleport: destination, facing, no momentum, telefrag") {
        gtest::place(*s.w, 1, Vec3(-1500, 1500, 40));  // standing on the destination
        gtest::place(*s.w, 0, Vec3(-100, -700, 40));
        s.player().pm.velocity = Vec3(200, 0, 0);
        const u32 seq = s.player().forced_angles_seq;
        gtest::run(*s.w, 0, cmd(0.0f), 1);
        CHECK(grim::length(s.player().pm.origin - Vec3(-1500, 1500, 36.03125f)) < 1e-3f);
        CHECK(s.player().pm.velocity.x == 0.0f);
        CHECK(s.player().forced_angles.yaw == 90.0f);
        CHECK(s.player().forced_angles_seq == seq + 1);
        CHECK((s.w->entity(s.w->player_handle(0))->flags & kEntTeleported) != 0);
        CHECK(s.w->events().count_of(GameEventType::Teleport) == 1);
        CHECK_FALSE(s.player(1).alive);
        CHECK(s.player().kills == 1);
    }
    SUBCASE("out of bounds kills even in god mode") {
        s.allow_cheats();
        REQUIRE(s.w->set_player_cheats(0, kEntGod));
        gtest::place(*s.w, 0, Vec3(1700, -1700, 40));
        gtest::run(*s.w, 0, cmd(0.0f), 1);
        CHECK_FALSE(s.player().alive);
    }
}

TEST_CASE("world: breakables, targets, lights, +use and toggles") {
    const Sandbox s(1);
    GameWorld& w = *s.w;
    const ConfigStrings& cs = w.config_strings();
    const EntityHandle br = s.entity(s.m.breakable);
    DamageInfo info;
    info.amount = 30.0f;
    for (const bool broken : {false, true}) {
        w.apply_damage(br, info);
        CHECK(w.breakables().get(br.index())->broken == broken);
        CHECK(w.collision().model_solid(s.m.breakable) == !broken);
    }
    CHECK(w.events().count_of(GameEventType::Break) == 1);
    CHECK(cs.get(kCsLightStyles + 32) == "a");  // its target, the lamp, went off
    CHECK(w.events().count_of(GameEventType::LightStyle) == 1);
    CHECK(w.fire_targets(w.find_name("ctl"), kNullEntity) == 1);
    CHECK(cs.get(kCsLightStyles + 40) == "a");
    w.fire_targets(w.find_name("ctl"), kNullEntity);
    CHECK(cs.get(kCsLightStyles + 40) == "aaz");
    const EntityCore& sound = w.entities().at(gtest::find_entity(w, "ambient_sound"));
    CHECK(sound.loop_sound != 0);
    w.fire_targets(w.find_name("music"), kNullEntity);
    CHECK(sound.loop_sound == 0);
    // The targeted gate only opens when fired; +use is refused.
    gtest::place(w, 0, Vec3(-940, 0, 40));
    gtest::run(w, 0, cmd(180.0f, 0.0f, 0, 0, kButtonUse), 1);
    CHECK(s.mover(s.m.gate).state == MoverState::Closed);
    CHECK(w.fire_targets(w.find_name("gate"), w.player_handle(0)) == 1);
    CHECK(s.mover(s.m.gate).state == MoverState::Opening);
    // +use opens the untargeted door on the press.
    gtest::place(w, 0, Vec3(64, 1060, 40));
    gtest::run(w, 0, cmd(270.0f), 1);
    gtest::run(w, 0, cmd(270.0f, 0.0f, 0, 0, kButtonUse), 1);
    CHECK(s.mover(s.m.door).state == MoverState::Opening);
    CHECK(w.events().count_of(GameEventType::Use) == 1);
}

TEST_CASE("world: entity and player state for replication") {
    const Sandbox s(1);
    GameWorld& w = *s.w;
    w.run_tick();
    EntityState es;
    const u32 index = GameWorld::player_entity_index(0);
    REQUIRE(w.fill_entity_state(index, es));
    CHECK(es.number == index);
    CHECK(es.type == static_cast<u8>(EntityType::Player));
    CHECK(es.solid == static_cast<u8>(SolidKind::Box));
    CHECK(es.mins[2] == -36);
    CHECK(es.maxs[2] == 36);
    CHECK(es.held_item != 0);
    CHECK((es.effect_bits & kEfOnGround) != 0);
    CHECK_FALSE(w.fill_entity_state(0, es));  // the world
    CHECK_FALSE(w.fill_entity_state(9999, es));
    CHECK_FALSE(w.fill_entity_state(s.entity(s.m.hurt).index(), es));  // triggers are server-only
    // A moving door is a LinearStop trajectory.
    w.mover_open(s.entity(s.m.door), kNullEntity);
    w.run_tick();
    REQUIRE(w.fill_entity_state(s.entity(s.m.door).index(), es));
    CHECK(es.solid == static_cast<u8>(SolidKind::BrushModel));
    CHECK(es.pos.type == TrajectoryType::LinearStop);
    CHECK(es.pos.delta.x == doctest::Approx(200.0f).epsilon(0.02));
    CHECK(es.loop_sound != 0);
    PlayerState ps;
    REQUIRE(w.fill_player_state(0, ps));
    CHECK(ps.health == 100);
    CHECK(ps.alive == 1);
    CHECK(ps.inventory_count == 4);
    CHECK(ps.item_move_speed == 215.0f);
    CHECK(pmove_state_equal(ps.pm, s.player().pm));
    CHECK_FALSE(w.fill_player_state(5, ps));
}

TEST_CASE("world: setpos and setang move and turn a living player, with cheats only") {
    const Sandbox s(1);
    GameWorld& w = *s.w;
    w.run_tick();
    PlayerComponent& p = s.player();
    const Vec3 spawn = p.pm.origin, up = spawn + Vec3(0.0f, 0.0f, 48.0f);
    CHECK_FALSE(w.set_player_pose(0, kPoseOrigin, up, grim::Angles()));
    s.allow_cheats();
    CHECK_FALSE(w.set_player_pose(3, kPoseOrigin, up, grim::Angles()));  // no such player
    CHECK_FALSE(w.set_player_pose(0, 0, up, grim::Angles()));            // nothing to set
    CHECK_FALSE(w.set_player_pose(0, 0x80, up, grim::Angles()));
    CHECK_FALSE(w.set_player_pose(0, kPoseOrigin, Vec3(std::nanf(""), 0.0f, 0.0f), grim::Angles()));
    CHECK(p.pm.origin == spawn);
    const u32 seq = p.forced_angles_seq;
    REQUIRE(w.set_player_pose(0, kPoseOrigin, up, grim::Angles(10.0f, 20.0f, 0.0f)));
    CHECK(p.pm.origin == up);
    CHECK(p.pm.velocity == Vec3());
    CHECK(p.forced_angles_seq == seq);
    CHECK(w.entity(w.player_handle(0))->origin == up);
    gtest::run(w, -1, UserCmd{}, 64);
    CHECK(grim::length(p.pm.origin - spawn) < 0.05f);  // straight down again
    REQUIRE(w.set_player_pose(0, kPoseAngles, Vec3(), grim::Angles(-20.0f, 135.0f, 0.0f)));
    CHECK(p.forced_angles_seq == seq + 1);
    CHECK(p.forced_angles.pitch == -20.0f);
    CHECK(p.forced_angles.yaw == 135.0f);
    CHECK(p.pm.origin.x == spawn.x);
    REQUIRE(w.kill_player(0));
    CHECK_FALSE(w.set_player_pose(0, kPoseAll, up, grim::Angles()));
}

TEST_CASE("world: events of inputs applied between ticks belong to the next tick") {
    const Sandbox s(1);
    GameWorld& w = *s.w;
    gtest::run(w, 0, cmd(0.0f), 10);
    CHECK(w.events().count_of(GameEventType::Spawn) == 0);
    REQUIRE(w.add_player("b", kTeamNone, false) == 1);
    REQUIRE(w.console_fire("gate") == 1);
    REQUIRE(w.console_fire("lamp") == 1);
    REQUIRE(w.kill_player(0));
    for (const u32 n : {1u, 0u}) {  // in the next tick, gone in the one after
        const u32 tick = w.tick();
        w.run_tick();
        CHECK(w.events().count_of(GameEventType::Spawn) == n);
        CHECK(w.events().count_of(GameEventType::MoverStart) == n);
        CHECK(w.events().count_of(GameEventType::LightStyle) == n);
        CHECK(w.events().count_of(GameEventType::Kill) == n);
        for (const GameEvent& e : w.events()) CHECK(e.tick == tick);
    }
}

TEST_CASE("world: game log lines carry the tick and the world time") {
    const Sandbox s(0);
    gtest::run(*s.w, -1, UserCmd{}, 64 * 75 + 29);
    std::string line;
    const auto sink = [](grim::LogLevel, const char* text, void* user) { *static_cast<std::string*>(user) = text; };
    REQUIRE(grim::log_add_sink(sink, &line));
    game_log(*s.w, grim::LogLevel::Info, "sunder: round %u to the %s", 3u, "wardens");
    grim::log_remove_sink(sink, &line);
    CHECK(line.find("[tick 4829 1:15.45] sunder: round 3 to the wardens") != std::string::npos);
}

TEST_CASE("world: the buy menu is in the config strings while the mode is Sunder") {
    BuyMenu menu;
    menu.count = 1;
    menu.categories[0].name.assign("secondary");
    menu.categories[0].count = 1;
    menu.categories[0].items[0].assign("hex_wand");
    GameWorldConfig cfg;
    cfg.buy_menu = &menu;
    auto w = gtest::make_world(build_sandbox().bytes, cfg);
    for (const GameMode mode : {GameMode::Sandbox, GameMode::Sunder, GameMode::Sandbox}) {
        GameRules rules = w->rules();
        rules.mode = static_cast<u32>(mode);
        w->set_rules(rules);
        CHECK(w->config_strings().get(kCsBuyMenu).empty() == (mode == GameMode::Sandbox));
    }
    cfg.rules.mode = static_cast<u32>(GameMode::Sunder);
    REQUIRE(w->restart(cfg).ok());
    CHECK_FALSE(w->config_strings().get(kCsBuyMenu).empty());
}

namespace {

struct HookCounts {
    int map_load = 0, spawn = 0, cmd = 0, death = 0, damage = 0, tick_begin = 0, tick_end = 0, freed = 0;
};
HookCounts g_hooks;

}  // namespace

TEST_CASE("world: GameSystem hooks run, systems of one order sorted by name") {
    g_hooks = HookCounts{};
    GameSystem s;
    s.name = "test_hooks";
    s.order = 5;
    s.on_map_load = [](GameWorld&, void*) { ++g_hooks.map_load; };
    s.on_player_spawn = [](GameWorld&, EntityHandle, void*) { ++g_hooks.spawn; };
    s.on_player_cmd = [](GameWorld&, EntityHandle, const UserCmd&, void*) { ++g_hooks.cmd; };
    s.on_player_death = [](GameWorld&, EntityHandle, const DamageInfo&, void*) { ++g_hooks.death; };
    s.on_damage = [](GameWorld&, EntityHandle, const DamageInfo&, const DamageResult&, void*) { ++g_hooks.damage; };
    s.on_tick_begin = [](GameWorld&, void*) { ++g_hooks.tick_begin; };
    s.on_tick_end = [](GameWorld& w, void*) {
        ++g_hooks.tick_end;
        w.free_entity(w.spawn_entity(EntityType::Projectile, "test_projectile"));  // systems may spawn and free
    };
    s.on_entity_free = [](GameWorld&, EntityHandle, void*) { ++g_hooks.freed; };
    GameSystem other;
    other.name = "aaa_first";
    other.order = 5;
    REQUIRE(register_game_system(s));
    REQUIRE(register_game_system(other));
    auto index_of = [](const char* name) {
        u32 i = 0;
        while (i < game_system_count() && std::strcmp(game_system(i).name, name) != 0) ++i;
        return i;
    };
    CHECK(index_of("aaa_first") < index_of("test_hooks"));
    {
        const Sandbox box(1);
        CHECK(g_hooks.map_load == 1);
        CHECK(g_hooks.spawn == 1);
        gtest::run(*box.w, 0, cmd(0.0f), 10);
        CHECK(g_hooks.cmd == 10);
        CHECK(g_hooks.tick_begin == 10);
        CHECK(g_hooks.tick_end == 10);
        CHECK(g_hooks.freed == 10);
        box.w->kill(box.w->player_handle(0), DamageInfo{});
        CHECK(g_hooks.death == 1);
        CHECK(g_hooks.damage == 1);
        gtest::run(*box.w, 0, cmd(0.0f), 5);
        CHECK(g_hooks.cmd == 10);  // the dead run no commands
    }
    CHECK(unregister_game_system("test_hooks"));
    CHECK(unregister_game_system("aaa_first"));
    CHECK_FALSE(unregister_game_system("test_hooks"));
}
