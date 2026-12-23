// pmove golden trajectories: scripted UserCmd streams compared with tests/golden/pmove/<name>.golden, every 8th tick
// within 1/64 unit and 1/64 u/s.
#include <doctest.h>

#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>
#include <vector>

#include "engine/core/hash.h"
#include "pmove_test_util.h"
#include "test_support.h"

using namespace grim;
using namespace pmtest;

namespace {

struct Scenario {
    std::string name;
    std::string description;
    const TestWorld* world;
    int ticks;
    std::function<void(Runner&)> setup;
    std::function<game::UserCmd(Runner&, int)> next;
    std::function<void(const Runner&)> verify = nullptr;  // behaviour the golden documents
    f32 item_speed = 250.0f;                              // Dagger
    game::MoveVars vars = {};
};

struct Sample {
    unsigned tick = 0;
    Vec3 origin, velocity;
    unsigned flags = 0;
};

// The samples of one run; `hash` covers the full state of every tick.
struct Recording {
    std::vector<Sample> samples;
    u64 hash = 0;
};

Recording record(const Scenario& sc) {
    Runner r = runner(*sc.world, sc.item_speed, sc.vars);
    sc.setup(r);
    Recording rec;
    Hasher64 h(0x676f6c64656e /* "golden" */);
    for (int n = 0; n < sc.ticks; ++n) {
        r.step(sc.next(r, n));
        const u64 sh = game::pmove_state_hash(r.s);
        h.update(&sh, sizeof(sh));
        if (n % 8 == 0 || n == sc.ticks - 1) {
            rec.samples.push_back({static_cast<unsigned>(n), r.s.origin, r.s.velocity, r.s.flags});
        }
    }
    rec.hash = h.digest();
    if (sc.verify) sc.verify(r);
    return rec;
}

std::string exact_vec(Vec3 v) {
    char buf[256];
    const f64 x = v.x, y = v.y, z = v.z;
    std::snprintf(buf, sizeof(buf), "%.6f %.6f %.6f | %a %a %a", x, y, z, x, y, z);
    return buf;
}

std::string golden_text(const Scenario& sc, const Recording& rec) {
    std::ostringstream o;
    char buf[256];
    o << "# Spellstrike pmove golden trajectory (tests/unit/pmove/pmove_golden_test.cpp).\n"
      << "# Compared with a tolerance of 1/64 unit and 1/64 u/s per sample; the state hash is informational.\n"
      << "# Regenerate ONLY with a design sign-off: grim_tests_pmove --update-goldens.\n"
      << "name " << sc.name << "\ndescription " << sc.description << "\n";
    const Sample& last = rec.samples.back();
    std::snprintf(buf, sizeof(buf), "movevars 0x%016llx\nitem_speed %g\nticks %d\n",
                  static_cast<unsigned long long>(game::move_vars_hash(sc.vars)), static_cast<f64>(sc.item_speed),
                  sc.ticks);
    o << buf << "final_origin " << exact_vec(last.origin) << "\nfinal_velocity " << exact_vec(last.velocity) << "\n";
    std::snprintf(buf, sizeof(buf), "final_flags 0x%x\nstate_hash 0x%016llx\nsamples %zu\n", last.flags,
                  static_cast<unsigned long long>(rec.hash), rec.samples.size());
    o << buf << "#  tick     origin.x     origin.y     origin.z   velocity.x   velocity.y   velocity.z  flags\n";
    for (const Sample& s : rec.samples) {
        std::snprintf(buf, sizeof(buf), "s %5u %12.6f %12.6f %12.6f %12.6f %12.6f %12.6f 0x%x\n", s.tick,
                      static_cast<f64>(s.origin.x), static_cast<f64>(s.origin.y), static_cast<f64>(s.origin.z),
                      static_cast<f64>(s.velocity.x), static_cast<f64>(s.velocity.y), static_cast<f64>(s.velocity.z),
                      s.flags);
        o << buf;
    }
    return o.str();
}

std::vector<Sample> read_samples(std::istream& in) {
    std::vector<Sample> out;
    for (std::string line; std::getline(in, line);) {
        Sample s;
        if (std::sscanf(line.c_str(), "s %u %f %f %f %f %f %f %x", &s.tick, &s.origin.x, &s.origin.y, &s.origin.z,
                        &s.velocity.x, &s.velocity.y, &s.velocity.z, &s.flags) == 8) {
            out.push_back(s);
        }
    }
    return out;
}

bool close(Vec3 a, Vec3 b) {
    constexpr f32 kTolerance = 1.0f / 64.0f;
    return std::fabs(a.x - b.x) <= kTolerance && std::fabs(a.y - b.y) <= kTolerance &&
           std::fabs(a.z - b.z) <= kTolerance;
}

// Compares with the committed file (or rewrites it with --update-goldens).
void check_golden(const Scenario& sc, const Recording& actual) {
    const std::string path = grim_test::source_path("tests/golden/pmove/") + sc.name + ".golden";
    if (grim_test::g_update_goldens) {
        std::ofstream(path, std::ios::binary) << golden_text(sc, actual);
        MESSAGE("golden updated: " << path);
        return;
    }
    std::ifstream in(path, std::ios::binary);
    REQUIRE_MESSAGE(static_cast<bool>(in), "missing golden " << path);
    const std::vector<Sample> expected = read_samples(in);
    REQUIRE(expected.size() == actual.samples.size());
    for (usize i = 0; i < expected.size(); ++i) {
        const Sample& e = expected[i];
        const Sample& a = actual.samples[i];
        if (e.tick == a.tick && close(e.origin, a.origin) && close(e.velocity, a.velocity)) continue;
        FAIL_CHECK("tick " << a.tick << ": origin " << exact_vec(a.origin) << " expected " << exact_vec(e.origin)
                           << ", velocity " << exact_vec(a.velocity) << " expected " << exact_vec(e.velocity));
        break;  // everything after the first difference follows from it
    }
}

// ---- Small worlds ----

const TestWorld& ceiling_world() {
    static const auto w = make_world([](CollisionBuilder& b) {
        b.add_box(Vec3(-512, -512, -64), Vec3(1024, 512, 0));
        b.add_box(Vec3(0, -512, 48), Vec3(256, 512, 128));  // a 48-unit crawl space
    });
    return *w;
}
const TestWorld& corner_world() {
    static const auto w = make_world([](CollisionBuilder& b) {
        b.add_box(Vec3(-1024, -1024, -64), Vec3(1024, 1024, 0));
        b.add_box(Vec3(256, -1024, 0), Vec3(320, 1024, 128));
        b.add_box(Vec3(-1024, 256, 0), Vec3(320, 320, 128));
    });
    return *w;
}
const TestWorld& ramp30_world() {
    static const auto w = make_world([](CollisionBuilder& b) {
        b.add_box(Vec3(-2048, -512, -64), Vec3(2048, 512, 0));
        b.add_ramp(Vec3(0, -512, 0), Vec2(512, 1024), RampDir::PosX, 30.0f);
        b.add_box(Vec3(512, -512, 0), Vec3(2048, 512, 295.6f));  // flat top after the crest
    });
    return *w;
}

// ---- Scenarios ----

using List = std::vector<Scenario>;
constexpr u16 kJump = game::kButtonJump, kDuck = game::kButtonDuck, kWalk = game::kButtonWalk;

const auto kRunForward = [](Runner&, int) { return cmd(0.0f, 0.0f, 127); };
const auto kStand = [](Runner&, int) { return cmd(0.0f); };
const auto kOnGround = [](const Runner& r) { CHECK(r.on_ground()); };
const auto kSpawnInLab = [](Runner& r) { r.spawn(lab::kSpawn); };
// Spawns on the floor at (x, y).
auto spawn_at(f32 x, f32 y = 0.0f, f32 floor_z = 0.0f) {
    return [x, y, floor_z](Runner& r) { r.spawn_on_floor(x, y, floor_z); };
}
// Spawns with the feet `height` above the floor of a flat world.
auto drop_from(f32 height) {
    return [height](Runner& r) { r.s = game::pmove_spawn_state(Vec3(0, 0, height + 36.0f + kDistEpsilon)); };
}

void add_jumps(List& out) {
    out.push_back({"jump_flat",
                   "Standing jump at the lab spawn: apex 44.97 + 1/32 on tick 21, lands on tick 43 (table B)",
                   &lab_world(), 64, kSpawnInLab,
                   [](Runner&, int n) { return cmd(0.0f, 0.0f, 0, 0, n == 0 ? kJump : 0); }, kOnGround});
    out.push_back({"crouch_jump_flat",
                   "Crouch-jump (duck held from the jump tick): apex 62.97 + 1/32, lands crouched on tick 47",
                   &lab_world(), 64, kSpawnInLab,
                   [](Runner&, int n) { return cmd(0.0f, 0.0f, 0, 0, n == 0 ? kDuck | kJump : kDuck); },
                   [](const Runner& r) { CHECK(game::pmove_ducked(r.s)); }});
}

void add_ground_speed(List& out) {
    out.push_back({"accel_dagger",
                   "Run from rest with the Dagger (250): 90% on tick 22, full speed on tick 31 (table D)", &lab_world(),
                   64, kSpawnInLab, kRunForward,
                   [](const Runner& r) { CHECK(r.speed2d() == doctest::Approx(250.0f)); }});
    out.push_back({"release_stop_dagger",
                   "Run 64 ticks then release: accurate (<= 85 u/s) on tick 14, stopped on tick 27", &lab_world(), 104,
                   kSpawnInLab, [](Runner&, int n) { return cmd(0.0f, 0.0f, n < 64 ? 127 : 0); },
                   [](const Runner& r) { CHECK(r.speed2d() == 0.0f); }});
    out.push_back({"counterstrafe_dagger",
                   "Strafe right 64 ticks then counter-strafe: accurate on tick 5, zero on tick 8", &lab_world(), 88,
                   kSpawnInLab, [](Runner&, int n) { return cmd(0.0f, 0.0f, 0, n < 64 ? 127 : -127); }});
    out.push_back({"crouch_walk_voidlance", "Crouch-walk with the Void Lance (200): 68 u/s reached (D-11 fix B)",
                   &lab_world(), 96, kSpawnInLab, [](Runner&, int) { return cmd(0.0f, 0.0f, 127, 0, kDuck); },
                   [](const Runner& r) { CHECK(r.speed2d() == doctest::Approx(68.0f).epsilon(1e-3)); }, 200.0f});
    out.push_back({"walk_dagger", "Walk with the Dagger: 130 u/s, silent", &lab_world(), 64, kSpawnInLab,
                   [](Runner&, int) { return cmd(0.0f, 0.0f, 127, 0, kWalk); },
                   [](const Runner& r) { CHECK(r.speed2d() == doctest::Approx(130.0f).epsilon(1e-3)); }});
    out.push_back({"tagged_run", "Running Dagger tagged at tick 64: 0.55x recovering over 0.4 s", &lab_world(), 128,
                   kSpawnInLab, [](Runner& r, int n) {
                       if (n == 64) game::pmove_apply_tag(r.s, r.vars);
                       return cmd(0.0f, 0.0f, 127);
                   }});
}

void add_air_strafing(List& out) {
    const f32 strip_y = lab::lane_cy(lab::kLaneBhop);
    out.push_back({"strafe_jump_ideal_dagger",
                   "Bhop strip: run, one ideal strafe-jump: landing speed 318.1 u/s (table F)", &lab_world(), 140,
                   spawn_at(64.0f, strip_y), [](Runner& r, int n) {
                       if (n < 64) return cmd(0.0f, 0.0f, 127);
                       if (n == 64) return autostrafe_cmd(r.s, 0.0f, kJump);
                       return r.on_ground() ? cmd(0.0f) : autostrafe_cmd(r.s, 0.0f);
                   }});
    // Runs for 64 ticks, then bunny-hops ten times with the ideal strafer.
    const auto hop = [&](const char* name, const char* description, f32 cap, u32 penalty) -> Scenario& {
        game::MoveVars v;
        v.bhop_cap = cap;
        v.landing_penalty = penalty;
        out.push_back({name, description, &lab_world(), 64 + 10 * 43 + 2, spawn_at(64.0f, strip_y),
                       [](Runner& r, int n) {
                           return n < 64 ? cmd(0.0f, 0.0f, 127) : autostrafe_cmd(r.s, 0.0f, r.on_ground() ? kJump : 0);
                       },
                       nullptr, 250.0f, v});
        return out.back();
    };
    const game::MoveVars defaults;
    hop("bhop10_dagger_cap115", "Bhop strip: 10 perfect hops, cap 1.15 with the D-12 landing penalty (avg ~272)", 1.15f,
        defaults.landing_penalty);
    hop("bhop10_dagger_cap120", "Bhop strip: 10 perfect hops, the default cap 1.20 with the D-12 landing penalty",
        defaults.bhop_cap, defaults.landing_penalty)
        .verify = [](const Runner& r) { CHECK(r.speed2d() <= 1.20f * 250.0f + 0.01f); };
    hop("bhop10_dagger_uncapped", "Bhop strip: 10 perfect hops, sv_bhop_cap 0 (Arena), avg ~493", 0.0f,
        defaults.landing_penalty)
        .verify = [](const Runner& r) { CHECK(r.speed2d() > 600.0f); };
    hop("bhop10_dagger_nopenalty", "Bhop strip: 10 perfect hops, cap 1.20, no landing penalty (avg ~316)",
        defaults.bhop_cap, 0);
    out.push_back({"landing_penalty_run",
                   "Run, jump, land and keep running: speed dips to 0.8x and recovers over 0.5 s", &flat_world(), 160,
                   spawn_at(0.0f), [](Runner&, int n) { return cmd(0.0f, 0.0f, 127, 0, n == 64 ? kJump : 0); }});
}

// One jump over a gap when the leading face of the hull reaches its edge (later take-offs lose speed to edge friction).
void add_gaps(List& out) {
    const auto gap = [&](const char* name, const char* description, int index, bool strafe, bool clears) {
        const f32 edge = lab::gap_x(index), width = lab::kGaps[index];
        out.push_back({name, description, &lab_world(), 120, spawn_at(edge - 220.0f, lab::lane_cy(lab::kLaneGaps)),
                       [edge, strafe](Runner& r, int) {
                           const f32 past_edge = r.s.origin.x + 16.0f - edge;
                           if (!r.on_ground()) return strafe ? autostrafe_cmd(r.s, 0.0f) : cmd(0.0f, 0.0f, 127);
                           if (past_edge >= 8.0f) return cmd(0.0f);
                           return cmd(0.0f, 0.0f, 127, 0, past_edge >= 0.0f ? kJump : 0);
                       },
                       [edge, width, clears](const Runner& r) {
                           CHECK(r.on_ground());
                           CHECK((r.feet() > -1.0f && r.s.origin.x + 16.0f > edge + width) == clears);
                       }});
    };
    gap("gap_160_jump",
        "Plain running jump over the 160 gap (Dagger, jump when the hull front reaches the edge): clears", 2, false,
        true);
    gap("gap_192_jump",
        "Plain running jump over the 192 gap (Dagger, jump when the hull front reaches the edge): falls into the pit",
        3, false, false);
    gap("gap_192_strafejump",
        "Ideal strafe-jump over the 192 gap (Dagger, jump when the hull front reaches the edge): clears", 3, true,
        true);
    gap("gap_224_strafejump",
        "Ideal strafe-jump over the 224 gap (Dagger, jump when the hull front reaches the edge): falls into the pit", 4,
        true, false);
}

void add_ledges_and_stairs(List& out) {
    const auto ledge = [&](const char* name, const char* description, int index, u16 held, bool mounts) {
        const f32 h = lab::kLedges[index];
        out.push_back(
            {name, description, &lab_world(), 96,
             spawn_at(lab::ledge_x0(index) - 16.25f, lab::lane_y0(lab::kLaneLedges) + 96.0f),
             [held](Runner&, int n) { return cmd(0.0f, 0.0f, 127, 0, static_cast<u16>(held | (n == 0 ? kJump : 0))); },
             [h, mounts](const Runner& r) { CHECK((r.on_ground() && r.feet() > h - 0.5f) == mounts); }});
    };
    ledge("ledge_40_jump", "Jump onto the 40 ledge from standing against it: mounted", 1, 0, true);
    ledge("ledge_48_jump", "Jump onto the 48 ledge from standing against it: not mounted", 2, 0, false);
    ledge("ledge_56_crouchjump", "Crouch-jump onto the 56 ledge from standing against it: mounted", 3, kDuck, true);
    ledge("ledge_64_crouchjump", "Crouch-jump onto the 64 ledge from standing against it: not mounted", 4, kDuck,
          false);

    const auto stairs = [&](const char* name, const char* description, int index) {
        const f32 h = lab::kStepHeights[index];
        out.push_back({name, description, &lab_world(), 128, spawn_at(lab::stairs_cx(index), lab::stairs_y0() - 64.0f),
                       [](Runner&, int) { return cmd(90.0f, 0.0f, 127); },
                       [h](const Runner& r) {
                           if (h <= 18.0f) CHECK(r.feet() > h * 5.0f);
                           if (h > 18.0f) CHECK(r.feet() < 1.0f);
                       }});
    };
    stairs("stairs_12", "Walk into the 12-unit staircase: walked up (step-slide)", 1);
    stairs("stairs_16", "Walk into the 16-unit staircase: walked up (step-slide)", 2);
    stairs("stairs_18", "Walk into the 18-unit staircase: walked up (step-slide)", 3);
    stairs("stairs_20", "Walk into the 20-unit staircase: blocked (sv_stepsize 18)", 4);
    out.push_back({"stairs_down_16",
                   "Walk down the 16-unit staircase from its landing: snapped to every step, never airborne",
                   &lab_world(), 96, spawn_at(lab::stairs_cx(2), lab::stairs_y0() + 232.0f, 96.0f),
                   [](Runner&, int) { return cmd(-90.0f, 0.0f, 127); },
                   [](const Runner& r) { CHECK(r.feet() == doctest::Approx(kDistEpsilon).epsilon(1e-3)); }});
}

void add_slopes(List& out) {
    const auto slope = [&](const char* name, const char* description, int index) {
        const f32 foot = lab::slope_platform_y() - lab::ramp_run(128.0f, lab::kSlopes[index]);
        out.push_back({name, description, &lab_world(), 224, spawn_at(lab::slope_cx(index), foot - 64.0f),
                       [](Runner&, int n) { return cmd(90.0f, 0.0f, n < 160 ? 127 : 0); }});
    };
    slope("slope_30_walk", "Run up the 30 degree ramp onto the 128 platform", 0);
    slope("slope_46_slide",
          "Run into the 46 degree ramp (normal z 0.695): never grounded on it, slides back on release", 2);
    out.push_back({"ramp_launch_30",
                   "Model B (D-13): 450 u/s up a 30 degree ramp leaves the ground (launch above 416 u/s)",
                   &ramp30_world(), 96,
                   [](Runner& r) {
                       r.spawn_on_floor(-40.0f, 0.0f, 0.0f);
                       r.s.velocity = Vec3(450.0f, 0.0f, 0.0f);
                   },
                   kRunForward});
    out.push_back({"surf_60", "Surf the lab's 60 degree slope at 900 u/s holding into it: no friction, never grounded",
                   &lab_world(), 128,
                   [](Runner& r) {
                       const f32 run = lab::ramp_run(lab::kSurfHeight, lab::kSurfAngle);
                       r.s = game::pmove_spawn_state(Vec3(1200.0f, lab::lane_y1(lab::kLaneSurf) - run * 0.5f, 260.0f));
                       r.s.velocity = Vec3(900.0f, 0.0f, 0.0f);
                   },
                   [](Runner&, int) { return cmd(0.0f, 0.0f, 0, -127); },
                   [](const Runner& r) { CHECK(r.s.velocity.x > 850.0f); }});
}

void add_ladder_and_water(List& out) {
    const f32 at_ladder = lab::tower_y0() - 32.5f;
    out.push_back({"ladder_climb", "Climb the func_ladder at 200 u/s and step onto the 320 tower", &lab_world(), 160,
                   spawn_at(640.0f, at_ladder), [](Runner&, int) { return cmd(90.0f, 0.0f, 127); },
                   [](const Runner& r) { CHECK(r.feet() > lab::kLadderTowerZ - 1.0f); }});
    out.push_back({"ladder_down_jumpoff", "Climb, look down (forward climbs down), jump off the ladder", &lab_world(),
                   96, spawn_at(640.0f, at_ladder), [](Runner&, int n) {
                       if (n < 50) return cmd(90.0f, n < 40 ? 0.0f : 45.0f, 127);
                       return cmd(90.0f, 0.0f, 0, 0, n == 50 ? kJump : 0);
                   }});
    out.push_back({"water_swim", "Walk into the pool, dive, swim, surface and water-jump out onto the far rim",
                   &lab_world(), 420, spawn_at(2048.0f, lab::kPoolY0 - 40.0f),
                   [](Runner&, int n) {
                       if (n >= 160) return cmd(90.0f, -30.0f, 127, 0, kJump);
                       return cmd(90.0f, n >= 32 && n < 96 ? 60.0f : 0.0f, 127);
                   },
                   [](const Runner& r) {
                       CHECK(r.on_ground());
                       CHECK(r.s.origin.y > lab::kPoolY1);
                   }});
}

void add_crouching(List& out) {
    out.push_back({"duck_under_ceiling",
                   "Crawl into a 48-unit tunnel, release duck inside (stays crouched, no jump), stand up outside",
                   &ceiling_world(), 420, spawn_at(-100.0f),
                   [](Runner&, int n) {
                       if (n < 170) return cmd(0.0f, 0.0f, n < 20 ? 0 : 127, 0, kDuck);
                       return cmd(0.0f, 0.0f, n < 180 ? 0 : 127, 0, n == 175 ? kJump : 0);
                   },
                   [](const Runner& r) {
                       CHECK_FALSE(game::pmove_ducked(r.s));
                       CHECK(r.s.origin.x > 272.0f);
                   }});
    out.push_back({"duck_spam_fatigue", "Duck toggled every 4 ticks: the 3rd press fatigues, then a slow 0.5 s crouch",
                   &flat_world(), 96, spawn_at(0.0f), [](Runner&, int n) {
                       const bool held = n < 24 ? ((n / 4) % 2 == 0) : n >= 40;
                       return cmd(0.0f, 0.0f, 0, 0, held ? kDuck : 0);
                   }});
}

void add_edges_and_falls(List& out) {
    out.push_back({"edge_friction", "Slide toward a ledge at 250 u/s with no input: edge friction stops it on the lip",
                   &edge_world(), 64,
                   [](Runner& r) {
                       r.spawn_on_floor(-30.0f, 0.0f, 0.0f);
                       r.s.velocity = Vec3(250.0f, 0.0f, 0.0f);
                   },
                   kStand, kOnGround});
    out.push_back({"edge_walk_off", "Run off a 192 ledge: falls, lands without damage (impact < 580)", &edge_world(),
                   128, spawn_at(-200.0f), kRunForward, [](const Runner& r) { CHECK(r.feet() < -190.0f); }});
    out.push_back({"corner_crease", "Run into a 60 degree V crease: slides into it and stops without jitter",
                   &crease_world(), 160, spawn_at(-200.0f, 30.0f), kRunForward});
    out.push_back({"corner_box", "Run diagonally into an inside box corner: stops 1/32 off both walls", &corner_world(),
                   128, spawn_at(0.0f), [](Runner&, int) { return cmd(45.0f, 0.0f, 127); }});
    out.push_back({"fall_256", "Drop 256 units: impact ~638 u/s, ~13 HP (table H)", &flat_world(), 72,
                   drop_from(256.0f), kStand});
    out.push_back({"fall_704", "Drop 704 units: impact ~1056 u/s, lethal (table H)", &flat_world(), 100,
                   drop_from(704.0f), kStand});
    out.push_back({"stuck_nudge", "Start 6 units inside the floor: nudged 8 up on the first tick, then lands",
                   &flat_world(), 24, [](Runner& r) { r.s = game::pmove_spawn_state(Vec3(0, 0, 30.0f)); }, kStand,
                   kOnGround});
}

}  // namespace

TEST_CASE("pmove goldens: scripted UserCmd streams match tests/golden/pmove") {
    List all;
    for (auto add : {add_jumps, add_ground_speed, add_air_strafing, add_gaps, add_ledges_and_stairs, add_slopes,
                     add_ladder_and_water, add_crouching, add_edges_and_falls}) {
        add(all);
    }
    for (const Scenario& sc : all) {
        CAPTURE(sc.name);
        const Recording rec = record(sc);
        check_golden(sc, rec);
        CHECK(record(sc).hash == rec.hash);  // no hidden state anywhere
    }
}
