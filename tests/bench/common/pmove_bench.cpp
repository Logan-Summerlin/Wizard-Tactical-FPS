// game/shared pmove micro-benchmarks: one full pmove_run() tick (64 Hz) of a
// player in a box world, replayed from a recorded minute of scripted
// movement (see Recording below).
//
// World: a closed 2048 x 2048 x 512 room (floor, four walls, ceiling) with
// 24 crates, a staircase, a ramp and a low ceiling slab, so the player runs
// into obstacles, steps and slides like in a real round. The command stream
// turns the view 1 degree per tick (a ~220 u radius circle at run speed).
#include "bench.h"
#include "engine/collision/collision.h"
#include "engine/collision/collision_builder.h"
#include "engine/core/rng.h"
#include "game/shared/move_vars.h"
#include "game/shared/pmove.h"
#include "game/shared/usercmd.h"

using namespace grim;

namespace {

struct BoxWorld {
    CollisionWorld collision;
    game::CollisionPmoveWorld pworld;
    bool ok = false;
    BoxWorld() : pworld(&collision) {}
};

const BoxWorld& box_world() {
    static BoxWorld w;
    static const bool built = [] {
        CollisionBuilder b;
        b.add_box(Vec3(-1088, -1088, -64), Vec3(1088, 1088, 0));    // floor
        b.add_box(Vec3(-1088, -1088, 512), Vec3(1088, 1088, 576));  // ceiling
        b.add_box(Vec3(-1088, -1088, 0), Vec3(-1024, 1088, 512));   // walls
        b.add_box(Vec3(1024, -1088, 0), Vec3(1088, 1088, 512));
        b.add_box(Vec3(-1024, -1088, 0), Vec3(1024, -1024, 512));
        b.add_box(Vec3(-1024, 1024, 0), Vec3(1024, 1088, 512));
        Rng rng(0x9A0Eu);
        for (int i = 0; i < 24; ++i) {
            const f32 x = rng.range_f32(-900.0f, 900.0f);
            const f32 y = rng.range_f32(-900.0f, 900.0f);
            const f32 s = rng.range_f32(16.0f, 48.0f);
            const f32 h = rng.range_f32(16.0f, 64.0f);
            b.add_box(Vec3(x - s, y - s, 0), Vec3(x + s, y + s, h));
        }
        b.add_stairs(Vec3(-200, -400, 0), RampDir::PosX, 8, 16, 16, 128);
        b.add_ramp(Vec3(200, 300, 0), Vec2(256, 128), RampDir::NegY, 30.0f);
        b.add_box(Vec3(-600, 400, 48), Vec3(-400, 600, 64));  // crouch-height slab
        w.ok = w.collision.build(b.data()).ok();
        return w.ok;
    }();
    (void)built;
    return w;
}

enum class Style { Run, Jump, Crouch };

game::UserCmd make_cmd(u32 tick, Style style) {
    game::UserCmd c;
    const f32 yaw = static_cast<f32>(tick % 360u);
    game::usercmd_set_angles(c, Angles(0.0f, yaw, 0.0f));
    c.command_number = tick;
    c.tick = tick;
    c.forward = 127;
    c.side = static_cast<i8>((tick / 64u) % 3u == 0 ? 64 : 0);
    if (style == Style::Jump && (tick & 1u) == 0) c.buttons = game::kButtonJump;  // tap jump: no pogo hold
    if (style == Style::Crouch) c.buttons = game::kButtonDuck;
    return c;
}

// One minute (3840 ticks) of scripted movement is recorded once per style:
// the state before each tick and its command. A timed operation replays one
// recorded tick from its saved state, visiting the ticks in a seeded random
// order, so the per-tick average does not depend on the calibrated
// iteration count (a long run and a smoke run measure the same mix).
constexpr u32 kTicks = 3840;

struct Recording {
    game::PmoveState states[kTicks];
    game::UserCmd cmds[kTicks];
    u32 order[kTicks];
    bool ok = false;
};

const Recording& recording(Style style, const BoxWorld& w) {
    static Recording recs[3];
    static bool done[3] = {false, false, false};
    const usize si = static_cast<usize>(style);
    Recording& r = recs[si];
    if (done[si]) return r;
    done[si] = true;
    const game::MoveVars vars{};
    game::PmoveState st = game::pmove_spawn_state(Vec3(0.0f, -700.0f, 40.0f));
    r.ok = game::pmove_drop_to_floor(st, vars, w.pworld);
    for (u32 t = 0; t < kTicks; ++t) {
        r.cmds[t] = make_cmd(t, style);
        r.states[t] = st;
        const game::PmoveInput in{&r.cmds[t], 250.0f, 1.0f};
        game::pmove_run(st, in, vars, w.pworld, nullptr);
        const bool inside = st.origin.x > -1024.0f && st.origin.x < 1024.0f && st.origin.y > -1024.0f &&
                            st.origin.y < 1024.0f && st.origin.z > 0.0f && st.origin.z < 512.0f;
        r.ok = r.ok && inside;
    }
    Rng rng(0x0BDE5u + si);
    for (u32 t = 0; t < kTicks; ++t) r.order[t] = t;
    for (u32 t = kTicks - 1; t > 0; --t) {
        const u32 j = rng.next_below(t + 1);
        const u32 tmp = r.order[t];
        r.order[t] = r.order[j];
        r.order[j] = tmp;
    }
    return r;
}

void bench_pmove(grim_bench::State& state, Style style) {
    const BoxWorld& w = box_world();
    if (!w.ok) {
        state.error("box world build failed");
        return;
    }
    const Recording& rec = recording(style, w);
    if (!rec.ok) {
        state.error("the scripted player left the room or found no floor: pmove or the benchmark world is broken");
        return;
    }
    const game::MoveVars vars{};
    game::PmoveEvents ev;
    u32 i = 0;
    for (auto _ : state) {
        const u32 t = rec.order[i];
        game::PmoveState st = rec.states[t];
        const game::PmoveInput in{&rec.cmds[t], 250.0f, 1.0f};
        game::pmove_run(st, in, vars, w.pworld, &ev);
        i = i + 1 == kTicks ? 0 : i + 1;
        grim_bench::do_not_optimize(st);
    }
}

GRIM_BENCHMARK(bm_pmove_run, "pmove/tick_running",
               "one pmove_run tick: running and turning in a box room with crates, stairs and a ramp") {
    bench_pmove(state, Style::Run);
}

GRIM_BENCHMARK(bm_pmove_jump, "pmove/tick_jumping",
               "one pmove_run tick: running with jump tapped every other tick (bunny hops, landings)") {
    bench_pmove(state, Style::Jump);
}

GRIM_BENCHMARK(bm_pmove_crouch, "pmove/tick_crouching",
               "one pmove_run tick: crouch-walking and turning (crouched hull, unduck room checks)") {
    bench_pmove(state, Style::Crouch);
}

}  // namespace
