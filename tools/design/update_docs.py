#!/usr/bin/env python3
"""Regenerate the generated parts of the design docs.

* docs/design/ttk-tables.md is written whole by ttk_calc.py.
* Other docs contain blocks delimited by

      <!-- BEGIN GENERATED: python3 tools/design/<tool>.py [args] -->
      ...
      <!-- END GENERATED -->

  The command in the BEGIN marker is run from the repository root and its
  output replaces the block (HTML comment lines in the output are dropped).
  Only commands under tools/design/ are allowed.

Usage:
    python3 tools/design/update_docs.py           # rewrite the docs
    python3 tools/design/update_docs.py --check   # exit 1 if any doc is stale (CI)
"""
from __future__ import annotations

import argparse
import re
import shlex
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DOCS = ROOT / "docs" / "design"
BLOCK = re.compile(r"(<!-- BEGIN GENERATED: (?P<cmd>[^>]*?) -->)(?P<body>.*?)(<!-- END GENERATED -->)", re.S)


def run(cmd: str) -> str:
    argv = shlex.split(cmd)
    if len(argv) < 2 or argv[0] != "python3" or not argv[1].startswith("tools/design/"):
        raise SystemExit(f"refusing to run generator command: {cmd!r}")
    argv[0] = sys.executable
    out = subprocess.run(argv, cwd=ROOT, check=True, capture_output=True, text=True).stdout
    return "\n".join(line for line in out.splitlines() if not line.startswith("<!--")).strip()


def regenerate(text: str) -> str:
    def sub(m: re.Match) -> str:
        return f"{m.group(1)}\n\n{run(m.group('cmd'))}\n\n<!-- END GENERATED -->"
    return BLOCK.sub(sub, text)


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--check", action="store_true", help="report stale docs instead of writing them")
    args = ap.parse_args(argv)
    stale = []
    ttk = [sys.executable, "tools/design/ttk_calc.py", "--out", "docs/design/ttk-tables.md"]
    if args.check:
        if subprocess.run(ttk + ["--check"], cwd=ROOT).returncode != 0:
            stale.append("docs/design/ttk-tables.md")
    else:
        subprocess.run(ttk, cwd=ROOT, check=True)
    for doc in sorted(DOCS.glob("*.md")):
        text = doc.read_text(encoding="utf-8")
        if "<!-- BEGIN GENERATED:" not in text:
            continue
        new = regenerate(text)
        if new != text:
            if args.check:
                stale.append(str(doc.relative_to(ROOT)))
            else:
                doc.write_text(new, encoding="utf-8")
                print(f"updated {doc.relative_to(ROOT)}")
    if stale:
        print("stale generated docs:\n  " + "\n  ".join(stale), file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
