#!/usr/bin/env python3
"""Starts a new item as a copy of an existing one, playable at once (`give <name>`).

Copies the item's block in content/defs/items.gdf and lists the copy after the template on the buy menu
(content/defs/modes.gdf) when the template is there. The copy shares the template's model, sounds and effects.

  python3 tools/new_item.py ember_wand --like prism_wand --display "Ember Wand"
"""
from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ITEMS = ROOT / "content" / "defs" / "items.gdf"
MODES = ROOT / "content" / "defs" / "modes.gdf"
NEXT_STEPS = """Next:
  1. Tune the numbers in content/defs/items.gdf, then run python3 tools/dev.py validate.
  2. Its own art and sounds, if any: tools/content_gen (viewmodels, sounds), content/defs/fx.gdf.
  3. Record the goldens that cover every item: grim_tests_spells -tc="spread and drift*" --update-goldens, and
     python3 tools/ci/replay.py --update --reason "new item"."""


def clone_item(text: str, like: str, name: str, display: str) -> str:
    """items.gdf with a renamed copy of `like`'s block after it."""
    if re.search(rf"(?m)^item\s+{name}\s*\{{", text):
        raise ValueError(f"items.gdf already has an item '{name}'")
    block = re.search(rf"(?ms)^item\s+{re.escape(like)}\s*\{{.*?^\}}[^\n]*\n", text)
    if not block:
        raise ValueError(f"items.gdf has no item '{like}'")
    copy = re.sub(r"^item\s+\w+", f"item {name}", block[0])
    copy, count = re.subn(r'(?m)^(\s*display_name\s+)"[^"]*"', lambda m: f'{m[1]}"{display}"', copy, count=1)
    if not count:
        raise ValueError(f"the item '{like}' has no display_name")
    return f"{text[:block.end()]}\n{copy}{text[block.end():]}"


def add_to_buy_menu(text: str, like: str, name: str) -> str:
    menu = re.search(r"(?ms)^([ \t]*)buy_menu[ \t]*\{.*?^\1\}", text)
    if not menu:
        return text
    longer = re.sub(rf"(?<=\s){re.escape(like)}(?=\s)", f"{like} {name}", menu[0])
    return text[:menu.start()] + longer + text[menu.end():]


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("name", help="item id: snake_case, at most 32 characters")
    ap.add_argument("--like", required=True, help="the item to copy")
    ap.add_argument("--display", help="display name (default: the id in title case)")
    a = ap.parse_args()
    display = a.display or a.name.replace("_", " ").title()
    if not re.fullmatch(r"[a-z][a-z0-9_]{1,31}", a.name) or '"' in display:
        ap.error("the id must be snake_case, and the display name must not contain double quotes")
    try:
        ITEMS.write_text(clone_item(ITEMS.read_text(encoding="utf-8"), a.like, a.name, display), encoding="utf-8")
    except ValueError as e:
        print(f"new_item: {e}", file=sys.stderr)
        return 1
    modes = MODES.read_text(encoding="utf-8")
    with_item = add_to_buy_menu(modes, a.like, a.name)
    MODES.write_text(with_item, encoding="utf-8")
    print(f"new_item: '{a.name}' copied from '{a.like}'" + ("" if with_item != modes else ", not on the buy menu"))
    print(NEXT_STEPS)
    return 0


if __name__ == "__main__":
    sys.exit(main())
