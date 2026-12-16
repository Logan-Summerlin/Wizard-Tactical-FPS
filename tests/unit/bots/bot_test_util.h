// Helpers for tests/unit/bots: a small Sunder map with a baked navmesh
// (grimc's bake, as content builds do) and a world that runs the Sunder bots
// the way the server does (docs/design/bots.md 8).
//
//   +-------------------------------------------------------------+
//   | Covenant spawn |door|  dummy   [wall]          [Nexus A]     |
//   |  (x -1800)     |    |                              Wardens  |
//   |  buy zone      |    |                          [Nexus B]  spawn |
//   +-------------------------------------------------------------+
//
// A partition at x = -1200 with one 128-unit door (every Covenant bot goes
// through it: the queue at a spawn door), a training dummy just past it, a
// tall wall in the middle (no line of sight across it), two Nexus volumes
// near the Wardens' side.
#pragma once

#include <doctest.h>

#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include "engine/bsp/bsp_map.h"
#include "game/server/bot_director.h"
#include "game/server/sv_archetypes.h"
#include "game/server/sv_minions.h"
#include "game/server/sv_sunder.h"
#include "test_support.h"
#include "tools/grimc/navmesh_bake.h"
#include "unit/spells/spell_test_util.h"

namespace btest {

using grim::f32;
using grim::i32;
using grim::u32;
using grim::u64;
using grim::u8;
using grim::Vec3;
using stest::MapBuilder;

// The map's layout (the tests aim at these).
inline constexpr f32 kPartitionX = -1200.0f;
inline constexpr f32 kDoorHalf = 64.0f;
inline const Vec3 kDummy(-1000.0f, 0.0f, 40.0f);
inline constexpr f32 kWallHalf = 64.0f;  // the middle wall: x -64..64, y -256..256
inline const Vec3 kNexusA(800.0f, 500.0f, 0.0f);
inline const Vec3 kNexusB(800.0f, -500.0f, 0.0f);
inline constexpr f32 kNexusHalf = 192.0f;

// A file's bytes (false when missing or empty).
inline bool read_bytes(const std::string& path, std::vector<u8>* out) {
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    u8 buf[65536];
    for (size_t n; (n = std::fread(buf, 1, sizeof(buf), f)) > 0;) out->insert(out->end(), buf, buf + n);
    std::fclose(f);
    return !out->empty();
}

// <base>/maps/<map>.gbsp of a compiled content tree: $GRIM_MAP_RULES_BASE, else build/<preset>/base
// of the usual presets ("" when none). Tests of the shipped map skip without one, unless
// $GRIM_MAP_RULES_REQUIRED is set (CI's content job): then they fail.
inline std::string find_compiled_map(const char* map) {
    std::vector<std::string> bases;
    if (const char* env = std::getenv("GRIM_MAP_RULES_BASE")) bases.emplace_back(env);
    for (const char* preset : {"linux-gcc", "linux-clang", "linux-server", "dev", "linux-release", "bsp"}) {
        bases.push_back(grim_test::source_path("build/") + preset + "/base");
    }
    for (const std::string& base : bases) {
        const std::string path = base + "/maps/" + map + ".gbsp";
        if (std::FILE* f = std::fopen(path.c_str(), "rb")) {
            std::fclose(f);
            return path;
        }
    }
    return std::string();
}

inline std::vector<u8> build_map_bytes(bool dummy, const std::string& extra_entities) {
    MapBuilder b;
    b.room(Vec3(-2048, -1024, 0), Vec3(2048, 1024, 384));
    b.world_box(Vec3(kPartitionX - 32, -1024, 0), Vec3(kPartitionX + 32, -kDoorHalf, 384));
    b.world_box(Vec3(kPartitionX - 32, kDoorHalf, 0), Vec3(kPartitionX + 32, 1024, 384));
    b.world_box(Vec3(-kWallHalf, -256, 0), Vec3(kWallHalf, 256, 384));
    const u32 cov_zone = b.model_box(Vec3(-2048, -1024, 0), Vec3(-1500, 1024, 128), grim::gbsp::kContentsBuyZone);
    const u32 war_zone = b.model_box(Vec3(1500, -1024, 0), Vec3(2048, 1024, 128), grim::gbsp::kContentsBuyZone);
    const Vec3 h(kNexusHalf, kNexusHalf, 0.0f);
    const u32 nexus_a = b.model_box(kNexusA - h, kNexusA + h + Vec3(0, 0, 128), grim::gbsp::kContentsNexus);
    const u32 nexus_b = b.model_box(kNexusB - h, kNexusB + h + Vec3(0, 0, 128), grim::gbsp::kContentsNexus);
    const auto kv = MapBuilder::kv;
    b.entity(kv("classname", "func_buyzone") + kv("model", "*" + std::to_string(cov_zone)) + kv("team", "1"));
    b.entity(kv("classname", "func_buyzone") + kv("model", "*" + std::to_string(war_zone)) + kv("team", "2"));
    b.entity(kv("classname", "func_nexus") + kv("model", "*" + std::to_string(nexus_a)) + kv("site", "A"));
    b.entity(kv("classname", "func_nexus") + kv("model", "*" + std::to_string(nexus_b)) + kv("site", "B"));
    for (int i = 0; i < 5; ++i) {
        const f32 y = -400.0f + 200.0f * static_cast<f32>(i);
        b.entity(kv("classname", "info_player_covenant") + kv("origin", MapBuilder::vec(Vec3(-1800, y, 40))) +
                 kv("angle", "0"));
        b.entity(kv("classname", "info_player_warden") + kv("origin", MapBuilder::vec(Vec3(1800, y, 40))) +
                 kv("angle", "180"));
    }
    if (dummy) {
        b.entity(kv("classname", "info_target_dummy") + kv("origin", MapBuilder::vec(kDummy)) + kv("angle", "180") +
                 kv("health", "100000"));
    }
    b.ents += extra_entities;
    return b.build("bots_test", 0xB075);
}

// The map with a navmesh lump baked for the shipped manifest's agent;
// `extra_entities`: more entity text (info_nav_hint points).
inline std::vector<u8> build_map(bool dummy = true, const std::string& extra_entities = std::string()) {
    const std::vector<u8> bytes = build_map_bytes(dummy, extra_entities);
    grim::BspMap map;
    REQUIRE(map.load(grim::Span<const u8>(bytes.data(), bytes.size()), grim::MemTag::Tools).ok());
    grimc::NavBakeOptions o;
    o.agent.enabled = true;
    o.agent.agent_radius = 24;  // content/game.gdf
    o.spawn_classes = {"info_player_covenant", "info_player_warden"};
    o.blocker_classes = {"func_wall"};
    const grimc::NavBakeResult r = grimc::bake_navmesh(map, o);
    REQUIRE(!r.lump.empty());
    return grimc::gbsp_with_lump(bytes, grim::gbsp::kLumpNavMesh, r.lump);
}

inline constexpr f32 kGateDelay = 5.0f;
inline constexpr f32 kGateSpeed = 144.0f;  // 72 units up in 0.5 s

// The bots' test map with a timed portcullis in the spawn door (x = -1200; open_delay 5 s) and
// hints (a plant spot, holds, a Covenant post-plant spot and a retake per site, a choke, a sniper spot).
inline std::vector<u8> gated_map() {
    MapBuilder b;
    b.room(Vec3(-2048, -1024, 0), Vec3(2048, 1024, 384));
    b.world_box(Vec3(kPartitionX - 32, -1024, 0), Vec3(kPartitionX + 32, -kDoorHalf, 384));
    b.world_box(Vec3(kPartitionX - 32, kDoorHalf, 0), Vec3(kPartitionX + 32, 1024, 384));
    const u32 gate = b.model_box(Vec3(kPartitionX - 8, -kDoorHalf, 0), Vec3(kPartitionX + 8, kDoorHalf, 160));
    const u32 cov_zone = b.model_box(Vec3(-2048, -1024, 0), Vec3(-1500, 1024, 128), grim::gbsp::kContentsBuyZone);
    const u32 war_zone = b.model_box(Vec3(1500, -1024, 0), Vec3(2048, 1024, 128), grim::gbsp::kContentsBuyZone);
    const Vec3 h(kNexusHalf, kNexusHalf, 0.0f);
    const u32 nexus_a = b.model_box(kNexusA - h, kNexusA + h + Vec3(0, 0, 128), grim::gbsp::kContentsNexus);
    const u32 nexus_b = b.model_box(kNexusB - h, kNexusB + h + Vec3(0, 0, 128), grim::gbsp::kContentsNexus);
    const auto kv = MapBuilder::kv;
    b.entity(kv("classname", "func_portcullis") + kv("model", "*" + std::to_string(gate)) + kv("open_delay", "5") +
             kv("speed", "144") + kv("lip", "8"));
    b.entity(kv("classname", "func_buyzone") + kv("model", "*" + std::to_string(cov_zone)) + kv("team", "1"));
    b.entity(kv("classname", "func_buyzone") + kv("model", "*" + std::to_string(war_zone)) + kv("team", "2"));
    b.entity(kv("classname", "func_nexus") + kv("model", "*" + std::to_string(nexus_a)) + kv("site", "A"));
    b.entity(kv("classname", "func_nexus") + kv("model", "*" + std::to_string(nexus_b)) + kv("site", "B"));
    for (int i = 0; i < 5; ++i) {
        const f32 y = -400.0f + 200.0f * static_cast<f32>(i);
        b.entity(kv("classname", "info_player_covenant") + kv("origin", MapBuilder::vec(Vec3(-1800, y, 40))) +
                 kv("angle", "0"));
        b.entity(kv("classname", "info_player_warden") + kv("origin", MapBuilder::vec(Vec3(1800, y, 40))) +
                 kv("angle", "180"));
    }
    // Hints: a plant spot per site, holds, a Covenant post-plant spot, retakes, a choke, a sniper spot.
    const auto hint = [&](int kind, int team, Vec3 at) {
        b.entity(kv("classname", "info_nav_hint") + kv("origin", MapBuilder::vec(at)) +
                 kv("hint", std::to_string(kind)) + kv("team", std::to_string(team)));
    };
    for (const Vec3 site : {kNexusA, kNexusB}) {
        hint(3, 0, site + Vec3(0, 0, 8));
        hint(0, 2, site + Vec3(300, 120, 8));
        hint(0, 2, site + Vec3(300, -120, 8));
        hint(0, 1, site + Vec3(-400, 0, 8));
        hint(4, 2, site + Vec3(500, 0, 8));
    }
    hint(2, 0, Vec3(kPartitionX + 100, 0, 8));
    hint(1, 0, Vec3(-1700, 800, 8));
    const std::vector<u8> bytes = b.build("map_rules_test", 0x3A95);
    grim::BspMap map;
    REQUIRE(map.load(grim::Span<const u8>(bytes.data(), bytes.size()), grim::MemTag::Tools).ok());
    grimc::NavBakeOptions o;
    o.agent.enabled = true;
    o.agent.agent_radius = 24;
    o.spawn_classes = {"info_player_covenant", "info_player_warden"};
    o.blocker_classes = {"func_wall"};
    const grimc::NavBakeResult r = grimc::bake_navmesh(map, o);
    REQUIRE(!r.lump.empty());
    return grimc::gbsp_with_lump(bytes, grim::gbsp::kLumpNavMesh, r.lump);
}

inline game::SunderRules short_rules() {
    game::SunderRules r;
    r.countdown_time = 0.5f;
    r.freeze_time = 2.0f;
    r.buy_time = 20.0f;
    r.round_time = 60.0f;
    r.round_end_delay = 0.5f;
    r.halftime_duration = 0.5f;
    r.overtime_intro = 0.5f;
    r.match_end_duration = 1.0f;
    r.rift_timer = 20.0f;
    r.max_rounds = 4;
    return r;
}

// A Sunder world of bots driven like sv_frame does: director update, then
// each bot's command and action.
struct BotSim {
    stest::SpellsOn spells;
    std::string item_text = grim_test::read_source_text("content/defs/items.gdf");
    std::string archetype_text = grim_test::read_source_text("content/defs/archetypes.gdf");
    game::ItemTable items;
    game::BotDefs defs;
    std::unique_ptr<game::GameWorld> w;
    game::BotDirector director;
    u32 stuck_reports = 0;

    // `archetypes`: GameRules::archetypes (mp_archetypes), with the limit of 2 per team.
    // `map`: the map's bytes (with a navmesh) instead of build_map(dummy).
    explicit BotSim(const game::SunderRules& rules = short_rules(), bool dummy = true, u64 seed = 7,
                    bool archetypes = false, const std::vector<u8>* map = nullptr) {
        game::sv_sunder_init();
        game::sv_archetypes_init();  // as sv_init: idle while the rules have archetypes off
        game::sv_archetypes_set_definitions_override(archetype_text);  // a view: the text lives as long as the sim
        game::sv_minions_init();
        REQUIRE(items.load_gdf(item_text, "items.gdf").ok());
        game::sv_spells_set_definitions_override(item_text);
        REQUIRE(defs.load(grim_test::read_source_text("content/defs/bots.gdf"), "bots.gdf", items).ok());
        game::GameWorldConfig cfg;
        cfg.items = &items;
        cfg.rules.mode = static_cast<u32>(game::GameMode::Sunder);
        cfg.rules.respawn_time = -1.0f;
        cfg.rules.sunder = rules;
        cfg.rules.archetypes = archetypes ? 1u : 0u;
        cfg.rng_seed = seed;
        w = stest::make_world(map ? *map : build_map(dummy), cfg, "bots_test");
        REQUIRE(w->nav().loaded());
        director.on_map_loaded(*w, defs);
    }
    ~BotSim() {
        w.reset();
        game::sv_spells_set_definitions_override({});
        game::sv_minions_shutdown();
        game::sv_archetypes_set_definitions_override({});
        game::sv_archetypes_shutdown();
        game::sv_sunder_shutdown();
    }
    BotSim(const BotSim&) = delete;
    BotSim& operator=(const BotSim&) = delete;

    i32 add(const char* name, u8 team, game::BotDifficulty d = game::BotDifficulty::Normal) {
        const i32 slot = w->add_player(name, team, true);
        REQUIRE(slot >= 0);
        director.add_bot(static_cast<u32>(slot), d, u64{0x9E3779B97F4A7C15} * static_cast<u64>(slot + 1));
        return slot;
    }

    void step(u32 n = 1) {
        for (u32 t = 0; t < n; ++t) {
            director.update(*w);
            for (u32 slot = 0; slot < game::kMaxPlayers; ++slot) {
                if (!director.has_bot(slot)) continue;
                const game::BotOutput out = director.think(*w, slot);
                if (out.action != game::PlayerAction::None) w->player_action(slot, out.action, out.action_arg);
                w->set_player_cmd(slot, out.cmd);
            }
            w->run_tick();
        }
    }
    game::SunderState& s() { return w->sunder(); }
    // Runs until `phase` or `max` ticks; whether it got there.
    bool until(game::MatchPhase phase, u32 max) {
        for (u32 i = 0; i < max && s().phase != phase; ++i) step();
        return s().phase == phase;
    }
    u32 max_stuck_ticks() const {
        u32 m = 0;
        for (u32 slot = 0; slot < game::kMaxPlayers; ++slot) {
            if (director.has_bot(slot) && director.bot(slot).stats().max_stuck_ticks > m) {
                m = director.bot(slot).stats().max_stuck_ticks;
            }
        }
        return m;
    }
};

}  // namespace btest
