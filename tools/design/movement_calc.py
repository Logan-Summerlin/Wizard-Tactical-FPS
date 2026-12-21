#!/usr/bin/env python3
"""Movement metrics for SPELLSTRIKE, derived by simulating pmove at 64 Hz.

Simulates the PROJECT_PLAN section 7.5 algorithms (Accelerate, AirAccelerate,
Friction, ApplyBhopCap) with the section 7.4 per-tick order and the section
7.2/7.3 constants, and prints the derived numbers of the movement metrics
sheet (docs/design/movement-metrics.md) as Markdown:

  * jump apex and air time (analytic and as integrated at 64 Hz),
  * crouch-jump height, maximum ledge heights and head clearances,
  * run / walk / crouch speeds per held item (item speeds read from arsenal.csv),
  * acceleration, release-stop and counter-strafe timings,
  * the low-speed friction trap (sustainable speed for slow movement states),
  * air-strafe gain, single strafe-jumps and bunny-hop chains under several
    sv_bhop_cap and landing-penalty settings,
  * fall damage, slope and ramp-launch limits, gap jumps,
  * map timing conversions for the section 14.1 metrics.

Model notes (kept identical to the plan wherever the plan is specific):
  * Vertical integration: half gravity, move, half gravity (section 7.4 step 8).
    This integrator is exact for constant gravity, so tick positions lie on the
    analytic parabola.
  * The player is grounded when within 2 units of a floor with vz <= 180 u/s
    (section 7.4 step 1); landing snaps to the floor.
  * Ducking in the air raises the hull bottom by 18 units (section 7.4 step 2).
  * "Ideal" strafing chooses the wish direction that maximises speed each tick;
    the "human" model turns the view at a constant yaw rate and holds one strafe key.
  * The landing penalty is not specified numerically in the plan; this script
    models the proposal in movement-metrics.md section 2.2 and labels it as such.

Plain Python 3 standard library, deterministic. Usage:

    python3 tools/design/movement_calc.py            # Markdown to stdout
"""
from __future__ import annotations

import argparse
import csv
import io
import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent

# --- Constants (PROJECT_PLAN 7.2, 7.3, 7.6, appendix A) ----------------------
TICK_RATE = 64
DT = 1.0 / TICK_RATE
GRAVITY = 800.0
JUMP_IMPULSE = 268.3
ACCEL = 5.5
AIR_ACCEL = 12.0
AIR_WISHCAP = 30.0
FRICTION = 5.0
STOPSPEED = 80.0
STEPSIZE = 18.0
WALK_SCALE = 0.52
ARCHER_WALK_SCALE = 0.60
DUCK_SCALE = 0.34
BHOP_CAP = 1.20  # sv_bhop_cap default (arsenal-v2 5, D-6 revised; was 1.15)
FALL_SAFE = 580.0
FALL_FATAL = 1024.0
TAGGING = 0.55
ACCURATE_FRACTION = 0.34
RIME_SCALE = 0.55            # -45% speed inside a Rime field (section 9.8)
CHILL_MAX_SCALE = 0.60       # Chill caps at -40% (section 9.10)
LADDER_SPEED = 200.0
GROUND_TRACE = 2.0
GROUND_MAX_VZ = 180.0
STANDABLE_NZ = 0.7
DIST_EPSILON = 1.0 / 32.0

HULL_WIDTH = 32.0
STAND_HEIGHT = 72.0
DUCK_HEIGHT = 36.0
EYE_STAND = 64.0
EYE_DUCK = 30.0
AIR_DUCK_RAISE = 18.0        # hull bottom rises this much when ducking in the air

# Proposed landing penalty (movement-metrics.md section 2.2): not in the plan.
LANDING_TIME = 0.5
LANDING_SLOW = 0.80
# Proposed fix B for the low-speed friction trap (movement-metrics.md section 2.1).
ACCEL_MIN_SPEED = 120.0


# --- Small 2D vector helpers ---------------------------------------------------

def v_len(v):
    return math.hypot(v[0], v[1])


def v_dot(a, b):
    return a[0] * b[0] + a[1] * b[1]


def v_scale(v, s):
    return (v[0] * s, v[1] * s)


def v_add(a, b):
    return (a[0] + b[0], a[1] + b[1])


def yaw_dir(deg):
    r = math.radians(deg)
    return (math.cos(r), math.sin(r))


# --- Section 7.5 algorithms ----------------------------------------------------

def accelerate(vel, wishdir, wishspeed, accel, rate_speed=None):
    """Ground Accelerate (section 7.5).

    rate_speed=None    the plan as written: the rate uses wishspeed.
    rate_speed=float   fix A: the rate uses this speed (the held item's base speed).
    rate_speed=("floor", x)  fix B: the rate uses max(wishspeed, x).
    The target speed is always wishspeed."""
    current = v_dot(vel, wishdir)
    add = wishspeed - current
    if add <= 0.0:
        return vel
    if rate_speed is None:
        rate = wishspeed
    elif isinstance(rate_speed, tuple):
        rate = max(wishspeed, rate_speed[1])
    else:
        rate = rate_speed
    step = min(accel * rate * DT, add)
    return v_add(vel, v_scale(wishdir, step))


def air_accelerate(vel, wishdir, wishspeed, accel=AIR_ACCEL):
    capped = min(wishspeed, AIR_WISHCAP)
    current = v_dot(vel, wishdir)
    add = capped - current
    if add <= 0.0:
        return vel
    step = min(accel * wishspeed * DT, add)
    return v_add(vel, v_scale(wishdir, step))


def friction(vel, edge_mult=1.0):
    speed = v_len(vel)
    if speed < 0.1:
        return vel
    control = max(speed, STOPSPEED)
    drop = control * FRICTION * edge_mult * DT
    newspeed = max(speed - drop, 0.0)
    return v_scale(vel, newspeed / speed)


def bhop_cap(vel, item_speed, cap):
    if cap <= 0:
        return vel
    limit = item_speed * cap
    sp = v_len(vel)
    return v_scale(vel, limit / sp) if sp > limit else vel


def vertical_air_tick(z, vz, floor=0.0):
    """One air tick of vertical motion for the hull bottom at height z.
    Returns (z, vz, landed)."""
    vz -= GRAVITY * DT * 0.5
    z_new = z + vz * DT
    if z_new <= floor:                     # FlyMove hits the floor: clip
        return floor, 0.0, True
    vz -= GRAVITY * DT * 0.5
    if z_new - floor <= GROUND_TRACE and vz <= 0.0 and vz <= GROUND_MAX_VZ:
        return floor, 0.0, True            # categorize: within 2 units, snap
    return z_new, vz, False


def jump_profile(duck_tick=None, floor=0.0, max_ticks=400):
    """Hull-bottom heights at each tick boundary of a jump from flat ground.
    duck_tick: tick index (1-based) on which the player ducks in the air.
    Returns (list of bottom heights after each tick, landed tick count)."""
    centre_offset = 0.0
    z, vz = 0.0, JUMP_IMPULSE
    heights = []
    for n in range(1, max_ticks):
        if duck_tick is not None and n == duck_tick:
            centre_offset = AIR_DUCK_RAISE
        # The standing-hull bottom follows the parabola; ducking raises it.
        vz -= GRAVITY * DT * 0.5
        z_stand = z + vz * DT
        vz -= GRAVITY * DT * 0.5
        bottom = z_stand + centre_offset
        if bottom <= floor or (bottom - floor <= GROUND_TRACE and vz <= 0.0):
            heights.append(floor)
            return heights, n
        heights.append(bottom)
        z = z_stand
    return heights, max_ticks


# --- Data ---------------------------------------------------------------------

def load_item_speeds():
    """(label, speed) pairs from arsenal.csv, grouped by speed, plus special states."""
    path = HERE / "arsenal.csv"
    with open(path, newline="", encoding="utf-8") as fh:
        rows = list(csv.DictReader(io.StringIO("".join(l for l in fh if not l.startswith("#")))))
    names: dict[str, float] = {}
    for r in rows:
        if r["category"] in ("melee", "wand", "primary") and r["move_speed"]:
            names.setdefault(r["name"], float(r["move_speed"]))
    names["Void Lance (zoomed)"] = 150.0
    names["Bulwark (Knight signature)"] = 140.0
    by_speed: dict[float, list[str]] = {}
    for n, s in names.items():
        by_speed.setdefault(s, []).append(n)
    return [(", ".join(ns), s) for s, ns in sorted(by_speed.items(), key=lambda kv: -kv[0])]


# --- Markdown helpers -----------------------------------------------------------

def table(header, rows, align=None):
    align = align or ["l"] + ["r"] * (len(header) - 1)
    sep = ["---:" if a == "r" else "---" for a in align]
    lines = ["| " + " | ".join(header) + " |", "| " + " | ".join(sep) + " |"]
    lines += ["| " + " | ".join(str(c) for c in r) + " |" for r in rows]
    return "\n".join(lines)


def ms(ticks):
    return f"{ticks} ({ticks * 1000.0 / TICK_RATE:.0f} ms)"


# --- Sections -------------------------------------------------------------------

def sec_jump():
    out = []
    analytic_apex = JUMP_IMPULSE ** 2 / (2 * GRAVITY)
    t_apex = JUMP_IMPULSE / GRAVITY
    heights, air_ticks = jump_profile()
    apex = max(heights)
    apex_tick = heights.index(apex) + 1
    dheights, dair_ticks = jump_profile(duck_tick=1)
    dapex = max(dheights)
    late_rows = []
    for k in (1, 8, 16, 21, 24, 30):
        h, at = jump_profile(duck_tick=k)
        late_rows.append([f"tick {k} ({k * 1000 / TICK_RATE:.0f} ms)", f"{max(h):.2f}", f"{max(h) - DIST_EPSILON:.2f}", at])
    rows = [
        ["Jump apex, analytic  v²/2g", f"{analytic_apex:.3f} u", f"time to apex {t_apex * 1000:.1f} ms"],
        ["Jump apex, 64 Hz sampled (hull bottom)", f"{apex:.3f} u", f"reached on tick {apex_tick}"],
        ["Air time, flat ground (standing landing)", f"{air_ticks} ticks", f"{air_ticks / TICK_RATE * 1000:.0f} ms (analytic {2 * t_apex * 1000:.0f} ms)"],
        ["Crouch-jump apex (duck on the first air tick)", f"{dapex:.3f} u", f"= apex + {AIR_DUCK_RAISE:g} (legs raised)"],
        ["Air time, crouch-jump landing crouched", f"{dair_ticks} ticks", f"{dair_ticks / TICK_RATE * 1000:.0f} ms"],
        ["Max ledge, normal jump (apex − 1/32 standoff)", f"{apex - DIST_EPSILON:.2f} u", "theoretical; needs perfect timing"],
        ["Max ledge, crouch-jump", f"{dapex - DIST_EPSILON:.2f} u", "theoretical"],
        ["Step up without jumping (sv_stepsize)", f"{STEPSIZE:g} u", "stairs and lips"],
        ["Headroom to jump without bonking (standing hull)", f"{STAND_HEIGHT + apex:.1f} u", "floor to ceiling"],
        ["Headroom to crouch-jump without bonking", f"{STAND_HEIGHT / 2 + DUCK_HEIGHT / 2 + apex:.1f} u",
         "the ducked hull keeps its centre: top = centre + 18"],
    ]
    out.append(table(["Quantity", "Value", "Notes"], rows, ["l", "r", "l"]))
    out.append("")
    out.append("Crouch-jump height does not depend on when the duck is pressed, as long as it is before the apex:")
    out.append("")
    out.append(table(["Duck pressed on air tick", "Hull-bottom apex (u)", "Max ledge (u)", "Air ticks"], late_rows))
    return "\n".join(out)


def sec_speeds(items):
    rows = []
    for label, s in items:
        rows.append([label, f"{s:g}", f"{s * WALK_SCALE:.1f}", f"{s * ARCHER_WALK_SCALE:.1f}", f"{s * DUCK_SCALE:.1f}",
                     f"{s * ACCURATE_FRACTION:.1f}", f"{s * TAGGING:.1f}", f"{s * RIME_SCALE:.1f}",
                     f"{s * BHOP_CAP:.1f}"])
    return table(["Held item", "Run", "Walk ×0.52", "Archer walk ×0.60", "Crouch ×0.34", "Accurate ≤ 34%",
                  "Tagged ×0.55", "Rime ×0.55", f"Bhop cap ×{BHOP_CAP:.2f}"], rows)


def ground_run(speed_target, rate_speed, start=0.0, ticks=400):
    v = (start, 0.0)
    hist = []
    for _ in range(ticks):
        v = friction(v)
        v = accelerate(v, (1.0, 0.0), speed_target, ACCEL, rate_speed)
        hist.append(v[0])
    return hist


def first_tick(hist, pred):
    for i, x in enumerate(hist):
        if pred(x):
            return i + 1
    return None


def sec_accel_stop(items):
    rows = []
    for label, s in items:
        hist = ground_run(s, None)
        t50 = first_tick(hist, lambda x: x >= 0.5 * s)
        t90 = first_tick(hist, lambda x: x >= 0.9 * s)
        t100 = first_tick(hist, lambda x: x >= s - 0.01)
        # Release: friction only.
        v = (s, 0.0)
        rel_acc = rel_zero = None
        for n in range(1, 400):
            v = friction(v)
            if rel_acc is None and v_len(v) <= ACCURATE_FRACTION * s:
                rel_acc = n
            if v_len(v) < 0.1:
                rel_zero = n
                break
        # Counter-strafe: friction + accelerate in the opposite direction.
        v = (s, 0.0)
        cs_acc = cs_zero = window_end = None
        for n in range(1, 400):
            v = friction(v)
            v = accelerate(v, (-1.0, 0.0), s, ACCEL)
            if cs_acc is None and abs(v[0]) <= ACCURATE_FRACTION * s:
                cs_acc = n
            if cs_zero is None and v[0] <= 0.0:
                cs_zero = n
            if cs_acc is not None and v[0] < 0 and abs(v[0]) > ACCURATE_FRACTION * s:
                window_end = n
                break
        window = (window_end - cs_acc) if window_end else None
        rows.append([label, ms(t50), ms(t90), ms(t100), ms(rel_acc), ms(rel_zero), ms(cs_acc), ms(cs_zero),
                     ms(window)])
    return table(["Held item", "0→50%", "0→90%", "0→100%", "Release: to accurate", "Release: to stop",
                  "Counter-strafe: to accurate", "Counter-strafe: to zero", "Accurate window while holding"], rows)


def steady_speed(target, rate_speed):
    """Speed a player sustains when holding a direction from rest (converged)."""
    hist = ground_run(target, rate_speed, start=0.0, ticks=4000)
    return sum(hist[-64:]) / 64.0


def rise_time(target, rate_speed, frac=0.9):
    """Seconds from rest to `frac` of the target speed (None = never)."""
    hist = ground_run(target, rate_speed, start=0.0, ticks=4000)
    n = first_tick(hist, lambda x: x >= frac * target)
    return None if n is None else n * DT


def sec_friction_trap(items):
    threshold = FRICTION * STOPSPEED / ACCEL
    states = [("Walk", WALK_SCALE), ("Crouch", DUCK_SCALE), ("Walk ×0.55 (Rime or tagged)", WALK_SCALE * RIME_SCALE),
              ("Crouch ×0.55 (Rime or tagged)", DUCK_SCALE * RIME_SCALE)]
    rows = []
    broken = {"plan": 0, "floor": 0, "base": 0}

    def cell(t, target, rate):
        if t is None:
            return f"**never ({steady_speed(target, rate):.1f})**"
        return f"**{t:.2f}**" if t > 1.0 else f"{t:.2f}"

    for label, s in items:
        cells = [f"{label} ({s:g})"]
        for _, k in states:
            target = s * k
            parts = []
            for key, rate in (("plan", None), ("floor", ("floor", ACCEL_MIN_SPEED)), ("base", s)):
                t = rise_time(target, rate)
                if t is None or t > 1.0:
                    broken[key] += 1
                parts.append(cell(t, target, rate))
            cells.append(" / ".join(parts))
        rows.append(cells)
    head = ["Held item (run speed)"] + [n for n, _ in states]
    total = len(items) * len(states)
    note = (f"Cells: seconds from rest to 90% of the state's target speed for **as written** / **fix B, rate floor "
            f"{ACCEL_MIN_SPEED:g} u/s** / **fix A, rate = item base speed**. \"never (x)\" means the target is never "
            f"reached and the player crawls at x u/s. Bold = broken (never, or slower than 1 s). Any wish speed below "
            f"friction × stopspeed / accelerate = {FRICTION:g} × {STOPSPEED:g} / {ACCEL:g} = {threshold:.1f} u/s "
            f"cannot be sustained as written, and targets just above it take seconds to reach. Broken combinations: "
            f"as written {broken['plan']} of {total}; fix B {broken['floor']}; fix A {broken['base']}. "
            f"Max Chill (×0.60) behaves like the ×0.55 columns.")
    return note + "\n\n" + table(head, rows)


def strafer_wishdir(vel, view_yaw, mode):
    """Wish direction for a strafer. mode 'ideal' or a yaw rate (deg/s)."""
    sp = v_len(vel)
    if mode == "ideal":
        # Perpendicular to the velocity: v^2 + 900 - c^2 is largest at c = 0 (sheet section 4.3).
        if sp < 1e-6:
            return (1.0, 0.0), view_yaw
        return (vel[1] / sp, -vel[0] / sp), view_yaw
    view_yaw -= mode * DT                    # turn right at a constant rate
    return yaw_dir(view_yaw - 90.0), view_yaw  # hold the right-strafe key


def bhop_chain(item_speed, cap, land_slow, mode, hops=10):
    """Average horizontal speed over `hops` perfectly timed bunny hops, starting
    from a run at item speed. Returns (average speed, speed at the last landing)."""
    vel = (item_speed, 0.0)
    view = 0.0
    z, vz = 0.0, 0.0
    grounded = True
    land_timer = 0.0
    hop = 0
    path = 0.0
    ticks = 0
    last_land_speed = item_speed
    while True:
        land_timer = max(0.0, land_timer - DT)
        m = 1.0 - (1.0 - land_slow) * (land_timer / LANDING_TIME)
        if grounded:
            if hop == hops:
                break
            hop += 1
            vz = JUMP_IMPULSE
            grounded = False
            if cap > 0:
                vel = bhop_cap(vel, item_speed * m, cap)   # friction is skipped on the jump tick
        wishdir, view = strafer_wishdir(vel, view, mode)
        vel = air_accelerate(vel, wishdir, item_speed)
        z, vz, landed = vertical_air_tick(z, vz)
        path += v_len(vel) * DT
        ticks += 1
        if landed:
            grounded = True
            last_land_speed = v_len(vel)
            if land_slow < 1.0:
                land_timer = LANDING_TIME
    return path / (ticks * DT), last_land_speed


def single_strafe_jump(item_speed, mode):
    vel = (item_speed, 0.0)
    view = 0.0
    z, vz = 0.0, JUMP_IMPULSE
    path = 0.0
    n = 0
    while True:
        wishdir, view = strafer_wishdir(vel, view, mode)
        vel = air_accelerate(vel, wishdir, item_speed)
        z, vz, landed = vertical_air_tick(z, vz)
        path += v_len(vel) * DT
        n += 1
        if landed:
            return v_len(vel), path, n


def sec_air_strafe():
    out = []
    rows = []
    for v in (200, 250, 287.5, 300, 400, 600):
        gain = math.sqrt(v * v + AIR_WISHCAP ** 2) - v
        turn = math.degrees(math.atan2(AIR_WISHCAP, v))
        rows.append([f"{v:g}", f"{gain:.3f}", f"{gain * TICK_RATE:.1f}", f"{turn:.2f}°", f"{turn * TICK_RATE:.0f}°/s"])
    out.append(table(["Speed (u/s)", "Ideal gain per tick (u/s)", "Gain per second", "Velocity turn per tick",
                      "Required view turn rate"], rows))
    out.append("")
    rows = []
    for label, s in (("Dagger", 250.0), ("Stormcaller", 221.0), ("Void Lance", 200.0)):
        for mode, mlabel in (("ideal", "ideal"), (450.0, "human 450°/s"), (300.0, "human 300°/s")):
            land, path, n = single_strafe_jump(s, mode)
            rows.append([label, mlabel, f"{s:g}", f"{land:.1f}", f"{(land / s - 1) * 100:+.1f}%", f"{path:.0f}",
                         f"{s * n * DT:.0f}"])
    out.append(table(["Item", "Strafer", "Take-off speed", "Landing speed", "Gain", "Air path length (u)",
                      "Air path without strafing (u)"], rows))
    return "\n".join(out)


def sec_bhop():
    out = []
    caps = [(1.0, "1.0"), (1.15, "1.15 (MVP)"), (1.2, "1.20 (default)"), (1.3, "1.3"), (1.7, "1.7"),
            (0.0, "0 (uncapped, Arena)")]
    for label, s in (("Dagger", 250.0), ("Stormcaller", 221.0)):
        rows = []
        for cap, clabel in caps:
            cells = [clabel]
            for mode in ("ideal", 300.0):
                for slow in (1.0, LANDING_SLOW):
                    avg, _ = bhop_chain(s, cap, slow, mode)
                    cells.append(f"{avg:.0f} ({(avg / s - 1) * 100:+.0f}%)")
            rows.append(cells)
        out.append(f"**{label}** (run speed {s:g} u/s), average horizontal speed over 10 chained hops:")
        out.append("")
        out.append(table(["sv_bhop_cap", "Ideal, no landing penalty", "Ideal, landing penalty",
                          "Human 300°/s, no penalty", "Human 300°/s, penalty"], rows))
        out.append("")
    return "\n".join(out)


def sec_fall():
    rows = []
    for h in (64, 128, 192, 210.25, 256, 320, 384, 448, 512, 576, 655.36, 704):
        v_an = math.sqrt(2 * GRAVITY * h)
        # Tick simulation of a walk-off drop from rest.
        z, vz, n, v_imp = float(h), 0.0, 0, 0.0
        while True:
            vz -= GRAVITY * DT * 0.5
            z_new = z + vz * DT
            n += 1
            if z_new <= 0.0:
                v_imp = -vz
                break
            vz -= GRAVITY * DT * 0.5
            if z_new <= GROUND_TRACE and vz <= 0:
                v_imp = -vz
                break
            z = z_new
        def dmg(v):
            if v <= FALL_SAFE:
                return 0.0
            return min(100.0, (v - FALL_SAFE) * 100.0 / (FALL_FATAL - FALL_SAFE))
        rows.append([f"{h:g}", f"{v_an:.0f}", f"{v_imp:.0f}", f"{dmg(v_an):.0f}", f"{dmg(v_imp):.0f}",
                     "fatal" if dmg(v_imp) >= 100 else ""])
    return table(["Drop height (u)", "Impact speed, analytic", "Impact speed, 64 Hz", "Damage, analytic",
                  "Damage, 64 Hz", "Note"], rows)


def sec_slopes():
    """Walkable slopes and the speed at which running up a ramp lifts the player
    off the ground (vz > 180 at categorize). Two candidate ground models:
      A: velocity is projected onto the slope keeping its length: vz = v sin(a)
      B: ground velocity is horizontal each tick and clipped by the slope plane:
         vz = v sin(a) cos(a)
    pmove v0 must pick one; the golden tests then lock it."""
    rows = []
    max_deg = math.degrees(math.acos(STANDABLE_NZ))
    for deg in (15, 20, 30, 35, 40, 45, max_deg, 50, 60):
        a = math.radians(deg)
        nz = math.cos(a)
        standable = nz >= STANDABLE_NZ - 1e-12
        launch_a = GROUND_MAX_VZ / math.sin(a)
        launch_b = GROUND_MAX_VZ / (math.sin(a) * math.cos(a))
        rows.append([f"{deg:.2f}°" if abs(deg - max_deg) < 1e-9 else f"{deg:g}°", f"{nz:.3f}",
                     "walkable" if standable else "slides (surf)",
                     f"{launch_a:.0f}" if standable else "—", f"{launch_b:.0f}" if standable else "—"])
    return table(["Slope", "Normal z", "Behaviour", "Launch speed, model A (u/s)", "Launch speed, model B (u/s)"],
                 rows)


def sec_gaps(items):
    _, air = jump_profile()
    _, dair = jump_profile(duck_tick=1)
    rows = []
    for label, s in items:
        d = s * air * DT
        dd = s * dair * DT
        rows.append([label, f"{s:g}", f"{d + HULL_WIDTH:.0f}", f"{dd + HULL_WIDTH:.0f}",
                     f"{d + 2 * HULL_WIDTH / 2 * math.sqrt(2):.0f}"])
    note = (f"Flat-to-flat gap a running jump clears without strafing: distance in the air plus the hull width "
            f"({HULL_WIDTH:g} u, the hull is supported while any part of it overlaps the floor). Air time "
            f"{air} ticks standing, {dair} ticks crouch-jumping (landing crouched).")
    return note + "\n\n" + table(["Held item", "Speed", "Max gap, jump (u)", "Max gap, crouch-jump (u)",
                                  "Max gap, diagonal jump (u)"], rows)


def sec_timing(items):
    rows = []
    for label, s in items:
        rows.append([label, f"{s:g}", f"{1000 / s:.2f}", f"{1000 / (s * WALK_SCALE):.2f}",
                     f"{1000 / (s * DUCK_SCALE):.2f}"])
    rows.append(["Ladder / ivy climb", f"{LADDER_SPEED:g}", f"{1000 / LADDER_SPEED:.2f}", "—", "—"])
    out = [table(["Held item", "Speed", "Run s / 1000 u", "Walk s / 1000 u", "Crouch s / 1000 u"], rows), ""]
    targets = [("Covenant spawn → Nexus", 18, 24), ("Warden spawn → Nexus", 7, 12),
               ("Warden rotation between sites", 12, 18), ("Mid: Warden lead over the Covenant", 2, 4)]
    rows = []
    for label, lo, hi in targets:
        rows.append([label, f"{lo}–{hi} s", f"{lo * 250:.0f}–{hi * 250:.0f}", f"{lo * 221:.0f}–{hi * 221:.0f}",
                     f"{lo * 200:.0f}–{hi * 200:.0f}"])
    out.append(table(["§14.1 timing", "Target", "Path at 250 (Dagger)", "Path at 221 (Stormcaller)",
                      "Path at 200 (Void Lance)"], rows))
    return "\n".join(out)


def sec_hull():
    rows = [
        ["Standing hull", f"{HULL_WIDTH:g} × {HULL_WIDTH:g} × {STAND_HEIGHT:g}", f"eye {EYE_STAND:g} (top − {STAND_HEIGHT - EYE_STAND:g})"],
        ["Crouched hull", f"{HULL_WIDTH:g} × {HULL_WIDTH:g} × {DUCK_HEIGHT:g}", f"eye {EYE_DUCK:g} (top − {DUCK_HEIGHT - EYE_DUCK:g})"],
        ["Eye drop when crouching on the ground", f"{EYE_STAND - EYE_DUCK:g} u", "bottom stays on the floor"],
        ["Crouching in the air", f"bottom +{AIR_DUCK_RAISE:g}, top −{STAND_HEIGHT - DUCK_HEIGHT - AIR_DUCK_RAISE:g}",
         "centre stays put (§7.4 step 2)"],
        ["Smallest crawl space", f"{DUCK_HEIGHT + DIST_EPSILON:.3f} u tall, {HULL_WIDTH + 2 * DIST_EPSILON:.3f} u wide",
         "use ≥ 40 × 40 in maps"],
        ["Smallest walk-through gap", f"{STAND_HEIGHT + DIST_EPSILON:.3f} u tall", "use ≥ 80 for clearance"],
        ["Diagonal half-width of the hull", f"{HULL_WIDTH / 2 * math.sqrt(2):.2f} u", "corner reach on diagonal approaches"],
    ]
    return table(["Item", "Size / value", "Notes"], rows, ["l", "l", "l"])


def render():
    items = load_item_speeds()
    out = []
    w = out.append
    w("<!-- Generated by tools/design/movement_calc.py: paste into movement-metrics.md after regenerating. -->")
    sections = [
        ("A. Hull and eye", sec_hull()),
        ("B. Jump, crouch-jump and ledges", sec_jump()),
        ("C. Speeds per held item (u/s)", sec_speeds(items)),
        ("D. Acceleration, stopping and counter-strafing (ticks at 64 Hz)", sec_accel_stop(items)),
        ("E. Low-speed friction trap", sec_friction_trap(items)),
        ("F. Air strafing and single strafe-jumps", sec_air_strafe()),
        ("G. Bunny-hop chains", sec_bhop()),
        ("H. Fall damage", sec_fall()),
        ("I. Slopes and ramp launches", sec_slopes()),
        ("J. Gap jumps", sec_gaps(items)),
        ("K. Map timing conversions", sec_timing(items)),
    ]
    for title, body in sections:
        w(f"#### {title}")
        w("")
        w(body)
        w("")
    return "\n".join(out)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.parse_args(argv)
    sys.stdout.write(render())
    return 0


if __name__ == "__main__":
    sys.exit(main())
