#!/usr/bin/env python3
"""Unit tests for tools/ci/tidy.py: argument handling, clang-tidy version
pinning, compile_commands.json loading (first-party TUs only), TU selection
(path filters, --exclude, --changed with transitive header users), parsing of
clang-tidy output and the output contract (human lines, --json, exit codes).
clang-tidy and git are mocked: no LLVM installation or build is needed.

Usage:
    python3 tools/ci/tests/test_tidy.py            (or: python3 -m unittest discover -s tools/ci/tests)
"""
from __future__ import annotations

import contextlib
import io
import json
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import tidy  # noqa: E402  (path set up above)


def completed(args, rc=0, stdout="", stderr=""):
    return subprocess.CompletedProcess(args, rc, stdout, stderr)


class FakeTools:
    """Stands in for subprocess.run: clang-tidy --version / runs, git, clang-apply-replacements."""

    def __init__(self, root: Path, version="Ubuntu LLVM version 18.1.3\n  Optimized build.", outputs=None,
                 git=None, crash=(), apply_rc=0):
        self.root = root
        self.apply_rc = apply_rc  # exit status of clang-apply-replacements
        self.version = version
        self.outputs = outputs or {}  # rel TU -> clang-tidy stdout (diagnostic lines)
        self.git = git or {}
        self.crash = set(crash)
        self.calls = []

    def __call__(self, args, cwd=None, **kw):
        self.calls.append(list(args))
        if args[0] == "git":
            key = tuple(args[1:])
            for k, (rc, out) in self.git.items():
                if key[:len(k)] == k:
                    return completed(args, rc, out, "" if rc == 0 else "fatal")
            return completed(args, 128, "", "fatal: unknown")
        if "--version" in args:
            return completed(args, 0, self.version + "\n")
        if "clang-apply-replacements" in Path(args[0]).name:
            return completed(args, self.apply_rc, "", "" if self.apply_rc == 0 else "conflicting replacements")
        tu = tidy.rel_path(args[-1], self.root)
        if tu in self.crash:
            return completed(args, -11, "", "Segmentation fault (core dumped)")
        out = self.outputs.get(tu, "")
        return completed(args, 1 if out else 0, out.replace("@ROOT@", str(self.root)))


class RepoFixture(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        files = {
            "engine/core/log.h": "#pragma once\n",
            "engine/core/log.cpp": '#include "engine/core/log.h"\n',
            "engine/core/util.h": '#pragma once\n#include "engine/core/log.h"\n',
            "engine/core/util.cpp": '#include "engine/core/util.h"\n',
            "engine/render/draw.cpp": "int d;\n",
            "game/shared/pmove.cpp": '#include "engine/core/util.h"\n',
            "tests/unit/core/log_test.cpp": '#include "engine/core/log.h"\n',
            "third_party/lib/lib.c": "int x;\n",
        }
        for rel, text in files.items():
            p = self.root / rel
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_text(text, encoding="utf-8")
        self.build = self.root / "build" / "clang"
        self.build.mkdir(parents=True)
        tus = ["engine/core/log.cpp", "engine/core/util.cpp", "engine/render/draw.cpp", "game/shared/pmove.cpp",
               "tests/unit/core/log_test.cpp", "third_party/lib/lib.c"]
        entries = [{"directory": str(self.build), "file": str(self.root / t),
                    "command": f"clang++ -c {self.root / t} -o x.o"} for t in tus]
        entries.append({"directory": str(self.build), "file": str(self.build / "grim_core_stub.cpp"),
                        "command": "clang++ -c stub.cpp"})
        (self.build / "compile_commands.json").write_text(json.dumps(entries), encoding="utf-8")
        for target, value in (("ROOT", self.root),):
            p = mock.patch.object(tidy, target, value)
            p.start()
            self.addCleanup(p.stop)
        which = mock.patch.object(tidy.shutil, "which",
                                  side_effect=lambda c: "/usr/bin/" + c if c.startswith("clang-") else None)
        which.start()
        self.addCleanup(which.stop)

    def run_main(self, argv, tools):
        out = io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(io.StringIO()), \
                mock.patch.object(tidy.Path, "cwd", return_value=self.root):
            rc = tidy.main(["--build", str(self.build), "-j", "2", *argv], run=tools)
        return rc, out.getvalue()

    def tidied(self, tools):
        return sorted(tidy.rel_path(c[-1], self.root) for c in tools.calls
                      if "clang-tidy" in Path(c[0]).name and "--version" not in c)


class PureFunctionTests(unittest.TestCase):
    def test_parse_major_version(self):
        self.assertEqual(tidy.parse_major_version("Ubuntu LLVM version 18.1.3\n  Optimized build."), 18)
        self.assertEqual(tidy.parse_major_version("LLVM (http://llvm.org/):\n  LLVM version 17.0.6"), 17)
        self.assertIsNone(tidy.parse_major_version("garbage"))

    def test_parse_output(self):
        root = Path("/repo")
        text = "\n".join([
            "/repo/engine/core/log.cpp:12:5: error: use nullptr [modernize-use-nullptr,-warnings-as-errors]",
            "   12 |     int* p = 0;",
            "      |              ^",
            "/repo/engine/core/log.h:3:1: note: declared here",
            "/repo/engine/core/log.h:7:9: warning: narrowing [bugprone-narrowing-conversions]",
            "/repo/engine/render/shaders_gen/x.glsl.h:1:1: warning: generated [readability-x]",
            "/repo/engine/core/log.cpp:20:1: error: unknown type name 'foo' [clang-diagnostic-error]",
            "/repo/engine/core/log.cpp:30:2: error: something without a check",
        ])
        diags = tidy.parse_output(text, "engine/core/log.cpp", root)
        self.assertEqual([(d["file"], d["line"], d["check"], d["kind"]) for d in diags], [
            ("engine/core/log.cpp", 12, "modernize-use-nullptr", "error"),
            ("engine/core/log.h", 7, "bugprone-narrowing-conversions", "warning"),
            ("engine/core/log.cpp", 20, "clang-diagnostic-error", "error"),
            ("engine/core/log.cpp", 30, "clang-diagnostic-error", "error"),
        ])
        self.assertEqual(diags[0]["message"], "use nullptr")

    def test_header_filter_matches_first_party_headers_only(self):
        hf = re.compile(tidy.header_filter(Path("/r")))
        for good in ("/r/engine/core/log.h", "/r/engine/render/render.h", "/r/game/shared/pmove.h",
                     "/r/tests/unit/net/net_test_util.h", "/r/tools/grimc/bsp2.h", "/r/apps/modelview/mv.h"):
            self.assertTrue(hf.search(good), good)
        for bad in ("/r/engine/render/shaders_gen/model.glsl.h", "/r/third_party/sokol/sokol_gfx.h",
                    "/usr/include/stdio.h", "/r/build/dev/x.h"):
            self.assertFalse(hf.search(bad), bad)

    def test_subsystem(self):
        self.assertEqual(tidy.subsystem_of("engine/render/model.cpp"), "engine/render")
        self.assertEqual(tidy.subsystem_of("tests/client/render/x_test.cpp"), "tests/client/render")


class ArgumentTests(unittest.TestCase):
    def parse(self, argv):
        with contextlib.redirect_stderr(io.StringIO()):
            return tidy.parse_args(argv)

    def test_defaults(self):
        a = self.parse([])
        self.assertFalse(a.fix)
        self.assertFalse(a.changed)
        self.assertEqual(a.exclude, [])
        self.assertGreaterEqual(a.jobs, 1)

    def test_base_needs_changed(self):
        with self.assertRaises(SystemExit):
            self.parse(["--base", "x"])

    def test_bad_jobs(self):
        with self.assertRaises(SystemExit):
            self.parse(["-j", "0"])

    def test_exclude_is_repeatable(self):
        self.assertEqual(self.parse(["--exclude", "game/", "--exclude", "apps/x/"]).exclude, ["game/", "apps/x/"])


class MainTests(RepoFixture):
    def test_loads_first_party_tus_only(self):
        tus = tidy.load_tus(self.build, self.root)
        self.assertEqual(sorted(tus), ["engine/core/log.cpp", "engine/core/util.cpp", "engine/render/draw.cpp",
                                       "game/shared/pmove.cpp", "tests/unit/core/log_test.cpp"])

    def test_clean_run_is_ok(self):
        tools = FakeTools(self.root)
        rc, out = self.run_main([], tools)
        self.assertEqual(rc, 0)
        self.assertTrue(out.strip().splitlines()[-1].startswith("tidy: OK (5 TUs"))
        cmd = next(c for c in tools.calls if "clang-tidy" in Path(c[0]).name and "--version" not in c)
        self.assertIn("-p", cmd)
        self.assertTrue(any(a.startswith("--header-filter=") for a in cmd))

    def test_findings_are_deduplicated_across_tus(self):
        header_diag = "@ROOT@/engine/core/log.h:1:1: warning: shared header [misc-definitions-in-headers]\n"
        tools = FakeTools(self.root, outputs={
            "engine/core/log.cpp": header_diag + "@ROOT@/engine/core/log.cpp:1:2: error: bad [bugprone-x]\n",
            "engine/core/util.cpp": header_diag,
        })
        js = self.root / "r.json"
        rc, out = self.run_main(["--json", str(js)], tools)
        self.assertEqual(rc, 1)
        lines = out.strip().splitlines()
        self.assertEqual(lines[:2], ["engine/core/log.cpp:1: [bugprone-x] bad",
                                     "engine/core/log.h:1: [misc-definitions-in-headers] shared header"])
        self.assertTrue(lines[-1].startswith("tidy: FAIL (5 TUs"))
        data = json.loads(js.read_text())
        self.assertEqual(set(data), {"tool", "ok", "summary", "duration_s", "counts", "findings", "skipped"})
        self.assertEqual(data["tool"], "tidy")
        self.assertEqual(data["counts"]["findings"], 2)
        self.assertEqual(data["counts"]["check:misc-definitions-in-headers"], 1)
        f = data["findings"][0]
        self.assertEqual((f["severity"], f["subsystem"], f["file"], f["line"], f["check"]),
                         ("error", "engine/core", "engine/core/log.cpp", 1, "bugprone-x"))
        self.assertIn("engine/core/log.cpp", f["repro"])
        self.assertIn("-p", f["repro"])

    def test_tu_failure_without_diagnostic_is_a_finding(self):
        rc, out = self.run_main([], FakeTools(self.root, crash={"engine/render/draw.cpp"}))
        self.assertEqual(rc, 1)
        self.assertIn("engine/render/draw.cpp:1: [clang-tidy-failure]", out)

    def test_path_filters_and_excludes(self):
        tools = FakeTools(self.root)
        rc, _ = self.run_main(["engine/core", "--exclude", "engine/core/util"], tools)
        self.assertEqual(rc, 0)
        self.assertEqual(self.tidied(tools), ["engine/core/log.cpp"])

    def test_single_file_filter(self):
        tools = FakeTools(self.root)
        self.run_main(["engine/render/draw.cpp"], tools)
        self.assertEqual(self.tidied(tools), ["engine/render/draw.cpp"])

    def test_list_prints_tus_without_running(self):
        tools = FakeTools(self.root)
        rc, out = self.run_main(["--list", "--exclude", "game/"], tools)
        self.assertEqual(rc, 0)
        self.assertEqual(self.tidied(tools), [])
        self.assertIn("engine/core/log.cpp", out)
        self.assertNotIn("game/shared/pmove.cpp", out)

    def test_changed_header_selects_transitive_users(self):
        git = {
            ("rev-parse", "--verify", "--quiet", "origin/main^{commit}"): (0, "x\n"),
            ("merge-base",): (0, "base\n"),
            ("diff",): (0, "engine/core/log.h\nREADME.md\n"),
            ("ls-files",): (0, ""),
        }
        tools = FakeTools(self.root, git=git)
        rc, out = self.run_main(["--changed"], tools)
        self.assertEqual(rc, 0)
        # log.h <- log.cpp, log_test.cpp, util.h <- util.cpp, pmove.cpp
        self.assertEqual(self.tidied(tools), ["engine/core/log.cpp", "engine/core/util.cpp", "game/shared/pmove.cpp",
                                              "tests/unit/core/log_test.cpp"])
        self.assertIn("changed vs origin/main", out)

    def test_changed_tu_missing_from_database_is_skipped(self):
        (self.root / "engine/core/os_win32.cpp").write_text("int w;\n")
        git = {
            ("rev-parse", "--verify", "--quiet", "origin/main^{commit}"): (1, ""),
            ("rev-parse", "--verify", "--quiet", "HEAD~1^{commit}"): (0, "p\n"),
            ("merge-base",): (0, "p\n"),
            ("diff",): (0, "engine/core/os_win32.cpp\nengine/render/draw.cpp\n"),
            ("ls-files",): (0, ""),
        }
        tools = FakeTools(self.root, git=git)
        js = self.root / "r.json"
        rc, out = self.run_main(["--changed", "--json", str(js)], tools)
        self.assertEqual(rc, 0)
        self.assertEqual(self.tidied(tools), ["engine/render/draw.cpp"])
        data = json.loads(js.read_text())
        self.assertEqual(data["skipped"][0]["what"], "engine/core/os_win32.cpp")
        self.assertIn("1 skipped", out)

    def test_changed_tu_missing_from_a_stale_database_exits_2(self):
        # A new file the build directory was not configured with: skipping it would pass a file nobody checked.
        (self.root / "engine/core/new_file.cpp").write_text("int n;\n")
        git = {
            ("rev-parse", "--verify", "--quiet", "origin/main^{commit}"): (0, "x\n"),
            ("merge-base",): (0, "base\n"),
            ("diff",): (0, "engine/render/draw.cpp\n"),
            ("ls-files",): (0, "engine/core/new_file.cpp\n"),
        }
        tools = FakeTools(self.root, git=git)
        rc, out = self.run_main(["--changed"], tools)
        self.assertEqual(rc, 2)
        self.assertEqual(self.tidied(tools), [])
        self.assertIn("engine/core/new_file.cpp", out)
        self.assertIn("configure it again", out)

    def test_wrong_version_exits_2(self):
        rc, out = self.run_main([], FakeTools(self.root, version="LLVM version 17.0.6"))
        self.assertEqual(rc, 2)
        self.assertIn("pins clang-tidy 18", out)

    def test_missing_compile_commands_exits_2(self):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            rc = tidy.main(["--build", str(self.root / "nope")], run=FakeTools(self.root))
        self.assertEqual(rc, 2)
        self.assertIn("compile_commands.json not found", out.getvalue())

    def test_fix_exports_and_applies_replacements(self):
        tools = FakeTools(self.root)
        rc, _ = self.run_main(["--fix", "engine/core/log.cpp"], tools)
        self.assertEqual(rc, 0)
        tidy_call = next(c for c in tools.calls if "clang-tidy" in Path(c[0]).name and "--version" not in c)
        self.assertTrue(any(a.startswith("--export-fixes=") for a in tidy_call))
        self.assertTrue(any("clang-apply-replacements" in Path(c[0]).name for c in tools.calls))

    def test_failed_fix_application_is_reported_not_claimed(self):
        # Regression: the summary said "fixes applied" although clang-apply-replacements had failed
        # (it applies nothing when two fixes conflict).
        rc, out = self.run_main(["--fix", "engine/core/log.cpp"], FakeTools(self.root, apply_rc=1))
        self.assertEqual(rc, 1)
        self.assertIn("fixes NOT applied", out)
        self.assertNotIn(", fixes applied", out)

    def test_checks_override_is_passed_through(self):
        tools = FakeTools(self.root)
        self.run_main(["--checks=-*,bugprone-*", "engine/core/log.cpp"], tools)
        tidy_call = next(c for c in tools.calls if "clang-tidy" in Path(c[0]).name and "--version" not in c)
        self.assertIn("--checks=-*,bugprone-*", tidy_call)


if __name__ == "__main__":
    unittest.main()
