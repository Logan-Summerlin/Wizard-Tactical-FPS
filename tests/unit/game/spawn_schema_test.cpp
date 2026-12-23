// The entity schema (content/defs/entities.gdf) and the game's spawn table (game/server/gw_spawn.cpp) describe the same
// entities.
#include <doctest.h>

#include <set>
#include <string>

#include "engine/core/entity_schema.h"
#include "engine/core/string_util.h"
#include "game_test_util.h"
#include "test_support.h"

using namespace game;
using gtest::MapBuilder;

namespace {

void load_schema(grim::EntitySchema& schema) {
    const std::string text = grim_test::read_source_text("content/defs/entities.gdf");
    const grim::Status st = schema.parse(text, "content/defs/entities.gdf");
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
    b.spawn(Vec3(-1800, -1800, 40));
    b.entity("info_target_dummy", "origin 1000 1000 40");
    b.entity("light_style_controller", "origin 0 0 0; targetname c");
    f32 x = -1500.0f;
    for (const char* cls : {"func_door", "func_portcullis", "func_plat", "func_breakable"}) {
        b.entity(cls, b.model_box(Vec3(x, 0, 8), Vec3(x + 128, 128, 192)));
        x += 256.0f;
    }
    for (const char* cls : {"trigger_hurt", "trigger_push"}) {
        b.entity(cls, b.model_box(Vec3(x, 0, 0), Vec3(x + 128, 128, 128), grim::gbsp::kContentsTrigger));
        x += 256.0f;
    }
    const auto w = gtest::make_world(b.build("schema_defaults"));
    auto check = [&](const char* cls, const char* key, f32 value) {
        CAPTURE(std::string(cls));
        CAPTURE(std::string(key));
        CHECK(value == schema_default(schema, cls, key));
    };
    const DummyComponent& dummy = *w->dummies().get(gtest::find_entity(*w, "info_target_dummy"));
    check("info_target_dummy", "health", dummy.max_health);
    check("info_target_dummy", "respawn", dummy.respawn_delay);
    const MoverComponent& door = *w->movers().get(gtest::find_entity(*w, "func_door"));
    check("func_door", "speed", door.speed);
    check("func_door", "wait", door.wait);
    check("func_door", "dmg", door.dmg);
    check("func_door", "lip", door.lip);
    check("func_door", "health", door.health);
    const MoverComponent& gate = *w->movers().get(gtest::find_entity(*w, "func_portcullis"));
    check("func_portcullis", "speed", gate.speed);
    check("func_portcullis", "lip", gate.lip);
    const MoverComponent& plat = *w->movers().get(gtest::find_entity(*w, "func_plat"));
    check("func_plat", "speed", plat.speed);
    check("func_plat", "wait", plat.wait);
    const BreakableComponent& crate = *w->breakables().get(gtest::find_entity(*w, "func_breakable"));
    check("func_breakable", "health", crate.health);
    check("func_breakable", "material", static_cast<f32>(crate.material));
    const TriggerComponent& hurt = *w->triggers().get(gtest::find_entity(*w, "trigger_hurt"));
    check("trigger_hurt", "dmg", hurt.dmg);
    check("trigger_hurt", "damagetype", static_cast<f32>(hurt.damage_type));
    check("trigger_push", "speed", w->triggers().get(gtest::find_entity(*w, "trigger_push"))->speed);
    const LightComponent& light = *w->lights().get(gtest::find_entity(*w, "light_style_controller"));
    check("light_style_controller", "style", static_cast<f32>(light.style));
}
