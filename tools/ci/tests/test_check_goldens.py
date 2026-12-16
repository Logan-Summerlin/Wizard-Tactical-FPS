"""Unit tests for tools/ci/check_goldens.py: trailer logic on a temporary git
repository with real commits; and the .gitattributes line-ending rules that
keep goldens byte-identical in a Windows checkout.

    python3 -m unittest discover -s tools/ci/tests
"""
from __future__ import annotations

import contextlib
import io
import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

CI_DIR = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(CI_DIR))

import check_goldens as cg  # noqa: E402

GIT_ENV = {
    "GIT_AUTHOR_NAME": "Test", "GIT_AUTHOR_EMAIL": "test@example.invalid",
    "GIT_COMMITTER_NAME": "Test", "GIT_COMMITTER_EMAIL": "test@example.invalid",
    "GIT_CONFIG_GLOBAL": os.devnull, "GIT_CONFIG_NOSYSTEM": "1",
}


@unittest.skipUnless(shutil.which("git"), "git not installed")
class GoldensTestCase(unittest.TestCase):
    def setUp(self):
        self.env_patch = {k: os.environ.get(k) for k in GIT_ENV}
        os.environ.update(GIT_ENV)
        self.dir = Path(tempfile.mkdtemp(prefix="check_goldens_test_"))
        self.git("init", "-q", "-b", "main")
        self.git("config", "commit.gpgsign", "false")
        self.c0 = self.commit("Initial", {"README.md": "x\n"})

    def tearDown(self):
        for k, v in self.env_patch.items():
            if v is None:
                os.environ.pop(k, None)
            else:
                os.environ[k] = v
        shutil.rmtree(self.dir, ignore_errors=True)

    def git(self, *args: str) -> str:
        return subprocess.run(["git", "-C", str(self.dir), *args], check=True, capture_output=True,
                              text=True).stdout.strip()

    def commit(self, message: str, files: dict | None = None, delete: tuple = ()) -> str:
        for rel, text in (files or {}).items():
            p = self.dir / rel
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_text(text, encoding="utf-8")
            self.git("add", rel)
        for rel in delete:
            self.git("rm", "-q", rel)
        self.git("commit", "-q", "--allow-empty", "-m", message)
        return self.git("rev-parse", "HEAD")

    def check(self, *args: str):
        out = self.dir / ".." / (self.dir.name + ".json")
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf), contextlib.redirect_stderr(io.StringIO()):
            rc = cg.main(["--root", str(self.dir), "--since", "", "--json", str(out), *args])
        doc = json.loads(out.read_text(encoding="utf-8")) if out.exists() else {}
        if out.exists():
            out.unlink()
        return rc, doc, buf.getvalue()

    @staticmethod
    def found(doc) -> list[tuple[str, str]]:
        return sorted((f["check"], f["file"]) for f in doc.get("findings", []))


class TrailerTest(GoldensTestCase):
    def test_golden_change_needs_trailer(self):
        c1 = self.commit("Add golden\n\nGolden-Update: first recording of the walk scenario",
                         {"tests/golden/pmove/walk.golden": "1\n"})
        c2 = self.commit("Tweak golden", {"tests/golden/pmove/walk.golden": "2\n"})
        rc, doc, out = self.check("--base", self.c0, "--head", c2)
        self.assertEqual(rc, 1)
        self.assertEqual(self.found(doc), [("golden-update-trailer", "tests/golden/pmove/walk.golden")])
        f = doc["findings"][0]
        self.assertIn(c2[:12], f["message"])
        self.assertIn("git show --stat " + c2[:12], f["repro"])
        self.assertEqual(f["actual"], "no trailer")
        self.assertTrue(out.strip().splitlines()[-1].startswith("check_goldens: FAIL ("))
        rc, doc, _ = self.check("--base", self.c0, "--head", c1)
        self.assertEqual((rc, doc["findings"]), (0, []))

    def test_baselines_and_gate_files(self):
        c = self.commit("Gate stuff", {
            "tests/bench/baselines/world.json": "{}\n",
            "tools/ci/arch_rules.json": "{}\n",
            "tools/ci/check_arch.py": "#\n",
            "tools/ci/tsan.supp": "# x\n",
            "cmake/GrimCompilerFlags.cmake": "#\n",
            ".clang-tidy": "Checks: '*'\n",
            "engine/.clang-format": "BasedOnStyle: LLVM\n",
            "tools/ci/mingw_check.py": "# not a gate file\n",
            "tests/golden_notes.txt": "not protected\n",
        })
        _, doc, _ = self.check("--commit", c)
        self.assertEqual(self.found(doc), [
            ("gate-change-trailer", ".clang-tidy"),
            ("gate-change-trailer", "cmake/GrimCompilerFlags.cmake"),
            ("gate-change-trailer", "engine/.clang-format"),
            ("gate-change-trailer", "tools/ci/arch_rules.json"),
            ("gate-change-trailer", "tools/ci/check_arch.py"),
            ("gate-change-trailer", "tools/ci/tsan.supp"),
            ("golden-update-trailer", "tests/bench/baselines/world.json"),
        ])

    def test_both_trailers_satisfy_both_kinds(self):
        c = self.commit("Both\n\nGolden-Update: new benchmark baseline after the lab rig swap\n"
                        "QA-Gate-Change: allow -Wno-foo for the new vendored header (see report)\n"
                        "Co-Authored-By: Someone <x@example.invalid>",
                        {"tests/bench/baselines/a.json": "{}\n", "tools/ci/arch_rules.json": "{}\n"})
        rc, doc, _ = self.check("--commit", c)
        self.assertEqual((rc, doc["findings"]), (0, []))

    def test_wrong_trailer_kind_does_not_count(self):
        c = self.commit("x\n\nQA-Gate-Change: this is a golden change mislabelled",
                        {"tests/golden/a.golden": "1\n"})
        _, doc, _ = self.check("--commit", c)
        self.assertEqual(self.found(doc), [("golden-update-trailer", "tests/golden/a.golden")])

    def test_short_or_placeholder_reason(self):
        c1 = self.commit("x\n\nGolden-Update: yes", {"tests/golden/a.golden": "1\n"})
        c2 = self.commit("y\n\nGolden-Update: TODO", {"tests/golden/a.golden": "2\n"})
        _, doc, _ = self.check("--base", self.c0, "--head", c2)
        self.assertEqual(len(doc["findings"]), 2)
        self.assertIn("reason too short", doc["findings"][0]["actual"])
        _ = c1

    def test_trailer_must_be_in_trailer_block(self):
        c = self.commit("Subject\n\nGolden-Update: re-recorded after the friction fix\n\nMore prose after it.",
                        {"tests/golden/a.golden": "1\n"})
        _, doc, _ = self.check("--commit", c)
        self.assertEqual(self.found(doc), [("golden-update-trailer", "tests/golden/a.golden")])

    def test_trailer_key_case_insensitive(self):
        c = self.commit("x\n\ngolden-update: re-recorded after the friction fix",
                        {"tests/golden/a.golden": "1\n"})
        rc, _, _ = self.check("--commit", c)
        self.assertEqual(rc, 0)

    def test_fuzz_regressions_only_deletions(self):
        c1 = self.commit("Add crashers", {"tests/fuzz/regressions/gdf/crash-1": "a", "tests/fuzz/regressions/gdf/crash-2": "b"})
        c2 = self.commit("Edit crasher", {"tests/fuzz/regressions/gdf/crash-1": "c"})
        c3 = self.commit("Drop crasher", delete=("tests/fuzz/regressions/gdf/crash-2",))
        _, doc, _ = self.check("--base", self.c0, "--head", c3)
        self.assertEqual(self.found(doc), [("gate-change-trailer", "tests/fuzz/regressions/gdf/crash-2")])
        self.assertIn("deletes", doc["findings"][0]["message"])
        _ = (c1, c2)

    def test_rename_out_of_golden_dir_counts(self):
        self.commit("add\n\nGolden-Update: first recording of the walk scenario", {"tests/golden/a.golden": "1\n"})
        self.git("mv", "tests/golden/a.golden", "docs_a.golden")
        self.git("commit", "-q", "-m", "move it away")
        _, doc, _ = self.check("--commit", "HEAD")
        self.assertEqual(self.found(doc), [("golden-update-trailer", "tests/golden/a.golden")])


class RangeTest(GoldensTestCase):
    def test_range_excludes_base(self):
        c1 = self.commit("bad", {"tests/golden/a.golden": "1\n"})
        c2 = self.commit("fine", {"src.txt": "x\n"})
        rc, doc, _ = self.check("--base", c1, "--head", c2)
        self.assertEqual((rc, doc["counts"]["commits_checked"]), (0, 1))

    def test_zero_base_without_fallback_checks_head_only(self):
        self.commit("bad", {"tests/golden/a.golden": "1\n"})
        c2 = self.commit("fine", {"src.txt": "x\n"})
        rc, doc, out = self.check("--base", "0" * 40, "--head", c2)
        self.assertEqual(rc, 0)
        self.assertEqual(doc["counts"]["commits_checked"], 1)
        self.assertIn("head commit", doc["skipped"][0]["reason"])
        self.assertIn("all-zero", doc["skipped"][0]["reason"])
        self.assertIn("[fallback range]", doc["summary"])

    def test_unknown_base_falls_back_to_merge_base(self):
        self.git("update-ref", "refs/remotes/origin/main", self.c0)
        self.commit("bad", {"tests/golden/a.golden": "1\n"})
        c2 = self.commit("fine", {"src.txt": "x\n"})
        rc, doc, _ = self.check("--base", "deadbeef" * 5, "--head", c2)
        self.assertEqual(rc, 1)
        self.assertEqual(doc["counts"]["commits_checked"], 2)
        self.assertIn("merge-base with origin/main", doc["skipped"][0]["reason"])

    def test_no_base_defaults_to_merge_base(self):
        self.git("update-ref", "refs/remotes/origin/main", self.c0)
        self.commit("bad", {"tests/golden/a.golden": "1\n"})
        rc, doc, _ = self.check()
        self.assertEqual((rc, doc["counts"]["commits_checked"]), (1, 1))

    def test_since_exempts_older_commits(self):
        c1 = self.commit("old, predates the tool", {"tests/golden/a.golden": "1\n"})
        c2 = self.commit("new, bad", {"tests/golden/a.golden": "2\n"})
        buf = io.StringIO()
        out = self.dir.parent / (self.dir.name + "-since.json")
        self.addCleanup(lambda: out.exists() and out.unlink())
        with contextlib.redirect_stdout(buf):
            rc = cg.main(["--root", str(self.dir), "--base", self.c0, "--head", c2, "--since", c1, "--json", str(out)])
        doc = json.loads(out.read_text())
        self.assertEqual(rc, 1)
        self.assertEqual((doc["counts"]["commits_checked"], doc["counts"]["commits_exempt"]), (1, 1))
        with contextlib.redirect_stdout(io.StringIO()):
            rc = cg.main(["--root", str(self.dir), "--commit", c1, "--since", c1])
        self.assertEqual(rc, 0)

    def test_unknown_since_is_reported(self):
        c = self.commit("bad", {"tests/golden/a.golden": "1\n"})
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            rc = cg.main(["--root", str(self.dir), "--commit", c, "--since", "f" * 40])
        self.assertEqual(rc, 1)
        self.assertIn("no commits exempted", buf.getvalue())

    def test_merge_commit_without_own_changes(self):
        self.git("checkout", "-q", "-b", "feature")
        self.commit("golden on branch\n\nGolden-Update: re-recorded after the friction fix",
                    {"tests/golden/a.golden": "1\n"})
        self.git("checkout", "-q", "main")
        self.commit("other work", {"src.txt": "x\n"})
        self.git("merge", "-q", "--no-ff", "-m", "Merge feature", "feature")
        rc, doc, _ = self.check("--base", self.c0, "--head", "HEAD")
        self.assertEqual(rc, 0, doc.get("findings"))
        self.assertEqual(doc["counts"]["commits_checked"], 3)

    def test_bad_head_is_usage_error(self):
        rc, _, _ = self.check("--head", "no-such-ref")
        self.assertEqual(rc, 2)

    def test_not_a_repository(self):
        d = Path(tempfile.mkdtemp(prefix="check_goldens_norepo_"))
        self.addCleanup(shutil.rmtree, d, True)
        with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
            rc = cg.main(["--root", str(d), "--since", ""])
        self.assertEqual(rc, 2)


class StagedTest(GoldensTestCase):
    def test_staged_mode(self):
        p = self.dir / "tests/golden/a.golden"
        p.parent.mkdir(parents=True)
        p.write_text("1\n")
        self.git("add", "tests/golden/a.golden")
        msg = self.dir / "MSG"
        msg.write_text("Subject\n\nBody.\n")
        rc, doc, _ = self.check("--staged", "--message-file", str(msg))
        self.assertEqual(rc, 1)
        msg.write_text("Subject\n\nGolden-Update: first recording of the walk scenario\n")
        rc, doc, _ = self.check("--staged", "--message-file", str(msg))
        self.assertEqual(rc, 0)


class HelperTest(unittest.TestCase):
    def test_required_trailer(self):
        self.assertEqual(cg.required_trailer("tests/golden/x/y.golden", "M"), cg.GOLDEN)
        self.assertEqual(cg.required_trailer("tools/ci/check_goldens.py", "M"), cg.GATE)
        self.assertEqual(cg.required_trailer("a/b/.clang-tidy", "A"), cg.GATE)
        self.assertEqual(cg.required_trailer(".clang-format", "M"), cg.GATE)
        self.assertIsNone(cg.required_trailer("tests/fuzz/regressions/x", "A"))
        self.assertEqual(cg.required_trailer("tests/fuzz/regressions/x", "D"), cg.GATE)
        self.assertIsNone(cg.required_trailer("tools/ci/tests/test_check_arch.py", "M"))
        self.assertIsNone(cg.required_trailer("tests/goldenx/a", "M"))

    def test_parse_trailers(self):
        t = cg.parse_trailers("Golden-Update: a b c\nco-authored-by: X <y>\nnot a trailer line\n")
        self.assertEqual(t["golden-update"], ["a b c"])
        self.assertIn("co-authored-by", t)

    def test_gate_since_is_a_full_hash_or_empty(self):
        # A short or symbolic ref would silently stop matching (or match the wrong commit).
        self.assertRegex(cg.GATE_SINCE, r"^([0-9a-f]{40})?$")


@unittest.skipUnless(shutil.which("git"), "git not installed")
class LineEndingsTest(unittest.TestCase):
    """.gitattributes: goldens and sources check out with LF on Windows too.

    Regression: with Git's core.autocrlf (the Windows runners' default) the
    golden spread_drift.golden and the sandbox's coin_room.map came out with
    CRLF, and unit_spells and unit_sandbox failed on windows-msvc."""

    ROOT = CI_DIR.parents[1]

    def attrs(self, path: str) -> dict[str, str]:
        out = subprocess.run(["git", "check-attr", "text", "eol", "--", path], cwd=self.ROOT,
                             capture_output=True, text=True)
        if out.returncode != 0:
            self.skipTest("not a git checkout")
        return {k: v for _, k, v in (line.split(": ", 2) for line in out.stdout.splitlines())}

    def test_text_files_are_lf(self):
        for path in ("tests/golden/spells/spread_drift.golden", "examples/sandbox/content/maps/coin_room.map",
                     "content/defs/items.gdf", "engine/core/log.h"):
            self.assertEqual(self.attrs(path)["eol"], "lf", path)

    def test_fuzz_inputs_are_never_converted(self):
        self.assertEqual(self.attrs("tests/fuzz/regressions/gdf/x")["text"], "unset")


if __name__ == "__main__":
    unittest.main()
