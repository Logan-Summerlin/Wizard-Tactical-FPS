#!/usr/bin/env python3
"""Regenerate every procedural placeholder asset for SPELLSTRIKE Phase 0/1.

    python3 tools/content_gen/generate_assets.py              # everything, then validate
    python3 tools/content_gen/generate_assets.py --only sounds,sprites
    python3 tools/content_gen/generate_assets.py --validate-only
    python3 tools/content_gen/generate_assets.py --content /tmp/out   # generate elsewhere

Outputs (relative to content/): textures/**, sprites/**, sounds/**, models/**
(`--only item_barriers`: the Ice Wall and Bulwark walls alone).
Maps are produced separately by tools/content_gen/build_maps.py.

Generation is deterministic: every random stream is seeded from the asset's
name, so a re-run reproduces byte-identical files with the same Python,
numpy and Pillow versions. Needs python3 with numpy and Pillow only.
"""

from __future__ import annotations

import argparse
import os
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from assets import common  # noqa: E402

STEP_NAMES = ["textures", "sky", "modeltex", "sprites", "sounds", "models", "item_barriers", "preview"]


def _steps():
    from assets import item_barriers, modeltex, models, sky, sounds, sprites, textures
    return {
        "textures": textures.generate,
        "sky": sky.generate,
        "modeltex": modeltex.generate,
        "sprites": sprites.generate,
        "sounds": sounds.generate,
        "models": models.generate,
        "item_barriers": item_barriers.generate,
        "preview": lambda: [textures.make_preview_sheet()],
    }


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--only", help="comma-separated subset of: " + ", ".join(STEP_NAMES))
    ap.add_argument("--content", help="output content root (default: <repo>/content)")
    ap.add_argument("--no-validate", action="store_true", help="skip validation after generating")
    ap.add_argument("--validate-only", action="store_true", help="only run the validator")
    ap.add_argument("--quiet", action="store_true", help="do not list written files")
    args = ap.parse_args(argv)

    if args.content:
        os.environ["GRIM_CONTENT_DIR"] = str(Path(args.content).resolve())
    print(f"content root: {common.content_dir()}")

    if not args.validate_only:
        wanted = STEP_NAMES if not args.only else [s.strip() for s in args.only.split(",") if s.strip()]
        unknown = [s for s in wanted if s not in STEP_NAMES]
        if unknown:
            ap.error(f"unknown step(s): {', '.join(unknown)}")
        steps = _steps()
        t_all = time.perf_counter()
        for name in STEP_NAMES:
            if name not in wanted:
                continue
            t0 = time.perf_counter()
            written = steps[name]()
            print(f"[{name:9s}] {len(written):3d} files in {time.perf_counter() - t0:5.2f} s")
            if not args.quiet:
                for w in written:
                    print(f"             {w}")
        print(f"generated in {time.perf_counter() - t_all:.2f} s")

    if args.no_validate:
        return 0
    from assets import validate
    return 0 if validate.run() else 1


if __name__ == "__main__":
    sys.exit(main())
