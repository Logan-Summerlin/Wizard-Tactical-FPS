// Shared helpers of the bot tests: small Sunder maps with a baked navmesh (grimc's bake, as content builds do), a world
// that runs the Sunder bots the way the server does, and compiled maps when there are any.
#pragma once

#include <cstdio>
#include <cstdlib>

#include "engine/bsp/bsp_map.h"
#include "game/server/bot_director.h"
#include "tools/grimc/navmesh_bake.h"
#include "unit/spells/spell_test_util.h"

namespace btest {

using namespace stest;

// The layout of bots_map() (the tests aim at these).
inline constexpr f32 kPartitionX = -1200.0f;
inline constexpr f32 kDoorHalf = 64.0f;
inline constexpr f32 kWallHalf = 64.0f;  // the middle wall: x -64..64, y -256..256
inline const Vec3 kNexusA(800.0f, 500.0f, 0.0f);
inline const Vec3 kNexusB(800.0f, -500.0f, 0.0f);
inline constexpr f32 kNexusHalf = 192.0f;

// The bots' room, 4096 x 2048 x 384.
inline MapBuilder sunder_room() {
    MapBuilder b;
    b.room(Vec3(-2048, -1024, 0), Vec3(2048, 1024, 384));
    return b;
}

// What every bots test map has: a buy zone at each end of the room, the two Nexus volumes and five spawns a side.
inline void add_sunder_entities(MapBuilder& b) {
    namespace gb = grim::gbsp;
    b.entity("func_buyzone", b.model_box(Vec3(-2048, -1024, 0), Vec3(-1500, 1024, 128), gb::kContentsBuyZone),
             "team 1");
    b.entity("func_buyzone", b.model_box(Vec3(1500, -1024, 0), Vec3(2048, 1024, 128), gb::kContentsBuyZone), "team 2");
    for (const Vec3 nexus : {kNexusA, kNexusB}) {
        const Vec3 h(kNexusHalf, kNexusHalf, 0.0f);
        b.entity("func_nexus", b.model_box(nexus - h, nexus + h + Vec3(0, 0, 128), gb::kContentsNexus),
                 nexus.y > 0.0f ? "site A" : "site B");
    }
    for (const f32 y : {-400.0f, -200.0f, 0.0f, 200.0f, 400.0f}) {
        b.spawn(Vec3(-1800, y, 40), 0.0f, "info_player_covenant");
        b.spawn(Vec3(1800, y, 40), 180.0f, "info_player_warden");
    }
}

enum Hint : u8 { kHintCover = 0, kHintSniper = 1, kHintChoke = 2, kHintPlant = 3, kHintRetake = 4 };
inline void add_hint(MapBuilder& b, Hint kind, u8 team, Vec3 at) {
    b.entity("info_nav_hint",
             "origin " + MapBuilder::vec(at) + "; hint " + std::to_string(kind) + "; team " + std::to_string(team));
}

// `bytes` with a navmesh lump baked for the shipped manifest's agent.
inline std::vector<u8> with_navmesh(const std::vector<u8>& bytes) {
    grim::BspMap map;
    REQUIRE(map.load(as_span(bytes), grim::MemTag::Tools).ok());
    grimc::NavBakeOptions o;
    o.agent.enabled = true;
    o.agent.agent_radius = 24;  // content/game.gdf
    o.spawn_classes = {"info_player_covenant", "info_player_warden"};
    o.blocker_classes = {"func_wall"};
    const grimc::NavBakeResult r = grimc::bake_navmesh(map, o);
    REQUIRE(!r.lump.empty());
    return grimc::gbsp_with_lump(bytes, grim::gbsp::kLumpNavMesh, r.lump);
}

// The room with a door in a partition before the Covenant's spawns and a wall in the middle, no navmesh yet.
inline MapBuilder bots_map() {
    MapBuilder b = sunder_room();
    b.world_box(Vec3(kPartitionX - 32, -1024, 0), Vec3(kPartitionX + 32, -kDoorHalf, 384));
    b.world_box(Vec3(kPartitionX - 32, kDoorHalf, 0), Vec3(kPartitionX + 32, 1024, 384));
    b.world_box(Vec3(-kWallHalf, -256, 0), Vec3(kWallHalf, 256, 384));
    add_sunder_entities(b);
    return b;
}

// Two lanes: a long wall along the middle of the room (x -1200..600, 128 thick) and nothing else. The Covenant reaches
// each site north or south of it: two routes a site.
inline constexpr f32 kLaneWallHalf = 64.0f;
inline std::vector<u8> lanes_map() {
    MapBuilder b = sunder_room();
    b.world_box(Vec3(kPartitionX, -kLaneWallHalf, 0), Vec3(600, kLaneWallHalf, 384));
    add_sunder_entities(b);
    return with_navmesh(b.build());
}

// A hill across the whole room (x -900..-100, six steps of 16 up and down again) on the way to both sites.
inline constexpr f32 kHillHeight = 96.0f;
inline std::vector<u8> hill_map() {
    MapBuilder b = sunder_room();
    for (int i = 0; i < 6; ++i) {
        const f32 in = 32.0f * static_cast<f32>(i);
        b.world_box(Vec3(-900 + in, -1024, 0), Vec3(-100 - in, 1024, 16.0f * static_cast<f32>(i + 1)));
    }
    add_sunder_entities(b);
    return with_navmesh(b.build());
}

// The spawn door with a timed portcullis (up 72 units in 0.5 s, 5 s into the round), no middle wall, and hints: a plant
// spot, two holds, a Covenant post-plant spot and a retake a site, a choke, a sniper spot.
inline constexpr f32 kGateDelay = 5.0f;
inline constexpr f32 kGateSpeed = 144.0f;
inline std::vector<u8> gated_map() {
    MapBuilder b = sunder_room();
    b.world_box(Vec3(kPartitionX - 32, -1024, 0), Vec3(kPartitionX + 32, -kDoorHalf, 384));
    b.world_box(Vec3(kPartitionX - 32, kDoorHalf, 0), Vec3(kPartitionX + 32, 1024, 384));
    b.entity("func_portcullis",
             b.model_box(Vec3(kPartitionX - 8, -kDoorHalf, 0), Vec3(kPartitionX + 8, kDoorHalf, 160)),
             "open_delay 5; speed 144; lip 8");
    add_sunder_entities(b);
    for (const Vec3 site : {kNexusA, kNexusB}) {
        add_hint(b, kHintPlant, 0, site + Vec3(0, 0, 8));
        add_hint(b, kHintCover, 2, site + Vec3(300, 120, 8));
        add_hint(b, kHintCover, 2, site + Vec3(300, -120, 8));
        add_hint(b, kHintCover, 1, site + Vec3(-400, 0, 8));
        add_hint(b, kHintRetake, 2, site + Vec3(500, 0, 8));
    }
    add_hint(b, kHintChoke, 0, Vec3(kPartitionX + 100, 0, 8));
    add_hint(b, kHintSniper, 0, Vec3(-1700, 800, 8));
    return with_navmesh(b.build());
}

// maps/<map>.gbsp of a compiled content tree: $GRIM_MAP_RULES_BASE, else build/<preset>/base of the usual presets.
// Without one it fails when GRIM_MAP_RULES_REQUIRED is set, else reports the skip and returns nullptr.
inline std::unique_ptr<game::GameWorld> compiled_world(const char* map,
                                                       const game::GameWorldConfig& cfg = game::GameWorldConfig()) {
    std::vector<std::string> bases;
    if (const char* env = std::getenv("GRIM_MAP_RULES_BASE")) bases.emplace_back(env);
    for (const char* preset : {"linux-gcc", "linux-clang", "linux-server", "dev", "linux-release"}) {
        bases.push_back(grim_test::source_path("build/") + preset + "/base");
    }
    for (const std::string& base : bases) {
        std::FILE* f = std::fopen((base + "/maps/" + map + ".gbsp").c_str(), "rb");
        if (!f) continue;
        std::vector<u8> bytes;
        u8 buf[65536];
        for (size_t n; (n = std::fread(buf, 1, sizeof(buf), f)) > 0;) bytes.insert(bytes.end(), buf, buf + n);
        std::fclose(f);
        return make_world(bytes, cfg, map);
    }
    if (std::getenv("GRIM_MAP_RULES_REQUIRED")) FAIL("no compiled " << map << ".gbsp (set GRIM_MAP_RULES_BASE)");
    MESSAGE("skipping: no compiled " << map << ".gbsp (tools/build_content.py, or set GRIM_MAP_RULES_BASE)");
    return nullptr;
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

struct BotSimOptions {
    game::SunderRules rules = short_rules();
    u64 seed = 7;
    bool archetypes = false;
    std::vector<u8> map;  // with a navmesh; empty: bots_map()
};

// A Sunder world of bots driven like sv_frame does: director update, then each bot's command and action. Humans get
// their command of `cmds`.
struct BotSim : Sim {
    game::BotDefs defs;
    game::BotDirector director;

    explicit BotSim(const BotSimOptions& o = {})
        : Sim(o.map.empty() ? with_navmesh(bots_map().build()) : o.map, config(o), "bots_test") {
        REQUIRE(defs.load(grim_test::read_source_text("content/defs/bots.gdf"), "bots.gdf", items).ok());
        REQUIRE(w->nav().loaded());
        director.on_map_loaded(*w, defs);
    }
    static game::GameWorldConfig config(const BotSimOptions& o) {
        game::GameWorldConfig cfg;
        cfg.rules.mode = static_cast<u32>(game::GameMode::Sunder);
        cfg.rules.respawn_time = -1.0f;
        cfg.rules.sunder = o.rules;
        cfg.rules.archetypes = o.archetypes ? 1u : 0u;
        cfg.rng_seed = o.seed;
        return cfg;
    }

    u32 add_bot(u8 team, game::BotDifficulty d = game::BotDifficulty::Normal) {
        const i32 slot = w->add_player("bot", team, true);
        REQUIRE(slot >= 0);
        director.add_bot(static_cast<u32>(slot), d, u64{0x9E3779B97F4A7C15} * static_cast<u64>(slot + 1));
        return static_cast<u32>(slot);
    }
    void add_bots(u32 covenant, u32 wardens) {
        for (u32 i = 0; i < covenant; ++i) add_bot(game::kTeamCovenant);
        for (u32 i = 0; i < wardens; ++i) add_bot(game::kTeamWardens);
    }
    // A human of `team` that spawns with the others.
    u32 add_human(u8 team) {
        const i32 slot = w->add_player("human", team, false);
        REQUIRE(slot >= 0);
        return static_cast<u32>(slot);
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
            run();
        }
    }
    // Runs `n` ticks in which the director perceives and no bot thinks (they keep their last command).
    void perceive(u32 n = 1) {
        for (u32 t = 0; t < n; ++t) {
            director.update(*w);
            run();
        }
    }
    // Has a bot take `item` in hand and waits for the deploy; no bot thinks meanwhile.
    void take(u32 bot, const char* item) {
        game::UserCmd c{};
        c.item_select = static_cast<u8>(w->find_inventory_item(bot, id(item)) + 1);
        for (u32 t = 0; t < 48; ++t) {
            c.command_number = ++command;
            c.tick = w->tick();
            w->set_player_cmd(bot, c);
            c.item_select = 0;
            run();
        }
        REQUIRE(w->held_item(bot)->name.view() == item);
    }
    game::SunderState& s() { return w->sunder(); }
    // Runs until `phase` (fails after `seconds`).
    void until(game::MatchPhase phase, u32 seconds = 30) {
        for (u32 i = 0; i < 64 * seconds && s().phase != phase; ++i) step();
        REQUIRE(s().phase == phase);
    }
    void put(u32 slot, Vec3 at) { place(*w, slot, at + Vec3(0, 0, 40)); }  // `at`: on the floor
    // The view of a player as the director's sight reads it (the last command's angles).
    void face(u32 slot, f32 yaw) { game::usercmd_set_angles(p(slot).last_cmd, grim::Angles(0.0f, yaw, 0.0f)); }
    // No bot was reported stuck, or stood 10 s where it wanted to walk.
    void check_not_stuck() const {
        for (u32 slot = 0; slot < game::kMaxPlayers; ++slot) {
            if (!director.has_bot(slot)) continue;
            CAPTURE(slot);
            CHECK(director.bot(slot).stats().stuck_reports == 0);
            CHECK(director.bot(slot).stats().max_stuck_ticks < 64 * 10);
        }
    }
    const game::BotSite& site(char letter) const {
        const game::BotSite* s = director.annotations().site(letter);
        REQUIRE(s);
        return *s;
    }
    // Whether a spell passes from `a` to `b`.
    bool clear_line(Vec3 a, Vec3 b) const {
        return !w->collision().trace(a, b, Vec3(), Vec3(), grim::gbsp::kMaskShot).hit();
    }
    u32 minions_alive(u8 team = game::kTeamCount) const {
        u32 n = 0;
        for (u32 i = 0; i < w->entities().high_water(); ++i) {
            const game::MinionComponent* m = w->minions().get(i);
            n += m && !m->dead && (team == game::kTeamCount || w->entities().at(i).team == team) ? 1u : 0u;
        }
        return n;
    }
    // Two Skeletons of `owner`'s Grave Bell at `at`.
    void summon(u32 owner, Vec3 at, Vec3 dir = Vec3(1, 0, 0)) {
        REQUIRE(game::sv_minions_summon(*w, handle(owner), static_cast<u16>(id("grave_bell") + 1),
                                        def("grave_bell").cast[0].thrown.summon, at, dir) == 2);
    }
};

// The read-only context a brain thinks with, for a player the test moves itself.
struct Context {
    game::TeamPlan plan;
    game::TeamKnowledge know;
    game::BotSight sight;
    game::BotYield yield;

    game::BotContext of(const BotSim& sim) {
        return game::BotContext{*sim.w, sim.director.annotations(), sim.defs, &sim.sw->spells, plan, know, sight,
                                yield};
    }
    void knows(const BotSim& sim, u32 enemy, Vec3 at) {
        know.enemy[enemy].pos = at;
        know.enemy[enemy].tick = sim.w->tick();
        know.enemy[enemy].seen = true;
    }
};

}  // namespace btest
