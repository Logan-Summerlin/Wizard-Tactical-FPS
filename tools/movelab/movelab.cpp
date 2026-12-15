// movelab scenarios and the Markdown report (see movelab.h).
#include "tools/movelab/movelab.h"

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "engine/bsp/entity_list.h"
#include "engine/collision/collision_builder.h"
#include "tools/movelab/lab_scenarios.h"

namespace movelab {

namespace {

using grim::kDistEpsilon;
using grim::TraceResult;

std::string fmt(const char* f, ...) GRIM_PRINTF_FMT(1, 2);
std::string fmt(const char* f, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, f);
    std::vsnprintf(buf, sizeof(buf), f, ap);
    va_end(ap);
    return buf;
}

std::string ms(int ticks) {
    if (ticks < 0) return "never";
    return fmt("%d (%.0f ms)", ticks, static_cast<double>(ticks) * 1000.0 / 64.0);
}

// A small built world for synthetic measurements (ledge limits, launches, falls).
struct OwnedWorld {
    grim::CollisionWorld collision;
    game::CollisionPmoveWorld pworld;
    OwnedWorld() : pworld(&collision) {}
};
template <typename Fn>
std::unique_ptr<OwnedWorld> build(Fn&& fn) {
    auto w = std::make_unique<OwnedWorld>();
    grim::CollisionBuilder b;
    fn(b);
    if (!w->collision.build(b.data()).ok()) return nullptr;
    return w;
}

// Height of the first floor below (x, y, z_from) (ray), NaN when none.
float probe_floor(const game::PmoveWorld& w, float x, float y, float z_from, float depth) {
    const TraceResult tr =
        w.trace(Vec3(x, y, z_from), Vec3(x, y, z_from - depth), Vec3(), Vec3(), grim::gbsp::kMaskPlayerSolid);
    if (tr.start_solid || !tr.hit()) return std::nanf("");
    return tr.end_pos.z;
}

bool feature_ok(const LabContext& ctx, std::string& out, const char* what, float x, float y, float expect_z) {
    const float z = probe_floor(*ctx.world, x, y, expect_z + 64.0f, 256.0f);
    if (std::isfinite(z) && std::fabs(z - expect_z) < 0.5f) return true;
    out += fmt("* **%s not found**: expected a floor at z = %.1f under (%.0f, %.0f), probe found %.2f\n", what,
               static_cast<double>(expect_z), static_cast<double>(x), static_cast<double>(y), static_cast<double>(z));
    return false;
}

Runner make_runner(const LabContext& ctx, float item) { return Runner(*ctx.world, ctx.vars, item); }

float spawn_floor(const LabContext& ctx) {
    Runner r = make_runner(ctx, ctx.item_speed);
    if (!r.spawn(ctx.spawn)) return std::nanf("");
    return r.feet() - kDistEpsilon;
}

// ---------------------------------------------------------------------------
// Scenarios
// ---------------------------------------------------------------------------

int sc_jump(const LabContext& ctx, std::string& out, bool crouch) {
    const float floor = spawn_floor(ctx);
    out += crouch ? "### Crouch-jump (table B)\n\n" : "### Jump (table B)\n\n";
    if (!std::isfinite(floor)) {
        out += "* no floor under the spawn point\n\n";
        return 1;
    }
    out +=
        "| Variant | Apex (hull bottom above floor) | Apex tick | Landed on tick | Sheet |\n|---|---:|---:|---:|---|\n";
    Runner r = make_runner(ctx, ctx.item_speed);
    if (!crouch) {
        const JumpResult j = measure_jump(r, ctx.spawn.x, ctx.spawn.y, floor, -1);
        out += fmt("| standing jump | %.3f | %d | %d | 44.97 (+1/32 rest) on tick 21, lands tick 43 |\n",
                   static_cast<double>(j.apex), j.apex_tick + 1, j.land_tick + 1);
    } else {
        // Ticks are 1-based with the jump tick as tick 1 (the sheet's "air tick").
        for (int tick : {1, 8, 16, 21, 24, 30}) {
            const JumpResult j = measure_jump(r, ctx.spawn.x, ctx.spawn.y, floor, tick - 1);
            out += fmt("| duck from tick %d | %.3f | %d | %d | %s |\n", tick, static_cast<double>(j.apex),
                       j.apex_tick + 1, j.land_tick + 1,
                       tick <= 21 ? "62.97 (+1/32), lands crouched on 47" : (tick == 24 ? "62.36" : "55.88"));
        }
    }
    out += "\n";
    return 0;
}

float ledge_limit(const LabContext& ctx, bool crouch) {
    float lo = crouch ? 56.0f : 40.0f;
    float hi = crouch ? 66.0f : 48.0f;
    for (int it = 0; it < 16; ++it) {
        const float mid = (lo + hi) * 0.5f;
        auto w = build([mid](grim::CollisionBuilder& b) {
            b.add_box(Vec3(-1024, -1024, -64), Vec3(1024, 1024, 0));
            b.add_box(Vec3(0, -256, 0), Vec3(512, 256, mid));
        });
        Runner r(w->pworld, ctx.vars, ctx.item_speed);
        if (try_ledge(r, 0.0f, 0.0f, 0.0f, mid, crouch)) {
            lo = mid;
        } else {
            hi = mid;
        }
    }
    return lo;
}

int sc_ledges(const LabContext& ctx, std::string& out) {
    int missing = 0;
    out += "### Ledges (tables A/B, PROJECT_PLAN 7.7, 14.1)\n\n";
    out +=
        fmt("Highest ledge mounted from standing against it (bisection in a built-in world): **jump %.3f**, "
            "**crouch-jump %.3f** (sheet: 44.94 / 62.94 = apex - 1/32; the player itself rests 1/32 above the floor, "
            "which gives the 1/32 back).\n\n",
            static_cast<double>(ledge_limit(ctx, false)), static_cast<double>(ledge_limit(ctx, true)));
    struct L {
        float h;
        float face;  // face coordinate along the approach axis
        float y;     // position across
        bool along_x;
    };
    std::vector<L> ledges;
    if (ctx.kind == MapKind::Lab) {
        const float y = lab::lane_y0(lab::kLaneLedges) + 96.0f;
        for (int i = 0; i < 5; ++i) {
            if (feature_ok(ctx, out, fmt("ledge %.0f", static_cast<double>(lab::kLedges[i])).c_str(),
                           lab::ledge_x0(i) + 96.0f, y, lab::kLedges[i])) {
                ledges.push_back({lab::kLedges[i], lab::ledge_x0(i), y, true});
            } else {
                ++missing;
            }
        }
    } else if (ctx.kind == MapKind::Box) {
        // gb_box: ledges against the south wall (y -1024..-896), approached moving -Y.
        if (feature_ok(ctx, out, "ledge 40", -384.0f, -960.0f, 40.0f))
            ledges.push_back({40.0f, -896.0f, -384.0f, false});
        if (feature_ok(ctx, out, "ledge 56", 0.0f, -960.0f, 56.0f)) ledges.push_back({56.0f, -896.0f, 0.0f, false});
    }
    if (!ledges.empty()) {
        out += "\n| Ledge | Jump | Crouch-jump | Map rule (14.1) |\n|---:|---|---|---|\n";
        for (const L& l : ledges) {
            bool res[2];
            for (int c = 0; c < 2; ++c) {
                Runner r = make_runner(ctx, ctx.item_speed);
                if (l.along_x) {
                    res[c] = try_ledge(r, l.face, l.y, 0.0f, l.h, c == 1);
                } else {
                    // Approach along -Y: stand against the +Y face.
                    r.spawn_on_floor(l.y, l.face + 16.0f + 0.25f, 0.0f);
                    for (int n = 0; n < 96; ++n) {
                        u16 b = n == 0 ? game::kButtonJump : 0;
                        if (c == 1) b |= game::kButtonDuck;
                        r.step(cmd(-90.0f, 0.0f, 127, 0, b));
                    }
                    res[c] = r.on_ground() && r.feet() > l.h - 0.5f;
                }
            }
            const char* rule = l.h <= 40.0f ? "jump" : (l.h <= 56.0f ? "crouch-jump only" : "no climb");
            out += fmt("| %.0f | %s | %s | %s |\n", static_cast<double>(l.h), res[0] ? "mounted" : "no",
                       res[1] ? "mounted" : "no", rule);
        }
    }
    out += "\n";
    return missing;
}

int sc_accel(const LabContext& ctx, std::string& out) {
    const float floor = spawn_floor(ctx);
    if (!std::isfinite(floor)) return 1;
    out += "### Ground acceleration (table D) and slow states (table E, D-11 fix B)\n\n";
    out += "| Item speed | 0->50% | 0->90% | 0->100% | 0->240 u/s |\n|---:|---:|---:|---:|---:|\n";
    for (float item : {250.0f, 240.0f, 221.0f, 200.0f, 140.0f}) {
        Runner r = make_runner(ctx, item);
        const AccelResult a = measure_accel(r, ctx.spawn.x, ctx.spawn.y, floor, ctx.spawn_yaw);
        out += fmt("| %.0f | %s | %s | %s | %s |\n", static_cast<double>(item), ms(a.t50).c_str(), ms(a.t90).c_str(),
                   ms(a.t100).c_str(), ms(a.t240).c_str());
    }
    out += "\nSheet (Dagger 250): 50% on tick 9, 90% on 22, 100% on 31.\n\n";
    out += "| State | Target (u/s) | Seconds to 90% | Sheet fix B |\n|---|---:|---:|---:|\n";
    struct S {
        const char* name;
        float item;
        u16 buttons;
        float scale;
        float status;
        const char* sheet;
    };
    const S states[] = {{"Dagger walk", 250, game::kButtonWalk, 0.52f, 1.0f, "0.41"},
                        {"Dagger crouch", 250, game::kButtonDuck, 0.34f, 1.0f, "0.28"},
                        {"Void Lance crouch", 200, game::kButtonDuck, 0.34f, 1.0f, "0.22"},
                        {"Bulwark walk", 140, game::kButtonWalk, 0.52f, 1.0f, "0.23"},
                        {"Dagger walk in Rime", 250, game::kButtonWalk, 0.52f, 0.55f, "0.23"},
                        {"Bulwark crouch in Rime", 140, game::kButtonDuck, 0.34f, 0.55f, "0.08"}};
    for (const S& s : states) {
        Runner r = make_runner(ctx, s.item);
        r.speed_scale = s.status;
        r.spawn_on_floor(ctx.spawn.x, ctx.spawn.y, floor);
        if (s.buttons & game::kButtonDuck) r.steps(cmd(ctx.spawn_yaw, 0.0f, 0, 0, game::kButtonDuck), 20);
        const float target = s.item * s.scale * s.status;
        const int t = ticks_until(r, cmd(ctx.spawn_yaw, 0.0f, 127, 0, s.buttons), 256,
                                  [&](Runner& rr) { return rr.speed2d() >= 0.9f * target; });
        out += fmt("| %s | %.1f | %.2f | %s |\n", s.name, static_cast<double>(target),
                   t < 0 ? -1.0 : static_cast<double>(t) / 64.0, s.sheet);
    }
    out += "\n(Crouch states start already crouched: the ground crouch itself takes sv_duck_time.)\n\n";
    return 0;
}

int sc_stop(const LabContext& ctx, std::string& out) {
    const float floor = spawn_floor(ctx);
    if (!std::isfinite(floor)) return 1;
    out += "### Stopping and counter-strafing (table D)\n\n";
    out +=
        "| Item | Release: to accurate | Release: to stop | Counter-strafe: to accurate | Counter-strafe: to zero | "
        "Accurate window |\n|---:|---:|---:|---:|---:|---:|\n";
    for (float item : {250.0f, 221.0f, 200.0f}) {
        Runner r = make_runner(ctx, item);
        const StopResult s = measure_stop(r, ctx.spawn.x, ctx.spawn.y, floor, ctx.spawn_yaw);
        out += fmt("| %.0f | %s | %s | %s | %s | %s |\n", static_cast<double>(item), ms(s.release_accurate).c_str(),
                   ms(s.release_stop).c_str(), ms(s.counter_accurate).c_str(), ms(s.counter_zero).c_str(),
                   ms(s.counter_window).c_str());
    }
    out +=
        "\nSheet (Dagger): release 14 / 27 ticks, counter-strafe 5 / 8 ticks, window 9 ticks. The strafe runs "
        "along the spawn's right axis.\n\n";
    return 0;
}

int sc_bhop(const LabContext& ctx, std::string& out) {
    float x = ctx.spawn.x, y = ctx.spawn.y, floor = spawn_floor(ctx);
    int hops = 10;
    if (ctx.kind == MapKind::Lab) {
        x = 64.0f;
        y = lab::lane_cy(lab::kLaneBhop);
        floor = 0.0f;
        if (!feature_ok(ctx, out, "bunny-hop strip", 2048.0f, y, 0.0f)) return 1;
    } else {
        hops = 5;  // a box map has room for a few hops only
    }
    if (!std::isfinite(floor)) return 1;
    out += fmt("### Bunny hopping (table G): %d perfect hops, ideal strafer, Dagger\n\n", hops);
    struct C {
        const char* name;
        float cap;
        unsigned penalty;
        const char* sheet;
    };
    const C cases[] = {{"cap 1.15 + landing penalty (default)", 1.15f, 1, "272"},
                       {"cap 1.15, no penalty", 1.15f, 0, "316"},
                       {"cap 1.0 + penalty", 1.0f, 1, "249"},
                       {"uncapped (Arena, sv_bhop_cap 0)", 0.0f, 1, "493"}};
    out +=
        "| Rules | Average (u/s) | Sheet (10 hops) | Take-off speed per hop (after the jump tick) "
        "|\n|---|---:|---:|---|\n";
    for (const C& c : cases) {
        LabContext cc = ctx;
        cc.vars.bhop_cap = c.cap;
        cc.vars.landing_penalty = c.penalty;
        Runner r = make_runner(cc, ctx.item_speed);
        const BhopResult b = measure_bhop(r, x, y, floor, hops, ctx.kind == MapKind::Lab ? 0.0f : ctx.spawn_yaw);
        std::string speeds;
        for (float s : b.takeoff_speeds) speeds += fmt("%.0f ", static_cast<double>(s));
        out += fmt("| %s | %.1f | %s | %s|\n", c.name, static_cast<double>(b.average), c.sheet, speeds.c_str());
    }
    out += "\n";
    return 0;
}

int sc_strafe(const LabContext& ctx, std::string& out) {
    out += "### Strafe-jumping (table F) and gaps (table J)\n\n";
    float x = ctx.spawn.x, y = ctx.spawn.y, floor = spawn_floor(ctx);
    if (ctx.kind == MapKind::Lab) {
        x = 64.0f;
        y = lab::lane_cy(lab::kLaneBhop);
        floor = 0.0f;
    }
    out += "| Item | Take-off | Landing speed | Sheet | Air path (u) | Air ticks |\n|---:|---:|---:|---:|---:|---:|\n";
    const float sheet[3] = {318.1f, 295.9f, 280.5f};
    const float items[3] = {250.0f, 221.0f, 200.0f};
    for (int i = 0; i < 3; ++i) {
        Runner r = make_runner(ctx, items[i]);
        const StrafeJumpResult s = measure_strafe_jump(r, x, y, floor, ctx.kind == MapKind::Lab ? 0.0f : ctx.spawn_yaw);
        out += fmt("| %.0f | %.1f | %.1f | %.1f | %.0f | %d |\n", static_cast<double>(items[i]),
                   static_cast<double>(s.takeoff), static_cast<double>(s.landing), static_cast<double>(sheet[i]),
                   static_cast<double>(s.air_path), s.air_ticks);
    }
    out += "\n";
    if (ctx.kind != MapKind::Lab) return 0;
    // Gap course: jump when the hull's leading face reaches the edge (a later
    // take-off loses speed to edge friction). The bunny-hop columns start the
    // jump on the landing tick of a previous strafe-jump (318 u/s), so the
    // take-off is capped at 1.15 x 250 x the landing factor.
    const float gy = lab::lane_cy(lab::kLaneGaps);
    out += "Gap course (lane 1), Dagger, take-off when the hull front reaches the edge:\n\n";
    out +=
        "| Gap | Plain jump (250) | Strafe-jump (250) | Strafe-jump from a bunny hop, landing penalty (take-off 232) "
        "| Same, sv_landing_penalty 0 (take-off 287.5) | Same, Arena sv_bhop_cap 0 (take-off 318) |\n"
        "|---:|---|---|---|---|---|\n";
    int missing = 0;
    for (int gi = 0; gi < 7; ++gi) {
        const float edge = lab::gap_x(gi);
        const float w = lab::kGaps[gi];
        if (!feature_ok(ctx, out, fmt("gap %.0f far platform", static_cast<double>(w)).c_str(), edge + w + 32.0f, gy,
                        0.0f)) {
            ++missing;
            continue;
        }
        std::string cells[5];
        for (int mode = 0; mode < 5; ++mode) {
            LabContext mc = ctx;
            if (mode == 3) mc.vars.landing_penalty = 0;
            if (mode == 4) mc.vars.bhop_cap = 0.0f;
            Runner r = make_runner(mc, ctx.item_speed);
            bool jumped = false;
            if (mode < 2) {
                r.spawn_on_floor(edge - 220.0f, gy, 0.0f);
            } else {
                r.spawn_on_floor(edge - 18.0f, gy, 0.0f);
                r.s.velocity = Vec3(318.0f, 0.0f, 0.0f);
                r.s.landing_timer = mc.vars.landing_penalty ? mc.vars.landing_time : 0.0f;
            }
            for (int n = 0; n < 240; ++n) {
                game::UserCmd c = cmd(0.0f, 0.0f, 127);
                const bool before = r.s.origin.x + 16.0f < edge + 8.0f;
                if (!jumped && r.on_ground() && before && (mode >= 2 || r.s.origin.x + 16.0f >= edge)) {
                    c = mode == 0 ? cmd(0.0f, 0.0f, 127, 0, game::kButtonJump)
                                  : autostrafe_cmd(r.s, 0.0f, game::kButtonJump);
                    jumped = true;
                } else if (!r.on_ground() && mode > 0) {
                    c = autostrafe_cmd(r.s, 0.0f);
                }
                r.step(c);
                if (jumped && r.on_ground()) break;
            }
            const bool cleared = jumped && r.feet() > -1.0f && r.s.origin.x + 16.0f > edge + w;
            cells[mode] = cleared ? "clears" : "falls";
        }
        out += fmt("| %.0f | %s | %s | %s | %s | %s |\n", static_cast<double>(w), cells[0].c_str(), cells[1].c_str(),
                   cells[2].c_str(), cells[3].c_str(), cells[4].c_str());
    }
    out +=
        "\nSheet table J (Dagger): 200 with a jump, 216 crouch-jumping, assuming take-off with the hull's back at "
        "the edge and no edge friction.\n\n";
    return missing;
}

int sc_stairs(const LabContext& ctx, std::string& out) {
    out += "### Stairs (sv_stepsize 18)\n\n| Step height | Result | Time to the top |\n|---:|---|---:|\n";
    int missing = 0;
    if (ctx.kind == MapKind::Lab) {
        for (int i = 0; i < 5; ++i) {
            const float h = lab::kStepHeights[i];
            const float top = h * static_cast<float>(lab::kStairSteps);
            if (!feature_ok(ctx, out, fmt("stairs %.0f landing", static_cast<double>(h)).c_str(), lab::stairs_cx(i),
                            lab::stairs_y0() + 6.0f * 32.0f + 32.0f, top)) {
                ++missing;
                continue;
            }
            Runner r = make_runner(ctx, ctx.item_speed);
            r.spawn_on_floor(lab::stairs_cx(i), lab::stairs_y0() - 64.0f, 0.0f);
            const int t =
                ticks_until(r, cmd(90.0f, 0.0f, 127), 256, [&](Runner& rr) { return rr.feet() > top - 0.5f; });
            out += fmt("| %.0f | %s | %s |\n", static_cast<double>(h), t > 0 ? "walked up" : "blocked", ms(t).c_str());
        }
    } else if (ctx.kind == MapKind::Box) {
        // gb_box: 16 steps of 16 (24 deep) rising +X from x = -640 at y = 928.
        if (feature_ok(ctx, out, "gb_box staircase", -640.0f + 15.5f * 24.0f, 928.0f, 256.0f)) {
            Runner r = make_runner(ctx, ctx.item_speed);
            r.spawn_on_floor(-720.0f, 928.0f, 0.0f);
            const int t = ticks_until(r, cmd(0.0f, 0.0f, 127), 512, [&](Runner& rr) { return rr.feet() > 255.5f; });
            out += fmt("| 16 | %s | %s |\n", t > 0 ? "walked up" : "blocked", ms(t).c_str());
        } else {
            ++missing;
        }
    }
    out += "\n";
    return missing;
}

float launch_speed(const LabContext& ctx, float angle) {
    float lo = 150.0f, hi = 2000.0f;  // lo: no launch, hi: launch
    for (int it = 0; it < 18; ++it) {
        const float v = (lo + hi) * 0.5f;
        auto w = build([angle](grim::CollisionBuilder& b) {
            b.add_box(Vec3(-4096, -512, -64), Vec3(4096, 512, 0));
            b.add_ramp(Vec3(0, -512, 0), Vec2(2048, 1024), grim::RampDir::PosX, angle);
        });
        game::MoveVars vars = ctx.vars;
        vars.maxspeed = 4000.0f;
        vars.friction = 0.0f;  // isolate the slope rule from friction
        Runner r(w->pworld, vars, v);
        r.spawn_on_floor(-40.0f, 0.0f, 0.0f);
        r.s.velocity = Vec3(v, 0.0f, 0.0f);
        bool launched = false;
        for (int n = 0; n < 64 && !launched; ++n) {
            r.step(cmd(0.0f, 0.0f, 127));
            launched = !r.on_ground() && r.s.origin.x > 0.0f;
        }
        if (launched) {
            hi = v;
        } else {
            lo = v;
        }
    }
    return hi;
}

int sc_slopes(const LabContext& ctx, std::string& out) {
    out += "### Slopes and ramp launches (table I, D-13 model B)\n\n";
    int missing = 0;
    if (ctx.kind == MapKind::Lab) {
        out +=
            "| Ramp | Normal z | Result holding forward 4 s | Height reached | Released: back on the floor |\n"
            "|---:|---:|---|---:|---|\n";
        for (int i = 0; i < 4; ++i) {
            const float a = lab::kSlopes[i];
            const float run = lab::ramp_run(128.0f, a);
            const float y0 = lab::slope_platform_y() - run;
            if (!feature_ok(ctx, out, fmt("%.0f degree ramp", static_cast<double>(a)).c_str(), lab::slope_cx(i),
                            y0 + run * 0.5f, 64.0f)) {
                ++missing;
                continue;
            }
            Runner r = make_runner(ctx, ctx.item_speed);
            r.spawn_on_floor(lab::slope_cx(i), y0 - 64.0f, 0.0f);
            float best = 0.0f;
            for (int n = 0; n < 256; ++n) {
                r.step(cmd(90.0f, 0.0f, 127));
                best = grim::max(best, r.feet());
            }
            const bool top = r.on_ground() && r.feet() > 127.0f;
            r.steps(cmd(90.0f), 192);
            out += fmt("| %.0f deg | %.3f | %s | %.1f | %s |\n", static_cast<double>(a),
                       static_cast<double>(grim::det_cos(a * grim::kDegToRad)),
                       top ? "walked onto the platform" : "never standing on it", static_cast<double>(best),
                       r.feet() < 1.0f ? "yes" : (top ? "stays on top" : "no"));
        }
        out += "\n";
    }
    out +=
        "Launch speed (lowest ground speed at which running up the ramp leaves the ground, vz > 180 at the "
        "ground check), built-in ramps:\n\n| Slope | Measured (u/s) | Sheet model B | Sheet model A "
        "|\n|---:|---:|---:|---:|\n";
    const struct {
        float a;
        const char* b;
        const char* m;
    } rows[] = {{15, "720", "695"}, {20, "560", "526"}, {30, "416", "360"}, {40, "366", "280"}, {45, "360", "255"}};
    for (const auto& row : rows) {
        out += fmt("| %.0f deg | %.0f | %s | %s |\n", static_cast<double>(row.a),
                   static_cast<double>(launch_speed(ctx, row.a)), row.b, row.m);
    }
    out += "\n";
    return missing;
}

int sc_surf(const LabContext& ctx, std::string& out) {
    if (ctx.kind != MapKind::Lab) return 0;
    out += "### Surfing (lane 2, 60 degree slopes)\n\n";
    const float run = lab::ramp_run(lab::kSurfHeight, lab::kSurfAngle);
    const float y = lab::lane_y1(lab::kLaneSurf) - run * 0.5f;
    if (!feature_ok(ctx, out, "surf slope", 2000.0f, y, lab::kSurfHeight * 0.5f)) return 1;
    out +=
        "| Entry speed (+X) | Input | After 3 s: speed | Vertical drift over the last second (u/s, + = up) | Ticks "
        "grounded "
        "| Distance |\n|---:|---|---:|---:|---:|---:|\n";
    for (float v : {400.0f, 900.0f}) {
        for (int hold = 0; hold < 2; ++hold) {
            Runner r = make_runner(ctx, ctx.item_speed);
            r.s = game::pmove_spawn_state(Vec3(900.0f, y, 260.0f));
            r.s.velocity = Vec3(v, 0.0f, 0.0f);
            r.steps(cmd(0.0f), 2);  // settle onto the slope
            const float x0 = r.s.origin.x;
            float z_two_s = 0.0f;
            int grounded = 0;
            for (int n = 0; n < 192; ++n) {
                r.step(cmd(0.0f, 0.0f, 0, hold ? -127 : 0));
                if (r.on_ground()) ++grounded;
                if (n == 127) z_two_s = r.s.origin.z;
            }
            out += fmt("| %.0f | %s | %.0f | %+.1f | %d | %.0f |\n", static_cast<double>(v),
                       hold ? "strafe into the ramp" : "none", static_cast<double>(grim::length(r.s.velocity)),
                       static_cast<double>(r.s.origin.z - z_two_s), grounded, static_cast<double>(r.s.origin.x - x0));
        }
    }
    out += "\n";
    return 0;
}

int sc_ladder(const LabContext& ctx, std::string& out) {
    if (ctx.kind != MapKind::Lab) return 0;
    out +=
        "### Ladder and ivy (lane 5)\n\n| Climbable | Height | Time to stand on top | Climb speed "
        "|\n|---|---:|---:|---:|\n";
    int missing = 0;
    const float front = lab::tower_y0();
    struct C {
        const char* name;
        float x;
        float depth;
        float top;
    };
    for (const C c : {C{"func_ladder (ladder1)", 640.0f, 16.0f, lab::kLadderTowerZ},
                      C{"func_ivy (grass1)", 1152.0f, 8.0f, lab::kIvyTowerZ}}) {
        const grim::u32 contents =
            ctx.world->box_contents(Vec3(c.x - 4, front - c.depth + 1, 8), Vec3(c.x + 4, front - 1, 16));
        if ((contents & grim::gbsp::kContentsLadder) == 0) {
            out += fmt("* **%s not found** in front of the tower\n", c.name);
            ++missing;
            continue;
        }
        Runner r = make_runner(ctx, ctx.item_speed);
        r.spawn_on_floor(c.x, front - c.depth - 16.5f, 0.0f);
        float vz = 0.0f;
        const int t = ticks_until(r, cmd(90.0f, 0.0f, 127), 400, [&](Runner& rr) {
            if (rr.s.flags & game::kPmOnLadder) vz = grim::max(vz, rr.s.velocity.z);
            return rr.on_ground() && rr.feet() > c.top - 0.5f;
        });
        out += fmt("| %s | %.0f | %s | %.0f u/s |\n", c.name, static_cast<double>(c.top), ms(t).c_str(),
                   static_cast<double>(vz));
    }
    out += "\nSheet: ladder / ivy climb 200 u/s (5.00 s per 1000 u).\n\n";
    return missing;
}

int sc_water(const LabContext& ctx, std::string& out) {
    if (ctx.kind != MapKind::Lab) return 0;
    out += "### Water (lane 5 pool, 128 deep)\n\n";
    if ((ctx.world->point_contents(Vec3(2048, 1280, -60)) & grim::gbsp::kMaskLiquid) == 0) {
        out += "* **pool not found** (no liquid at (2048, 1280, -60))\n\n";
        return 1;
    }
    Runner r = make_runner(ctx, ctx.item_speed);
    r.s = game::pmove_spawn_state(Vec3(lab::kPoolX0 + 40.0f, 1280.0f, -90.0f));
    r.steps(cmd(0.0f, 0.0f, 127), 96);
    const float swim = grim::length(r.s.velocity);
    r.s = game::pmove_spawn_state(Vec3(2048.0f, 1280.0f, -40.0f));
    r.steps(cmd(0.0f), 40);
    const float sink = -r.s.velocity.z;
    // From the pool floor at the far wall: swim up and water-jump out.
    r.s = game::pmove_spawn_state(Vec3(2048.0f, lab::kPoolY1 - 60.0f, lab::kPoolBottom + 37.0f));
    const int out_ticks = ticks_until(r, cmd(90.0f, -30.0f, 127, 0, game::kButtonJump), 600,
                                      [](Runner& rr) { return rr.on_ground() && rr.s.water_level == 0; });
    // Fall into the pool from the rim: no fall damage in deep water.
    out += "| Metric | Value | Rule |\n|---|---:|---|\n";
    out += fmt("| Swim speed underwater (Dagger) | %.1f u/s | item speed x sv_water_speed_scale 0.7 |\n",
               static_cast<double>(swim));
    out += fmt("| Idle sink speed | %.1f u/s | sv_water_sink_speed 60 |\n", static_cast<double>(sink));
    out += fmt("| Pool floor -> water jump -> standing on the rim | %s | sv_water_jump_speed 350 |\n",
               ms(out_ticks).c_str());
    out += "\n";
    return 0;
}

int sc_falls(const LabContext& ctx, std::string& out) {
    out +=
        "### Fall damage (table H)\n\n| Drop (u) | Impact (u/s) | Damage (HP) | Sheet (64 Hz) "
        "|\n|---:|---:|---:|---:|\n";
    auto w = build([](grim::CollisionBuilder& b) { b.add_box(Vec3(-512, -512, -64), Vec3(512, 512, 0)); });
    const struct {
        float h;
        const char* sheet;
    } rows[] = {{64, "0"}, {192, "0"}, {256, "13"}, {320, "31"}, {448, "59"}, {576, "85"}, {704, "100 (fatal)"}};
    for (const auto& row : rows) {
        Runner r(w->pworld, ctx.vars, ctx.item_speed);
        const FallResult f = measure_fall(r, 0, 0, 0, row.h);
        out += fmt("| %.0f | %.1f | %.1f%s | %s |\n", static_cast<double>(row.h), static_cast<double>(f.impact),
                   static_cast<double>(f.damage), f.lethal ? " (lethal)" : "", row.sheet);
    }
    out += "\n";
    return 0;
}

}  // namespace

const std::vector<std::string>& scenario_names() {
    static const std::vector<std::string> names = {"jump",   "crouchjump", "ledges", "accel",  "stop",
                                                   "bhop",   "strafe",     "stairs", "slopes", "surf",
                                                   "ladder", "water",      "falls"};
    return names;
}

int run_scenarios(const LabContext& ctx, const std::vector<std::string>& names, std::string& out) {
    int missing = 0;
    for (const std::string& n : names) {
        if (n == "jump") missing += sc_jump(ctx, out, false);
        else if (n == "crouchjump") missing += sc_jump(ctx, out, true);
        else if (n == "ledges") missing += sc_ledges(ctx, out);
        else if (n == "accel") missing += sc_accel(ctx, out);
        else if (n == "stop") missing += sc_stop(ctx, out);
        else if (n == "bhop") missing += sc_bhop(ctx, out);
        else if (n == "strafe") missing += sc_strafe(ctx, out);
        else if (n == "stairs") missing += sc_stairs(ctx, out);
        else if (n == "slopes") missing += sc_slopes(ctx, out);
        else if (n == "surf") missing += sc_surf(ctx, out);
        else if (n == "ladder") missing += sc_ladder(ctx, out);
        else if (n == "water") missing += sc_water(ctx, out);
        else if (n == "falls") missing += sc_falls(ctx, out);
    }
    return missing;
}

MapKind classify_map(const char* entity_text, grim::Vec3* spawn, float* spawn_yaw) {
    grim::EntityList ents;
    if (!entity_text || !ents.parse(entity_text, grim::MemTag::Tools).ok()) return MapKind::Generic;
    const grim::i32 start = ents.find_first("info_player_start");
    if (start >= 0) {
        *spawn = ents.origin(static_cast<grim::u32>(start));
        *spawn_yaw = ents.value_angles(static_cast<grim::u32>(start)).yaw;
    }
    const grim::i32 world = ents.find_first("worldspawn");
    const std::string message = world >= 0 ? std::string(ents.value(static_cast<grim::u32>(world), "message")) : "";
    if (message.starts_with("lab_movement")) return MapKind::Lab;
    if (message.starts_with("gb_box")) return MapKind::Box;
    bool gap_start = false;
    ents.for_each_class("info_teleport_destination", [&](grim::u32 i) {
        if (ents.value(i, "targetname") == "gap_start") gap_start = true;
    });
    if (gap_start && ents.find_first("func_ladder") >= 0) return MapKind::Lab;
    return MapKind::Generic;
}

}  // namespace movelab
