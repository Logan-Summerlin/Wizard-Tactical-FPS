#!/usr/bin/env python3
"""Unit tests for tools/new_item.py: the item block, the arsenal rows and the
buy menu entry of a clone, on the shipped files (in memory), and the result
passes check_arsenal's comparison.

Usage:
    python3 tools/ci/tests/test_new_item.py      (or: python3 -m unittest discover -s tools/ci/tests)
"""
from __future__ import annotations

import csv
import io
import sys
import tempfile
import unittest
from contextlib import redirect_stderr, redirect_stdout
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "design"))

import check_arsenal  # noqa: E402  (paths set up above)
import new_item  # noqa: E402


def csv_rows(text: str) -> list[dict]:
    return list(csv.DictReader(io.StringIO("".join(ln for ln in text.splitlines(True) if not ln.startswith("#")))))


class CloneTests(unittest.TestCase):
    def setUp(self) -> None:
        self.items = new_item.ITEMS.read_text(encoding="utf-8")
        self.arsenal = new_item.ARSENAL.read_text(encoding="utf-8")
        self.modes = new_item.MODES.read_text(encoding="utf-8")

    def test_item_block_is_copied_after_the_template(self) -> None:
        out = new_item.clone_item(self.items, "hex_wand", "storm_wand", "Storm Wand")
        start, end = new_item.item_block_span(out, "storm_wand")
        block = out[start:end]
        self.assertIn('display_name    "Storm Wand"', block)
        self.assertNotIn("Hex Wand", block)
        self.assertIn('viewmodel       "models/viewmodels/v_hex_wand"', block)
        self.assertTrue(block.rstrip().endswith("}"))
        # Right after the template, with a note line in between.
        _, hex_end = new_item.item_block_span(out, "hex_wand")
        self.assertLess(hex_end, start)
        self.assertIn("cloned from hex_wand", out[hex_end:start])
        # The rest of the file is unchanged.
        self.assertEqual(out[:hex_end] + out[end:], self.items)

    def test_clone_passes_check_arsenal(self) -> None:
        items = new_item.clone_item(self.items, "frostshard_staff", "rime_staff", "Rime Staff")
        arsenal = new_item.clone_arsenal_rows(self.arsenal, "frostshard_staff", "rime_staff", "Rime Staff")
        rows = csv_rows(arsenal)
        clones = [r for r in rows if r["item_id"] == "rime_staff"]
        originals = [r for r in rows if r["item_id"] == "frostshard_staff"]
        self.assertEqual(len(clones), len(originals))
        self.assertEqual(clones[0]["name"], "Rime Staff")
        self.assertEqual(clones[0]["damage"], originals[0]["damage"])
        findings = check_arsenal.compare(rows, check_arsenal.parse_gdf(items))
        self.assertEqual([f for f in findings if f.kind == "MISMATCH"], [])
        # Comment lines are kept.
        self.assertEqual([ln for ln in arsenal.splitlines() if ln.startswith("#")],
                         [ln for ln in self.arsenal.splitlines() if ln.startswith("#")])

    def test_buy_menu_entry_follows_the_template(self) -> None:
        out, changed = new_item.add_to_buy_menu(self.modes, "hex_wand", "storm_wand")
        self.assertTrue(changed)
        self.assertIn("[ hex_wand storm_wand warden_wand", out)
        self.assertEqual(out.count("storm_wand"), 1)
        out, changed = new_item.add_to_buy_menu(self.modes, "dagger", "knife")  # not for sale
        self.assertFalse(changed)
        self.assertEqual(out, self.modes)

    def test_errors(self) -> None:
        with self.assertRaises(new_item.Error):
            new_item.clone_item(self.items, "no_such_item", "x_item", "X")
        with self.assertRaises(new_item.Error):
            new_item.clone_item(self.items, "hex_wand", "warden_wand", "Twice")
        with self.assertRaises(new_item.Error):
            new_item.clone_arsenal_rows(self.arsenal, "no_such_item", "x_item", "X")
        with self.assertRaises(new_item.Error):
            new_item.clone_arsenal_rows(self.arsenal, "hex_wand", "warden_wand", "Twice")

    def test_special_attacks_are_reported(self) -> None:
        self.assertIn("stab", new_item.special_attacks("dagger"))
        self.assertEqual(new_item.special_attacks("hex_wand"), [])
        self.assertIn("CAST_FOR_ATTACK", new_item.next_steps("knife", "dagger", False))


class MainTests(unittest.TestCase):
    def run_main(self, *argv: str) -> tuple[int, str]:
        out, err = io.StringIO(), io.StringIO()
        with redirect_stdout(out), redirect_stderr(err):
            code = new_item.main(list(argv))
        return code, out.getvalue() + err.getvalue()

    def test_usage_errors(self) -> None:
        with redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
            new_item.main(["x_item"])  # --like is required
        self.assertEqual(self.run_main("Bad-Name", "--like", "hex_wand")[0], 2)
        self.assertEqual(self.run_main("x_item", "--like", "hex_wand", "--display", 'say "hi"')[0], 2)
        self.assertEqual(self.run_main("x_item", "--like", "no_such_item")[0], 1)

    def test_writes_copies_not_the_tree_in_this_test(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            paths = {}
            for attr in ("ITEMS", "ARSENAL", "MODES"):
                src = getattr(new_item, attr)
                dst = Path(tmp) / src.name
                dst.write_text(src.read_text(encoding="utf-8"), encoding="utf-8")
                paths[attr] = dst
            with mock.patch.object(new_item, "ITEMS", paths["ITEMS"]), \
                    mock.patch.object(new_item, "ARSENAL", paths["ARSENAL"]), \
                    mock.patch.object(new_item, "MODES", paths["MODES"]), \
                    mock.patch.object(new_item, "ROOT", Path(tmp)):
                code, text = self.run_main("storm_wand", "--like", "hex_wand", "--dry-run")
                self.assertEqual(code, 0, text)
                self.assertNotIn("storm_wand", paths["ITEMS"].read_text(encoding="utf-8"))
                code, text = self.run_main("storm_wand", "--like", "hex_wand")
                self.assertEqual(code, 0, text)
                self.assertIn("Next steps", text)
            self.assertIn("item storm_wand", paths["ITEMS"].read_text(encoding="utf-8"))
            self.assertIn("storm_wand,", paths["ARSENAL"].read_text(encoding="utf-8"))
            self.assertIn("hex_wand storm_wand", paths["MODES"].read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()
