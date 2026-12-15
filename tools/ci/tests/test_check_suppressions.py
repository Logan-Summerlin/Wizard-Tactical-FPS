"""Unit tests for tools/ci/check_suppressions.py: positive and negative cases
for every suppression kind, on files written to a temporary directory.

    python3 -m unittest discover -s tools/ci/tests
"""
from __future__ import annotations

import io
import json
import shutil
import sys
import tempfile
import unittest
from contextlib import redirect_stdout
from pathlib import Path

CI_DIR = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(CI_DIR))

import check_suppressions as cs  # noqa: E402


class SuppTestCase(unittest.TestCase):
    def run_tree(self, files: dict, *args: str):
        d = Path(tempfile.mkdtemp(prefix="check_supp_test_"))
        self.addCleanup(shutil.rmtree, d, True)
        for rel, text in files.items():
            p = d / rel
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_text(text, encoding="utf-8")
        out = d / "out.json"
        buf = io.StringIO()
        with redirect_stdout(buf):
            rc = cs.main(["--root", str(d), "--json", str(out), *args])
        doc = json.loads(out.read_text(encoding="utf-8"))
        return rc, doc, buf.getvalue()

    def findings(self, doc) -> list[tuple[str, str, int]]:
        return sorted((f["file"], f["check"], f["line"]) for f in doc["findings"])


class CppTest(SuppTestCase):
    def test_nolint_forms(self):
        code = (
            "int a(int);  // NOLINT\n"                                                       # 1 no checks
            "int b(int);  // NOLINT(*): whatever reason here\n"                              # 2 no checks
            "int c(int);  // NOLINT(bugprone-foo)\n"                                         # 3 no reason
            "int d(int);  // NOLINT(bugprone-foo): todo\n"                                   # 4 placeholder
            "int e(int);  // NOLINT(bugprone-foo): the spec table needs both branches\n"     # 5 ok
            "// reason: D3D headers define these as function-like macros\n"                  # 6
            "// NOLINTNEXTLINE(cppcoreguidelines-macro-usage)\n"                             # 7 ok (reason above)
            "#define X 1\n"                                                                  # 8
            "// unrelated comment that explains the macro\n"                                 # 9
            "// NOLINTNEXTLINE(cppcoreguidelines-macro-usage)\n"                             # 10 no reason
            "#define Y 2\n"                                                                  # 11
            "// NOLINTBEGIN(google-explicit-constructor): implicit success and failure\n"    # 12 ok
            "// NOLINTEND(google-explicit-constructor)\n"                                    # 13 ignored
            "const char* s = \"// NOLINT in a string is not a suppression\";\n"              # 14 ignored
            "/* NOLINT(readability-x) - block comment form with a reason */\n"              # 15 ok
        )
        rc, doc, _ = self.run_tree({"engine/core/a.h": code})
        self.assertEqual(rc, 1)
        self.assertEqual(self.findings(doc), [
            ("engine/core/a.h", "nolint-no-checks", 1),
            ("engine/core/a.h", "nolint-no-checks", 2),
            ("engine/core/a.h", "nolint-no-reason", 3),
            ("engine/core/a.h", "nolint-no-reason", 4),
            ("engine/core/a.h", "nolint-no-reason", 10),
        ])
        self.assertEqual(doc["counts"]["suppressions_total"], 9)   # lines 1-5, 7, 10, 12, 15

    def test_pragmas(self):
        code = (
            '#pragma GCC diagnostic push\n'                                                  # 1 not a suppression
            '#pragma GCC diagnostic ignored "-Wshadow"\n'                                    # 2 no reason
            '#pragma clang diagnostic ignored "-Wunused"  // stb macro expands unused locals\n'  # 3 ok
            '// reason: MSVC C4505 on header-only helpers that some TUs do not call\n'      # 4
            '#pragma warning(disable : 4505)\n'                                              # 5 ok
            '// some unrelated comment\n'                                                    # 6
            '#pragma warning(disable: 4996)\n'                                               # 7 no reason
            '#pragma warning(push)\n'                                                        # 8 not a suppression
            '#pragma warning(push, 0)\n'                                                     # 9 no reason
            '#pragma warning(suppress: 4127) // constant condition in a template guard\n'   # 10 ok
            '_Pragma("GCC diagnostic ignored \\"-Wfoo\\"")\n'                                # 11 no reason
            '#pragma once\n'                                                                 # 12 not a suppression
        )
        _, doc, _ = self.run_tree({"engine/render/b.cpp": code})
        self.assertEqual(self.findings(doc), [
            ("engine/render/b.cpp", "pragma-no-reason", 2),
            ("engine/render/b.cpp", "pragma-no-reason", 7),
            ("engine/render/b.cpp", "pragma-no-reason", 9),
            ("engine/render/b.cpp", "pragma-no-reason", 11),
        ])

    def test_sanitizer_attributes_and_annotations(self):
        code = (
            '__attribute__((no_sanitize("address"))) void f();\n'                            # 1
            '__attribute__((no_sanitize_address)) void g();  // reads a guard page on purpose\n'  # 2 ok
            '[[clang::no_sanitize("undefined")]] void h();\n'                                # 3
            'void k() { __lsan_ignore_object(p); }\n'                                        # 4
            '// reason: the registry is intentionally leaked at exit (process lifetime)\n'   # 5
            'void m() { __lsan_ignore_object(q); }\n'                                        # 6 ok
            'const char* s = "no_sanitize";\n'                                               # 7 ignored
        )
        _, doc, _ = self.run_tree({"engine/core/c.cpp": code})
        self.assertEqual(self.findings(doc), [
            ("engine/core/c.cpp", "no-sanitize-no-reason", 1),
            ("engine/core/c.cpp", "no-sanitize-no-reason", 3),
            ("engine/core/c.cpp", "sanitizer-annotation-no-reason", 4),
        ])

    def test_doctest_decorators(self):
        code = (
            'TEST_CASE("a" * doctest::skip()) {}\n'                                          # 1
            'TEST_CASE("b" * doctest::skip(false)) {}\n'                                     # 2 not a skip
            'TEST_CASE("c" * doctest::may_fail()) {}  // llvmpipe rounding differs, tracked in QA-2\n'  # 3 ok
            '// reason: documents a known bug until the fix lands\n'                        # 4
            'TEST_CASE("d" * doctest::should_fail()) {}\n'                                   # 5 ok
            'TEST_CASE("e" * doctest::expected_failures(2)) {}\n'                            # 6
        )
        _, doc, _ = self.run_tree({"tests/unit/core/d_test.cpp": code})
        self.assertEqual(self.findings(doc), [
            ("tests/unit/core/d_test.cpp", "test-skip-no-reason", 1),
            ("tests/unit/core/d_test.cpp", "test-skip-no-reason", 6),
        ])

    def test_third_party_sources_are_out_of_scope(self):
        rc, doc, _ = self.run_tree({"third_party/foo/foo.h": "int x;  // NOLINT\n#pragma warning(disable: 1)\n"})
        self.assertEqual(rc, 0)
        self.assertEqual(doc["findings"], [])


class CMakeTest(SuppTestCase):
    def test_flags(self):
        text = (
            "target_compile_options(t PRIVATE\n"                                             # 1
            "    -Wall -Wextra\n"                                                            # 2
            "    -Wno-unused-parameter\n"                                                    # 3 no reason
            "    -Wno-missing-field-initializers  # aggregates rely on member defaults\n"     # 4 ok
            ")\n"                                                                            # 5
            "# Third-party code is compiled quietly (not ours to fix).\n"                    # 6
            "target_compile_options(tp PRIVATE -w)\n"                                        # 7 ok (above)
            "target_compile_options(m PRIVATE /W0 /wd4100)\n"                                # 8 two, no reason
            "# vptr: runtime code has no RTTI, so the check reports false positives\n"       # 9
            "set(F\n"                                                                        # 10
            "    -fsanitize=address -fno-sanitize=vptr\n"                                    # 11 ok (cmd above)
            "    -fno-omit-frame-pointer)\n"                                                 # 12
            'set(G "-Wno-error=foo")\n'                                                      # 13 no reason
            "set_tests_properties(t PROPERTIES DISABLED TRUE)\n"                             # 14 no reason
            "set_tests_properties(u PROPERTIES WILL_FAIL ON)  # negative control: must fail\n"  # 15 ok
            "target_compile_options(z PRIVATE -Wnon-virtual-dtor -fno-sanitize-recover=all)\n"  # 16 not suppressions
            "add_subdirectory(${TP}/wuffs)\n"                                                # 17 not /w
        )
        _, doc, _ = self.run_tree({"cmake/Flags.cmake": text, "engine/CMakeLists.txt": "# empty\n"})
        self.assertEqual(self.findings(doc), [
            ("cmake/Flags.cmake", "cmake-flag-no-reason", 3),
            ("cmake/Flags.cmake", "cmake-flag-no-reason", 8),
            ("cmake/Flags.cmake", "cmake-flag-no-reason", 8),
            ("cmake/Flags.cmake", "cmake-flag-no-reason", 13),
            ("cmake/Flags.cmake", "cmake-test-disabled-no-reason", 14),
        ])

    def test_third_party_cmakelists_is_first_party(self):
        text = ("if(X)\n    set_source_files_properties(a.c PROPERTIES\n"
                "        COMPILE_OPTIONS \"-fno-sanitize=null\")\nendif()\n")
        _, doc, _ = self.run_tree({"third_party/CMakeLists.txt": text,
                                   "third_party/sdl/CMakeLists.txt": "add_compile_options(-Wno-everything)\n"})
        self.assertEqual(self.findings(doc), [("third_party/CMakeLists.txt", "cmake-flag-no-reason", 3)])

    def test_vcpkg_overlays_are_first_party(self):
        # Triplets and overlay ports carry the instrumentation of third-party code (ADR-0015).
        triplet = ('set(VCPKG_C_FLAGS "-fsanitize=address")\n'
                   'if(PORT STREQUAL "enet")\n'
                   '    string(APPEND VCPKG_C_FLAGS " -fno-sanitize=shift-base")\n'          # 3 no reason
                   'endif()\n'
                   '# reason: the library has no RTTI-compatible vtables at link time\n'
                   'set(VCPKG_LINKER_FLAGS "-fno-sanitize=vptr")\n')                         # 6 ok
        _, doc, _ = self.run_tree({"third_party/vcpkg/triplets/x64-linux-t.cmake": triplet,
                                   "third_party/vcpkg/ports/lib/portfile.cmake": "set(F -w)\n"})
        self.assertEqual(self.findings(doc), [
            ("third_party/vcpkg/ports/lib/portfile.cmake", "cmake-flag-no-reason", 1),
            ("third_party/vcpkg/triplets/x64-linux-t.cmake", "cmake-flag-no-reason", 3),
        ])

    def test_downloaded_tools_are_out_of_scope(self):
        # tools/bin holds the vcpkg registry clone (tools/fetch_tools.py): not ours.
        rc, doc, _ = self.run_tree({
            "tools/bin/vcpkg/ports/x/CMakeLists.txt": "add_compile_options(/wd4005)\n",
            "tools/bin/vcpkg/scripts/a.cpp": "int x;  // NOLINT\n",
            "tools/bin/vcpkg/.clang-tidy": "Checks: '-*,-bugprone-foo'\n",
        })
        self.assertEqual(rc, 0)
        self.assertEqual(doc["findings"], [])


class SuppFileTest(SuppTestCase):
    def test_supp_entries(self):
        text = ("# UBSan suppressions.\n"
                "# ENet shifts 1 << 31 on int in protocol.c; harmless, vendored.\n"
                "shift-base:third_party/enet/protocol.c\n"
                "alignment:third_party/enet/packet.c\n"
                "\n"
                "vptr:engine/core/x.cpp\n")
        _, doc, _ = self.run_tree({"tools/ci/ubsan.supp": text})
        self.assertEqual(self.findings(doc), [("tools/ci/ubsan.supp", "supp-no-reason", 6)])


class ClangTidyTest(SuppTestCase):
    def test_list_form(self):
        text = ("Checks:\n"
                "  - -*\n"
                "  - bugprone-*\n"
                "  # reason: engine handles are u32 pairs by design\n"
                "  - -bugprone-easily-swappable-parameters\n"
                "  - -bugprone-narrowing-conversions  # -Wconversion covers it with fewer false positives\n"
                "  - -readability-magic-numbers\n"
                "WarningsAsErrors: '*,-clang-analyzer-optin.*'\n")
        rc, doc, _ = self.run_tree({".clang-tidy": text})
        self.assertEqual(rc, 1)
        self.assertEqual(self.findings(doc), [
            (".clang-tidy", "clang-tidy-disabled-no-reason", 7),
            (".clang-tidy", "clang-tidy-disabled-no-reason", 8),
        ])

    def test_block_scalar_comment_is_value(self):
        text = ("Checks: >\n"
                "  -*,\n"
                "  bugprone-*,\n"
                "  -bugprone-easily-swappable-parameters,  # reason: noisy\n"
                "  -bugprone-narrowing-conversions\n")
        _, doc, _ = self.run_tree({"engine/.clang-tidy": text})
        got = self.findings(doc)
        self.assertIn(("engine/.clang-tidy", "clang-tidy-comment-in-value", 4), got)
        self.assertIn(("engine/.clang-tidy", "clang-tidy-disabled-no-reason", 5), got)

    def test_single_line_with_comment(self):
        text = ("# reason: magic numbers are table data in this directory\n"
                "Checks: '-readability-magic-numbers'\n")
        rc, doc, _ = self.run_tree({"tools/.clang-tidy": text})
        self.assertEqual(doc["findings"], [])
        self.assertEqual(rc, 0)

    def test_no_clang_tidy_is_reported_as_skipped(self):
        rc, doc, _ = self.run_tree({"engine/core/a.cpp": "int a;\n"})
        self.assertEqual(rc, 0)
        self.assertEqual([s["what"] for s in doc["skipped"]], [".clang-tidy"])


class ContractTest(SuppTestCase):
    def test_only_filter_and_output(self):
        files = {"engine/core/a.h": "int a;  // NOLINT\n", "engine/fs/b.h": "int b;  // NOLINT\n"}
        rc, doc, out = self.run_tree(files, "--only", "engine/fs")
        self.assertEqual([f["file"] for f in doc["findings"]], ["engine/fs/b.h"])
        self.assertTrue(out.strip().splitlines()[0].startswith("engine/fs/b.h:1: [nolint-no-checks] "))
        self.assertTrue(out.strip().splitlines()[-1].startswith("check_suppressions: FAIL ("))
        f = doc["findings"][0]
        self.assertEqual(f["subsystem"], "engine/fs")
        self.assertEqual(f["repro"], "python3 tools/ci/check_suppressions.py --only engine/fs/b.h")
        self.assertEqual(doc["tool"], "check_suppressions")

    def test_reason_ok(self):
        self.assertTrue(cs.reason_ok("implicit by design"))
        self.assertTrue(cs.reason_ok("reason: matches sokol's layout"))
        for bad in (None, "", "todo", "TODO.", "reason:", "short", "  n/a  ", "reason: fixme"):
            self.assertFalse(cs.reason_ok(bad), bad)


class RealTreeTest(unittest.TestCase):
    def test_real_tree_scan_completes(self):
        root = CI_DIR.parents[1]
        if not (root / "engine").is_dir():
            self.skipTest("not inside the repository")
        buf = io.StringIO()
        with redirect_stdout(buf):
            rc = cs.main(["--root", str(root), "-q"])
        self.assertIn(rc, (0, 1))


if __name__ == "__main__":
    unittest.main()
