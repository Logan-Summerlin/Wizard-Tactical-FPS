// The sandbox example project (examples/sandbox, ADR-0016): a game built on
// the engine alone. Its schema and spawn table agree, its map source passes
// its schema, and its rules play a level to the end deterministically.
#include <doctest.h>

#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "engine/bsp/gbsp_writer.h"
#include "engine/collision/collision_builder.h"
#include "engine/core/entity_schema.h"
#include "engine/core/project.h"
#include "examples/sandbox/code/sandbox_world.h"

using sandbox::SandboxWorld;
using sandbox::Vec3;

namespace {

std::string read(const char* rel) {
    std::ifstream in(std::string(GRIM_SOURCE_DIR) + "/" + rel, std::ios::binary);
    REQUIRE_MESSAGE(in.good(), rel);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

void load_schema(grim::EntitySchema& schema) {
    const grim::Status st = schema.parse(read("examples/sandbox/content/defs/entities.gdf"), "entities.gdf");
    REQUIRE_MESSAGE(st.ok(), (st ? "" : st.error().message));
}

// A walled room with a pillar at the centre (the layout of coin_room.map),
// built in memory, and the given entity text.
std::vector<grim::u8> build_map(const std::string& entities) {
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
    return std::vector<grim::u8>(out.data(), out.data() + out.size());
}

// The entity text of coin_room.map (brushes dropped).
std::string coin_room_entities() {
    const std::string map = read("examples/sandbox/content/maps/coin_room.map");
    std::string out;
    std::istringstream in(map);
    std::string line;
    int depth = 0;
    while (std::getline(in, line)) {
        if (line.starts_with("//")) continue;
        if (line == "{") {
            if (++depth == 1) out += "{\n";
        } else if (line == "}") {
            if (depth-- == 1) out += "}\n";
        } else if (depth == 1) {
            out += line + "\n";
        }
    }
    return out;
}

std::span<const grim::u8> span(const std::vector<grim::u8>& v) { return std::span<const grim::u8>(v.data(), v.size()); }

}  // namespace

TEST_CASE("sandbox: manifest and schema are valid, and the schema matches the spawn table") {
    const grim::Result<grim::ProjectManifest> m =
        grim::project_manifest_parse(read("examples/sandbox/content/game.gdf"), "game.gdf");
    REQUIRE_MESSAGE(m.ok(), (m ? "" : m.error().message));
    grim::ProjectHost host;
    host.expected_id = "sandbox";
    CHECK(grim::project_manifest_check_host(*m, host).ok());
    CHECK(m->start_map.view() == "coin_room");

    grim::EntitySchema schema(grim::MemTag::Temp);
    load_schema(schema);
    std::set<std::string> table;
    for (grim::u32 i = 0; i < SandboxWorld::spawn_class_count(); ++i) {
        const std::string name(SandboxWorld::spawn_class_name(i));
        table.insert(name);
        CHECK_MESSAGE(schema.find_class(name), name);
    }
    CHECK(SandboxWorld::spawn_class_name(SandboxWorld::spawn_class_count()).empty());
    for (const grim::SchemaClass& c : schema.classes()) {
        if (c.kind != grim::SchemaClassKind::Base) CHECK_MESSAGE(table.count(std::string(c.name)) == 1, c.name);
    }
}

TEST_CASE("sandbox: the runner collects every coin of coin_room, around the pillar") {
    grim::EntitySchema schema(grim::MemTag::Temp);
    load_schema(schema);
    const std::vector<grim::u8> bytes = build_map(coin_room_entities());
    SandboxWorld w;
    const grim::Status st = w.load(span(bytes), schema, "coin_room");
    REQUIRE_MESSAGE(st.ok(), (st ? "" : st.error().message));
    CHECK(w.title() == "Coin room");
    REQUIRE(w.coin_count() == 4);
    CHECK(w.coins_left() == 4);

    // It lands on the floor first (spawned 8 units up).
    for (int i = 0; i < 32; ++i) w.tick();
    CHECK(w.on_ground());
    CHECK(w.runner_origin().z == doctest::Approx(24.0).epsilon(0.01));

    // The first coin is behind the pillar: the runner must slide around it,
    // never entering the pillar's box.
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

    // Finished worlds stand still.
    const grim::u64 h = w.state_hash();
    w.tick();
    CHECK(w.state_hash() == h);
}

TEST_CASE("sandbox: deterministic, and the tick rate comes from the manifest") {
    grim::EntitySchema schema(grim::MemTag::Temp);
    load_schema(schema);
    const std::vector<grim::u8> bytes = build_map(coin_room_entities());
    SandboxWorld a;
    SandboxWorld b;
    REQUIRE(a.load(span(bytes), schema, "coin_room").ok());
    REQUIRE(b.load(span(bytes), schema, "coin_room").ok());
    for (int i = 0; i < 600; ++i) {
        a.tick();
        b.tick();
        REQUIRE(a.state_hash() == b.state_hash());
    }
    // Reloading resets everything.
    REQUIRE(a.load(span(bytes), schema, "coin_room").ok());
    CHECK(a.tick_count() == 0);
    CHECK(a.score() == 0);

    // At 32 Hz the same level needs about half the ticks.
    SandboxWorld slow;
    REQUIRE(slow.load(span(bytes), schema, "coin_room", 32).ok());
    while (!slow.finished() && slow.tick_count() < 32 * 60) slow.tick();
    CHECK(slow.finished());
    while (!b.finished()) b.tick();
    CHECK(slow.tick_count() < b.tick_count() * 6 / 10);
    CHECK(slow.tick_count() > b.tick_count() * 4 / 10);
}

TEST_CASE("sandbox: maps that fail the schema or lack a start are refused") {
    grim::EntitySchema schema(grim::MemTag::Temp);
    load_schema(schema);
    SandboxWorld w;
    const std::string world = "{\n\"classname\" \"worldspawn\"\n}\n";

    // A SPELLSTRIKE entity is not part of the sandbox's entity set.
    std::vector<grim::u8> bytes = build_map(world +
                                            "{\n\"classname\" \"info_player_start\"\n\"origin\" \"0 0 32\"\n}\n"
                                            "{\n\"classname\" \"info_target_dummy\"\n\"origin\" \"0 0 40\"\n}\n");
    grim::Status st = w.load(span(bytes), schema, "bad");
    REQUIRE_FALSE(st.ok());
    CHECK(std::string(st.error().message).find("info_target_dummy") != std::string::npos);
    CHECK(std::string(st.error().message).find("unknown entity class") != std::string::npos);

    bytes = build_map(world +
                      "{\n\"classname\" \"info_player_start\"\n\"origin\" \"0 0 32\"\n}\n"
                      "{\n\"classname\" \"item_coin\"\n\"origin\" \"0 0 24\"\n\"value\" \"lots\"\n}\n");
    st = w.load(span(bytes), schema, "bad");
    REQUIRE_FALSE(st.ok());
    CHECK(std::string(st.error().message).find("value: expects an integer") != std::string::npos);

    bytes = build_map(world + "{\n\"classname\" \"item_coin\"\n\"origin\" \"0 0 24\"\n}\n");
    st = w.load(span(bytes), schema, "nostart");
    REQUIRE_FALSE(st.ok());
    CHECK(st.code() == grim::ErrorCode::NotFound);

    // An out-of-range value is a warning (the map loads, the value is clamped).
    bytes = build_map(world +
                      "{\n\"classname\" \"info_player_start\"\n\"origin\" \"200 0 32\"\n}\n"
                      "{\n\"classname\" \"item_coin\"\n\"origin\" \"-200 0 24\"\n\"value\" \"500\"\n}\n");
    REQUIRE(w.load(span(bytes), schema, "clamp").ok());
    CHECK(w.coin(0).value == 100);
    while (!w.finished() && w.tick_count() < 64 * 10) w.tick();
    CHECK(w.score() == 100);
}
