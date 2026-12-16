"""Unit tests for tools/ci/check_doc_refs.py: citations of documents, sections,
PROJECT_PLAN and ADRs in comments, on trees written to a temporary directory,
and the shipped tree.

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

import check_doc_refs as cdr  # noqa: E402

DOCS = {
    "docs/design/sunder.md": "# Sunder\n\n## 1. Shape\n\n## 4. The Rift Seed\n\n### 4.2 Carrying\n\n## 5. Plant\n",
    "docs/design/README.md": "# Design\n",
    "tests/README.md": "# Tests\n",
    "docs/PROJECT_PLAN.md": "# Plan\n\n## 9. Spells\n\n### 9.14 Readability\n",
    "docs/adr/ADR-0016-general-engine.md": "# ADR-0016\n",
}


class DocRefsTestCase(unittest.TestCase):
    def run_tree(self, files: dict[str, str]):
        d = Path(tempfile.mkdtemp(prefix="check_doc_refs_test_"))
        self.addCleanup(shutil.rmtree, d, True)
        for rel, text in {**DOCS, **files}.items():
            p = d / rel
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_text(text, encoding="utf-8")
        out = d / "out.json"
        with redirect_stdout(io.StringIO()):
            rc = cdr.main(["--root", str(d), "--json", str(out)])
        doc = json.loads(out.read_text(encoding="utf-8"))
        return rc, sorted((f["file"], f["check"], f["line"]) for f in doc["findings"]), doc

    def test_valid_citations(self) -> None:
        rc, findings, doc = self.run_tree({
            "game/a.cpp": "// sunder.md 4.2, docs/design/sunder.md section 5, sunder.md §1, sunder.md 4-5\n"
                          "/* sunder.md 4–5 and PROJECT_PLAN 9.14, PROJECT_PLAN §9 and ADR-0016 */\n"
                          "int x = 1;  // README.md 7 is ambiguous (several README.md): not checked\n",
            "tools/t.py": '"""See docs/design/sunder.md section 4."""\n# sunder.md 4.2\nx = 1\n',
            "content/x.gdf": "// sunder.md 1\nitem a { }\n",
            "cmake/X.cmake": 'set(A "x#y")  # sunder.md 5\n',
        })
        self.assertEqual(findings, [])
        self.assertEqual(rc, 0)
        self.assertGreaterEqual(doc["counts"]["sections"], 10)

    def test_missing_documents_sections_and_adrs(self) -> None:
        rc, findings, _ = self.run_tree({
            "game/b.h": "// spells.md 3\n"            # no such document
                        "// sunder.md 4.3\n"          # no such section
                        "// sunder.md 4-6\n"          # range: the end is missing
                        "// docs/design/nope.md\n"    # path that does not exist
                        "// PROJECT_PLAN 9.15\n"
                        "// ADR-0099\n",
        })
        self.assertEqual(rc, 1)
        self.assertEqual(findings, [
            ("game/b.h", "missing-adr", 6),
            ("game/b.h", "missing-document", 1),
            ("game/b.h", "missing-document", 4),
            ("game/b.h", "missing-section", 2),
            ("game/b.h", "missing-section", 3),
            ("game/b.h", "missing-section", 5),
        ])

    def test_string_literals_and_placeholders_are_not_citations(self) -> None:
        rc, findings, _ = self.run_tree({
            "tools/c.cpp": 'const char* k = "spells.md 3 out.md";  // writes <out.md>\n'
                           'const char* r = R"(sunder.md 9)";\n',
            "tools/d.py": 'x = "missing.md 3"\nprint(f"[plan](../PROJECT_PLAN.md)")\n',
            "tests/e.cpp": '// a file "x\\nREADME.md" is test data\n',
        })
        self.assertEqual(findings, [])
        self.assertEqual(rc, 0)

    def test_shipped_tree_is_clean(self) -> None:
        out = io.StringIO()
        with tempfile.TemporaryDirectory() as tmp, redirect_stdout(out):
            rc = cdr.main(["--json", str(Path(tmp) / "r.json"), "-q"])
        self.assertEqual(rc, 0, out.getvalue())


if __name__ == "__main__":
    unittest.main()
