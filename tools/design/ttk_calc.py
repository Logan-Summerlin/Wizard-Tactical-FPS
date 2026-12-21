#!/usr/bin/env python3
"""Shots-to-kill and time-to-kill tables for the SPELLSTRIKE arsenal.

Reads tools/design/arsenal.csv (a transcription of PROJECT_PLAN section 9.8)
and applies the section 9.6 damage model exactly:

    covered   = ward > 0 and (hit group != head or target has a hood)
    absorbed  = raw * (1 - ward_pen)
    ward_cost = absorbed * 0.5            # the ward drains at half rate
    if ward_cost > ward:                  # the ward breaks mid-hit
        absorbed  = ward / 0.5
        ward_cost = ward
    ward     -= ward_cost
    health   -= raw - absorbed            # (raw when not covered)

Every arithmetic step is rounded to IEEE-754 single precision so the result
matches the engine's `float` implementation bit for bit (for example 4 x 25
must leave exactly 0 health). A target dies when health <= 0.

Output is Markdown. The design doc docs/design/ttk-tables.md is generated with

    python3 tools/design/ttk_calc.py --out docs/design/ttk-tables.md

The script uses only the Python standard library and is deterministic.
"""
from __future__ import annotations

import argparse
import csv
import io
import math
import struct
import sys
from dataclasses import dataclass
from pathlib import Path

HERE = Path(__file__).resolve().parent
DEFAULT_CSV = HERE / "arsenal.csv"

# Section 9.6 hit-group multipliers (head is per item).
GROUP_MULT = {"chest": 1.0, "stomach": 1.25, "legs": 0.75}
GROUPS = ["head", "chest", "stomach", "legs"]
WARD_STATES = [("none", "No ward"), ("ward", "Ward (body only)"), ("hood", "Ward + Hood")]
MARKED_MULT = 1.10           # Hex Mark: +10% damage taken (section 9.5)
PLAYER_HP = 100.0
WARD_POINTS = 100.0
SKELETON_HP = 60.0           # section 9.11
THRALL_HP = 150.0
FIELD_TICK_RATE = 64         # area fields apply damage every server tick (assumption)


def f32(x: float) -> float:
    """Round a Python float to the nearest IEEE-754 binary32 value."""
    return struct.unpack("<f", struct.pack("<f", x))[0]


# ---------------------------------------------------------------------------
# Data
# ---------------------------------------------------------------------------

@dataclass
class Attack:
    item_id: str
    attack: str
    name: str
    category: str
    side: str
    cost: int
    kill_reward: int
    pages: int
    delivery: str
    damage: float
    count: int
    head_mult: float
    hit_groups: bool
    ward_pen: float
    interval: float
    count_spacing: float
    charges: int | None
    move_speed: float | None
    penetration: int
    falloff_base: float | None
    falloff_dist: float | None
    range: float | None
    assumed: list[str]
    notes: str

    @property
    def label(self) -> str:
        default = {"primary", "burst", "blast", "beam", "stream", "direct", "slash", "bash", "swing"}
        if self.attack in default and self.item_id not in ("dagger", "arming_sword", "fireball_staff"):
            return self.name
        return f"{self.name} ({self.attack.replace('_', ' ')})"


def _num(s: str, kind=float, default=None):
    s = s.strip()
    return default if s == "" else kind(s)


def load_arsenal(path: Path) -> list[Attack]:
    with open(path, newline="", encoding="utf-8") as fh:
        lines = [ln for ln in fh if not ln.startswith("#")]
    out = []
    for r in csv.DictReader(io.StringIO("".join(lines))):
        if r["delivery"] in ("barrier", "leap"):
            continue  # no damage: walls and leaps (arsenal-v2 2.10, 2.11) are not in the kill tables
        out.append(Attack(
            item_id=r["item_id"], attack=r["attack"], name=r["name"], category=r["category"],
            side=r["side"], cost=int(r["cost"]), kill_reward=int(r["kill_reward"]), pages=int(r["pages"]),
            delivery=r["delivery"], damage=float(r["damage"]), count=int(r["count"]),
            head_mult=float(r["head_mult"]), hit_groups=r["hit_groups"].strip() == "1",
            ward_pen=float(r["ward_pen"]), interval=float(r["interval_s"]),
            count_spacing=_num(r["count_spacing_s"], float, 0.0),
            charges=_num(r["charges"], int), move_speed=_num(r["move_speed"], float),
            penetration=_num(r["penetration"], int, 0),
            falloff_base=_num(r["falloff_base"], float), falloff_dist=_num(r["falloff_dist"], float),
            range=_num(r["range"], float),
            assumed=[a for a in r["assumed"].split(";") if a], notes=r["notes"]))
    return out


# ---------------------------------------------------------------------------
# Damage model (section 9.6, float32)
# ---------------------------------------------------------------------------

@dataclass
class Target:
    health: float = PLAYER_HP
    ward: float = 0.0
    hood: bool = False


def apply_damage(t: Target, raw: float, head: bool, ward_pen: float) -> float:
    """Exact transcription of ApplyDamage() from PROJECT_PLAN section 9.6."""
    raw = f32(raw)
    pen = f32(ward_pen)
    covered = t.ward > 0.0 and (not head or t.hood)
    to_health = raw
    if covered:
        absorbed = f32(raw * f32(1.0 - pen))
        ward_cost = f32(absorbed * f32(0.5))
        if ward_cost > t.ward:
            absorbed = f32(t.ward / f32(0.5))
            ward_cost = t.ward
        t.ward = f32(t.ward - ward_cost)
        to_health = f32(raw - absorbed)
    t.health = f32(t.health - to_health)
    return to_health


def make_target(state: str, hp: float = PLAYER_HP) -> Target:
    if state == "none":
        return Target(health=f32(hp))
    return Target(health=f32(hp), ward=f32(WARD_POINTS), hood=(state == "hood"))


def group_mult(a: Attack, group: str) -> float:
    if not a.hit_groups:
        return 1.0                      # area/melee: no hit group
    return a.head_mult if group == "head" else GROUP_MULT[group]


def falloff(a: Attack, distance: float) -> float:
    if not a.falloff_base or not a.falloff_dist or distance <= 0:
        return 1.0
    if a.delivery == "stream":       # linear to falloff_base at the range (arsenal-v2 2.2)
        return f32(1.0 - (1.0 - a.falloff_base) * min(distance / a.falloff_dist, 1.0))
    return f32(a.falloff_base ** (distance / a.falloff_dist))


def raw_damage(a: Attack, group: str, distance: float = 0.0, marked: bool = False) -> float:
    raw = f32(a.damage * group_mult(a, group))
    raw = f32(raw * falloff(a, distance))
    if marked:
        raw = f32(raw * f32(MARKED_MULT))
    return raw


def hits_to_kill(a: Attack, group: str, state: str, distance: float = 0.0,
                 marked: bool = False, hp: float = PLAYER_HP, cap: int = 2000) -> int | None:
    """Number of individual hits (bolts, pellets, darts, beam ticks) to kill."""
    t = make_target(state, hp)
    raw = raw_damage(a, group, distance, marked)
    if raw <= 0:
        return None
    head = a.hit_groups and group == "head"
    for n in range(1, cap + 1):
        apply_damage(t, raw, head, a.ward_pen)
        if t.health <= 0.0:
            return n
    return None


def hit_time(a: Attack, n: int) -> float:
    """Time of the n-th hit (1-based) after the first, perfect accuracy, no travel time."""
    if a.delivery == "cone":
        return (math.ceil(n / a.count) - 1) * a.interval
    if a.count > 1:   # bursts (Arcane Darts)
        k = n - 1
        return (k // a.count) * a.interval + (k % a.count) * a.count_spacing
    return (n - 1) * a.interval


def fmt_kill(a: Attack, n: int | None) -> str:
    if n is None:
        return "—"
    t = hit_time(a, n)
    if a.delivery == "cone":
        blasts = math.ceil(n / a.count)
        if blasts == 1:
            return f"1 blast ({n}/{a.count} pellets)"
        return f"{blasts} blasts ({t:.2f} s)"
    if a.count > 1:
        bursts = math.ceil(n / a.count)
        return f"{n} darts / {bursts} burst{'s' if bursts > 1 else ''} ({t:.2f} s)"
    if a.delivery in ("beam", "stream"):
        return f"{n} ticks ({t:.2f} s)"
    if a.delivery == "aura":
        return f"{n} pulses ({t:.2f} s)"
    if n == 1:
        return "1"
    return f"{n} ({t:.3f} s)"


def dmg_str(x: float) -> str:
    return f"{x:.2f}".rstrip("0").rstrip(".")


# ---------------------------------------------------------------------------
# Report sections
# ---------------------------------------------------------------------------

def single_target_attacks(arsenal: list[Attack]) -> list[Attack]:
    keep = []
    for a in arsenal:
        if a.damage <= 0 or a.category in ("utility", "equipment", "minion"):
            continue
        if a.delivery in ("explosion", "area"):
            continue
        if a.attack.startswith("backstab"):
            continue
        keep.append(a)
    return keep


def table(header: list[str], rows: list[list[str]], align: list[str] | None = None) -> str:
    align = align or ["l"] + ["r"] * (len(header) - 1)
    sep = ["---:" if x == "r" else (":-:" if x == "c" else "---") for x in align]
    out = ["| " + " | ".join(header) + " |", "| " + " | ".join(sep) + " |"]
    out += ["| " + " | ".join(r) + " |" for r in rows]
    return "\n".join(out)


def section_per_hit(attacks: list[Attack]) -> str:
    rows = []
    for a in attacks:
        chest = raw_damage(a, "chest")
        head = raw_damage(a, "head")
        t = make_target("ward")
        to_h = apply_damage(t, chest, False, a.ward_pen)
        drain = WARD_POINTS - t.ward
        mark = " †" if not a.hit_groups else ""
        rows.append([a.label + mark, dmg_str(a.damage) + (f" × {a.count}" if a.count > 1 else ""),
                     f"×{dmg_str(a.head_mult)}" if a.hit_groups else "—",
                     f"{a.ward_pen * 100:g}%", dmg_str(head), dmg_str(chest), dmg_str(to_h), dmg_str(drain),
                     f"{a.interval:g} s"])
    return table(["Item", "Damage", "Head", "Ward pen", "Head raw", "Chest raw",
                  "Chest to health (warded)", "Ward drain per hit", "Interval"], rows)


def section_stk(attacks: list[Attack], state: str) -> str:
    rows = []
    for a in attacks:
        cells = [a.label + (" †" if not a.hit_groups else "")]
        for g in GROUPS:
            cells.append(fmt_kill(a, hits_to_kill(a, g, state)))
        rows.append(cells)
    return table(["Item", "Head", "Chest / arms", "Stomach", "Legs"], rows)


def bisect_breakpoint(a: Attack, group: str, state: str, lo: float, hi: float) -> float:
    """Smallest distance at which hits_to_kill increases relative to distance lo."""
    n_lo = hits_to_kill(a, group, state, lo)
    if hits_to_kill(a, group, state, hi) == n_lo:
        return math.inf
    for _ in range(60):
        mid = (lo + hi) / 2
        if hits_to_kill(a, group, state, mid) == n_lo:
            lo = mid
        else:
            hi = mid
    return hi


def section_falloff(a: Attack, alt_base: float | None = None) -> tuple[str, dict]:
    distances = [0, 250, 500, 1000, 1500, 2000, 2500, 3000, 3500, 4000]
    rows = []
    for d in distances:
        rows.append([f"{d}", dmg_str(raw_damage(a, "chest", d)),
                     fmt_kill(a, hits_to_kill(a, "chest", "none", d)),
                     fmt_kill(a, hits_to_kill(a, "chest", "ward", d)),
                     fmt_kill(a, hits_to_kill(a, "stomach", "ward", d)),
                     "kills" if hits_to_kill(a, "head", "none", d) == 1 else "no",
                     "kills" if hits_to_kill(a, "head", "hood", d) == 1 else "no"])
    tbl = table(["Distance (u)", "Chest raw", "Chest, no ward", "Chest, ward", "Stomach, ward",
                 "1 head, no hood", "1 head, hood"], rows)
    bp = {
        "chest_none": bisect_breakpoint(a, "chest", "none", 0, 20000),
        "chest_ward": bisect_breakpoint(a, "chest", "ward", 0, 20000),
        "head_hood": bisect_breakpoint(a, "head", "hood", 0, 20000),
        "head_none": bisect_breakpoint(a, "head", "none", 0, 20000),
    }
    return tbl, bp


def kills_in(a: Attack, n: int | None) -> int | None:
    """Hits for single-shot items, blasts for cones."""
    if n is None:
        return None
    return math.ceil(n / a.count) if a.delivery == "cone" else n


def breakpoint_casts(a: Attack, group: str, state: str, limit: float) -> tuple[int | None, float]:
    """(casts to kill at 0 u, distance where one more cast is needed or inf)."""
    n0 = kills_in(a, hits_to_kill(a, group, state, 0.0))
    if kills_in(a, hits_to_kill(a, group, state, limit)) == n0:
        return n0, math.inf
    lo, hi = 0.0, limit
    for _ in range(60):
        mid = (lo + hi) / 2
        if kills_in(a, hits_to_kill(a, group, state, mid)) == n0:
            lo = mid
        else:
            hi = mid
    return n0, hi


def section_falloff_all(attacks: list[Attack], max_dist: float = 4000.0) -> tuple[str, list[str]]:
    """Breakpoints for every attack with a range falloff, up to the maximum sightline.
    Returns the table and a list of notable short-range breakpoints."""
    rows, notes = [], []
    for a in attacks:
        if not a.falloff_base or a.falloff_base >= 1.0:
            continue
        limit = min(max_dist, a_range(a))
        unit = "blast" if a.delivery == "cone" else "bolt"
        cells = [a.label, f"{a.falloff_base:g} per {a.falloff_dist:g} u", f"{limit:,.0f} u"]
        for group, state in (("chest", "none"), ("chest", "ward"), ("head", "none"), ("head", "hood")):
            n0, bp = breakpoint_casts(a, group, state, limit)
            if n0 is None:
                cells.append("—")
            elif group == "head" and n0 != 1:
                cells.append(f"{n0} {unit}s at 0 u" + ("" if math.isinf(bp) else f", {n0 + 1} from {bp:,.0f} u"))
            elif math.isinf(bp):
                cells.append(f"{n0} {unit}{'s' if n0 > 1 else ''} at every range" if group == "chest"
                             else "kills at every range")
            elif group == "head":
                cells.append(f"one-shots up to {bp:,.0f} u")
            else:
                cells.append(f"{n0} → {n0 + 1} {unit}s at {bp:,.0f} u")
            if group == "chest" and state == "none" and not math.isinf(bp) and bp < 1000:
                notes.append(f"{a.label}: the {n0}-{unit} unwarded body kill holds only within {bp:,.0f} u.")
            if group == "head" and state == "none" and n0 == 1 and not math.isinf(bp) and bp < 1000:
                notes.append(f"{a.label}: the unhooded one-shot headshot holds only within {bp:,.0f} u.")
        rows.append(cells)
    return table(["Item", "Falloff", "Checked to", "Chest, no ward", "Chest, ward", "Head, no hood",
                  "Head, hood"], rows), notes


def a_range(a: Attack) -> float:
    return a.range if a.range else math.inf


def section_marked(attacks: list[Attack]) -> str:
    rows = []
    for a in attacks:
        if a.category not in ("wand", "primary") or a.delivery in ("splash",):
            continue
        cells = [a.label]
        changed = False
        for state in ("none", "ward"):
            base = hits_to_kill(a, "chest", state)
            mk = hits_to_kill(a, "chest", state, marked=True)
            cells.append(fmt_kill(a, base))
            cells.append(fmt_kill(a, mk))
            changed |= (base != mk)
        hood_base = hits_to_kill(a, "head", "hood") == 1
        hood_mk = hits_to_kill(a, "head", "hood", marked=True) == 1
        cells.append(("kills" if hood_mk else "no") + (" (new)" if hood_mk and not hood_base else ""))
        cells.append("**yes**" if changed or (hood_mk != hood_base) else "no")
        rows.append(cells)
    return table(["Item", "Chest, no ward", "Marked", "Chest, ward", "Marked",
                  "Marked 1 head vs hood", "Breakpoint?"], rows)


def section_minions(attacks: list[Attack]) -> str:
    rows = []
    for a in attacks:
        if a.category not in ("wand", "primary", "melee"):
            continue
        sk = hits_to_kill(a, "chest", "none", hp=SKELETON_HP)
        th = hits_to_kill(a, "chest", "none", hp=THRALL_HP)
        rows.append([a.label, fmt_kill(a, sk), fmt_kill(a, th)])
    return table(["Item", f"Skeleton ({SKELETON_HP:g} HP), chest", f"Thrall ({THRALL_HP:g} HP), chest"], rows)


def section_minion_damage(arsenal: list[Attack]) -> str:
    rows = []
    for a in arsenal:
        if a.category not in ("minion", "signature"):
            continue
        cells = [a.label, dmg_str(a.damage), f"{a.interval:g} s"]
        for state in ("none", "ward"):
            n = hits_to_kill(a, "chest", state)
            cells.append(f"{n} ({(n - 1) * a.interval:.1f} s)" if n else "—")
        rows.append(cells)
    return table(["Attacker", "Damage", "Swing interval", "Hits to kill, no ward", "Hits to kill, ward"], rows)


def section_area(arsenal: list[Attack]) -> str:
    lines = []
    by_id = {(a.item_id, a.attack): a for a in arsenal}
    # Explosions: single application at the centre.
    rows = []
    for key in [("thunder_rune", "blast"), ("fireball_staff", "splash_only"), ("fireball_staff", "direct")]:
        a = by_id[key]
        cells = [a.label, dmg_str(a.damage), f"{a.ward_pen * 100:g}%"]
        for state in ("none", "ward"):
            t = make_target(state)
            apply_damage(t, raw_damage(a, "chest"), False, a.ward_pen)
            cells.append("dead" if t.health <= 0 else f"{dmg_str(t.health)} HP, {dmg_str(t.ward)} ward"
                         if state != "none" else f"{dmg_str(t.health)} HP")
        rows.append(cells)
    lines.append(table(["Source (at the centre)", "Damage", "Ward pen", "Unwarded target after", "Warded target after"], rows))
    lines.append("")
    # Fields: damage per tick.
    a = by_id[("dragonfire_flask", "field")]
    rows = []
    for burn in (False, True):
        dps = a.damage + (4.0 if burn else 0.0)
        per_tick = dps / FIELD_TICK_RATE
        for state in ("none", "ward"):
            t = make_target(state)
            n = 0
            while t.health > 0 and n < 100000:
                apply_damage(t, per_tick, False, a.ward_pen)
                n += 1
            rows.append([("Dragonfire + Burn" if burn else "Dragonfire only"), dmg_str(dps),
                         "Ward" if state == "ward" else "No ward", f"{n / FIELD_TICK_RATE:.2f} s"])
    lines.append(table(["Field", "Damage per second", "Target", "Time standing in the field to die"], rows))
    return "\n".join(lines)


@dataclass
class Check:
    target: str
    computed: str
    verdict: str
    note: str = ""
    cause: str = ""          # "falloff" or "other" for non-PASS verdicts


def balance_checks(by_id: dict, storm_bp: dict, alt_bp: dict) -> list[Check]:
    sc = by_id[("stormcaller_staff", "primary")]
    al = by_id[("arcane_lancet", "primary")]
    fs = by_id[("frostshard_staff", "primary")]
    vl = by_id[("void_lance", "primary")]
    lb = by_id[("hunters_longbow", "primary")]
    fb = by_id[("fireball_staff", "direct")]
    checks = []

    def stk(a, g, s, d=0.0):
        return hits_to_kill(a, g, s, d)

    n = stk(sc, "chest", "none")
    ok = n == 3 and abs(hit_time(sc, n) - 0.2) < 0.03
    checks.append(Check("Stormcaller, unwarded body: 3 bolts, about 0.2 s",
                        f"{n} bolts, {hit_time(sc, n):.3f} s at 0 u; 4 bolts beyond {storm_bp['chest_none']:.0f} u",
                        "PARTIAL" if ok else "MISMATCH",
                        f"Holds to {storm_bp['chest_none']:.0f} u only: range falloff (0.98 per 500) makes it 4 bolts "
                        f"on long sightlines (typical max 3,000 u, §14.1).", "falloff"))
    n = stk(al, "chest", "none")
    checks.append(Check("Lancet, unwarded body: 4 bolts, about 0.27 s", f"{n} bolts, {hit_time(al, n):.3f} s",
                        "PASS" if n == 4 and abs(hit_time(al, n) - 0.27) < 0.03 else "MISMATCH"))
    heads = {x.name: stk(x, "head", "none") for x in (sc, al)}
    checks.append(Check("One headshot kills (rifles, unwarded or Ward without Hood)",
                        ", ".join(f"{k}: {raw_damage(x, 'head'):g} dmg" for k, x in (("Stormcaller", sc), ("Lancet", al))),
                        "PASS" if all(v == 1 for v in heads.values()) else "MISMATCH"))
    hood_sc = stk(sc, "head", "hood") == 1
    hood_al = stk(al, "head", "hood") == 1
    t = make_target("hood")
    apply_damage(t, raw_damage(al, "head"), True, al.ward_pen)
    checks.append(Check("Stormcaller one-shots the head even through a Hood (Lancet does not)",
                        f"Stormcaller {raw_damage(sc, 'head') * sc.ward_pen:.1f} to health at 0 u, kills up to "
                        f"{storm_bp['head_hood']:.0f} u; Lancet leaves {dmg_str(t.health)} HP",
                        "PARTIAL" if hood_sc and not hood_al else "MISMATCH",
                        f"Holds to {storm_bp['head_hood']:.0f} u only (falloff). With falloff 0.99 per 500 the "
                        f"hood one-shot holds to {alt_bp['head_hood']:.0f} u.", "falloff"))
    n = stk(sc, "chest", "ward")
    checks.append(Check("Stormcaller, warded body: 4 bolts, about 0.3 s",
                        f"{n} bolts, {hit_time(sc, n):.3f} s at 0 u; 5 bolts beyond {storm_bp['chest_ward']:.0f} u",
                        "PARTIAL" if n == 4 and abs(hit_time(sc, n) - 0.3) < 0.03 else "MISMATCH",
                        f"Holds to {storm_bp['chest_ward']:.0f} u only (falloff).", "falloff"))
    n = stk(al, "chest", "ward")
    checks.append(Check("Lancet, warded body: 5 bolts, about 0.36 s", f"{n} bolts, {hit_time(al, n):.3f} s",
                        "PASS" if n == 5 and abs(hit_time(al, n) - 0.36) < 0.03 else "MISMATCH"))
    n = stk(fs, "chest", "none")
    checks.append(Check("Frostshard, unwarded body: 4 shards, about 0.23 s", f"{n} shards, {hit_time(fs, n):.3f} s",
                        "PASS" if n == 4 and abs(hit_time(fs, n) - 0.23) < 0.02 else "MISMATCH"))
    body_ok = all(stk(vl, g, s) == 1 for g in ("chest", "stomach") for s in ("none", "ward", "hood"))
    legs_one = any(stk(vl, "legs", s) == 1 for s in ("none", "ward", "hood"))
    checks.append(Check("Void Lance: one body shot kills unless hit in the legs",
                        f"chest/arms/stomach kill in every ward state; legs deal {raw_damage(vl, 'legs'):g} (no kill)",
                        "PASS" if body_ok and not legs_one else "MISMATCH"))
    head_ok = all(stk(lb, "head", s) == 1 for s in ("none", "ward", "hood"))
    two = {(g, s): stk(lb, g, s) for g in ("chest", "stomach", "legs") for s in ("none", "ward", "hood")}
    off = [f"{g} with {'no ward' if s == 'none' else s}: {n}" for (g, s), n in two.items() if n != 2]
    chest_ok = all(two[("chest", s)] == 2 for s in ("none", "ward", "hood"))
    checks.append(Check("Longbow: headshot kills; two body shots",
                        f"head kills in every ward state; chest needs 2 in every ward state"
                        + (f"; exceptions: {', '.join(off)}" if off else ""),
                        "PASS" if head_ok and not off else ("PARTIAL" if head_ok and chest_ok else "MISMATCH"),
                        (f"A stomach arrow deals {raw_damage(lb, 'stomach'):g} and one-shots unwarded "
                         "targets. Accept (a reward for precise aim, like the Void Lance), or lower the Longbow to "
                         "79 damage (stomach 98.75) to make it strictly two body shots." if off else ""),
                        "other"))
    t_un = make_target("none")
    apply_damage(t_un, raw_damage(fb, "chest"), False, fb.ward_pen)
    t_w = make_target("ward")
    apply_damage(t_w, raw_damage(fb, "chest"), False, fb.ward_pen)
    checks.append(Check("Fireball: direct hit plus splash kills unwarded; warded players need a follow-up",
                        f"unwarded: {'dead' if t_un.health <= 0 else dmg_str(t_un.health) + ' HP'}; "
                        f"warded: {dmg_str(t_w.health)} HP left",
                        "PASS" if t_un.health <= 0 < t_w.health else "MISMATCH"))
    return checks


def render(arsenal: list[Attack], csv_path: Path) -> str:
    by_id = {(a.item_id, a.attack): a for a in arsenal}
    attacks = single_target_attacks(arsenal)
    storm = by_id[("stormcaller_staff", "primary")]
    falloff_tbl, storm_bp = section_falloff(storm)
    alt = Attack(**{**storm.__dict__, "falloff_base": 0.99})
    _, alt_bp = section_falloff(alt)
    checks = balance_checks(by_id, storm_bp, alt_bp)
    assumed_rows = [[a.label, ", ".join(a.assumed)] for a in arsenal if a.assumed]

    out = []
    w = out.append
    w("# Time-to-kill tables")
    w("")
    w("> **Generated file.** Produced by `python3 tools/design/ttk_calc.py --out docs/design/ttk-tables.md` "
      f"from `tools/design/{csv_path.name}`, a transcription of [PROJECT_PLAN §9.8](../PROJECT_PLAN.md#98-the-arsenal). "
      "Do not edit by hand: change the CSV or the script and regenerate. All numbers are initial tuning targets "
      "(PROJECT_PLAN header note).")
    w("")
    w("## 1. Model")
    w("")
    w("* **Damage model:** the [§9.6](../PROJECT_PLAN.md#96-health-wards-and-damage-model) `ApplyDamage` code, "
      "transcribed exactly and evaluated in IEEE single precision (the engine uses `float`). Health 100, ward 100. "
      "A target dies at health ≤ 0.")
    w("* **`ward_pen`** is the fraction of damage that passes through the ward. While the ward holds, health "
      "loses `raw × ward_pen` and the ward loses `raw × (1 − ward_pen) × 0.5` (it drains at half rate). If the "
      "ward cost exceeds the remaining ward, the ward breaks mid-hit and absorbs only `ward / 0.5`.")
    w("* **Coverage:** *Ward* covers chest, arms, stomach and legs; *Ward + Hood* also covers the head. "
      "Damage without a hit group (area damage, melee, Fireball) is treated as body damage and is covered by either.")
    w("* **Hit groups:** head ×(per item), chest and arms ×1.0, stomach ×1.25, legs ×0.75. "
      "Rows marked † have no hit groups.")
    w("* **Time to kill (TTK)** = time from the first hit to the killing hit with perfect accuracy, every hit in "
      "the same group, no travel time, no recharge and no damage-over-time. Bursts use the dart spacing in the CSV; "
      "cones assume every pellet hits (the pellets needed are shown for one-blast kills); channels (beams, streams) tick every 0.0625 s; auras pulse every 0.25 s.")
    w("* **Range falloff** is `damage × base^(distance / range)`, from the Stormcaller's `falloff 0.98 per 500` "
      "in the [§10.2](../PROJECT_PLAN.md#102-definition-format-gdf) GDF example; other items' falloffs are assumptions "
      "shared with `content/defs/items.gdf`. Every table except section 6 is at distance 0.")
    w("")
    w("## 2. Per-hit damage")
    w("")
    w(section_per_hit(attacks))
    w("")
    for i, (state, title) in enumerate(WARD_STATES):
        w(f"## {3 + i}. Shots to kill and TTK: {title}")
        w("")
        w("Cell format: hits to kill (TTK). `1` means a one-hit kill.")
        w("")
        w(section_stk(attacks, state))
        w("")
    w("## 6. Range falloff")
    w("")
    w("### 6.1 Stormcaller (the plan's example)")
    w("")
    w(falloff_tbl)
    w("")
    w("Breakpoints (distance at which one more bolt is needed), found by bisection on the same float model:")
    w("")
    def more(group: str, state: str) -> str:
        n = hits_to_kill(storm, group, state, 0.0)
        return f"{n} → {n + 1} bolts"

    bp_rows = [
        [f"Chest, no ward: {more('chest', 'none')}", f"{storm_bp['chest_none']:.0f} u", f"{alt_bp['chest_none']:.0f} u"],
        [f"Chest, ward: {more('chest', 'ward')}", f"{storm_bp['chest_ward']:.0f} u", f"{alt_bp['chest_ward']:.0f} u"],
        [f"Head through a Hood: {more('head', 'hood')}", f"{storm_bp['head_hood']:.0f} u", f"{alt_bp['head_hood']:.0f} u"],
        [f"Head, no hood: {more('head', 'none')}",
         "never (≤ 20,000 u)" if math.isinf(storm_bp['head_none']) else f"{storm_bp['head_none']:.0f} u",
         "never (≤ 20,000 u)" if math.isinf(alt_bp['head_none']) else f"{alt_bp['head_none']:.0f} u"],
    ]
    w(table(["Breakpoint", "Falloff 0.98 / 500 (plan)", "What-if: 0.99 / 500"], bp_rows))
    w("")
    w("Map metrics for context ([§14.1](../PROJECT_PLAN.md#141-scale-and-metrics)): typical sightline ≤ 3,000 u, "
      "maximum 4,000 u.")
    w("")
    w("### 6.2 Every item with a falloff")
    w("")
    w("The plan gives a falloff only for the Stormcaller. `content/defs/items.gdf` also gives the wands, the Thunder "
      "Rod, the Arcane Lancet and the cones one; the CSV carries the same values, flagged as assumptions. "
      "Breakpoints up to the maximum sightline (4,000 u) or the item's range:")
    w("")
    fall_tbl, fall_notes = section_falloff_all(attacks)
    w(fall_tbl)
    w("")
    if fall_notes:
        w("**Check the content assumptions:** these short-range breakpoints come from falloffs the plan does not "
          "specify. They are strong design statements (pistols and cones lose their kill thresholds quickly) and "
          "need a design sign-off ([open-decisions.md](open-decisions.md) D-19):")
        w("")
        for n in fall_notes:
            w(f"* {n}")
        w("")
    w("## 7. Marked targets (+10% damage taken)")
    w("")
    w("Hex Mark ([§9.5](../PROJECT_PLAN.md#95-archetypes)) makes the target take +10% damage for 4 s. "
      "The multiplier is applied to the raw damage before the ward. Rows where a breakpoint moves are flagged.")
    w("")
    w(section_marked(attacks))
    w("")
    w("## 8. Minions")
    w("")
    w(f"Minions ([§9.11](../PROJECT_PLAN.md#911-minions-and-necromancy)) have no ward and **die to any headshot**, "
      "so only body hits are listed.")
    w("")
    w(section_minions(attacks))
    w("")
    w("Damage dealt *by* minions and Shield Bash to a player (100 HP):")
    w("")
    w(section_minion_damage(arsenal))
    w("")
    w("## 9. Area and utility damage")
    w("")
    w(section_area(arsenal))
    w("")
    w("## 10. Balance targets check ([§9.15](../PROJECT_PLAN.md#915-balance-philosophy))")
    w("")
    rows = [[str(i + 1), c.target, c.computed, f"**{c.verdict}**", c.note] for i, c in enumerate(checks)]
    w(table(["#", "Target", "Computed", "Verdict", "Notes"], rows, ["l", "l", "l", "l", "l"]))
    w("")
    n_pass = sum(1 for c in checks if c.verdict == "PASS")
    n_fall = sum(1 for c in checks if c.verdict != "PASS" and c.cause == "falloff")
    others = [i + 1 for i, c in enumerate(checks) if c.verdict != "PASS" and c.cause != "falloff"]
    body = hits_to_kill(storm, "chest", "none", 0.0)
    hood = hits_to_kill(storm, "head", "hood", 0.0)
    w(f"**Summary:** {n_pass} of {len(checks)} targets pass unconditionally. "
      f"{n_fall} hold only at close and medium range because of the Stormcaller's range falloff: "
      f"its {body}-bolt body kill ends at {storm_bp['chest_none']:.0f} u and its hooded {hood}-bolt head kill at "
      f"{storm_bp['head_hood']:.0f} u, both inside the 3,000 u typical sightline. "
      "Either accept this as intended long-range softening (and say so in §9.15), or change the falloff to "
      f"0.99 per 500 ({body}-bolt kill to {alt_bp['chest_none']:.0f} u, hooded head kill to {alt_bp['head_hood']:.0f} u)."
      + (f" Other partial or failed targets: #{', #'.join(map(str, others))} (see notes)." if others else "")
      + " These decisions are tracked in [open-decisions.md](open-decisions.md).")
    w("")
    w("## 11. Assumptions (values not given in the plan)")
    w("")
    w("These cells in the CSV are assumptions made so the tables can be computed. Each needs a design "
      "sign-off before the damage model is implemented (Phase 2, [open-decisions.md](open-decisions.md)).")
    w("")
    w(table(["Row", "Assumed fields"], assumed_rows, ["l", "l"]))
    w("")
    w("* Melee ward penetration is assumed at 85% and melee has no hit groups.")
    w("* Thunder Rune ward penetration is assumed at 60% and Dragonfire at 50% (the plan only says \"ward reduces it\").")
    w("* Falloffs other than the Stormcaller's, and recharge times the plan leaves open, follow `content/defs/items.gdf`. "
      "`python3 tools/design/check_arsenal.py` verifies that the CSV and the GDF agree.")
    w("* Arcane Darts spacing inside a burst is assumed at 0.05 s.")
    w("* Shield Bash and Thrall swing intervals are assumed (Shield Bash 0.8 s, Thrall 1.0 s like the Skeleton).")
    w("* Damage over time (Burn 4 dps for 3 s) is excluded from TTK except in the Dragonfire table.")
    w("")
    return "\n".join(out) + "\n"


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--csv", type=Path, default=DEFAULT_CSV, help="arsenal CSV (default: %(default)s)")
    ap.add_argument("--out", type=Path, help="write Markdown here instead of stdout")
    ap.add_argument("--check", action="store_true",
                    help="exit with status 1 if --out exists and differs from the generated text")
    args = ap.parse_args(argv)
    text = render(load_arsenal(args.csv), args.csv)
    if args.out:
        if args.check:
            current = args.out.read_text(encoding="utf-8") if args.out.exists() else ""
            if current != text:
                print(f"{args.out} is stale; regenerate with tools/design/ttk_calc.py --out {args.out}", file=sys.stderr)
                return 1
            return 0
        args.out.write_text(text, encoding="utf-8")
        print(f"wrote {args.out}")
    else:
        sys.stdout.write(text)
    return 0


if __name__ == "__main__":
    sys.exit(main())
