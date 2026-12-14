#!/usr/bin/env python3
"""Unit tests for tools/ci/mutate.py: source masking (comments, strings, raw
strings, digit separators, preprocessor lines, assert / log calls), every
mutation operator and its exclusions, "// mutate: off", stable mutant ids,
deterministic sampling, and an end-to-end run on a throwaway git repository
with a tiny CMake project (killed / survived / build-failed classification,
the worktree is removed and the original file is untouched; needs cmake,
ninja and a C++ compiler, else skipped).

Usage:
    python3 tools/ci/tests/test_mutate.py      (or: python3 -m unittest discover -s tools/ci/tests)
"""
from __future__ import annotations

import io
import json
import os
import shutil
import subprocess
import sys
import tempfile
import textwrap
import time
import unittest
from contextlib import redirect_stderr, redirect_stdout
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import mutate  # noqa: E402  (path set up above)


def gen(src: str, ops=mutate.OPERATORS, line_range=None):
    src = textwrap.dedent(src)
    return mutate.generate(src.split("\n"), mutate.mask_source(src).split("\n"), set(ops), line_range)


def pairs(muts):
    return [(m.original, m.replacement) for m in muts]


class Masking(unittest.TestCase):
    def test_comments_strings_and_preprocessor_are_blanked(self):
        src = 'int a = 1; // b < c\n/* x + y\n z */ const char* s = "p < q";\n#define F(x) (x + 1)\nchar c = \'<\';\n'
        masked = mutate.mask_source(src)
        self.assertEqual(len(masked), len(src))
        self.assertNotIn("b < c", masked)
        self.assertNotIn("x + y", masked)
        self.assertNotIn("p < q", masked)
        self.assertNotIn("x + 1", masked)
        self.assertNotIn("'<'", masked)
        self.assertIn("int a = 1;", masked)
        self.assertEqual(masked.count("\n"), src.count("\n"))

    def test_raw_strings_digit_separators_and_continuations(self):
        src = 'auto r = R"(a < b)"; int n = 1\'000 + 2;\n#define M \\\n  (a + b)\nint z = 3;\n'
        masked = mutate.mask_source(src)
        self.assertNotIn("a < b", masked)
        self.assertIn("1'000 + 2", masked)  # digit separator is not a char literal
        self.assertNotIn("(a + b)", masked)
        self.assertIn("int z = 3;", masked)

    def test_assert_and_log_calls_are_blanked_across_lines(self):
        src = "GRIM_ASSERT(a < b);\nlog_warn(\"x\", a +\n         b);\nint k = a + b;\nstatic_assert(N > 0);\n"
        masked = mutate.mask_source(src)
        self.assertNotIn("a < b", masked)
        self.assertNotIn("a +", masked.split("\n")[1])
        self.assertNotIn("b)", masked.split("\n")[2])
        self.assertIn("a + b", masked.split("\n")[3])
        self.assertNotIn("N > 0", masked)


class Operators(unittest.TestCase):
    def test_relational_swaps_only_binary_operators(self):
        m = gen("if (a < b && c >= d) x = p->q; std::vector<int> v; y = a << 2; z = (e == f);\n", ops=["rel"])
        self.assertEqual(sorted(pairs(m)), sorted([("<", "<="), ("<", ">"), (">=", ">"), (">=", "<="),
                                                   ("==", "!=")]))

    def test_arithmetic_and_compound(self):
        m = gen("x = a + b * c - d / e;\ny += 2;\nz *= w;\n++i; p = -q; ptr->f(); k--;\n", ops=["arith"])
        self.assertEqual(sorted(pairs(m)), sorted([("+", "-"), ("*", "/"), ("-", "+"), ("/", "*"), ("+=", "-="),
                                                   ("*=", "/=")]))

    def test_logical(self):
        m = gen("if (a && !b || c != d) {}\n", ops=["logic"])
        self.assertEqual(sorted(pairs(m)), sorted([("&&", "||"), ("||", "&&"), ("!", "")]))

    def test_constants(self):
        m = gen("int a = 0; int b = 1; int c = 7; unsigned m = 0xFFu; float f = 0.5f; float g = -2.0f;\n",
                ops=["const"])
        p = pairs(m)
        for want in [("0", "1"), ("1", "0"), ("1", "2"), ("7", "8"), ("7", "6"), ("0.5f", "0.25f"),
                     ("0.5f", "1.0f"), ("0.5f", "(-0.5f)"), ("2.0f", "1.0f"), ("2.0f", "4.0f"), ("-2.0f", "2.0f")]:
            self.assertIn(want, p)
        self.assertFalse(any("FF" in o for o, _ in p))  # hex masks are left alone

    def test_statement_deletion(self):
        src = """\
            x = y + 1;
            s->field.v[2] += 3;
            ++count;
            call(a, b);
            obj.method();
            const int k = 3;
            Vec3 v = w;
            return x;
            if (a) b = c;
            int arr[2] = {1, 2};
            """
        m = gen(src, ops=["del"])
        self.assertEqual([x.line for x in m], [1, 2, 3, 4, 5])
        self.assertTrue(all(x.replacement == ";" for x in m))

    def test_bool_returns(self):
        m = gen("return true;\nreturn false;\nbool b = true;\n", ops=["bool"])
        self.assertEqual(pairs(m), [("true", "false"), ("false", "true")])

    def test_mutate_off_and_line_range(self):
        src = "a = b + c;\nd = e + f; // mutate: off\ng = h + i;\n"
        self.assertEqual([m.line for m in gen(src, ops=["arith"])], [1, 3])
        self.assertEqual([m.line for m in gen(src, ops=["arith"], line_range=(2, 3))], [3])

    def test_ids_are_unique_and_stable(self):
        src = "if (a < b) x = 1;\n"
        a, b = gen(src), gen(src)
        self.assertEqual([m.id for m in a], [m.id for m in b])
        self.assertEqual(len({m.id for m in a}), len(a))
        self.assertTrue(all(m.id.startswith("L1C") for m in a))

    def test_apply_changes_exactly_one_token(self):
        src = "x = a < b;"
        m = gen(src, ops=["rel"])[0]
        self.assertEqual(mutate.apply_mutant([src], m), ["x = a <= b;"])


def have_toolchain() -> bool:
    return all(shutil.which(t) for t in ("cmake", "ninja", "git")) and (shutil.which("c++") or shutil.which("g++"))


@unittest.skipUnless(have_toolchain(), "needs cmake, ninja, git and a C++ compiler")
class EndToEnd(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.repo = Path(self.tmp.name) / "repo"
        self.repo.mkdir()
        files = {
            "CMakeLists.txt": "cmake_minimum_required(VERSION 3.20)\nproject(t CXX)\n"
                              "add_executable(unit unit.cpp lib.cpp)\n"
                              "set_target_properties(unit PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)\n",
            "CMakePresets.json": json.dumps({"version": 3, "configurePresets": [
                {"name": "t", "generator": "Ninja", "binaryDir": "${sourceDir}/build/t"}]}),
            "lib.cpp": textwrap.dedent("""\
                int clamp_add(int a, int b) {
                    int s = a + b;
                    if (s > 100) s = 100;
                    int unused_trace = 0;
                    unused_trace += 1;
                    return s;
                }
                """),
            "unit.cpp": textwrap.dedent("""\
                int clamp_add(int a, int b);
                int main() {
                    if (clamp_add(2, 3) != 5) return 1;
                    if (clamp_add(90, 20) != 100) return 2;
                    return 0;
                }
                """),
        }
        for name, text in files.items():
            (self.repo / name).write_text(text)
        env = dict(os.environ, GIT_AUTHOR_NAME="t", GIT_AUTHOR_EMAIL="t@example.invalid", GIT_COMMITTER_NAME="t",
                   GIT_COMMITTER_EMAIL="t@example.invalid")
        for cmd in (["git", "init", "-q"], ["git", "add", "."], ["git", "commit", "-qm", "init"]):
            subprocess.run(cmd, cwd=self.repo, check=True, env=env, capture_output=True)
        self.old_root = mutate.ROOT
        self.real_worktrees = self.worktrees(self.old_root)
        mutate.ROOT = self.repo

    def tearDown(self):
        mutate.ROOT = self.old_root
        self.tmp.cleanup()
        # The tool must only ever touch the throwaway repository.
        self.assertEqual(self.worktrees(self.old_root), self.real_worktrees)

    @staticmethod
    def worktrees(repo: Path) -> str:
        return subprocess.run(["git", "worktree", "list", "--porcelain"], cwd=repo, capture_output=True,
                              text=True).stdout

    def run_tool(self, *extra: str) -> tuple[int, str, dict, dict]:
        wt = Path(self.tmp.name) / "wt"
        out = Path(self.tmp.name) / "out.json"
        rep = Path(self.tmp.name) / "rep.json"
        so, se = io.StringIO(), io.StringIO()
        with redirect_stdout(so), redirect_stderr(se):
            code = mutate.main(["--file", "lib.cpp", "--target", "unit", "--preset", "t", "--worktree", str(wt),
                                "--max", "0", "--out", str(out), "--json", str(rep), "-j", "2", *extra])
        self.assertFalse(wt.exists(), "worktree must be removed")
        details = json.loads(out.read_text()) if out.is_file() else {}
        self.stderr = se.getvalue()  # per-mutant progress lines
        return code, so.getvalue(), json.loads(rep.read_text()), details

    def test_classification_and_cleanup(self):
        before = (self.repo / "lib.cpp").read_text()
        code, text, rep, details = self.run_tool("--operators", "rel,del,arith")
        self.assertEqual(code, 0, text)
        self.assertEqual((self.repo / "lib.cpp").read_text(), before)
        status = {m["id"]: m["status"] for m in details["mutants"]}
        by_line = {}
        for m in details["mutants"]:
            by_line.setdefault((m["line"], m["op"], m["mutated"]), m["status"])
        self.assertEqual(by_line[(2, "arith", "-")], "killed")      # a - b
        self.assertEqual(by_line[(3, "rel", ">=")], "survived")     # s >= 100: equivalent at the boundary
        self.assertEqual(by_line[(5, "del", ";")], "survived")      # dead store
        self.assertEqual(by_line[(5, "arith", "-=")], "survived")
        self.assertIn("killed", status.values())
        surv = [f for f in rep["findings"] if f["check"] == "mutant-survived"]
        self.assertTrue(surv)
        self.assertTrue(all(f["severity"] == "warning" and f["file"] == "lib.cpp" and f["repro"] for f in surv))
        self.assertIn("--mutant", surv[0]["repro"])
        self.assertGreater(rep["counts"]["score_pct"], 0)
        self.assertRegex(text.strip().splitlines()[-1], r"^mutate: OK \(lib\.cpp vs unit: score ")

    def test_min_score_fails(self):
        code, text, rep, details = self.run_tool("--operators", "del,const", "--min-score", "100")
        self.assertEqual(code, 1, text)
        self.assertTrue(any(f["check"] == "mutation-score" for f in rep["findings"]))

    def test_mutant_selection_and_unknown_ids(self):
        ids = [m.id for m in mutate.generate((self.repo / "lib.cpp").read_text().split("\n"),
                                             mutate.mask_source((self.repo / "lib.cpp").read_text()).split("\n"),
                                             {"arith"}, None)]
        code, text, rep, details = self.run_tool("--mutant", ids[0])
        self.assertEqual(code, 0, text)
        self.assertEqual([m["id"] for m in details["mutants"]], [ids[0]])
        code, _, rep, _ = self.run_tool("--mutant", "L999C1-rel-0")
        self.assertEqual(code, 2)

    def test_overlays_are_put_back_and_an_overlaid_target_is_mutated_as_in_the_working_tree(self):
        wt = Path(self.tmp.name) / "wt"
        # Working-tree changes (not committed): new lines in the target and a test for them.
        (self.repo / "unit.cpp").write_text((self.repo / "unit.cpp").read_text().replace(
            "    return 0;\n}", "    if (clamp_add(-200, 0) != -100) return 3;\n    return 0;\n}"))
        (self.repo / "lib.cpp").write_text("// working-tree header line\n" + (self.repo / "lib.cpp").read_text().replace(
            "    if (s > 100) s = 100;\n", "    if (s > 100) s = 100;\n    if (s < -100) s = -100;\n"))
        (self.repo / "extra.h").write_text("// new, untracked\n")
        committed_unit = subprocess.run(["git", "show", "HEAD:unit.cpp"], cwd=self.repo, capture_output=True,
                                        check=True).stdout
        out = Path(self.tmp.name) / "out.json"
        so, se = io.StringIO(), io.StringIO()
        # A first run builds the committed tests in the kept worktree; the working-tree files are
        # older than those objects (edited before that build), which must not keep them stale.
        with redirect_stdout(so), redirect_stderr(se):
            code = mutate.main(["--file", "lib.cpp", "--target", "unit", "--preset", "t", "--worktree", str(wt),
                                "--keep-worktree", "--operators", "rel", "--max", "1", "-j", "2"])
        self.assertEqual(code, 0, so.getvalue() + se.getvalue())
        old = time.time() - 3600
        for name in ("unit.cpp", "lib.cpp", "extra.h"):
            os.utime(self.repo / name, (old, old))
        with redirect_stdout(so), redirect_stderr(se):
            code = mutate.main(["--file", "lib.cpp", "--target", "unit", "--preset", "t", "--worktree", str(wt),
                                "--keep-worktree", "--operators", "const", "--max", "0", "--out", str(out), "-j", "2",
                                "--overlay", "unit.cpp", "--overlay", "./lib.cpp", "--overlay", "extra.h"])
        try:
            self.assertEqual(code, 0, so.getvalue() + se.getvalue())
            details = json.loads(out.read_text())
            self.assertEqual(details["source"], "working tree")
            # Ids and lines refer to the working-tree text: line 5 exists only there, and its mutant
            # "s = -101" is killed only by the overlaid test.
            status = {m["id"]: (m["status"], m["original_line"].strip()) for m in details["mutants"]}
            self.assertEqual(status["L5C24-const-0"], ("killed", "if (s < -100) s = -100;"))
            self.assertEqual(status["L4C22-const-0"], ("killed", "if (s > 100) s = 100;"))
            # Everything is back at the committed state; the untracked overlay is gone.
            self.assertEqual((wt / "unit.cpp").read_bytes(), committed_unit)
            status = subprocess.run(["git", "status", "--porcelain", "--untracked-files=all", "--", ".",
                                     ":(exclude)build"], cwd=wt, capture_output=True, text=True).stdout
            self.assertEqual(status.strip(), "")
        finally:
            mutate.remove_worktree(wt)


if __name__ == "__main__":
    unittest.main()
