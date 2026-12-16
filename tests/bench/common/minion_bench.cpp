// Minion budget (MVP M8; PROJECT_PLAN 11.1: 0.3 ms per server tick at the cap):
// one GameWorld tick with the minions at their cap, against the same tick
// without them. The difference is what the minions cost.
//
// World: a 4096 x 2048 room without a navmesh (the minions walk straight), two
// Covenant and two Warden players in god mode standing still, and, for the
// minion case, every Skeleton the caps allow (cap_per_team 4 for each team:
// 8) raised between them, so they advance, engage the enemies in sight, wind
// up and swing every tick of the measurement (lifetime long enough to last).
#include "bench.h"
#include "engine/bsp/gbsp_writer.h"
#include "engine/collision/collision_builder.h"
#include "game/server/game_world.h"
#include "game/server/sv_minions.h"

using namespace grim;

namespace {

constexpr f32 kLifetime = 100000.0f;  // seconds: the minions outlast any measurement

std::vector<u8> room_map() {
    CollisionBuilder b;
    b.add_box(Vec3(-2080, -1056, -32), Vec3(2080, 1056, 0));    // floor
    b.add_box(Vec3(-2080, -1056, 384), Vec3(2080, 1056, 416));  // ceiling
    b.add_box(Vec3(-2080, -1056, 0), Vec3(-2048, 1056, 384));   // walls
    b.add_box(Vec3(2048, -1056, 0), Vec3(2080, 1056, 384));
    b.add_box(Vec3(-2048, -1056, 0), Vec3(2048, -1024, 384));
    b.add_box(Vec3(-2048, 1024, 0), Vec3(2048, 1056, 384));
    GbspWriter w;
    w.set_source("minion_bench", 0x3B1Du);
    w.set_entities(
        "{\n\"classname\" \"worldspawn\"\n}\n"
        "{\n\"classname\" \"info_player_start\"\n\"origin\" \"0 0 40\"\n}\n");
    w.set_planes(b.planes());
    w.set_brushes(b.brushes());
    w.set_brush_sides(b.sides());
    w.set_models(b.models());
    Array<u8> out(MemTag::Tools);
    if (!w.write(out).ok()) return {};
    return std::vector<u8>(out.data(), out.data() + out.size());
}

struct Arena {
    game::GameWorld world;
    u32 command = 0;
    u32 minions = 0;
    bool ok = false;
};

// Places player `slot` at `at` (feet on the floor) in god mode.
void place(game::GameWorld& w, u32 slot, Vec3 at) {
    game::PlayerComponent* p = w.player(slot);
    p->pm = game::pmove_spawn_state(at);
    w.entity(w.player_handle(slot))->origin = p->pm.origin;
    w.set_player_cheats(slot, game::kEntGod);
}

// Builds the arena once per case (`with_minions`: the minions at their cap).
Arena* make_arena(bool with_minions) {
    static const std::vector<u8> map = room_map();
    auto* a = new Arena;  // process lifetime: the benchmark's fixture
    if (map.empty()) return a;
    game::sv_minions_init();
    game::GameWorldConfig cfg;
    cfg.rules.cheats = 1;
    if (!a->world.load_map_from_memory(Span<const u8>(map.data(), map.size()), "minion_bench", cfg).ok()) return a;
    game::GameWorld& w = a->world;
    const u8 teams[4] = {game::kTeamCovenant, game::kTeamCovenant, game::kTeamWardens, game::kTeamWardens};
    const Vec3 spots[4] = {Vec3(-600, -150, 40), Vec3(-600, 150, 40), Vec3(600, -150, 40), Vec3(600, 150, 40)};
    for (u32 i = 0; i < 4; ++i) {
        const i32 slot = w.add_player(i < 2 ? "cov" : "war", teams[i], false);
        if (slot < 0) return a;
        place(w, static_cast<u32>(slot), spots[i]);
    }
    if (with_minions) {
        game::SummonDef summon;
        summon.enabled = true;
        summon.count = 2;
        summon.lifetime = kLifetime;
        summon.advance = 400.0f;
        summon.minion.assign("skeleton");
        // Each team's two bells (4 Skeletons, its cap) between the players, walking toward the enemies.
        for (u32 k = 0; k < 2; ++k) {
            const f32 y = k == 0 ? -200.0f : 200.0f;
            a->minions += game::sv_minions_summon(w, w.player_handle(0), 1, summon, Vec3(-300, y, 0), Vec3(1, 0, 0));
            a->minions += game::sv_minions_summon(w, w.player_handle(2), 1, summon, Vec3(300, y, 0), Vec3(-1, 0, 0));
        }
        // Past the 1 s rise and the advance: from here on they engage and swing.
        for (u32 t = 0; t < 64 * 4; ++t) w.run_tick();
    }
    a->ok = true;
    return a;
}

void bench_tick(grim_bench::State& state, bool with_minions) {
    static Arena* const plain = make_arena(false);
    static Arena* const busy = make_arena(true);
    Arena& a = with_minions ? *busy : *plain;
    if (!a.ok || (with_minions && a.minions != 8 && a.world.minions().size() != 8)) {
        state.error("arena build failed (map, players or the 8 Skeletons)");
        return;
    }
    for (auto _ : state) {
        a.world.run_tick();
        grim_bench::clobber_memory();
    }
    if (with_minions && a.world.minions().size() != 8) state.error("a Skeleton collapsed during the measurement");
}

GRIM_BENCHMARK(bm_world_tick_players, "server/world_tick_4_players",
               "one GameWorld tick: four idle players in a room (the baseline of server/world_tick_8_minions)") {
    bench_tick(state, false);
}

GRIM_BENCHMARK(bm_world_tick_minions, "server/world_tick_8_minions",
               "one GameWorld tick: the same four players and 8 Skeletons (both teams' caps) engaging and "
               "swinging; minus the baseline: the minions' cost (budget 0.3 ms per tick, PROJECT_PLAN 11.1)") {
    bench_tick(state, true);
}

}  // namespace
