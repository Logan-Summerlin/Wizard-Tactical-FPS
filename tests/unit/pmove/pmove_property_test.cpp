// pmove properties: determinism (replays are bit-identical, snapshot/restore
// prediction replay), no tunnelling and never ending inside solid over long
// random command streams in random worlds, and the .gbsp -> CollisionWorld
// glue on a compiled map (skipped when build/bsp is absent).
#include <doctest.h>

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "engine/bsp/bsp_map.h"
#include "engine/core/hash.h"
#include "engine/core/memory.h"
#include "engine/core/rng.h"
#include "engine/core/time.h"
#include "game/shared/world_collision.h"
#include "pmove_test_util.h"
#include "test_support.h"
#include "unit/collision/collision_test_util.h"

using namespace grim;
using namespace pmtest;
namespace lab = movelab::lab;

namespace {

// A scripted tour of the lab world exercising most code paths: running,
// strafe-jumping, crouching, stairs, slopes, ladder, water and duck spam.
std::vector<game::UserCmd> tour_commands(Rng& rng, int count) {
    std::vector<game::UserCmd> out;
    f32 yaw = 0.0f;
    f32 pitch = 0.0f;
    u16 buttons = 0;
    int fwd = 127, side = 0;
    for (int n = 0; n < count; ++n) {
        if ((n & 15) == 0) {
            const u32 r = rng.next_u32();
            buttons = 0;
            if (r & 1) buttons |= game::kButtonJump;
            if ((r & 6) == 6) buttons |= game::kButtonDuck;
            if ((r & 24) == 24) buttons |= game::kButtonWalk;
            fwd = static_cast<int>(rng.range_i32(-127, 127));
            side = static_cast<int>(rng.range_i32(-127, 127));
            if (rng.next_u32() % 3 == 0) fwd = 127;
        }
        yaw += rng.range_f32(-6.0f, 6.0f);
        pitch = grim::clamp(pitch + rng.range_f32(-4.0f, 4.0f), -89.0f, 89.0f);
        out.push_back(cmd(yaw, pitch, fwd, side, buttons));
    }
    return out;
}

u64 run_hash(const TestWorld& w, Vec3 start, const std::vector<game::UserCmd>& cmds, game::PmoveState* final_state) {
    Runner r = runner(w);
    r.s = game::pmove_spawn_state(start);
    Hasher64 h;
    for (const game::UserCmd& c : cmds) {
        r.step(c);
        const u64 sh = game::pmove_state_hash(r.s);
        h.update(&sh, sizeof(sh));
        h.update(&r.ev.flags, sizeof(r.ev.flags));
    }
    if (final_state) *final_state = r.s;
    return h.digest();
}

}  // namespace

TEST_CASE("pmove determinism: the same command stream twice is bit-identical") {
    const TestWorld& w = lab_world();
    Rng rng(1234, 5);
    const std::vector<game::UserCmd> cmds = tour_commands(rng, 4000);
    for (Vec3 start : {lab::kSpawn, Vec3(640.0f, lab::tower_y0() - 40.0f, 40.0f), Vec3(2048.0f, 1280.0f, -60.0f),
                       Vec3(lab::stairs_cx(2), lab::stairs_y0() - 64.0f, 40.0f)}) {
        game::PmoveState a, b;
        const u64 ha = run_hash(w, start, cmds, &a);
        const u64 hb = run_hash(w, start, cmds, &b);
        CHECK(ha == hb);
        CHECK(game::pmove_state_equal(a, b));
        MESSAGE("tour from (" << start.x << ", " << start.y << "): hash " << ha);
    }
}

TEST_CASE("pmove determinism: snapshot, restore and replay (prediction) reproduces the state") {
    const TestWorld& w = lab_world();
    Rng rng(99, 1);
    const std::vector<game::UserCmd> cmds = tour_commands(rng, 1500);
    Runner r = runner(w);
    r.s = game::pmove_spawn_state(lab::kSpawn);
    std::vector<game::PmoveState> history;
    for (const game::UserCmd& c : cmds) {
        history.push_back(r.s);
        r.step(c);
    }
    const game::PmoveState final_state = r.s;
    // Re-predict from several acknowledged points, like the client does.
    for (usize ack : {usize(0), usize(100), usize(777), usize(1490)}) {
        Runner p = runner(w);
        p.s = history[ack];
        for (usize i = ack; i < cmds.size(); ++i) p.step(cmds[i]);
        CHECK(game::pmove_state_equal(p.s, final_state));
    }
}

TEST_CASE("pmove property: random worlds and commands never end inside solid") {
    constexpr int kWorlds = 8;
    constexpr int kTicks = 2500;  // 20k ticks in total
    int total_ticks = 0, kicks = 0, unstuck = 0;
    for (int wi = 0; wi < kWorlds; ++wi) {
        Rng rng(777 + static_cast<u64>(wi), 3);
        CollisionBuilder b;
        // Closed room.
        b.add_box(Vec3(-1088, -1088, -64), Vec3(1088, 1088, 0));
        b.add_box(Vec3(-1088, -1088, 512), Vec3(1088, 1088, 576));
        b.add_box(Vec3(-1088, -1088, 0), Vec3(-1024, 1088, 512));
        b.add_box(Vec3(1024, -1088, 0), Vec3(1088, 1088, 512));
        b.add_box(Vec3(-1024, -1088, 0), Vec3(1024, -1024, 512));
        b.add_box(Vec3(-1024, 1024, 0), Vec3(1024, 1088, 512));
        for (int k = 0; k < 24; ++k) {
            const f32 x = rng.range_f32(-900.0f, 900.0f);
            const f32 y = rng.range_f32(-900.0f, 900.0f);
            const u32 kind = rng.next_below(5);
            if (kind == 0) {
                const f32 sx = rng.range_f32(8.0f, 160.0f);
                const f32 sy = rng.range_f32(8.0f, 160.0f);
                const f32 z0 = rng.range_f32(0.0f, 200.0f);
                const f32 sz = rng.range_f32(4.0f, 120.0f);
                b.add_box(Vec3(x, y, z0), Vec3(x + sx, y + sy, z0 + sz));
            } else if (kind == 1) {
                const f32 hx = rng.range_f32(8.0f, 96.0f);
                const f32 hy = rng.range_f32(4.0f, 48.0f);
                const f32 hz = rng.range_f32(16.0f, 96.0f);
                const f32 yaw = rng.range_f32(0.0f, 180.0f);
                b.add_yawed_box(Vec3(x, y, hz), Vec3(hx, hy, hz), yaw);
            } else if (kind == 2) {
                const f32 angle = rng.range_f32(10.0f, 70.0f);
                const f32 len = rng.range_f32(64.0f, 256.0f);
                const RampDir dir = static_cast<RampDir>(rng.next_below(4));
                b.add_ramp(Vec3(x, y, 0), Vec2(len, len), dir, angle);
            } else if (kind == 3) {
                const RampDir dir = static_cast<RampDir>(rng.next_below(4));
                b.add_stairs(Vec3(x, y, 0), dir, 1 + rng.next_below(8), rng.range_f32(12.0f, 48.0f),
                             rng.range_f32(4.0f, 24.0f), rng.range_f32(48.0f, 160.0f));
            } else {
                const f32 z0 = rng.range_f32(40.0f, 120.0f);  // low ceilings to crawl under
                b.add_box(Vec3(x, y, z0),
                          Vec3(x + rng.range_f32(64.0f, 256.0f), y + rng.range_f32(64.0f, 256.0f), z0 + 16.0f));
            }
        }
        CollisionWorld cw;
        REQUIRE(cw.build(b.data()).ok());
        game::CollisionPmoveWorld pw(&cw);
        const auto refs = coltest::reference_brushes(b.data());

        game::MoveVars vars;
        vars.maxspeed = 2000.0f;
        Runner r(pw, vars, 250.0f);
        // Free spawn.
        for (int attempt = 0; attempt < 1000; ++attempt) {
            r.s = game::pmove_spawn_state(Vec3(rng.range_f32(-900, 900), rng.range_f32(-900, 900), 300.0f));
            if (!cw.trace(r.s.origin, r.s.origin, game::kHullStandMins, game::kHullStandMaxs, gbsp::kMaskPlayerSolid)
                     .start_solid) {
                break;
            }
        }
        f32 yaw = 0.0f;
        u16 buttons = 0;
        int fwd = 0, side = 0;
        for (int n = 0; n < kTicks; ++n) {
            if ((n % 12) == 0) {
                const u32 bits = rng.next_u32();
                buttons = static_cast<u16>(bits & (game::kButtonJump | game::kButtonDuck | game::kButtonWalk));
                fwd = rng.range_i32(-127, 127);
                side = rng.range_i32(-127, 127);
                r.item_speed = rng.range_f32(140.0f, 260.0f);
            }
            if (rng.next_below(200) == 0) {
                // Knockback / explosion: fast arbitrary velocity (tunnelling check).
                r.s.velocity = Vec3(rng.range_f32(-1500, 1500), rng.range_f32(-1500, 1500), rng.range_f32(-600, 1200));
                ++kicks;
            }
            yaw += rng.range_f32(-20.0f, 20.0f);
            r.step(cmd(yaw, rng.range_f32(-60.0f, 60.0f), fwd, side, buttons));
            ++total_ticks;
            if (r.ev.has(game::kPmEvUnstuck)) ++unstuck;
            CHECK_FALSE(r.ev.has(game::kPmEvStuck));
            const Vec3 mins = game::pmove_hull_mins(r.s);
            const Vec3 maxs = game::pmove_hull_maxs(r.s);
            const TraceResult pos = cw.trace(r.s.origin, r.s.origin, mins, maxs, gbsp::kMaskPlayerSolid);
            if (pos.start_solid || pos.all_solid) {
                FAIL_CHECK("inside solid at tick " << n << " world " << wi);
                break;
            }
            const double pen = coltest::max_penetration(refs, r.s.origin, mins, maxs, gbsp::kMaskPlayerSolid);
            if (pen > 1e-3) {
                FAIL_CHECK("penetration " << pen << " at tick " << n << " world " << wi);
                break;
            }
            // Inside the room.
            if (std::fabs(r.s.origin.x) > 1024.0f || std::fabs(r.s.origin.y) > 1024.0f || r.s.origin.z < 0.0f ||
                r.s.origin.z > 512.0f) {
                FAIL_CHECK("left the room at tick " << n << " world " << wi);
                break;
            }
        }
    }
    MESSAGE("random worlds: " << total_ticks << " ticks, " << kicks << " velocity kicks, " << unstuck << " nudges");
    CHECK(total_ticks == kWorlds * kTicks);
}

TEST_CASE("pmove property: other players' boxes block like world brushes") {
    std::vector<game::PmoveBox> boxes(1);
    boxes[0].mins = Vec3(100, -16, 0.03125f);
    boxes[0].maxs = Vec3(132, 16, 72.03125f);
    TestWorld w;
    {
        CollisionBuilder b;
        b.add_box(Vec3(-1024, -1024, -64), Vec3(1024, 1024, 0));
        REQUIRE(w.collision.build(b.data()).ok());
    }
    w.pworld.set_boxes(Span<const game::PmoveBox>(boxes.data(), boxes.size()));
    Runner r = runner(w);
    REQUIRE(r.spawn_on_floor(0, 0, 0));
    r.steps(cmd(0.0f, 0.0f, 127), 64);
    CHECK(r.s.origin.x == doctest::Approx(100.0f - 16.0f - kDistEpsilon).epsilon(1e-4));
    // Boosting: a player standing on another player's head.
    r.s = game::pmove_spawn_state(Vec3(116, 0, 72.03125f + 36.0f + 10.0f));
    r.steps(cmd(0.0f), 32);
    CHECK(r.on_ground());
    CHECK(r.s.ground_model == -2);  // box 0
    CHECK(r.feet() == doctest::Approx(72.03125f + kDistEpsilon).epsilon(1e-4));
}

TEST_CASE("world_collision: compiled lab_movement.gbsp behaves like the replica") {
    const std::string path = grim_test::source_path("build/bsp/base/maps/lab_movement.gbsp");
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        MESSAGE("skipped: " << path << " not found (build it with grimc bridge)");
        return;
    }
    const std::vector<char> bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    BspMap map;
    REQUIRE(map.load(Span<const u8>(reinterpret_cast<const u8*>(bytes.data()), bytes.size())).ok());
    TestWorld w;
    REQUIRE(game::build_world_collision(map, w.collision).ok());
    CHECK(w.collision.model_count() == map.model_count());

    // Same jump apex and stairs as on the replica.
    Runner r = runner(w);
    REQUIRE(r.spawn(lab::kSpawn));
    CHECK(r.feet() == doctest::Approx(kDistEpsilon).epsilon(1e-3));
    const movelab::JumpResult j = movelab::measure_jump(r, lab::kSpawn.x, lab::kSpawn.y, 0.0f, -1);
    CHECK(j.apex == doctest::Approx(44.97f + kDistEpsilon).epsilon(0.0005));
    Runner s = runner(w);
    REQUIRE(s.spawn_on_floor(lab::stairs_cx(3), lab::stairs_y0() - 64.0f, 0.0f));
    s.steps(cmd(90.0f, 0.0f, 127), 192);
    CHECK(s.feet() == doctest::Approx(18.0f * 6.0f + kDistEpsilon).epsilon(1e-3));
    // The func_ladder volume is a brush model with ladder contents.
    const u32 c = w.pworld.box_contents(Vec3(600, lab::tower_y0() - 20.0f, 10), Vec3(610, lab::tower_y0() - 10.0f, 20));
    CHECK((c & gbsp::kContentsLadder) != 0);
    // The pool is water.
    CHECK((w.pworld.point_contents(Vec3(2048, 1280, -60)) & gbsp::kContentsWater) != 0);
    // Not loaded -> error.
    BspMap empty;
    CollisionWorld cw;
    CHECK_FALSE(game::build_world_collision(empty, cw).ok());
}

TEST_CASE("pmove benchmark: cost per tick, no heap allocation") {
    const TestWorld& w = lab_world();
    Rng rng(4242, 9);
    const std::vector<game::UserCmd> cmds = tour_commands(rng, 20000);
    Runner r = runner(w);
    r.s = game::pmove_spawn_state(lab::kSpawn);
    auto total_allocs = [] {
        i64 n = 0;
        for (usize t = 0; t < kMemTagCount; ++t) n += mem_stats(static_cast<MemTag>(t)).total_allocs;
        return n;
    };
    const i64 before = total_allocs();
    const f64 t0 = time_seconds();
    for (const game::UserCmd& c : cmds) r.step(c);
    const f64 t1 = time_seconds();
    CHECK(total_allocs() == before);
    MESSAGE("pmove_run: " << (t1 - t0) * 1e6 / static_cast<f64>(cmds.size()) << " us per tick (lab world, "
                          << cmds.size() << " ticks)");
}
