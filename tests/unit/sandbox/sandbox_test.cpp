// The sandbox example project (examples/sandbox): a game built on the engine alone. Its schema and spawn table agree,
// its map source passes its schema, and its rules play a level to the end deterministically.
#include <doctest.h>

#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "engine/bsp/gbsp_writer.h"
#include "engine/collision/collision_builder.h"
#include "engine/core/entity_schema.h"
#include "engine/core/project.h"
#include "examples/sandbox/code/sandbox_world.h"
#include "test_support.h"

using sandbox::SandboxWorld;
using sandbox::Vec3;

namespace {

struct Schema : grim::EntitySchema {
    Schema() : grim::EntitySchema(grim::MemTag::Temp) {
        const grim::Status st =
            parse(grim_test::read_source_text("examples/sandbox/content/defs/entities.gdf"), "entities.gdf");
        REQUIRE_MESSAGE(st.ok(), (st ? "" : st.error().message));
    }
};

// Loads a walled room with a pillar at the centre (the layout of coin_room.map) and the given entities.
grim::Status load(SandboxWorld& world, const std::string& entities, grim::u32 tick_rate = 64) {
    const Schema schema;
    grim::CollisionBuilder col;
    col.add_box(Vec3(-544, -544, -32), Vec3(544, 544, 0));    // floor
    col.add_box(Vec3(-544, -544, 256), Vec3(544, 544, 288));  // ceiling
    col.add_box(Vec3(-544, -544, 0), Vec3(-512, 544, 256));
    col.add_box(Vec3(512, -544, 0), Vec3(544, 544, 256));
    col.add_box(Vec3(-512, -544, 0), Vec3(512, -512, 256));
    col.add_box(Vec3(-512, 512, 0), Vec3(512, 544, 256));
    col.add_box(Vec3(-64, -64, 0), Vec3(64, 64, 128));  // pillar
    grim::GbspWriter w;
    w.set_source("coin_room", 0x5A4D);
    w.set_entities(entities);
    w.set_planes(col.planes());
    w.set_brushes(col.brushes());
    w.set_brush_sides(col.sides());
    w.set_models(col.models());
    grim::Array<grim::u8> out(grim::MemTag::Tools);
    REQUIRE(w.write(out).ok());
    return world.load(std::span<const grim::u8>(out.data(), out.size()), schema, "coin_room", tick_rate);
}

// The entity text of coin_room.map (comments and brushes dropped).
std::string coin_room_entities() {
    std::istringstream in(grim_test::read_source_text("examples/sandbox/content/maps/coin_room.map"));
    std::string out;
    int depth = 0;
    for (std::string line; std::getline(in, line);) {
        if (line.starts_with("//")) continue;
        depth += line == "{" ? 1 : 0;
        if (depth == 1) out += line + "\n";
        depth -= line == "}" ? 1 : 0;
    }
    return out;
}

}  // namespace

TEST_CASE("sandbox: manifest and schema are valid, and the schema matches the spawn table") {
    const grim::Result<grim::ProjectManifest> m =
        grim::project_manifest_parse(grim_test::read_source_text("examples/sandbox/content/game.gdf"), "game.gdf");
    REQUIRE_MESSAGE(m.ok(), (m ? "" : m.error().message));
    grim::ProjectHost host;
    host.expected_id = "sandbox";
    CHECK(grim::project_manifest_check_host(*m, host).ok());
    CHECK(m->start_map.view() == "coin_room");

    std::set<std::string> table, declared;
    for (grim::u32 i = 0; i < SandboxWorld::spawn_class_count(); ++i) {
        table.insert(std::string(SandboxWorld::spawn_class_name(i)));
    }
    CHECK(SandboxWorld::spawn_class_name(SandboxWorld::spawn_class_count()).empty());
    const Schema schema;
    for (const grim::SchemaClass& c : schema.classes()) {
        if (c.kind != grim::SchemaClassKind::Base) declared.insert(std::string(c.name));
    }
    CHECK(table == declared);
}

TEST_CASE("sandbox: the runner collects every coin of coin_room, around the pillar") {
    SandboxWorld w;
    const grim::Status st = load(w, coin_room_entities());
    REQUIRE_MESSAGE(st.ok(), (st ? "" : st.error().message));
    CHECK(w.title() == "Coin room");
    CHECK(w.coin_count() == 4);
    CHECK(w.coins_left() == 4);

    for (int i = 0; i < 32; ++i) w.tick();  // it spawns 8 units up and lands on the floor first
    CHECK(w.on_ground());
    CHECK(w.runner_origin().z == doctest::Approx(24.0).epsilon(0.01));

    // The first coin is behind the pillar: the runner slides around the box and never enters it.
    bool inside_pillar = false;
    while (!w.finished() && w.tick_count() < 64 * 60) {
        w.tick();
        const Vec3 o = w.runner_origin();
        inside_pillar = inside_pillar || (o.x > -64 - 16 + 0.5f && o.x < 64 + 16 - 0.5f && o.y > -64 - 16 + 0.5f &&
                                          o.y < 64 + 16 - 0.5f && o.z < 128 + 24);
    }
    CHECK_FALSE(inside_pillar);
    REQUIRE(w.finished());
    CHECK(w.score() == 5 + 1 + 1 + 3);
    CHECK(w.tick_count() < 64 * 20);  // about 2600 units at 240 u/s
    for (grim::u32 i = 0; i < w.coin_count(); ++i) CHECK(w.coin(i).taken);

    const grim::u64 h = w.state_hash();
    w.tick();
    CHECK(w.state_hash() == h);  // finished worlds stand still
}

TEST_CASE("sandbox: deterministic, and the tick rate comes from the manifest") {
    SandboxWorld a, b, slow;
    REQUIRE(load(a, coin_room_entities()).ok());
    REQUIRE(load(b, coin_room_entities()).ok());
    for (int i = 0; i < 600; ++i) {
        a.tick();
        b.tick();
        REQUIRE(a.state_hash() == b.state_hash());
    }
    REQUIRE(load(a, coin_room_entities()).ok());  // reloading resets everything
    CHECK(a.tick_count() == 0);
    CHECK(a.score() == 0);

    // At 32 Hz the same level needs about half the ticks.
    REQUIRE(load(slow, coin_room_entities(), 32).ok());
    while (!slow.finished() && slow.tick_count() < 32 * 60) slow.tick();
    while (!b.finished()) b.tick();
    CHECK(slow.finished());
    CHECK(slow.tick_count() < b.tick_count() * 6 / 10);
    CHECK(slow.tick_count() > b.tick_count() * 4 / 10);
}

TEST_CASE("sandbox: maps that fail the schema or lack a start are refused") {
    SandboxWorld w;
    const std::string world = "{\n\"classname\" \"worldspawn\"\n}\n";
    const std::string start = "{\n\"classname\" \"info_player_start\"\n\"origin\" \"200 0 32\"\n}\n";
    const auto error_of = [&](const std::string& entities) {
        const grim::Status st = load(w, entities);
        return st.ok() ? std::string() : std::string(st.error().message);
    };
    // An entity of SPELLSTRIKE is not part of the sandbox's entity set.
    const std::string foreign =
        error_of(world + start + "{\n\"classname\" \"info_target_dummy\"\n\"origin\" \"0 0 40\"\n}\n");
    CHECK(foreign.find("info_target_dummy") != std::string::npos);
    CHECK(foreign.find("unknown entity class") != std::string::npos);
    CHECK(error_of(world + start + "{\n\"classname\" \"item_coin\"\n\"origin\" \"0 0 24\"\n\"value\" \"lots\"\n}\n")
              .find("value: expects an integer") != std::string::npos);
    const grim::Status no_start = load(w, world + "{\n\"classname\" \"item_coin\"\n\"origin\" \"0 0 24\"\n}\n");
    REQUIRE_FALSE(no_start.ok());
    CHECK(no_start.code() == grim::ErrorCode::NotFound);

    // An out-of-range value is a warning: the map loads, the value is clamped.
    REQUIRE(error_of(world + start + "{\n\"classname\" \"item_coin\"\n\"origin\" \"-200 0 24\"\n\"value\" \"500\"\n}\n")
                .empty());
    CHECK(w.coin(0).value == 100);
    while (!w.finished() && w.tick_count() < 64 * 10) w.tick();
    CHECK(w.score() == 100);
}
