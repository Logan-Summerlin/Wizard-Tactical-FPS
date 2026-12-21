#!/usr/bin/env python3
"""Cross-check tools/design/arsenal.csv against content/defs/items.gdf.

arsenal.csv is the design transcription of PROJECT_PLAN section 9.8 (with
explicitly flagged assumptions); content/defs/items.gdf is the runtime data
the game loads. They must agree. This script compares every field both files
define and prints a Markdown report:

  * MISMATCH   both define the value and they differ
  * GDF ONLY   items.gdf defines a gameplay value the CSV leaves open
               (assumptions made in content, not in the plan)

Exit status 1 when there is at least one MISMATCH (usable in CI).

    python3 tools/design/check_arsenal.py [--gdf content/defs/items.gdf]

Contains a minimal reader for GDF (engine/core/gdf.h syntax, including the
single-line block rule). Standard library only, deterministic.
"""
from __future__ import annotations

import argparse
import csv
import io
import re
import sys
from dataclasses import dataclass, field
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]


# --- Minimal GDF reader ----------------------------------------------------------

@dataclass
class Node:
    key: str
    values: list[str] = field(default_factory=list)
    items: list[str] = field(default_factory=list)
    children: list["Node"] = field(default_factory=list)

    def find(self, key: str) -> "Node | None":
        return next((c for c in self.children if c.key == key), None)

    def get(self, key: str, i: int = 0) -> str | None:
        n = self.find(key)
        return n.values[i] if n and len(n.values) > i else None


_TOKEN = re.compile(r'"(?:[^"\\]|\\.)*"|//[^\n]*|/\*.*?\*/|\n|[{}\[\]]|[^\s{}\[\]"]+', re.S)


def _is_value(tok: str) -> bool:
    if tok.startswith('"'):
        return True
    return not (tok[0].isalpha() or tok[0] == "_")


def parse_gdf(text: str) -> Node:
    toks = [t for t in _TOKEN.findall(text) if not t.startswith("//") and not t.startswith("/*")]
    root = Node("")
    stack: list[tuple[Node, int]] = [(root, -1)]      # (node, line on which its '{' opened)
    line = 0
    i = 0
    cur: Node | None = None                           # statement being filled
    cur_inline = False
    first_value = False
    while i < len(toks):
        t = toks[i]
        i += 1
        if t == "\n":
            line += 1
            cur = None
            continue
        parent, open_line = stack[-1]
        if t == "{":
            target = cur if cur is not None else (parent.children[-1] if parent.children else parent)
            stack.append((target, line))
            cur = None
            continue
        if t == "}":
            stack.pop()
            cur = None
            continue
        if t == "[":
            target = cur if cur is not None else parent
            while i < len(toks) and toks[i] != "]":
                if toks[i] != "\n":
                    target.items.append(toks[i].strip('"'))
                else:
                    line += 1
                i += 1
            i += 1
            continue
        inline = open_line == line
        if cur is None or (cur_inline and not first_value and not _is_value(t)):
            cur = Node(t)
            parent.children.append(cur)
            cur_inline = inline
            first_value = True
            continue
        cur.values.append(t.strip('"'))
        first_value = False
    return root


# --- Comparison --------------------------------------------------------------------

def load_csv() -> list[dict]:
    with open(HERE / "arsenal.csv", newline="", encoding="utf-8") as fh:
        return list(csv.DictReader(io.StringIO("".join(l for l in fh if not l.startswith("#")))))


CAST_FOR_ATTACK = {
    ("dagger", "slash"): "primary_cast", ("dagger", "stab"): "alt_cast", ("dagger", "backstab_stab"): "alt_cast",
    ("arming_sword", "slash"): "primary_cast", ("arming_sword", "overhead"): "alt_cast",
    # Arsenal v2 alternate spells.
    ("hellfire_censer", "carpet"): "alt_cast", ("fireball_staff", "cinder"): "alt_cast",
    ("stormcaller_staff", "ball"): "alt_cast", ("arcane_lancet", "orb"): "alt_cast",

}


# Attack names that are an item's alternate cast whatever the item (a copy made by new_item.py too).
ALT_ATTACKS = {"icewall", "leap"}


def num(s: str | None) -> float | None:
    try:
        return float(s) if s is not None and s != "" else None
    except ValueError:
        return None


@dataclass
class Finding:
    kind: str
    row: str
    field: str
    csv: str
    gdf: str


def compare(rows: list[dict], doc: Node) -> list[Finding]:
    items = {c.values[0]: c for c in doc.children if c.key == "item" and c.values}
    minions = {c.values[0]: c for c in doc.children if c.key == "minion" and c.values}
    out: list[Finding] = []

    def check(row: str, name: str, a: str, b: str | None, numeric: bool = True) -> None:
        if b is None and a in ("", None):
            return
        if b is None:
            return                                   # CSV-only values are the plan's; not a finding
        if a in ("", None):
            out.append(Finding("GDF ONLY", row, name, "—", b))
            return
        same = (abs(num(a) - num(b)) < 1e-6) if numeric and num(a) is not None and num(b) is not None else a == b
        if not same:
            out.append(Finding("MISMATCH", row, name, a, b))

    for r in rows:
        iid, atk = r["item_id"], r["attack"]
        label = f"{iid}.{atk}"
        if r["category"] == "minion":
            m = minions.get(iid)
            if m is None:
                out.append(Finding("MISMATCH", label, "(block)", "present", "missing"))
                continue
            check(label, "damage", r["damage"], m.get("damage"))
            check(label, "interval_s", r["interval_s"], m.get("attack_interval"))
            check(label, "move_speed", r["move_speed"], m.get("move_speed"))
            continue
        if r["category"] == "signature":
            continue
        it = items.get(iid)
        if it is None:
            out.append(Finding("MISMATCH", label, "(block)", "present", "missing"))
            continue
        if atk in ("slash", "primary", "burst", "blast", "direct", "beam", "stream", "throw", "field", "equip"):
            check(iid, "cost", r["cost"], it.get("cost"))
            check(iid, "kill_reward", r["kill_reward"], it.get("kill_reward")) if r["category"] != "equipment" else None
            check(iid, "pages", r["pages"], it.get("spellbook_pages"))
            check(iid, "side", r["side"], it.get("side"), numeric=False)
            if r["category"] not in ("utility", "equipment"):
                check(iid, "move_speed", r["move_speed"], it.get("move_speed"))
            if r["max_carry"]:
                check(iid, "max_carry", r["max_carry"], it.get("max_carry"))
            res = it.find("resource")
            if res is not None:
                check(iid, "charges", r["charges"], res.get("charges"))
                check(iid, "reserve", r["reserve"], res.get("reserve"))
                check(iid, "recharge_s", r["recharge_s"], res.get("recharge_time"))
        cast = it.find(CAST_FOR_ATTACK.get((iid, atk), "alt_cast" if atk in ALT_ATTACKS else "primary_cast"))
        if cast is None:
            continue
        if atk.startswith("backstab"):
            check(label, "damage", r["damage"], cast.get("backstab_damage"))
            continue
        if r["delivery"] == "explosion":
            ex = cast.find("explosion")
            check(label, "damage", r["damage"], ex.get("damage") if ex else None)
            check(label, "ward_pen", r["ward_pen"], ex.get("ward_pen") if ex else None)
            continue
        if r["delivery"] == "area":
            fl = cast.find("field")
            check(label, "damage (dps)", r["damage"], fl.get("dps") if fl else None)
            check(label, "ward_pen", r["ward_pen"], fl.get("ward_pen") if fl else None)
            continue
        if r["delivery"] in ("thrown", "none"):
            continue
        if r["delivery"] == "aura":
            au = cast.find("aura")
            check(label, "damage (aura)", r["damage"], au.get("damage") if au else None)
            check(label, "interval_s (aura)", r["interval_s"], au.get("interval") if au else None)
            check(label, "range (aura radius)", r["range"], au.get("radius") if au else None)
            check(label, "ward_pen", r["ward_pen"], cast.get("ward_pen"))
            check(label, "projectile_speed", r["projectile_speed"], cast.get("speed"))
            continue
        if iid == "fireball_staff":
            sp = cast.find("splash")
            direct = num(cast.get("direct_damage")) or 0.0
            splash = num(sp.get("damage")) if sp else None
            if atk in ("direct", "cinder"):
                check(label, "damage (direct + splash)", r["damage"],
                      None if splash is None else f"{direct + splash:g}")
            else:
                check(label, "splash damage", r["damage"], None if splash is None else f"{splash:g}")
            check(label, "ward_pen", r["ward_pen"], cast.get("ward_pen"))
            check(label, "interval_s", r["interval_s"], cast.get("interval"))
            continue
        check(label, "damage", r["damage"], cast.get("damage"))
        check(label, "ward_pen", r["ward_pen"], cast.get("ward_pen"))
        check(label, "interval_s", r["interval_s"], cast.get("interval"))
        if r["hit_groups"] == "1":
            check(label, "head_mult", r["head_mult"], cast.get("headshot_mult"))
        if r["delivery"] == "cone":
            check(label, "count (pellets)", r["count"], cast.get("pellets"))
            check(label, "range", r["range"], cast.get("range"))
        if r["delivery"] in ("stream", "beam"):
            check(label, "range", r["range"], cast.get("range"))
        if r["count"] != "1" and r["delivery"] == "projectile":
            check(label, "count (burst)", r["count"], cast.get("burst"))
            check(label, "count_spacing_s", r["count_spacing_s"], cast.get("burst_interval"))
        if r["delivery"] in ("hitscan",):
            check(label, "penetration", r["penetration"], cast.get("penetration"))
        if r["delivery"] == "projectile":
            check(label, "projectile_speed", r["projectile_speed"], cast.get("speed"))
        fb, fd = cast.get("falloff"), cast.get("falloff_range")
        if fb is not None and not (r["falloff_base"] == "" and num(fb) == 1.0):
            check(label, "falloff", r["falloff_base"], fb)
            check(label, "falloff_range", r["falloff_dist"], fd)
    return out


def render(findings: list[Finding], gdf_path: Path) -> str:
    rel = gdf_path.relative_to(ROOT) if gdf_path.is_relative_to(ROOT) else gdf_path
    mism = [f for f in findings if f.kind == "MISMATCH"]
    only = [f for f in findings if f.kind == "GDF ONLY"]
    lines = [f"Compared `tools/design/arsenal.csv` with `{rel}`: "
             f"**{len(mism)} mismatches**, {len(only)} values defined only in the GDF.", ""]
    if findings:
        lines.append("| Kind | Row | Field | arsenal.csv | items.gdf |")
        lines.append("| --- | --- | --- | ---: | ---: |")
        for f in sorted(findings, key=lambda f: (f.kind != "MISMATCH", f.row, f.field)):
            lines.append(f"| {f.kind} | `{f.row}` | {f.field} | {f.csv} | {f.gdf} |")
    return "\n".join(lines) + "\n"


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--gdf", type=Path, default=ROOT / "content" / "defs" / "items.gdf")
    args = ap.parse_args(argv)
    if not args.gdf.exists():
        print(f"{args.gdf} not found; nothing to compare.")
        return 0
    doc = parse_gdf(args.gdf.read_text(encoding="utf-8"))
    findings = compare(load_csv(), doc)
    sys.stdout.write(render(findings, args.gdf.resolve()))
    return 1 if any(f.kind == "MISMATCH" for f in findings) else 0


if __name__ == "__main__":
    sys.exit(main())
