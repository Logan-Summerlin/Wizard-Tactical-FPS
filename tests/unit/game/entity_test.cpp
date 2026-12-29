// The shared data of the simulation: entity handles and the entity table, component pools, config strings, the event
// list, trajectories, items, routes and the buy menu strings.
#include <doctest.h>

#include <cstring>
#include <deque>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "engine/core/rng.h"
#include "game/shared/buy_menu.h"
#include "game/shared/config_strings.h"
#include "game/shared/entity.h"
#include "game/shared/entity_state.h"
#include "game/shared/game_events.h"
#include "game/shared/items.h"
#include "game/shared/route.h"

using namespace game;

TEST_CASE("entities: the table reuses indices last, with a new generation; stale handles are dead") {
    const EntityHandle packed = EntityHandle::make(2047, (1u << 21) - 1);
    CHECK(packed.index() == 2047);
    CHECK(packed.generation() == (1u << 21) - 1);
    CHECK(EntityHandle::from_packed(packed.value) == packed);
    CHECK_FALSE(kNullEntity.valid());

    auto t = std::make_unique<EntityTable>();
    // The world and the player slots are reserved.
    CHECK(t->alloc_reserved(EntityTable::kWorldIndex, EntityType::World).index() == 0);
    CHECK_FALSE(t->alloc_reserved(EntityTable::kWorldIndex, EntityType::World).valid());
    CHECK_FALSE(t->alloc_reserved(EntityTable::kFirstDynamicIndex, EntityType::Info).valid());
    const EntityHandle a = t->alloc(EntityType::Info);
    const EntityHandle b = t->alloc(EntityType::Mover);
    CHECK(a.index() == EntityTable::kFirstDynamicIndex);
    CHECK(b.index() == a.index() + 1);
    CHECK(t->core(a)->type == EntityType::Info);
    CHECK(t->high_water() == b.index() + 1);
    CHECK(t->free(a));
    CHECK(t->core(a) == nullptr);
    CHECK_FALSE(t->free(a));
    CHECK(t->alloc(EntityType::Info).index() == b.index() + 1);
    EntityHandle last;
    while (const EntityHandle h = t->alloc(EntityType::Info)) last = h;
    CHECK(last.index() == a.index());
    CHECK(last.generation() == a.generation() + 1);
    CHECK(t->free_count() == 0);
    CHECK(t->live_count() == kMaxEntities - EntityTable::kFirstDynamicIndex + 1);

    // The generation wraps within 21 bits and never becomes 0.
    bool wrapped = false;
    for (u32 k = 0; k < (1u << 21) + 5; ++k) {
        const EntityHandle prev = last;
        REQUIRE(t->free(last));
        last = t->alloc(EntityType::Info);
        REQUIRE(last.generation() != 0);
        wrapped |= last.generation() < prev.generation();
    }
    CHECK(wrapped);
    // clear() makes allocation sequences reproducible.
    t->clear();
    CHECK(t->live_count() == 0);
    CHECK_FALSE(t->alloc(EntityType::None).valid());
    CHECK(t->alloc(EntityType::Info) == EntityHandle::make(EntityTable::kFirstDynamicIndex, 1));
}

TEST_CASE("entities: component pool add, get, swap-remove") {
    struct Comp {
        int value = 7;
    };
    auto pool = std::make_unique<ComponentPool<Comp, 4>>();
    Comp* a = pool->add(10);
    REQUIRE(a);
    CHECK(a->value == 7);
    pool->add(20)->value = 2;
    pool->add(30)->value = 3;
    CHECK(pool->add(10) == a);
    CHECK(pool->size() == 3);
    pool->remove(10);  // the last moves into its place
    CHECK_FALSE(pool->has(10));
    CHECK(pool->get(30)->value == 3);
    CHECK(pool->get(20)->value == 2);
    CHECK(pool->dense_entity(0) == 30);
    pool->add(40);
    pool->add(50);
    CHECK(pool->full());
    CHECK(pool->add(60) == nullptr);
    CHECK(pool->add(kMaxEntities) == nullptr);
    pool->remove(9999);
    pool->clear();
    CHECK(pool->size() == 0);
}

// Random operations against a model: every live entity with its handle, the free dynamic indices in FIFO order, and the
// component of each entity that has one.
TEST_CASE("entities: the table and a component pool match a simple model under random operations") {
    struct Comp {
        u32 payload = 7;
    };
    constexpr u32 kPool = 64;
    for (const u64 seed : {1ull, 2ull, 3ull}) {
        CAPTURE(seed);
        grim::Rng rng(seed, 11);
        auto t = std::make_unique<EntityTable>();
        auto pool = std::make_unique<ComponentPool<Comp, kPool>>();
        std::map<u32, EntityHandle> live;
        std::map<u32, u32> comps, generation;
        std::deque<u32> free_list;
        for (u32 i = EntityTable::kFirstDynamicIndex; i < kMaxEntities; ++i) free_list.push_back(i);
        std::vector<EntityHandle> issued;  // most become stale
        const auto added = [&](EntityHandle h, u32 index) {
            REQUIRE(h.index() == index);
            REQUIRE(h.generation() == ++generation[index]);
            EntityCore& c = *t->core(h);
            REQUIRE(c.type == EntityType::Info);  // a reused slot starts from the defaults
            REQUIRE(c.flags == 0);
            REQUIRE(c.next_think == 0);
            REQUIRE(c.brush_model == -1);
            REQUIRE_FALSE(c.owner.valid());
            c.flags = 0xFFFF;
            c.next_think = 77;
            c.brush_model = 5;
            c.owner = h;
            live[index] = h;
            issued.push_back(h);
        };
        for (u32 op = 0; op < 30000; ++op) {
            const u32 kind = rng.next_below(100);
            const EntityHandle any =
                issued.empty() ? kNullEntity : issued[rng.next_below(static_cast<u32>(issued.size()))];
            const auto found = live.find(any.index());
            const bool resolves = any.valid() && found != live.end() && found->second == any;
            if (kind < 45) {
                const EntityHandle h = t->alloc(EntityType::Info);
                REQUIRE(h.valid() == !free_list.empty());
                if (!h) continue;
                added(h, free_list.front());
                free_list.pop_front();
            } else if (kind < 50) {  // the world and the player slots, never handed out by alloc
                const u32 index = rng.next_below(EntityTable::kFirstDynamicIndex + 4);
                const bool can = index < EntityTable::kFirstDynamicIndex && !live.contains(index);
                const EntityHandle h = t->alloc_reserved(index, EntityType::Info);
                REQUIRE(h.valid() == can);
                if (h) added(h, index);
            } else if (kind < 80) {
                REQUIRE((t->core(any) != nullptr) == resolves);
                REQUIRE(t->free(any) == resolves);
                if (!resolves) continue;
                live.erase(any.index());
                if (any.index() >= EntityTable::kFirstDynamicIndex) free_list.push_back(any.index());
            } else if (kind < 90) {
                const u32 e = rng.next_below(200);
                Comp* c = pool->add(e);
                REQUIRE((c != nullptr) == (comps.contains(e) || comps.size() < kPool));
                if (!c) continue;
                REQUIRE(c->payload == (comps.contains(e) ? comps[e] : 7u));
                c->payload = comps[e] = op;
            } else {
                const u32 e = rng.next_below(200);
                pool->remove(e);
                comps.erase(e);
            }
            REQUIRE(t->live_count() == live.size());
            REQUIRE(t->free_count() == free_list.size());
            if (op % 64 != 0) continue;
            REQUIRE(pool->size() == comps.size());
            for (u32 i = 0; i < pool->size(); ++i) REQUIRE(comps.at(pool->dense_entity(i)) == pool->dense(i).payload);
            for (u32 e = 0; e < 200; ++e) REQUIRE(pool->has(e) == comps.contains(e));
        }
    }
}

TEST_CASE("config strings: precache order and serials") {
    auto cs = std::make_unique<ConfigStrings>();
    CHECK(cs->model_index("") == 0);
    CHECK(cs->model_index("*1") == 1);
    CHECK(cs->model_index("models/x") == 2);
    CHECK(cs->model_index("*1") == 1);
    CHECK(cs->model_index("MODELS/X") == 2);
    CHECK(cs->find_sound("world/door_move") == 0);
    CHECK(cs->sound_index("world/door_move") == 1);
    CHECK(cs->sound_name(1) == "world/door_move");
    CHECK(cs->get(kCsSounds + 1) == "world/door_move");
    const u32 serial = cs->serial();
    for (int same = 0; same < 2; ++same) {  // an unchanged string gets no new serial
        CHECK(cs->set(kCsMapName, "lab"));
        CHECK(cs->serial() == serial + 1);
        CHECK(cs->modified_serial(kCsMapName) == serial + 1);
    }
    CHECK_FALSE(cs->set(kCsCount, "x"));
    const u64 hash = cs->hash();
    cs->set(kCsLightStyles + 33, "a");
    CHECK(cs->hash() != hash);
    for (u32 i = 0; i < kCsMaxFx + 4; ++i) cs->fx_index("fx" + std::to_string(i));
    CHECK(cs->fx_index("one_more") == 0);  // full
    CHECK(cs->find_fx("fx0") == 1);
}

TEST_CASE("events: a full list drops and counts") {
    auto list = std::make_unique<EventList>();
    for (u32 i = 0; i < kMaxEventsPerTick; ++i) REQUIRE(list->push(GameEventType::Sound, 1));
    CHECK(list->push(GameEventType::Fx, 1) == nullptr);
    CHECK(list->dropped() == 1);
    CHECK(list->count_of(GameEventType::Sound) == kMaxEventsPerTick);
    list->clear();
    CHECK(list->empty());
}

TEST_CASE("trajectories: linear, gravity and stopping") {
    Trajectory t;
    t.type = TrajectoryType::Linear;
    t.start_tick = 10;
    t.base = Vec3(0, 0, 100);
    t.delta = Vec3(640, 0, 0);
    CHECK(trajectory_position(t, 5).x == 0.0f);  // before the start
    CHECK(trajectory_position(t, 74).x == doctest::Approx(640.0f));
    t.type = TrajectoryType::Gravity;
    t.gravity = 800.0f;
    t.delta = Vec3(0, 0, 400);
    CHECK(trajectory_position(t, 42).z == doctest::Approx(200.0f));  // the apex after 0.5 s
    CHECK(trajectory_velocity(t, 42).z == doctest::Approx(0.0f));
    t.type = TrajectoryType::LinearStop;
    t.delta = Vec3(64, 0, 0);
    t.duration = 32;
    CHECK(trajectory_velocity(t, 20).x == 64.0f);
    CHECK(trajectory_position_at(t, 26.0f).x == doctest::Approx(16.0f));
    CHECK(trajectory_position(t, 1000).x == doctest::Approx(32.0f));
    CHECK(trajectory_velocity(t, 1000).x == 0.0f);
}

TEST_CASE("items: the loader reads items.gdf blocks, clamps speeds and refuses syntax errors") {
    auto items = std::make_unique<ItemTable>();
    REQUIRE(items
                ->load_gdf(R"(
item dagger { display_name "Dagger" slot melee side both move_speed 250 droppable false }
item fireball_staff { slot primary move_speed 215 resource { type charges charges 4 } }
item ward_hood { slot equipment ward_points 100 coverage body_and_head }
minion skeleton { move_speed 230 }
item broken_speed { slot primary move_speed 99999 }
)",
                           "items.gdf")
                .ok());
    CHECK(items->count() == 4);
    CHECK(items->find_id("dagger") == 0);
    CHECK(items->at(0).slot == ItemSlot::Melee);
    CHECK_FALSE(items->at(0).droppable);
    CHECK(items->find("fireball_staff")->move_speed == 215.0f);
    CHECK(items->find("ward_hood")->ward_hood);
    CHECK(items->find("ward_hood")->ward_points == 100.0f);
    CHECK(items->find("skeleton") == nullptr);
    CHECK(items->find("broken_speed")->move_speed == 250.0f);  // out of range: the default
    REQUIRE(items->gdf_node(1));
    CHECK(items->gdf_node(1)->find("resource") != nullptr);
    u16 loadout[kMaxInventory];
    REQUIRE(sandbox_loadout(*items, loadout, kMaxInventory) == 2);
    CHECK(loadout[0] == 1);
    CHECK(loadout[1] == 0);
    const u64 hash = items->sim_hash();
    items->load_builtin();
    CHECK(items->sim_hash() != hash);
    CHECK(items->find("stormcaller_staff")->move_speed == 221.0f);
    CHECK_FALSE(items->load_gdf("item { ", "bad.gdf").ok());
    CHECK(items->count() == 0);
}

TEST_CASE("routes: the parser reads points and flags and refuses bad ones") {
    auto set = std::make_unique<RouteSet>();
    REQUIRE(set->parse("route bhop { loop true item dagger\n point 0 0 0\n point 100 0 0 64 run jump\n"
                       " point 200 0 -16 32 crouch walk precise\n}\nroute other {\n point 1 2 3\n point 4 5 6\n}\n",
                       "test.route.gdf")
                .ok());
    CHECK(set->count() == 2);
    const Route* r = set->find("BHOP");
    REQUIRE(r);
    CHECK(r->loop);
    CHECK(r->item == "dagger");
    REQUIRE(r->count == 3);
    CHECK(r->points[0].radius == kRouteDefaultRadius);
    CHECK(r->points[1].radius == 64.0f);
    CHECK(r->points[1].flags == (kRouteRun | kRouteJump));
    CHECK(r->points[2].flags == (kRouteCrouch | kRouteWalk | kRoutePrecise));
    CHECK(r->points[2].pos.z == -16.0f);
    const std::string good = "route x {\n point 1 2 3\n point 1 1 1\n}\n";
    for (const std::string& bad : {std::string("route x { point 1 2 }"),                         // no z
                                   std::string("route x {\n point 1 2 3\n point 1 2 3 fly\n}"),  // unknown flag
                                   std::string("route x {\n point 1 2 3\n}"),                    // one point
                                   std::string("route x {\n point 1 2 3 1\n point 1 1 1\n}"),    // radius < 4
                                   good + good}) {                                               // the name twice
        CAPTURE(std::string(bad));
        CHECK_FALSE(set->parse(bad, "bad.route.gdf").ok());
    }
}

TEST_CASE("buy menu: the server's menu travels by item id in the config strings; bad strings are refused") {
    ItemTable items;
    items.load_builtin();
    ConfigStrings cs;
    for (u32 i = 0; i < items.count(); ++i) cs.set(kCsItems + i + 1, items.at(i).name.view());
    BuyMenu menu;
    menu.count = 2;
    menu.categories[0].name.assign("primary");
    menu.categories[0].count = 3;
    menu.categories[0].items[0].assign("stormcaller_staff");
    menu.categories[0].items[1].assign("not_an_item");  // left out, with a warning
    menu.categories[0].items[2].assign("fireball_staff");
    menu.categories[1].name.assign("secondary");
    menu.categories[1].count = 1;
    menu.categories[1].items[0].assign("hex_wand");
    buy_menu_write(&menu, items, cs);
    CHECK(cs.get(kCsBuyMenu + 1) == "secondary " + std::to_string(items.find_id("hex_wand") + 1));
    CHECK(cs.get(kCsBuyMenu + 2).empty());
    BuyMenu got;
    REQUIRE(buy_menu_decode(cs, &got));
    REQUIRE(got.count == 2);
    CHECK(got.categories[0].name.view() == "primary");
    REQUIRE(got.categories[0].count == 2);
    CHECK(got.categories[0].items[0].view() == "stormcaller_staff");
    CHECK(got.categories[0].items[1].view() == "fireball_staff");
    CHECK(got.categories[1].items[0].view() == "hex_wand");
    buy_menu_write(nullptr, items, cs);  // no menu (not Sunder)
    REQUIRE(buy_menu_decode(cs, &got));
    CHECK(got.count == 0);

    cs.set(kCsBuyMenu, "secondary 1");
    for (const char* bad : {"primary x", "primary 0", "primary 63", "Prim@ry 1", "primary -1", "primary 1.5",
                            "primary 1 1 1 1 1 1 1 1 1 1 1"}) {
        CAPTURE(std::string(bad));
        cs.set(kCsBuyMenu + 1, bad);
        got.count = 77;
        CHECK_FALSE(buy_menu_decode(cs, &got));
        CHECK(got.count == 77);
    }
}
