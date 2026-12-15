#!/usr/bin/env python3
"""Unit tests for tools/ci/format.py: argument handling, clang-format version
pinning, file selection (--changed, explicit paths, exclusions), changed-line
counting and the output contract (human lines, --json, exit codes). The
clang-format and git processes are mocked: no LLVM installation is needed.

Usage:
    python3 tools/ci/tests/test_format.py            (or: python3 -m unittest discover -s tools/ci/tests)
"""
from __future__ import annotations

import contextlib
import io
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import format as fmt  # noqa: E402  (path set up above)


def completed(args, rc=0, stdout="", stderr=""):
    return subprocess.CompletedProcess(args, rc, stdout, stderr)


class FakeTools:
    """Stands in for subprocess.run: clang-format --version / formatting and git."""

    def __init__(self, version="Ubuntu clang-format version 18.1.3 (1ubuntu1)", formatted=None,
                 git=None, fail_files=()):
        self.version = version
        self.formatted = formatted or {}  # rel path -> formatted text (default: unchanged)
        self.git = git or {}              # tuple(args) -> (rc, stdout)
        self.fail_files = set(fail_files)
        self.calls = []

    def __call__(self, args, cwd=None, **kw):
        self.calls.append(list(args))
        if args[0] == "git":
            key = tuple(args[1:])
            for k, (rc, out) in self.git.items():
                if key[:len(k)] == k:
                    return completed(args, rc, out, "" if rc == 0 else "fatal: bad revision")
            return completed(args, 128, "", "fatal: unknown")
        if "--version" in args:
            return completed(args, 0, self.version + "\n")
        rel = args[-1]
        if rel in self.fail_files:
            return completed(args, 1, "", "error: cannot parse")
        text = (Path(cwd) / rel).read_text(encoding="utf-8")
        return completed(args, 0, self.formatted.get(rel, text))


class RepoFixture(unittest.TestCase):
    """A throwaway repository layout with first-party and excluded files."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        files = {
            ".clang-format": "BasedOnStyle: Google\n",
            "engine/core/a.cpp": "int a() { return 1; }\n",
            "engine/core/a.h": "int a();\n",
            "engine/render/shaders_gen/s.glsl.h": "int  generated;\n",
            "game/shared/g.cpp": "int g;\n",
            "tests/unit/core/t_test.cpp": "int t;\n",
            "tools/ci/script.py": "print()\n",
            "third_party/lib/x.c": "int   x;\n",
            "build/dev/gen.cpp": "int  y;\n",
            "tools/bin/tool/z.cpp": "int  z;\n",
        }
        for rel, text in files.items():
            p = self.root / rel
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_text(text, encoding="utf-8")
        patcher = mock.patch.object(fmt, "ROOT", self.root)
        patcher.start()
        self.addCleanup(patcher.stop)
        self.addCleanup(self.tmp.cleanup)
        which = mock.patch.object(fmt.shutil, "which", side_effect=lambda c: "/usr/bin/" + c if "clang-format" in c else None)
        which.start()
        self.addCleanup(which.stop)

    def run_main(self, argv, tools):
        out = io.StringIO()
        with contextlib.redirect_stdout(out), mock.patch.object(fmt.Path, "cwd", return_value=self.root):
            rc = fmt.main(argv, run=tools)
        return rc, out.getvalue()


class PureFunctionTests(unittest.TestCase):
    def test_parse_major_version(self):
        self.assertEqual(fmt.parse_major_version("Ubuntu clang-format version 18.1.3 (1ubuntu1)"), 18)
        self.assertEqual(fmt.parse_major_version("clang-format version 17.0.6"), 17)
        self.assertEqual(fmt.parse_major_version("Homebrew clang-format version 19.1.0"), 19)
        self.assertIsNone(fmt.parse_major_version("no version here"))

    def test_first_party_filter(self):
        self.assertTrue(fmt.is_first_party("engine/core/log.cpp"))
        self.assertTrue(fmt.is_first_party("tests/unit/core/x_test.cpp"))
        self.assertTrue(fmt.is_first_party("tools/grimc/bsp2.h"))
        self.assertFalse(fmt.is_first_party("engine/render/shaders_gen/model.glsl.h"))
        self.assertFalse(fmt.is_first_party("third_party/sokol/sokol_gfx.h"))
        self.assertFalse(fmt.is_first_party("build/dev/x.cpp"))
        self.assertFalse(fmt.is_first_party("tools/bin/ericw-tools/x.cpp"))
        self.assertFalse(fmt.is_first_party("tools/ci/format.py"))
        self.assertFalse(fmt.is_first_party("docs/x.cpp"))

    def test_subsystem(self):
        self.assertEqual(fmt.subsystem_of("engine/core/log.cpp"), "engine/core")
        self.assertEqual(fmt.subsystem_of("tests/unit/core/a_test.cpp"), "tests/unit/core")
        self.assertEqual(fmt.subsystem_of("apps/spellstrike/main.cpp"), "apps/spellstrike")
        self.assertEqual(fmt.subsystem_of(None), "tools/ci")

    def test_diff_stats_counts_added_and_removed_lines(self):
        self.assertEqual(fmt.diff_stats("a\nb\n", "a\nb\n")[0], 0)
        changed, first, actual, expected = fmt.diff_stats("a\nb  \nc\n", "a\nb\nc\n")
        self.assertEqual((changed, first, actual, expected), (2, 2, "b  ", "b"))
        # One line split into two: 1 removed + 2 added.
        changed, first, _, _ = fmt.diff_stats("x\nf(a, b);\n", "x\nf(a,\n  b);\n")
        self.assertEqual((changed, first), (3, 2))

    def test_diff_stats_ignores_crlf(self):
        self.assertEqual(fmt.diff_stats("a\r\nb\r\n", "a\nb\n")[0], 0)

    def test_check_version_rejects_other_majors(self):
        run = FakeTools(version="clang-format version 17.0.6")
        with self.assertRaises(fmt.InfraError) as cm:
            fmt.check_version("clang-format", run)
        self.assertIn("pins clang-format 18", str(cm.exception))
        self.assertEqual(fmt.check_version("clang-format-18", FakeTools()), 18)


class ArgumentTests(unittest.TestCase):
    def parse(self, argv):
        with contextlib.redirect_stderr(io.StringIO()):
            return fmt.parse_args(argv)

    def test_defaults_to_check(self):
        a = self.parse([])
        self.assertFalse(a.fix)
        self.assertFalse(a.changed)
        self.assertEqual(a.paths, [])

    def test_check_and_fix_are_exclusive(self):
        with self.assertRaises(SystemExit) as cm:
            self.parse(["--check", "--fix"])
        self.assertEqual(cm.exception.code, 2)

    def test_base_needs_changed(self):
        with self.assertRaises(SystemExit):
            self.parse(["--base", "HEAD~3"])
        self.assertEqual(self.parse(["--changed", "--base", "HEAD~3"]).base, "HEAD~3")

    def test_changed_and_paths_are_exclusive(self):
        with self.assertRaises(SystemExit):
            self.parse(["--changed", "engine/core"])

    def test_bad_jobs(self):
        with self.assertRaises(SystemExit):
            self.parse(["-j", "0"])


class MainTests(RepoFixture):
    def test_all_clean_is_ok(self):
        rc, out = self.run_main([], FakeTools())
        self.assertEqual(rc, 0)
        self.assertTrue(out.strip().splitlines()[-1].startswith("format: OK ("))
        self.assertIn("4 files", out)  # a.cpp a.h g.cpp t_test.cpp; excluded dirs skipped

    def test_unformatted_file_is_a_finding_with_line_and_count(self):
        tools = FakeTools(formatted={"engine/core/a.cpp": "int a() {\n    return 1;\n}\n"})
        js = self.root / "out" / "r.json"
        rc, out = self.run_main(["--json", str(js)], tools)
        self.assertEqual(rc, 1)
        lines = out.strip().splitlines()
        self.assertEqual(lines[0], "engine/core/a.cpp:1: [clang-format] 4 line(s) differ from clang-format 18 output")
        self.assertTrue(lines[-1].startswith("format: FAIL ("))
        data = json.loads(js.read_text())
        self.assertEqual(set(data), {"tool", "ok", "summary", "duration_s", "counts", "findings", "skipped"})
        self.assertEqual(data["tool"], "format")
        self.assertFalse(data["ok"])
        self.assertEqual(data["counts"]["files_need_format"], 1)
        f = data["findings"][0]
        self.assertEqual((f["severity"], f["subsystem"], f["file"], f["line"], f["check"]),
                         ("error", "engine/core", "engine/core/a.cpp", 1, "clang-format"))
        self.assertEqual(f["actual"], "int a() { return 1; }")
        self.assertEqual(f["expected"], "int a() {")
        self.assertIn("format.py --diff engine/core/a.cpp", f["repro"])

    def test_fix_rewrites_and_reports_ok(self):
        tools = FakeTools(formatted={"engine/core/a.h": "int a();  // fixed\n"})
        rc, out = self.run_main(["--fix"], tools)
        self.assertEqual(rc, 0)
        self.assertEqual((self.root / "engine/core/a.h").read_text(), "int a();  // fixed\n")
        self.assertIn("engine/core/a.h:1: [clang-format] reformatted", out)
        self.assertIn("1 reformatted", out.splitlines()[-1])

    def test_check_does_not_write(self):
        tools = FakeTools(formatted={"engine/core/a.h": "int a();  // fixed\n"})
        self.run_main([], tools)
        self.assertEqual((self.root / "engine/core/a.h").read_text(), "int a();\n")

    def test_clang_format_failure_is_a_finding(self):
        rc, out = self.run_main([], FakeTools(fail_files={"game/shared/g.cpp"}))
        self.assertEqual(rc, 1)
        self.assertIn("game/shared/g.cpp:1: [clang-format] clang-format failed", out)

    def test_wrong_version_exits_2(self):
        js = self.root / "r.json"
        rc, out = self.run_main(["--json", str(js)], FakeTools(version="clang-format version 19.1.0"))
        self.assertEqual(rc, 2)
        self.assertIn("format: FAIL (", out)
        data = json.loads(js.read_text())
        self.assertFalse(data["ok"])
        self.assertEqual(data["findings"][0]["check"], "infrastructure")

    def test_missing_binary_exits_2(self):
        with mock.patch.object(fmt.shutil, "which", return_value=None):
            rc, out = self.run_main(["--clang-format", "/nonexistent/clang-format"], FakeTools())
        self.assertEqual(rc, 2)
        self.assertIn("not found", out)

    def test_explicit_paths_filter_and_skip(self):
        tools = FakeTools(formatted={"engine/core/a.cpp": "x\n", "game/shared/g.cpp": "y\n"})
        rc, out = self.run_main(["engine/core/a.h", "third_party/lib/x.c"], tools)
        self.assertEqual(rc, 0)  # only a.h checked; it is clean
        self.assertIn("1 files", out)
        self.assertIn("skipped 1: third_party/lib/x.c", out)

    def test_directory_argument_excludes_generated_headers(self):
        tools = FakeTools()
        rc, out = self.run_main(["engine"], tools)
        self.assertEqual(rc, 0)
        self.assertIn("2 files", out)
        checked = sorted(c[-1] for c in tools.calls if "--version" not in c)
        self.assertEqual(checked, ["engine/core/a.cpp", "engine/core/a.h"])

    def test_only_excluded_paths_is_a_usage_error(self):
        rc, out = self.run_main(["third_party/lib/x.c"], FakeTools())
        self.assertEqual(rc, 2)
        self.assertIn("no first-party C/C++ files", out)

    def test_nonexistent_path_is_a_usage_error(self):
        rc, _ = self.run_main(["engine/nope.cpp"], FakeTools())
        self.assertEqual(rc, 2)

    def test_changed_uses_merge_base_and_untracked_files(self):
        git = {
            ("rev-parse", "--verify", "--quiet", "origin/main^{commit}"): (0, "abc\n"),
            ("merge-base", "origin/main", "HEAD"): (0, "base123\n"),
            ("diff", "--name-only", "--diff-filter=ACMRT", "base123"): (0, "engine/core/a.cpp\ntools/ci/script.py\n"
                                                                          "third_party/lib/x.c\ndeleted/gone.cpp\n"),
            ("ls-files", "--others", "--exclude-standard"): (0, "tests/unit/core/t_test.cpp\n"),
        }
        tools = FakeTools(git=git)
        rc, out = self.run_main(["--changed"], tools)
        self.assertEqual(rc, 0)
        self.assertIn("2 files (changed vs origin/main)", out)
        checked = sorted(c[-1] for c in tools.calls if "clang-format" in Path(c[0]).name and "--version" not in c)
        self.assertEqual(checked, ["engine/core/a.cpp", "tests/unit/core/t_test.cpp"])

    def test_changed_falls_back_to_head_parent(self):
        git = {
            ("rev-parse", "--verify", "--quiet", "origin/main^{commit}"): (1, ""),
            ("rev-parse", "--verify", "--quiet", "HEAD~1^{commit}"): (0, "p\n"),
            ("merge-base", "HEAD~1", "HEAD"): (0, "p\n"),
            ("diff",): (0, ""),
            ("ls-files",): (0, ""),
        }
        rc, out = self.run_main(["--changed"], FakeTools(git=git))
        self.assertEqual(rc, 0)
        self.assertIn("changed vs HEAD~1", out)

    def test_changed_with_unknown_base_exits_2(self):
        git = {("rev-parse",): (1, "")}
        rc, out = self.run_main(["--changed", "--base", "nope"], FakeTools(git=git))
        self.assertEqual(rc, 2)
        self.assertIn("--base nope", out)


if __name__ == "__main__":
    unittest.main()
