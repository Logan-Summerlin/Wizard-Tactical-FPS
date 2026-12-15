// Entities: handles, the table (alloc/free/generations/FIFO reuse), component
// pools, config strings, event lists, items and routes.
#include <doctest.h>

#include <cstring>
#include <memory>
#include <string>

#include "game/shared/config_strings.h"
#include "game/shared/entity.h"
#include "game/shared/entity_state.h"
#include "game/shared/game_events.h"
#include "game/shared/items.h"
#include "game/shared/route.h"

using namespace game;

TEST_CASE("game: EntityHandle packs index:11 generation:21") {
    const EntityHandle h = EntityHandle::make(2047, (1u << 21) - 1);
    CHECK(h.index() == 2047);
    CHECK(h.generation() == (1u << 21) - 1);
    CHECK(h.valid());
    CHECK_FALSE(kNullEntity.valid());
    CHECK(EntityHandle::from_packed(h.value) == h);
    CHECK(sizeof(EntityHandle) == 4);
}

TEST_CASE("game: entity table alloc, free, generations and FIFO reuse") {
    auto t = std::make_unique<EntityTable>();
    CHECK(t->live_count() == 0);
    // Reserved indices: world and player slots.
    const EntityHandle world = t->alloc_reserved(EntityTable::kWorldIndex, EntityType::World);
    REQUIRE(world.valid());
    CHECK(world.index() == 0);
    CHECK_FALSE(t->alloc_reserved(EntityTable::kWorldIndex, EntityType::World).valid());        // taken
    CHECK_FALSE(t->alloc_reserved(EntityTable::kFirstDynamicIndex, EntityType::Info).valid());  // not reserved
    const EntityHandle p0 = t->alloc_reserved(EntityTable::kFirstPlayerIndex, EntityType::Player);
    CHECK(p0.index() == 1);

    // Dynamic indices start after the player slots, ascending.
    const EntityHandle a = t->alloc(EntityType::Info);
    const EntityHandle b = t->alloc(EntityType::Mover);
    CHECK(a.index() == EntityTable::kFirstDynamicIndex);
    CHECK(b.index() == EntityTable::kFirstDynamicIndex + 1);
    CHECK(t->core(a)->type == EntityType::Info);
    CHECK(t->high_water() == b.index() + 1);

    // Free bumps the generation: the old handle goes stale.
    const u32 gen = a.generation();
    CHECK(t->free(a));
    CHECK(t->core(a) == nullptr);
    CHECK_FALSE(t->free(a));  // double free is ignored
    // FIFO: the freed index is reused only after every other free index.
    const EntityHandle c = t->alloc(EntityType::Info);
    CHECK(c.index() != a.index());
    CHECK(c.index() == b.index() + 1);
    // Exhaust the table; the freed slot comes back last with a new generation.
    EntityHandle last;
    u32 allocated = 0;
    for (;;) {
        const EntityHandle h = t->alloc(EntityType::Info);
        if (!h) break;
        last = h;
        ++allocated;
    }
    CHECK(allocated == kMaxEntities - EntityTable::kFirstDynamicIndex - 2);  // b and c were live
    CHECK(last.index() == a.index());
    CHECK(last.generation() == gen + 1);
    CHECK(t->free_count() == 0);
    CHECK(t->live_count() == kMaxEntities - (EntityTable::kFirstDynamicIndex - 2));  // 31 player slots unused
    CHECK_FALSE(t->alloc(EntityType::Info).valid());                                 // full
    // Invalid types are refused.
    t->clear();
    CHECK_FALSE(t->alloc(EntityType::None).valid());
    CHECK(t->live_count() == 0);
    // clear() resets generations: allocation sequences are reproducible.
    const EntityHandle again = t->alloc(EntityType::Info);
    CHECK(again.index() == EntityTable::kFirstDynamicIndex);
    CHECK(again.generation() == 1);
}

TEST_CASE("game: generation wraps within 21 bits and never becomes 0") {
    auto t = std::make_unique<EntityTable>();
    // Force many frees of the same index by keeping the free list length 1.
    for (u32 i = EntityTable::kFirstDynamicIndex; i < kMaxEntities - 1; ++i)
        REQUIRE(t->alloc(EntityType::Info).valid());
    EntityHandle h = t->alloc(EntityType::Info);
    REQUIRE(h.valid());
    const u32 first_gen = h.generation();
    u32 failures = 0;
    bool wrapped = false;
    for (u32 k = 0; k < (1u << 21) + 5; ++k) {
        failures += t->free(h) ? 0u : 1u;
        const u32 prev = h.generation();
        h = t->alloc(EntityType::Info);
        failures += (h.valid() && h.generation() != 0) ? 0u : 1u;
        wrapped |= h.generation() < prev;
    }
    CHECK(failures == 0);
    CHECK(wrapped);
    CHECK(h.generation() != first_gen);
}

TEST_CASE("game: component pool add, get, swap-remove") {
    struct Comp {
        int value = 7;
    };
    auto pool = std::make_unique<ComponentPool<Comp, 4>>();
    CHECK(pool->size() == 0);
    Comp* a = pool->add(10);
    REQUIRE(a);
    CHECK(a->value == 7);
    a->value = 1;
    pool->add(20)->value = 2;
    pool->add(30)->value = 3;
    CHECK(pool->add(10) == a);  // existing
    CHECK(pool->size() == 3);
    pool->remove(10);  // last (30) moves into slot 0
    CHECK_FALSE(pool->has(10));
    CHECK(pool->get(30)->value == 3);
    CHECK(pool->get(20)->value == 2);
    CHECK(pool->dense_entity(0) == 30);
    pool->add(40);
    pool->add(50);
    CHECK(pool->full());
    CHECK(pool->add(60) == nullptr);
    CHECK(pool->add(kMaxEntities) == nullptr);
    pool->remove(9999);  // ignored
    pool->clear();
    CHECK(pool->size() == 0);
    CHECK(pool->get(20) == nullptr);
}

TEST_CASE("game: config strings precache order and serials") {
    auto cs = std::make_unique<ConfigStrings>();
    CHECK(cs->model_index("") == 0);
    const u16 a = cs->model_index("*1");
    const u16 b = cs->model_index("models/x");
    CHECK(a == 1);
    CHECK(b == 2);
    CHECK(cs->model_index("*1") == 1);        // find
    CHECK(cs->model_index("MODELS/X") == 2);  // case-insensitive
    CHECK(cs->find_sound("world/door_move") == 0);
    CHECK(cs->sound_index("world/door_move") == 1);
    CHECK(cs->sound_name(1) == "world/door_move");
    CHECK(cs->get(kCsSounds + 1) == "world/door_move");
    const u32 serial = cs->serial();
    CHECK(cs->set(kCsMapName, "lab"));
    CHECK(cs->serial() == serial + 1);
    CHECK(cs->modified_serial(kCsMapName) == serial + 1);
    CHECK(cs->set(kCsMapName, "lab"));  // unchanged: no new serial
    CHECK(cs->serial() == serial + 1);
    CHECK_FALSE(cs->set(kCsCount, "x"));
    const u64 h1 = cs->hash();
    cs->set(kCsLightStyles + 33, "a");
    CHECK(cs->hash() != h1);
    // A full range refuses further names.
    for (u32 i = 0; i < kCsMaxFx + 4; ++i) cs->fx_index("fx" + std::to_string(i));
    CHECK(cs->fx_index("one_more") == 0);
    CHECK(cs->find_fx("fx0") == 1);
}

TEST_CASE("game: event list capacity and counting") {
    auto list = std::make_unique<EventList>();
    for (u32 i = 0; i < kMaxEventsPerTick; ++i) REQUIRE(list->push(GameEventType::Sound, 1));
    CHECK(list->push(GameEventType::Fx, 1) == nullptr);
    CHECK(list->dropped() == 1);
    CHECK(list->count_of(GameEventType::Sound) == kMaxEventsPerTick);
    list->clear();
    CHECK(list->empty());
    CHECK(std::strcmp(game_event_name(GameEventType::DamageTaken), "damage_taken") == 0);
}

TEST_CASE("game: trajectories") {
    Trajectory t;
    t.type = TrajectoryType::Linear;
    t.start_tick = 10;
    t.base = Vec3(0, 0, 100);
    t.delta = Vec3(640, 0, 0);
    CHECK(trajectory_position(t, 10).x == 0.0f);
    CHECK(trajectory_position(t, 74).x == doctest::Approx(640.0f));
    CHECK(trajectory_position(t, 5).x == 0.0f);  // before the start
    t.type = TrajectoryType::Gravity;
    t.gravity = 800.0f;
    t.delta = Vec3(0, 0, 400);
    // apex at t = 0.5 s (32 ticks): 400*0.5 - 400*0.25 = 100
    CHECK(trajectory_position(t, 42).z == doctest::Approx(200.0f));
    CHECK(trajectory_velocity(t, 42).z == doctest::Approx(0.0f));
    t.type = TrajectoryType::LinearStop;
    t.delta = Vec3(64, 0, 0);
    t.duration = 32;
    CHECK(trajectory_position(t, 1000).x == doctest::Approx(32.0f));
    CHECK(trajectory_velocity(t, 1000).x == 0.0f);
    CHECK(trajectory_velocity(t, 20).x == 64.0f);
    CHECK(trajectory_position_at(t, 26.0f).x == doctest::Approx(16.0f));
}

TEST_CASE("game: items.gdf loader") {
    const char* text = R"(
item dagger {
    display_name "Dagger"
    slot melee
    side both
    move_speed 250
    droppable false
}
item fireball_staff {
    slot primary
    move_speed 215
    resource { type charges   charges 4 }
}
item ward_hood { slot equipment  ward_points 100  coverage body_and_head }
minion skeleton { move_speed 230 }
item broken_speed { slot primary  move_speed 99999 }
)";
    auto items = std::make_unique<ItemTable>();
    REQUIRE(items->load_gdf(text, "items.gdf").ok());
    CHECK(items->count() == 4);
    CHECK(items->find_id("dagger") == 0);
    CHECK(items->at(0).slot == ItemSlot::Melee);
    CHECK_FALSE(items->at(0).droppable);
    CHECK(items->find("fireball_staff")->move_speed == 215.0f);
    CHECK(items->find("ward_hood")->ward_hood);
    CHECK(items->find("ward_hood")->ward_points == 100.0f);
    CHECK(items->find("skeleton") == nullptr);
    CHECK(items->find("broken_speed")->move_speed == 250.0f);  // out of range -> default
    CHECK(items->gdf_node(1) != nullptr);
    CHECK(items->gdf_node(1)->find("resource") != nullptr);
    u16 loadout[kMaxInventory];
    const u32 n = sandbox_loadout(*items, loadout, kMaxInventory);
    CHECK(n == 2);  // fireball_staff, dagger (no hex_wand / stormcaller in this table)
    CHECK(loadout[0] == 1);
    CHECK(loadout[1] == 0);
    const u64 h = items->sim_hash();
    items->load_builtin();
    CHECK(items->sim_hash() != h);
    CHECK(items->find("stormcaller_staff")->move_speed == 221.0f);
    CHECK_FALSE(items->load_gdf("item { ", "bad.gdf").ok());
    CHECK(items->count() == 0);
}

TEST_CASE("game: route.gdf parser") {
    const char* text = R"(
route bhop {
    description "test"
    loop true
    item dagger
    point 0 0 0
    point 100 0 0 64 run jump
    point 200 0 -16 32 crouch walk precise
}
route other {
    point 1 2 3
    point 4 5 6
}
)";
    auto set = std::make_unique<RouteSet>();
    REQUIRE(set->parse(text, "test.route.gdf").ok());
    CHECK(set->count() == 2);
    const Route* r = set->find("BHOP");
    REQUIRE(r);
    CHECK(r->loop);
    CHECK(r->item == "dagger");
    CHECK(r->count == 3);
    CHECK(r->points[0].radius == kRouteDefaultRadius);
    CHECK(r->points[1].radius == 64.0f);
    CHECK(r->points[1].flags == (kRouteRun | kRouteJump));
    CHECK(r->points[2].flags == (kRouteCrouch | kRouteWalk | kRoutePrecise));
    CHECK(r->points[2].pos.z == -16.0f);
    CHECK_FALSE(set->parse("route x { point 1 2 }", "a").ok());                       // missing z
    CHECK_FALSE(set->parse("route x { point 1 2 3 \n point 1 2 3 fly }", "b").ok());  // unknown flag
    CHECK_FALSE(set->parse("route x {\n point 1 2 3\n}", "c").ok());                  // one point
    CHECK_FALSE(set->parse("route x {\n point 1 2 3 1\n point 1 1 1\n}", "d").ok());  // radius < 4
    CHECK_FALSE(
        set->parse("route x {\n point 1 2 3\n point 1 1 1\n}\nroute x {\n point 1 2 3\n point 1 1 1\n}", "e").ok());
}

TEST_CASE("game: state structs are flat PODs") {
    CHECK(sizeof(EntityState) == 120);
    CHECK(sizeof(PlayerState) == 320);
    CHECK(sizeof(GameEvent) == 64);
    CHECK(std::is_trivially_copyable_v<EntityState>);
    CHECK(std::is_trivially_copyable_v<PlayerState>);
}
