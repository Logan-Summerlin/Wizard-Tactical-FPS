// The entity schema (content/defs/entities.gdf) and the game's spawn table
// (game/server/gw_spawn.cpp) describe the same entities (ADR-0016):
//   * the schema declares exactly the classes the spawner handles;
//   * where the spawner has a fallback for a missing key, it equals the
//     schema default (the value the editor shows and writes).
#include <doctest.h>

#include <fstream>
#include <set>
#include <sstream>
#include <string>

#include "engine/core/entity_schema.h"
#include "engine/core/string_util.h"
#include "tests/unit/game/game_test_util.h"

using namespace game;
using gtest::MapBuilder;

namespace {

void load_schema(grim::EntitySchema& schema) {
    std::ifstream in(GRIM_SOURCE_DIR "/content/defs/entities.gdf", std::ios::binary);
    REQUIRE(in.good());
    std::stringstream ss;
    ss << in.rdbuf();
    const grim::Status st = schema.parse(ss.str(), "content/defs/entities.gdf");
    REQUIRE_MESSAGE(st.ok(), (st ? "" : st.error().message));
}

// Schema default of `cls`.`key` as a number.
f32 schema_default(const grim::EntitySchema& schema, const char* cls, const char* key) {
    const grim::SchemaClass* c = schema.find_class(cls);
    REQUIRE_MESSAGE(c, cls);
    const grim::SchemaField* f = schema.find_field(*c, key);
    REQUIRE_MESSAGE(f, key);
    REQUIRE_MESSAGE(f->has_default, key);
    f32 v = 0.0f;
    REQUIRE_MESSAGE(grim::parse_f32(f->default_value, &v), key);
    return v;
}

// The component of the first live entity of class `cls`.
template <typename Pool>
const auto* component_of(const GameWorld& w, const Pool& pool, const char* cls) {
    for (u32 i = 0; i < w.entities().high_water(); ++i) {
        if (w.entities().live(i) && std::string(w.entities().at(i).classname) == cls) return pool.get(i);
    }
    return static_cast<decltype(pool.get(0))>(nullptr);
}

}  // namespace

TEST_CASE("spawn schema: the schema declares exactly the classes the game spawns") {
    grim::EntitySchema schema(grim::MemTag::Temp);
    load_schema(schema);

    std::set<std::string> spawned;
    for (u32 i = 0; i < spawn_class_count(); ++i) {
        const std::string_view name = spawn_class_name(i);
        CAPTURE(std::string(name));
        CHECK(spawned.insert(std::string(name)).second);  // no duplicates in the table
        const grim::SchemaClass* c = schema.find_class(name);
        REQUIRE_MESSAGE(c, "the game spawns a class the schema does not declare");
        CHECK(c->kind != grim::SchemaClassKind::Base);
    }
    CHECK(spawn_class_name(spawn_class_count()).empty());

    for (const grim::SchemaClass& c : schema.classes()) {
        if (c.kind == grim::SchemaClassKind::Base) continue;
        CAPTURE(std::string(c.name));
        const bool world_variant = c.name.substr(0, kSpawnWorldPrefix.size()) == kSpawnWorldPrefix;
        CHECK_MESSAGE((spawned.count(std::string(c.name)) == 1 || world_variant),
                      "the schema declares a class the game does not spawn");
    }
}

TEST_CASE("spawn schema: the spawner's fallbacks equal the schema defaults") {
    grim::EntitySchema schema(grim::MemTag::Temp);
    load_schema(schema);

    // One of each entity with every defaulted key left out.
    MapBuilder b;
    b.room(Vec3(-2048, -2048, 0), Vec3(2048, 2048, 512));
    const u32 door = b.model_box(Vec3(0, 1000, 0), Vec3(128, 1016, 128));
    const u32 gate = b.model_box(Vec3(-1000, -100, 0), Vec3(-984, 100, 128));
    const u32 plat = b.model_box(Vec3(-600, 0, 8), Vec3(-472, 128, 192));
    const u32 brk = b.model_box(Vec3(1200, -100, 0), Vec3(1232, 100, 128));
    const u32 hurt = b.model_box(Vec3(600, -200, 0), Vec3(800, 0, 128), grim::gbsp::kContentsTrigger);
    const u32 push = b.model_box(Vec3(600, 400, 0), Vec3(800, 600, 64), grim::gbsp::kContentsTrigger);
    using K = MapBuilder;
    b.entity(K::kv("classname", "info_player_start") + K::kv("origin", "-1800 -1800 40"));
    b.entity(K::kv("classname", "info_target_dummy") + K::kv("origin", "1000 1000 40"));
    b.entity(K::kv("classname", "func_door") + K::kv("model", K::model(door)));
    b.entity(K::kv("classname", "func_portcullis") + K::kv("model", K::model(gate)));
    b.entity(K::kv("classname", "func_plat") + K::kv("model", K::model(plat)));
    b.entity(K::kv("classname", "func_breakable") + K::kv("model", K::model(brk)));
    b.entity(K::kv("classname", "trigger_hurt") + K::kv("model", K::model(hurt)));
    b.entity(K::kv("classname", "trigger_push") + K::kv("model", K::model(push)));
    b.entity(K::kv("classname", "light_style_controller") + K::kv("origin", "0 0 0") + K::kv("targetname", "c"));
    const auto w = gtest::make_world(b.build("schema_defaults"));

    const DummyComponent* d = component_of(*w, w->dummies(), "info_target_dummy");
    REQUIRE(d);
    CHECK(d->max_health == schema_default(schema, "info_target_dummy", "health"));
    CHECK(d->respawn_delay == schema_default(schema, "info_target_dummy", "respawn"));

    const MoverComponent* m = component_of(*w, w->movers(), "func_door");
    REQUIRE(m);
    CHECK(m->speed == schema_default(schema, "func_door", "speed"));
    CHECK(m->wait == schema_default(schema, "func_door", "wait"));
    CHECK(m->dmg == schema_default(schema, "func_door", "dmg"));
    CHECK(m->lip == schema_default(schema, "func_door", "lip"));
    CHECK(m->health == schema_default(schema, "func_door", "health"));

    const MoverComponent* g = component_of(*w, w->movers(), "func_portcullis");
    REQUIRE(g);
    CHECK(g->speed == schema_default(schema, "func_portcullis", "speed"));
    CHECK(g->lip == schema_default(schema, "func_portcullis", "lip"));

    const MoverComponent* p = component_of(*w, w->movers(), "func_plat");
    REQUIRE(p);
    CHECK(p->speed == schema_default(schema, "func_plat", "speed"));
    CHECK(p->wait == schema_default(schema, "func_plat", "wait"));

    const BreakableComponent* br = component_of(*w, w->breakables(), "func_breakable");
    REQUIRE(br);
    CHECK(br->health == schema_default(schema, "func_breakable", "health"));
    CHECK(static_cast<f32>(br->material) == schema_default(schema, "func_breakable", "material"));

    const TriggerComponent* th = component_of(*w, w->triggers(), "trigger_hurt");
    REQUIRE(th);
    CHECK(th->dmg == schema_default(schema, "trigger_hurt", "dmg"));
    CHECK(static_cast<f32>(th->damage_type) == schema_default(schema, "trigger_hurt", "damagetype"));

    const TriggerComponent* tp = component_of(*w, w->triggers(), "trigger_push");
    REQUIRE(tp);
    CHECK(tp->speed == schema_default(schema, "trigger_push", "speed"));

    const LightComponent* lc = component_of(*w, w->lights(), "light_style_controller");
    REQUIRE(lc);
    CHECK(static_cast<f32>(lc->style) == schema_default(schema, "light_style_controller", "style"));
}
