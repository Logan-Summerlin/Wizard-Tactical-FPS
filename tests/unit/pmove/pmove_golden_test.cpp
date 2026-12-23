// pmove golden trajectories (PROJECT_PLAN 7.8, 18.1; movement-metrics.md 6).
//
// Each scenario drives pmove with a scripted UserCmd stream (some commands
// depend on the state, e.g. the ideal autostrafer; that stays deterministic)
// in the built-in lab world or a small purpose-built world, records the
// trajectory and compares it with tests/golden/pmove/<name>.golden (see
// golden_util.h for the format and the tolerance rules).
//
//   grim_tests_pmove -tc="pmove goldens*"           compare
//   grim_tests_pmove --update-goldens               rewrite (design sign-off only)
#include <doctest.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "engine/core/hash.h"
#include "golden_util.h"
#include "pmove_test_util.h"

using namespace grim;
using namespace pmtest;
namespace lab = movelab::lab;
using movelab::autostrafe_cmd;

namespace {

struct Scenario {
    std::string name;
    std::string description;
    const TestWorld* world = nullptr;
    f32 item_speed = 250.0f;
    game::MoveVars vars;
    int ticks = 64;
    std::function<void(Runner&)> setup;
    std::function<game::UserCmd(Runner&, int)> next;
    std::function<void(const Runner&)> verify;  // behaviour the golden documents
};

GoldenRecord record(const Scenario& sc) {
    Runner r(sc.world->pworld, sc.vars, sc.item_speed);
    sc.setup(r);
    GoldenRecord g;
    g.name = sc.name;
    g.description = sc.description;
    g.movevars_hash = game::move_vars_hash(sc.vars);
    g.item_speed = sc.item_speed;
    g.ticks = static_cast<unsigned>(sc.ticks);
    Hasher64 h(0x676f6c64656e /* "golden" */);
    for (int n = 0; n < sc.ticks; ++n) {
        r.step(sc.next(r, n));
        const u64 sh = game::pmove_state_hash(r.s);
        h.update(&sh, sizeof(sh));
        if (n % 8 == 0 || n == sc.ticks - 1) {
            GoldenSample s;
            s.tick = static_cast<unsigned>(n);
            s.origin = r.s.origin;
            s.velocity = r.s.velocity;
            s.flags = r.s.flags;
            g.samples.push_back(s);
        }
    }
    g.final_origin = r.s.origin;
    g.final_velocity = r.s.velocity;
    g.final_flags = r.s.flags;
    g.state_hash = h.digest();
    if (sc.verify) sc.verify(r);
    return g;
}

// ---- Small worlds ----------------------------------------------------------------

const TestWorld& ceiling_world() {
    static auto w = make_world([](CollisionBuilder& b) {
        b.add_box(Vec3(-512, -512, -64), Vec3(1024, 512, 0));
        b.add_box(Vec3(0, -512, 48), Vec3(256, 512, 128));  // 48-unit crawl space
    });
    return *w;
}

const TestWorld& edge_world() {
    static auto w = make_world([](CollisionBuilder& b) {
        b.add_box(Vec3(-2048, -512, -64), Vec3(0, 512, 0));     // platform ending at x = 0
        b.add_box(Vec3(0, -512, -256), Vec3(2048, 512, -192));  // floor 192 below
    });
    return *w;
}

const TestWorld& crease_world() {
    static auto w = make_world([](CollisionBuilder& b) {
        b.add_box(Vec3(-1024, -1024, -64), Vec3(1024, 1024, 0));
        b.add_yawed_box(Vec3(300, 120, 64), Vec3(200, 16, 64), 30.0f);
        b.add_yawed_box(Vec3(300, -120, 64), Vec3(200, 16, 64), -30.0f);
        b.add_box(Vec3(400, -1024, 0), Vec3(1024, 1024, 128));
    });
    return *w;
}

const TestWorld& corner_world() {
    static auto w = make_world([](CollisionBuilder& b) {
        b.add_box(Vec3(-1024, -1024, -64), Vec3(1024, 1024, 0));
        b.add_box(Vec3(256, -1024, 0), Vec3(320, 1024, 128));
        b.add_box(Vec3(-1024, 256, 0), Vec3(320, 320, 128));
    });
    return *w;
}

const TestWorld& ramp30_world() {
    static auto w = make_world([](CollisionBuilder& b) {
        b.add_box(Vec3(-2048, -512, -64), Vec3(2048, 512, 0));
        b.add_ramp(Vec3(0, -512, 0), Vec2(512, 1024), RampDir::PosX, 30.0f);
        b.add_box(Vec3(512, -512, 0), Vec3(2048, 512, 295.6f));  // flat top after the crest
    });
    return *w;
}

const TestWorld& open_world() {
    static auto w = make_world([](CollisionBuilder& b) { b.add_box(Vec3(-4096, -4096, -64), Vec3(4096, 4096, 0)); });
    return *w;
}

game::UserCmd none() { return cmd(0.0f); }

// Runs forward along +X for `run` ticks, then bunny hops with the ideal strafer.
game::UserCmd bhop_next(Runner& r, int n, int run) {
    if (n < run) return cmd(0.0f, 0.0f, 127);
    return autostrafe_cmd(r.s, 0.0f, r.on_ground() ? game::kButtonJump : 0);
}

// The list of golden scenarios, built one family at a time; scenarios() calls
// the families in the order of the list.
struct ScenarioList {
    std::vector<Scenario> out;
    const TestWorld* labw = &lab_world();

    void add(Scenario s) { out.push_back(std::move(s)); }

    void add_jumps();
    void add_ground_speed();
    void add_air_strafing();
    void add_gaps();
    void add_ledges_and_stairs();
    void add_slopes();
    void add_ladder_and_water();
    void add_crouching();
    void add_edges_and_falls();
};

// ---- Jumps ---------------------------------------------------------------------
void ScenarioList::add_jumps() {
    add({"jump_flat",
         "Standing jump at the lab spawn: apex 44.97 + 1/32 on tick 21, lands on tick 43 (table B)",
         labw,
         250,
         {},
         64,
         [](Runner& r) { r.spawn(lab::kSpawn); },
         [](Runner&, int n) { return cmd(0.0f, 0.0f, 0, 0, n == 0 ? game::kButtonJump : 0); },
         [](const Runner& r) { CHECK(r.on_ground()); }});
    add({"crouch_jump_flat",
         "Crouch-jump (duck held from the jump tick): apex 62.97 + 1/32, lands crouched on tick 47",
         labw,
         250,
         {},
         64,
         [](Runner& r) { r.spawn(lab::kSpawn); },
         [](Runner&, int n) { return cmd(0.0f, 0.0f, 0, 0, game::kButtonDuck | (n == 0 ? game::kButtonJump : 0)); },
         [](const Runner& r) { CHECK(game::pmove_ducked(r.s)); }});
}

// ---- Ground speed ------------------------------------------------------------------
void ScenarioList::add_ground_speed() {
    add({"accel_dagger",
         "Run from rest with the Dagger (250): 90% on tick 22, full speed on tick 31 (table D)",
         labw,
         250,
         {},
         64,
         [](Runner& r) { r.spawn(lab::kSpawn); },
         [](Runner&, int) { return cmd(0.0f, 0.0f, 127); },
         [](const Runner& r) { CHECK(r.speed2d() == doctest::Approx(250.0f)); }});
    add({"release_stop_dagger",
         "Run 64 ticks then release: accurate (<= 85 u/s) on tick 14, stopped on tick 27",
         labw,
         250,
         {},
         104,
         [](Runner& r) { r.spawn(lab::kSpawn); },
         [](Runner&, int n) { return cmd(0.0f, 0.0f, n < 64 ? 127 : 0); },
         [](const Runner& r) { CHECK(r.speed2d() == 0.0f); }});
    add({"counterstrafe_dagger",
         "Strafe right 64 ticks then counter-strafe: accurate on tick 5, zero on tick 8",
         labw,
         250,
         {},
         88,
         [](Runner& r) { r.spawn(lab::kSpawn); },
         [](Runner&, int n) { return cmd(0.0f, 0.0f, 0, n < 64 ? 127 : -127); },
         nullptr});
    add({"crouch_walk_voidlance",
         "Crouch-walk with the Void Lance (200): 68 u/s reached (D-11 fix B)",
         labw,
         200,
         {},
         96,
         [](Runner& r) { r.spawn(lab::kSpawn); },
         [](Runner&, int) { return cmd(0.0f, 0.0f, 127, 0, game::kButtonDuck); },
         [](const Runner& r) { CHECK(r.speed2d() == doctest::Approx(68.0f).epsilon(1e-3)); }});
    add({"walk_dagger",
         "Walk with the Dagger: 130 u/s, silent",
         labw,
         250,
         {},
         64,
         [](Runner& r) { r.spawn(lab::kSpawn); },
         [](Runner&, int) { return cmd(0.0f, 0.0f, 127, 0, game::kButtonWalk); },
         [](const Runner& r) { CHECK(r.speed2d() == doctest::Approx(130.0f).epsilon(1e-3)); }});
    add({"tagged_run",
         "Running Dagger tagged at tick 64: 0.55x recovering over 0.4 s",
         labw,
         250,
         {},
         128,
         [](Runner& r) { r.spawn(lab::kSpawn); },
         [](Runner& r, int n) {
             if (n == 64) game::pmove_apply_tag(r.s, r.vars);
             return cmd(0.0f, 0.0f, 127);
         },
         nullptr});
}

// ---- Air strafing and bunny hopping -----------------------------------------------
void ScenarioList::add_air_strafing() {
    const f32 strip_y = lab::lane_cy(lab::kLaneBhop);
    add({"strafe_jump_ideal_dagger",
         "Bhop strip: run, one ideal strafe-jump: landing speed 318.1 u/s (table F)",
         labw,
         250,
         {},
         140,
         [strip_y](Runner& r) { r.spawn_on_floor(64.0f, strip_y, 0.0f); },
         [](Runner& r, int n) {
             if (n < 64) return cmd(0.0f, 0.0f, 127);
             if (n == 64) return autostrafe_cmd(r.s, 0.0f, game::kButtonJump);
             return r.on_ground() ? cmd(0.0f) : autostrafe_cmd(r.s, 0.0f);
         },
         nullptr});
    {
        // The MVP cap (D-6 before arsenal v2), kept to show what a cap value does.
        game::MoveVars v;
        v.bhop_cap = 1.15f;
        add({"bhop10_dagger_cap115", "Bhop strip: 10 perfect hops, cap 1.15 with the D-12 landing penalty (avg ~272)",
             labw, 250, v, 64 + 10 * 43 + 2, [strip_y](Runner& r) { r.spawn_on_floor(64.0f, strip_y, 0.0f); },
             [](Runner& r, int n) { return bhop_next(r, n, 64); }, nullptr});
    }
    // The default cap, 1.20 (arsenal-v2 5, D-6 revised): never above 1.20 x 250 u/s.
    add({"bhop10_dagger_cap120",
         "Bhop strip: 10 perfect hops, the default cap 1.20 with the D-12 landing penalty",
         labw,
         250,
         {},
         64 + 10 * 43 + 2,
         [strip_y](Runner& r) { r.spawn_on_floor(64.0f, strip_y, 0.0f); },
         [](Runner& r, int n) { return bhop_next(r, n, 64); },
         [](const Runner& r) { CHECK(r.speed2d() <= 1.20f * 250.0f + 0.01f); }});
    {
        game::MoveVars v;
        v.bhop_cap = 0.0f;
        add({"bhop10_dagger_uncapped", "Bhop strip: 10 perfect hops, sv_bhop_cap 0 (Arena), avg ~493", labw, 250, v,
             64 + 10 * 43 + 2, [strip_y](Runner& r) { r.spawn_on_floor(64.0f, strip_y, 0.0f); },
             [](Runner& r, int n) { return bhop_next(r, n, 64); },
             [](const Runner& r) { CHECK(r.speed2d() > 600.0f); }});
    }
    {
        game::MoveVars v;
        v.landing_penalty = 0;
        add({"bhop10_dagger_nopenalty", "Bhop strip: 10 perfect hops, cap 1.20, no landing penalty (avg ~316)", labw,
             250, v, 64 + 10 * 43 + 2, [strip_y](Runner& r) { r.spawn_on_floor(64.0f, strip_y, 0.0f); },
             [](Runner& r, int n) { return bhop_next(r, n, 64); }, nullptr});
    }
    add({"landing_penalty_run",
         "Run, jump, land and keep running: speed dips to 0.8x and recovers over 0.5 s",
         &open_world(),
         250,
         {},
         160,
         [](Runner& r) { r.spawn_on_floor(0, 0, 0); },
         [](Runner&, int n) { return cmd(0.0f, 0.0f, 127, 0, n == 64 ? game::kButtonJump : 0); },
         nullptr});
}

// ---- Gaps (lane 1) --------------------------------------------------------------
// Jump once, when the leading face of the hull reaches the edge (later
// take-offs lose speed to edge friction).
void ScenarioList::add_gaps() {
    const f32 gap_y = lab::lane_cy(lab::kLaneGaps);
    struct GapCase {
        const char* name;
        int index;
        bool strafe;
        bool clears;
    };
    for (const GapCase gc :
         {GapCase{"gap_160_jump", 2, false, true}, GapCase{"gap_192_jump", 3, false, false},
          GapCase{"gap_192_strafejump", 3, true, true}, GapCase{"gap_224_strafejump", 4, true, false}}) {
        const f32 edge = lab::gap_x(gc.index);
        const f32 width = lab::kGaps[gc.index];
        const bool strafe = gc.strafe;
        Scenario s;
        s.name = gc.name;
        s.description = std::string(strafe ? "Ideal strafe-jump" : "Plain running jump") + " over the " +
                        std::to_string(static_cast<int>(width)) +
                        " gap (Dagger, jump when the hull front reaches the edge): " +
                        (gc.clears ? "clears" : "falls into the pit");
        s.world = labw;
        s.ticks = 120;
        s.setup = [edge, gap_y](Runner& r) { r.spawn_on_floor(edge - 220.0f, gap_y, 0.0f); };
        s.next = [edge, strafe](Runner& r, int) {
            const bool before_gap = r.s.origin.x + 16.0f < edge + 8.0f;
            if (r.on_ground() && before_gap && r.s.origin.x + 16.0f >= edge)
                return cmd(0.0f, 0.0f, 127, 0, game::kButtonJump);
            if (!r.on_ground() && strafe) return autostrafe_cmd(r.s, 0.0f);
            return cmd(0.0f, 0.0f, r.on_ground() && !before_gap ? 0 : 127);
        };
        const bool clears = gc.clears;
        s.verify = [edge, width, clears](const Runner& r) {
            CHECK(r.on_ground());
            CHECK((r.feet() > -1.0f && r.s.origin.x + 16.0f > edge + width) == clears);
        };
        add(s);
    }
}

// ---- Ledges and stairs (lane 3) ----------------------------------------------------
void ScenarioList::add_ledges_and_stairs() {
    const f32 ledge_y = lab::lane_y0(lab::kLaneLedges) + 96.0f;
    struct LedgeCase {
        const char* name;
        int index;
        bool crouch;
        bool mounts;
    };
    for (const LedgeCase lc :
         {LedgeCase{"ledge_40_jump", 1, false, true}, LedgeCase{"ledge_48_jump", 2, false, false},
          LedgeCase{"ledge_56_crouchjump", 3, true, true}, LedgeCase{"ledge_64_crouchjump", 4, true, false}}) {
        const f32 x0 = lab::ledge_x0(lc.index);
        const f32 h = lab::kLedges[lc.index];
        Scenario s;
        s.name = lc.name;
        s.description = std::string(lc.crouch ? "Crouch-jump" : "Jump") + " onto the " +
                        std::to_string(static_cast<int>(h)) +
                        " ledge from standing against it: " + (lc.mounts ? "mounted" : "not mounted");
        s.world = labw;
        s.ticks = 96;
        s.setup = [x0, ledge_y](Runner& r) { r.spawn_on_floor(x0 - 16.25f, ledge_y, 0.0f); };
        const bool crouch = lc.crouch;
        s.next = [crouch](Runner&, int n) {
            u16 b = n == 0 ? game::kButtonJump : 0;
            if (crouch) b |= game::kButtonDuck;
            return cmd(0.0f, 0.0f, 127, 0, b);
        };
        const bool mounts = lc.mounts;
        s.verify = [mounts, h](const Runner& r) { CHECK((r.on_ground() && r.feet() > h - 0.5f) == mounts); };
        add(s);
    }
    for (int si : {1, 2, 3, 4}) {
        const f32 h = lab::kStepHeights[si];
        Scenario s;
        s.name = "stairs_" + std::to_string(static_cast<int>(h));
        s.description = "Walk into the " + std::to_string(static_cast<int>(h)) +
                        "-unit staircase: " + (h <= 18.0f ? "walked up (step-slide)" : "blocked (sv_stepsize 18)");
        s.world = labw;
        s.ticks = 128;
        s.setup = [si](Runner& r) { r.spawn_on_floor(lab::stairs_cx(si), lab::stairs_y0() - 64.0f, 0.0f); };
        s.next = [](Runner&, int) { return cmd(90.0f, 0.0f, 127); };
        s.verify = [h](const Runner& r) {
            if (h <= 18.0f) CHECK(r.feet() > h * 5.0f);
            if (h > 18.0f) CHECK(r.feet() < 1.0f);
        };
        add(s);
    }
    add({"stairs_down_16",
         "Walk down the 16-unit staircase from its landing: snapped to every step, never airborne",
         labw,
         250,
         {},
         96,
         [](Runner& r) { r.spawn_on_floor(lab::stairs_cx(2), lab::stairs_y0() + 6.0f * 32.0f + 40.0f, 6.0f * 16.0f); },
         [](Runner&, int) { return cmd(-90.0f, 0.0f, 127); },
         [](const Runner& r) { CHECK(r.feet() == doctest::Approx(kDistEpsilon).epsilon(1e-3)); }});
}

// ---- Slopes (lane 4) and model B ---------------------------------------------------
void ScenarioList::add_slopes() {
    for (int si : {0, 2}) {
        const f32 angle = lab::kSlopes[si];
        Scenario s;
        s.name = si == 0 ? "slope_30_walk" : "slope_46_slide";
        s.description =
            si == 0 ? "Run up the 30 degree ramp onto the 128 platform"
                    : "Run into the 46 degree ramp (normal z 0.695): never grounded on it, slides back on release";
        s.world = labw;
        s.ticks = 224;
        s.setup = [si, angle](Runner& r) {
            r.spawn_on_floor(lab::slope_cx(si), lab::slope_platform_y() - lab::ramp_run(128.0f, angle) - 64.0f, 0.0f);
        };
        s.next = [](Runner&, int n) { return cmd(90.0f, 0.0f, n < 160 ? 127 : 0); };
        add(s);
    }
    add({"ramp_launch_30",
         "Model B (D-13): 450 u/s up a 30 degree ramp leaves the ground (launch above 416 u/s)",
         &ramp30_world(),
         250,
         {},
         96,
         [](Runner& r) {
             r.spawn_on_floor(-40.0f, 0.0f, 0.0f);
             r.s.velocity = Vec3(450.0f, 0.0f, 0.0f);
         },
         [](Runner&, int) { return cmd(0.0f, 0.0f, 127); },
         nullptr});
    add({"surf_60",
         "Surf the lab's 60 degree slope at 900 u/s holding into it: no friction, never grounded",
         labw,
         250,
         {},
         128,
         [](Runner& r) {
             const f32 run = lab::ramp_run(lab::kSurfHeight, lab::kSurfAngle);
             r.s = game::pmove_spawn_state(Vec3(1200.0f, lab::lane_y1(lab::kLaneSurf) - run * 0.5f, 260.0f));
             r.s.velocity = Vec3(900.0f, 0.0f, 0.0f);
         },
         [](Runner&, int) { return cmd(0.0f, 0.0f, 0, -127); },
         [](const Runner& r) { CHECK(r.s.velocity.x > 850.0f); }});
}

// ---- Ladder and water (lane 5) ------------------------------------------------------
void ScenarioList::add_ladder_and_water() {
    const f32 ladder_front = lab::tower_y0() - 16.0f;
    add({"ladder_climb",
         "Climb the func_ladder at 200 u/s and step onto the 320 tower",
         labw,
         250,
         {},
         160,
         [ladder_front](Runner& r) { r.spawn_on_floor(640.0f, ladder_front - 16.5f, 0.0f); },
         [](Runner&, int) { return cmd(90.0f, 0.0f, 127); },
         [](const Runner& r) { CHECK(r.feet() > lab::kLadderTowerZ - 1.0f); }});
    add({"ladder_down_jumpoff",
         "Climb, look down (forward climbs down), jump off the ladder",
         labw,
         250,
         {},
         96,
         [ladder_front](Runner& r) { r.spawn_on_floor(640.0f, ladder_front - 16.5f, 0.0f); },
         [](Runner&, int n) {
             if (n < 40) return cmd(90.0f, 0.0f, 127);
             if (n < 50) return cmd(90.0f, 45.0f, 127);
             return cmd(90.0f, 0.0f, 0, 0, n == 50 ? game::kButtonJump : 0);
         },
         nullptr});
    add({"water_swim",
         "Walk into the pool, dive, swim, surface and water-jump out onto the far rim",
         labw,
         250,
         {},
         420,
         [](Runner& r) { r.spawn_on_floor(2048.0f, lab::kPoolY0 - 40.0f, 0.0f); },
         [](Runner&, int n) {
             if (n < 32) return cmd(90.0f, 0.0f, 127);
             if (n < 96) return cmd(90.0f, 60.0f, 127);
             if (n < 160) return cmd(90.0f, 0.0f, 127);
             return cmd(90.0f, -30.0f, 127, 0, game::kButtonJump);
         },
         [](const Runner& r) {
             CHECK(r.on_ground());
             CHECK(r.s.origin.y > lab::kPoolY1);
         }});
}

// ---- Crouching ------------------------------------------------------------------------
void ScenarioList::add_crouching() {
    add({"duck_under_ceiling",
         "Crawl into a 48-unit tunnel, release duck inside (stays crouched, no jump), stand up outside",
         &ceiling_world(),
         250,
         {},
         420,
         [](Runner& r) { r.spawn_on_floor(-100.0f, 0.0f, 0.0f); },
         [](Runner&, int n) {
             if (n < 20) return cmd(0.0f, 0.0f, 0, 0, game::kButtonDuck);
             if (n < 170) return cmd(0.0f, 0.0f, 127, 0, game::kButtonDuck);
             if (n < 180) return cmd(0.0f, 0.0f, 0, 0, n == 175 ? game::kButtonJump : 0);
             return cmd(0.0f, 0.0f, 127);
         },
         [](const Runner& r) {
             CHECK_FALSE(game::pmove_ducked(r.s));
             CHECK(r.s.origin.x > 272.0f);
         }});
    add({"duck_spam_fatigue",
         "Duck toggled every 4 ticks: the 3rd press fatigues, then a slow 0.5 s crouch",
         &open_world(),
         250,
         {},
         96,
         [](Runner& r) { r.spawn_on_floor(0, 0, 0); },
         [](Runner&, int n) {
             const bool held = n < 24 ? ((n / 4) % 2 == 0) : n >= 40;
             return cmd(0.0f, 0.0f, 0, 0, held ? game::kButtonDuck : 0);
         },
         nullptr});
}

// ---- Edges, creases, falls, stuck ---------------------------------------------------------
void ScenarioList::add_edges_and_falls() {
    add({"edge_friction",
         "Slide toward a ledge at 250 u/s with no input: edge friction stops it on the lip",
         &edge_world(),
         250,
         {},
         64,
         [](Runner& r) {
             r.spawn_on_floor(-30.0f, 0.0f, 0.0f);
             r.s.velocity = Vec3(250.0f, 0.0f, 0.0f);
         },
         [](Runner&, int) { return none(); },
         [](const Runner& r) { CHECK(r.on_ground()); }});
    add({"edge_walk_off",
         "Run off a 192 ledge: falls, lands without damage (impact < 580)",
         &edge_world(),
         250,
         {},
         128,
         [](Runner& r) { r.spawn_on_floor(-200.0f, 0.0f, 0.0f); },
         [](Runner&, int) { return cmd(0.0f, 0.0f, 127); },
         [](const Runner& r) { CHECK(r.feet() < -190.0f); }});
    add({"corner_crease",
         "Run into a 60 degree V crease: slides into it and stops without jitter",
         &crease_world(),
         250,
         {},
         160,
         [](Runner& r) { r.spawn_on_floor(-200.0f, 30.0f, 0.0f); },
         [](Runner&, int) { return cmd(0.0f, 0.0f, 127); },
         nullptr});
    add({"corner_box",
         "Run diagonally into an inside box corner: stops 1/32 off both walls",
         &corner_world(),
         250,
         {},
         128,
         [](Runner& r) { r.spawn_on_floor(0.0f, 0.0f, 0.0f); },
         [](Runner&, int) { return cmd(45.0f, 0.0f, 127); },
         nullptr});
    add({"fall_256",
         "Drop 256 units: impact ~638 u/s, ~13 HP (table H)",
         &open_world(),
         250,
         {},
         72,
         [](Runner& r) { r.s = game::pmove_spawn_state(Vec3(0, 0, 256.0f + 36.0f + kDistEpsilon)); },
         [](Runner&, int) { return none(); },
         nullptr});
    add({"fall_704",
         "Drop 704 units: impact ~1056 u/s, lethal (table H)",
         &open_world(),
         250,
         {},
         100,
         [](Runner& r) { r.s = game::pmove_spawn_state(Vec3(0, 0, 704.0f + 36.0f + kDistEpsilon)); },
         [](Runner&, int) { return none(); },
         nullptr});
    add({"stuck_nudge",
         "Start 6 units inside the floor: nudged 8 up on the first tick, then lands",
         &open_world(),
         250,
         {},
         24,
         [](Runner& r) { r.s = game::pmove_spawn_state(Vec3(0, 0, 30.0f)); },
         [](Runner&, int) { return none(); },
         [](const Runner& r) { CHECK(r.on_ground()); }});
}

std::vector<Scenario> scenarios() {
    ScenarioList list;
    list.add_jumps();
    list.add_ground_speed();
    list.add_air_strafing();
    list.add_gaps();
    list.add_ledges_and_stairs();
    list.add_slopes();
    list.add_ladder_and_water();
    list.add_crouching();
    list.add_edges_and_falls();
    return list.out;
}

}  // namespace

TEST_CASE("pmove goldens: scripted UserCmd streams match tests/golden/pmove") {
    const std::vector<Scenario> all = scenarios();
    for (const Scenario& sc : all) {
        CAPTURE(sc.name);
        const GoldenRecord g = record(sc);
        check_golden(g);
        // Recording twice is bit-identical (no hidden state anywhere).
        const GoldenRecord again = record(sc);
        CHECK(again.state_hash == g.state_hash);
    }
    MESSAGE(all.size() << " golden scenarios");
}

TEST_CASE("pmove goldens: format round trip and tolerance") {
    GoldenRecord g;
    g.name = "roundtrip";
    g.description = "a b c";
    g.movevars_hash = 0x0123456789abcdefull;
    g.item_speed = 221.0f;
    g.ticks = 9;
    g.final_origin = Vec3(1.0f / 3.0f, -2.5f, 1e-7f);
    g.final_velocity = Vec3(250.0f, 0.0f, -0.0f);
    g.state_hash = 42;
    GoldenSample s;
    s.tick = 8;
    s.origin = Vec3(1, 2, 3);
    s.flags = 3;
    g.samples.push_back(s);
    GoldenRecord p;
    std::string err;
    REQUIRE(golden_parse(golden_to_text(g), &p, &err));
    CHECK(p.name == g.name);
    CHECK(p.description == g.description);
    CHECK(p.movevars_hash == g.movevars_hash);
    CHECK(p.ticks == 9);
    CHECK(p.final_origin == g.final_origin);  // hex floats are exact
    CHECK(p.final_velocity.x == 250.0f);
    CHECK(p.samples.size() == 1);
    CHECK(p.samples[0].flags == 3u);
    GoldenRecord bad;
    CHECK_FALSE(golden_parse("bogus line\n", &bad, &err));
    CHECK_FALSE(golden_parse("samples 2\ns 0 0 0 0 0 0 0 0x0\n", &bad, &err));
}
