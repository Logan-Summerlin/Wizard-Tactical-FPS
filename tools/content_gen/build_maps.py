#!/usr/bin/env python3
"""Generate content/maps/<name>.map from tools/content_gen/mapgen/layouts/<name>.py.

The .map files are build outputs (git ignores them): tools/build_content.py runs this
with --if-stale. The output is deterministic.

    python3 tools/content_gen/build_maps.py            # all maps
    python3 tools/content_gen/build_maps.py gb_box     # one map
"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
FGD = ROOT / "editor" / "trenchbroom" / "spellstrike.fgd"
sys.path.insert(0, str(HERE))


def layout_names() -> list[str]:
    return sorted(p.stem for p in (HERE / "mapgen" / "layouts").glob("[a-z]*.py"))


def stale(names: list[str], out: Path) -> list[str]:
    """The maps that are missing or older than the generator, the layouts or the FGD."""
    newest = max(p.stat().st_mtime for p in [Path(__file__), FGD, *(HERE / "mapgen").rglob("*.py")])
    paths = {n: out / f"{n}.map" for n in names}
    return [n for n, p in paths.items() if not p.exists() or p.stat().st_mtime < newest]


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("maps", nargs="*", help="map names (default: all)")
    ap.add_argument("--out", type=Path, default=ROOT / "content" / "maps", help="output directory")
    ap.add_argument("--if-stale", action="store_true", help="only maps older than their sources")
    ap.add_argument("--preview", metavar="DIR", type=Path, help="also write plan-view PNGs (<name>_plan.png) to DIR")
    args = ap.parse_args()

    unknown = set(args.maps) - set(layout_names())
    if unknown:
        ap.error(f"unknown map(s): {', '.join(sorted(unknown))}; known: {', '.join(layout_names())}")
    names = args.maps or layout_names()
    if args.if_stale:
        names = stale(names, args.out)
    if not names:
        return 0
    from mapgen.fgd import check_entities, load_fgd
    from mapgen.layouts import ALL

    classes = load_fgd(FGD)
    failed = False
    for layout in (l for l in ALL if l.NAME in names):
        m = layout.build()
        problems = check_entities(classes, ((e.classname, e.keys.keys(), e.is_brush_entity)
                                            for e in m.all_entities()))
        if problems:
            failed = True
            print(f"{layout.NAME}: entities do not match {FGD.name}:\n  " + "\n  ".join(problems))
            continue
        path = args.out / f"{layout.NAME}.map"
        m.write(path)
        if args.preview:
            from mapgen.preview import render_plan

            ns = layout.negative_space() if hasattr(layout, "negative_space") else None
            render_plan(m, args.preview / f"{layout.NAME}_plan.png", ns.air if ns else ())
        print(f"{layout.NAME:16s} {m.brush_count():5d} brushes {len(m.all_entities()):4d} entities "
              f"{len(m.textures()):3d} textures  {path}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
