#!/usr/bin/env python3
"""Unit tests for tools/dev.py: every task plans its steps in dry-run mode,
the JSON report follows the documented shape, builds are shared between the
tasks of `verify`, and failures stop the run unless --keep-going.

Usage:
    python3 tools/ci/tests/test_dev.py            (or: python3 -m unittest discover -s tools/ci/tests)
"""
from __future__ import annotations

import io
import json
import sys
import tempfile
import unittest
from contextlib import redirect_stderr, redirect_stdout
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

import dev  # noqa: E402  (path set up above)


def run_dev(*argv: str) -> tuple[int, dict]:
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp) / "r.json"
        with redirect_stdout(io.StringIO()), redirect_stderr(io.StringIO()):
            code = dev.main([*argv, "--json", str(out), "-q"])
        return code, json.loads(out.read_text(encoding="utf-8"))


class DryRunTests(unittest.TestCase):
    def test_every_task_plans_steps(self) -> None:
        for task in dev.TASKS:
            with self.subTest(task=task):
                code, doc = run_dev(task, "--dry-run", "--xvfb" if dev.have("xvfb-run") else "--keep-going")
                self.assertEqual(code, 0)
                self.assertEqual(doc["tool"], "dev")
                self.assertEqual(doc["task"], task)
                self.assertTrue(doc["ok"])
                self.assertGreater(len(doc["steps"]), 0)
                for s in doc["steps"]:
                    for key in ("name", "command", "cwd", "exit_code", "ok", "duration_s", "skipped", "reason",
                                "report"):
                        self.assertIn(key, s)

    def test_verify_builds_each_preset_once(self) -> None:
        _, doc = run_dev("verify", "--dry-run", "--preset", "linux-gcc")
        builds = [s["name"] for s in doc["steps"] if s["name"].startswith("build ")]
        self.assertEqual(len(builds), len(set(builds)), builds)
        self.assertIn("build linux-gcc", builds)
        self.assertIn("build linux-clang", builds)
        self.assertIn("build linux-asan", builds)

    def test_lint_uses_changed_files_unless_full(self) -> None:
        _, doc = run_dev("lint", "--dry-run")
        fmt = next(s for s in doc["steps"] if s["name"] == "format")
        self.assertIn("--changed", fmt["command"])
        _, doc = run_dev("lint", "--dry-run", "--full")
        fmt = next(s for s in doc["steps"] if s["name"] == "format")
        self.assertNotIn("--changed", fmt["command"])

    def test_lint_touched_checks_uncommitted_files(self) -> None:
        _, doc = run_dev("lint", "--dry-run", "--touched")
        for name in ("format", "tidy"):
            step = next(s for s in doc["steps"] if s["name"] == name)
            self.assertIn("--changed --base HEAD", step["command"])
        with redirect_stderr(io.StringIO()):
            self.assertEqual(dev.main(["lint", "--dry-run", "--touched", "--full", "-q"]), 2)

    def test_validate_checks_generated_files_unless_fix(self) -> None:
        _, doc = run_dev("validate", "--dry-run", "--preset", "linux-gcc")
        names = [s["name"] for s in doc["steps"]]
        for p in dev.PROJECTS:
            for step in ("manifest", "entity schema", "map entities"):
                self.assertIn(f"{p.id}: {step}", names)
        fgd = next(s for s in doc["steps"] if s["name"].endswith(": FGD"))
        self.assertIn("--check", fgd["command"])
        defs = next(s for s in doc["steps"] if s["name"] == "spellstrike: definitions")
        self.assertIn("--content content", defs["command"])
        maps = next(s for s in doc["steps"] if s["name"].endswith(": map entities"))
        self.assertIn("--werror", maps["command"])
        self.assertIn("content/maps/gb_box.map", maps["command"])
        _, doc = run_dev("validate", "--dry-run", "--preset", "linux-gcc", "--fix")
        fgd = next(s for s in doc["steps"] if s["name"].endswith(": FGD"))
        self.assertNotIn("--check", fgd["command"])
        # The game's map rules on the shipped map: run when it is compiled, skipped otherwise.
        self.assertIn(f"map rules: {dev.SHIPPED_MAP}", [s["name"] for s in doc["steps"]])

    def test_tool_steps_request_json(self) -> None:
        _, doc = run_dev("lint", "--dry-run")
        arch = next(s for s in doc["steps"] if s["name"] == "check_arch")
        self.assertIn("--json", arch["command"])


class RunnerTests(unittest.TestCase):
    def test_failure_stops_later_steps(self) -> None:
        r = dev.Runner(dry_run=False, keep_going=False, quiet=True, xvfb=False)
        with redirect_stderr(io.StringIO()):
            self.assertFalse(r.run(dev.Step("fails", [sys.executable, "-c", "raise SystemExit(3)"])))
            self.assertFalse(r.run(dev.Step("after", [sys.executable, "-c", "pass"])))
        self.assertEqual(r.results[0]["exit_code"], 3)
        self.assertTrue(r.results[1]["skipped"])
        self.assertEqual(r.results[1]["reason"], "an earlier step failed")

    def test_keep_going_runs_everything(self) -> None:
        r = dev.Runner(dry_run=False, keep_going=True, quiet=True, xvfb=False)
        with redirect_stderr(io.StringIO()):
            r.run(dev.Step("fails", [sys.executable, "-c", "raise SystemExit(1)"]))
            self.assertTrue(r.run(dev.Step("after", [sys.executable, "-c", "pass"])))
        self.assertTrue(r.failed)
        self.assertEqual(r.results[1]["exit_code"], 0)

    def test_ok_codes_and_skip_reason(self) -> None:
        r = dev.Runner(dry_run=False, keep_going=False, quiet=True, xvfb=False)
        self.assertTrue(r.run(dev.Step("timing gate", [sys.executable, "-c", "raise SystemExit(1)"], ok_codes=(0, 1))))
        self.assertTrue(r.run(dev.Step("skipped", ["does-not-exist"], skip_reason="not installed")))
        self.assertTrue(r.results[1]["skipped"])
        self.assertFalse(r.failed)

    def test_embedded_tool_report(self) -> None:
        r = dev.Runner(dry_run=False, keep_going=False, quiet=True, xvfb=False)
        script = "import sys, json; open(sys.argv[2], 'w').write(json.dumps({'tool': 'x', 'ok': True}))"
        self.assertTrue(r.run(dev.Step("tool", [sys.executable, "-c", script], json_arg=True)))
        self.assertEqual(r.results[0]["report"], {"tool": "x", "ok": True})


if __name__ == "__main__":
    unittest.main()
