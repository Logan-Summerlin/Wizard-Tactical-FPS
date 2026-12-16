#!/usr/bin/env python3
"""Scaffold a new item by cloning an existing one (docs/design/spells.md section 8).

An item lives in several places. This tool writes the ones that must agree
for the build and the checks to pass, as a copy of a template item:

  content/defs/items.gdf     the `item` block, after the template's (new name and display name)
  tools/design/arsenal.csv   the template's rows (one per attack) with the new id and name
  content/defs/modes.gdf     the Sunder buy menu: after the template, when the template is listed

The clone uses the template's viewmodel, sounds and effects, so it is
playable at once (`give <name>`). What stays to do is printed at the end and
listed in spells.md section 8: the numbers (items.gdf and arsenal.csv together;
check_arsenal.py compares them), art and sounds of its own
(tools/content_gen/assets/models.py ITEM_VIEWMODELS, sounds.py SOUNDS, fx.gdf),
the generated design documents (tools/design/update_docs.py writes
ttk-tables.md), `dev.py validate`, and the two goldens that cover every item
(the spread/drift golden and the arsenal replay).

Usage:
  python3 tools/new_item.py <name> --like <template item> [--display "Display Name"] [--dry-run]

Exit status 0 on success, 1 when a file cannot be changed as asked, 2 on usage errors.
Python >= 3.10, stdlib only.
"""
from __future__ import annotations

import argparse
import csv
import io
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ITEMS = ROOT / "content" / "defs" / "items.gdf"
MODES = ROOT / "content" / "defs" / "modes.gdf"
ARSENAL = ROOT / "tools" / "design" / "arsenal.csv"

NAME_RE = re.compile(r"^[a-z][a-z0-9_]{1,31}$")


class Error(Exception):
    pass


def item_block_span(text: str, name: str) -> tuple[int, int]:
    """(start, end) of the top-level `item <name> { ... }` block: from its line to after its closing
    `}` line (blocks of items.gdf close with a `}` at the start of a line)."""
    m = re.search(rf"(?m)^item\s+{re.escape(name)}\s*\{{", text)
    if not m:
        raise Error(f"items.gdf has no item '{name}'")
    close = re.compile(r"(?m)^\}[ \t]*(//[^\n]*)?$").search(text, m.end())
    if not close:
        raise Error(f"items.gdf: the block of '{name}' does not end")
    end = close.end() + (1 if text[close.end():close.end() + 1] == "\n" else 0)
    return m.start(), end


def default_display(name: str) -> str:
    return " ".join(w.capitalize() for w in name.split("_"))


def clone_item(text: str, like: str, name: str, display: str) -> str:
    """items.gdf with a copy of `like`'s block, named `name`, inserted after it."""
    if re.search(rf"(?m)^item\s+{re.escape(name)}\s*\{{", text):
        raise Error(f"items.gdf already has an item '{name}'")
    start, end = item_block_span(text, like)
    block = text[start:end]
    block = re.sub(rf"^item\s+{re.escape(like)}\b", f"item {name}", block, count=1)
    block, n = re.subn(r'(?m)^(\s*display_name\s+)"[^"]*"', lambda m: f'{m.group(1)}"{display}"', block, count=1)
    if n != 1:
        raise Error(f"items.gdf: the block of '{like}' has no display_name line")
    note = f"// {display}: cloned from {like} by tools/new_item.py; tune it (docs/design/spells.md 8).\n"
    return text[:end] + "\n" + note + block + text[end:]


def clone_arsenal_rows(text: str, like: str, name: str, display: str) -> str:
    """arsenal.csv with `like`'s rows copied for `name`, right after them (comments and order kept)."""
    lines = text.splitlines(keepends=True)
    header = next((i for i, ln in enumerate(lines) if ln.startswith("item_id,")), None)
    if header is None:
        raise Error("arsenal.csv has no header row")
    fields = next(csv.reader([lines[header]]))
    rows = [i for i in range(header + 1, len(lines)) if not lines[i].startswith("#") and lines[i].strip()
            and next(csv.reader([lines[i]]))[0] == like]
    if not rows:
        raise Error(f"arsenal.csv has no rows for '{like}'")
    if any(not ln.startswith("#") and ln.strip() and next(csv.reader([ln]))[0] == name for ln in lines[header + 1:]):
        raise Error(f"arsenal.csv already has rows for '{name}'")
    clones = []
    for i in rows:
        values = dict(zip(fields, next(csv.reader([lines[i]]))))
        values["item_id"] = name
        values["name"] = display
        out = io.StringIO()
        csv.writer(out, lineterminator="\n").writerow([values[f] for f in fields])
        clones.append(out.getvalue())
    at = rows[-1] + 1
    return "".join(lines[:at] + clones + lines[at:])


def add_to_buy_menu(text: str, like: str, name: str) -> tuple[str, bool]:
    """modes.gdf with `name` after `like` in every buy_menu list that names `like`; (text, changed)."""
    menu = re.search(r"(?ms)^([ \t]*)buy_menu[ \t]*\{(.*?)^\1\}", text)
    if not menu:
        return text, False
    body = menu.group(2)
    new_body, n = re.subn(rf"(\[[^\]]*?\s){re.escape(like)}(?=\s)", rf"\g<1>{like} {name}", body)
    if n == 0:
        return text, False
    return text[:menu.start(2)] + new_body + text[menu.end(2):], True


def special_attacks(like: str) -> list[str]:
    """Attacks of `like` that check_arsenal.py maps to a cast by name (the clone needs entries too)."""
    sys.path.insert(0, str(ROOT / "tools" / "design"))
    try:
        import check_arsenal  # noqa: PLC0415  (tools/design is not a package)
    finally:
        sys.path.pop(0)
    return sorted(a for (item, a) in check_arsenal.CAST_FOR_ATTACK if item == like)


def next_steps(name: str, like: str, buy_menu: bool) -> str:
    steps = [
        f"Next steps for '{name}' (docs/design/spells.md section 8):",
        f"  1. Tune the item: content/defs/items.gdf and tools/design/arsenal.csv together "
        f"(python3 tools/design/check_arsenal.py).",
        "  2. Own art and sounds, if any: tools/content_gen/assets/models.py (ITEM_VIEWMODELS), sounds.py "
        "(SOUNDS), content/defs/fx.gdf; then python3 tools/content_gen/generate_assets.py.",
        "  3. python3 tools/design/update_docs.py (ttk-tables.md and the other generated tables).",
        "  4. python3 tools/dev.py validate (typed definitions and every referenced asset).",
        "  5. Goldens that list every item (with a Golden-Update trailer): grim_tests_spells "
        "-tc=\"spread and drift*\" --update-goldens (tests/golden/spells/spread_drift.golden), and the arsenal "
        "replay: python3 tools/ci/replay.py --build <dir> --update --reason \"...\".",
        "  6. ctest (ttk_test reads ttk-tables.md) and python3 tools/dev.py lint.",
    ]
    if not buy_menu:
        steps.append(f"  7. '{like}' is not on the buy menu: add '{name}' to buy_menu in content/defs/modes.gdf "
                     "if it should be bought.")
    for attack in special_attacks(like):
        steps.append(f"  ! check_arsenal.py maps ('{like}', '{attack}') to a cast by name: add ('{name}', "
                     f"'{attack}') to CAST_FOR_ATTACK.")
    return "\n".join(steps)


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0],
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("name", help="item id (snake_case, as `give` and the buy menu name it)")
    ap.add_argument("--like", required=True, help="the existing item to copy")
    ap.add_argument("--display", help="display name (default: the id in title case)")
    ap.add_argument("--dry-run", action="store_true", help="print what would change, write nothing")
    args = ap.parse_args(argv)
    if not NAME_RE.match(args.name):
        print(f"new_item: '{args.name}' is not a valid item id ([a-z][a-z0-9_]*, at most 32)", file=sys.stderr)
        return 2
    display = args.display or default_display(args.name)
    if '"' in display or not display.strip():
        print("new_item: the display name must be non-empty and have no double quotes", file=sys.stderr)
        return 2
    try:
        items = clone_item(ITEMS.read_text(encoding="utf-8"), args.like, args.name, display)
        arsenal = clone_arsenal_rows(ARSENAL.read_text(encoding="utf-8"), args.like, args.name, display)
        modes, in_menu = add_to_buy_menu(MODES.read_text(encoding="utf-8"), args.like, args.name)
    except Error as e:
        print(f"new_item: {e}", file=sys.stderr)
        return 1
    changed = [ITEMS, ARSENAL] + ([MODES] if in_menu else [])
    if not args.dry_run:
        ITEMS.write_text(items, encoding="utf-8")
        ARSENAL.write_text(arsenal, encoding="utf-8")
        if in_menu:
            MODES.write_text(modes, encoding="utf-8")
    verb = "would change" if args.dry_run else "changed"
    print(f"new_item: '{args.name}' (\"{display}\") cloned from '{args.like}'; {verb}: "
          + ", ".join(str(p.relative_to(ROOT)) for p in changed))
    print(next_steps(args.name, args.like, in_menu))
    return 0


if __name__ == "__main__":
    sys.exit(main())
