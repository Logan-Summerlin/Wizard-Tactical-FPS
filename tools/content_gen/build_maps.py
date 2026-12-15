#!/usr/bin/env python3
"""Generate the committed gray-box maps: content/maps/<name>.map.

The output is deterministic (same bytes on every run and OS), so the .map
files are committed and a diff shows exactly what a layout change did.

Usage::

    python3 tools/content_gen/build_maps.py            # all maps
    python3 tools/content_gen/build_maps.py gb_box     # one map
    python3 tools/content_gen/build_maps.py --check    # fail if a .map is stale

Then validate them with tools/content_gen/bridge_check.py.
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))

from mapgen.layouts import ALL  # noqa: E402


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("maps", nargs="*", help="map names (default: all)")
    ap.add_argument("--out", default=str(ROOT / "content" / "maps"), help="output directory")
    ap.add_argument("--check", action="store_true", help="only verify the committed files are up to date")
    ap.add_argument("--preview", metavar="DIR", help="also write plan-view PNGs (<name>_plan.png) to DIR")
    args = ap.parse_args()

    layouts = [l for l in ALL if not args.maps or l.NAME in args.maps]
    unknown = set(args.maps) - {l.NAME for l in ALL}
    if unknown:
        print(f"unknown map(s): {', '.join(sorted(unknown))}; known: {', '.join(l.NAME for l in ALL)}")
        return 1
    from mapgen.fgd import check_entities, load_fgd

    classes = load_fgd(ROOT / "editor" / "trenchbroom" / "spellstrike.fgd")
    stale = []
    failed = []
    for layout in layouts:
        m = layout.build()
        problems = check_entities(classes, ((e.classname, e.keys.keys(), e.is_brush_entity)
                                            for e in m.all_entities()))
        if problems:
            failed.append(layout.NAME)
            print(f"{layout.NAME}: entities do not match spellstrike.fgd:\n  " + "\n  ".join(problems))
            continue
        path = Path(args.out) / f"{layout.NAME}.map"
        text = m.to_text()
        ents = len(m.all_entities())
        if args.check:
            current = path.read_text(encoding="ascii") if path.exists() else ""
            status = "up to date" if current == text else "STALE"
            if current != text:
                stale.append(layout.NAME)
        else:
            m.write(path)
            status = "written"
        if args.preview:
            from mapgen.preview import render_plan

            ns = layout.negative_space() if hasattr(layout, "negative_space") else None
            render_plan(m, Path(args.preview) / f"{layout.NAME}_plan.png", ns.air if ns else ())
        print(f"{layout.NAME:14s} {m.brush_count():5d} brushes {ents:4d} entities "
              f"{len(m.textures()):3d} textures  {status}  {path}")
    if stale:
        print(f"stale maps (run build_maps.py): {', '.join(stale)}")
    return 1 if stale or failed else 0


if __name__ == "__main__":
    sys.exit(main())
