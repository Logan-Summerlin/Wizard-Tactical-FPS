#!/usr/bin/env python3
"""Documentation references in code: the cited documents and sections exist.

Code, tool and content comments (and Python docstrings) cite design
documents by name and section
("sunder-rules.md 4.2", "docs/design/spells.md section 8", "quality.md §5",
"netcode.md 6-8", "PROJECT_PLAN 9.6", "ADR-0016"). A citation of a document
or a section that does not exist (renamed, renumbered, or "to be written")
sends the reader nowhere. This check finds them:

  * a document named with a path (docs/design/game.md) must exist at that path
    (repository-rooted, or relative to the citing file); a bare file name
    (sunder.md) must name exactly one Markdown file of the repository (a name
    shared by several, like README.md, is only checked for existence);
  * a section number after the name (optionally "section", "sections" or
    "§"; a range "6-8" / "4–5" checks both ends) must be the number of a
    heading of that document ("## 4. ...", "### 4.2 ...");
  * PROJECT_PLAN <n> refers to docs/PROJECT_PLAN.md;
  * ADR-NNNN must have a file docs/adr/ADR-NNNN-*.md.

Scanned: the comments of *.h *.hpp *.c *.cpp *.inl *.glsl *.gdf *.cfg (// and
/* */, lexed so string literals never count), the comments and docstrings of
*.py, and the # comments of *.cmake and CMakeLists.txt, under engine/ game/
apps/ tools/ tests/ examples/ content/ cmake/ shaders/ (not build output,
tools/bin or third-party code). Text in string literals (file names a tool
writes, test data) is not a citation.

Usage:
    python3 tools/ci/check_doc_refs.py [--json PATH] [--root DIR] [-q] [paths ...]
Output and --json follow the tools/ci contract (check_arch.Report). Exit
status 0 when every citation resolves, 1 otherwise, 2 on usage errors.
Python >= 3.10, stdlib only.
"""
from __future__ import annotations

import argparse
import io
import os
import re
import sys
import tokenize
from dataclasses import dataclass, field
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from check_arch import Report, lex_cpp  # noqa: E402  (shared lexer and output contract of the tools/ci checks)

ROOT = Path(__file__).resolve().parents[2]
TOOL = "check_doc_refs"
SCAN_DIRS = ("engine", "game", "apps", "tools", "tests", "examples", "content", "cmake", "shaders")
C_LIKE = (".h", ".hpp", ".c", ".cpp", ".inl", ".glsl", ".gdf", ".cfg")
SCAN_SUFFIXES = C_LIKE + (".py", ".cmake")
SKIP_DIRS = {"build", "bin", "third_party", "__pycache__", ".git", "corpus", "regressions", "shaders_gen"}

SECTION = r"(?P<sec>\d+(?:\.\d+)*)(?:\s*[–-]\s*(?P<sec2>\d+(?:\.\d+)*))?"
# "<path>.md", optionally followed by a section: " 4.2", " section 7", " sections 2-3", " §5", ", §5".
DOC_RE = re.compile(r"(?<![\w./<\\-])(?P<path>(?:[\w.-]+/)*[\w-]+\.md)\b"
                    r"(?:(?:\s+(?:sections?|§)\s*|,?\s*§\s*|[ \t]+)" + SECTION + r"(?![\w.]*\w))?")
PLAN_RE = re.compile(r"\bPROJECT_PLAN(?:\.md)?(?:\s+(?:sections?\s+|§\s*)|\s*§\s*|\s+)" + SECTION + r"(?![\w.]*\w)")
ADR_RE = re.compile(r"\bADR-(?P<num>\d{4})\b")
HEADING_RE = re.compile(r"^#{1,6}\s+(?:§\s*)?(?P<num>\d+(?:\.\d+)*)\.?\s", re.MULTILINE)


@dataclass
class Docs:
    root: Path
    by_name: dict[str, list[Path]] = field(default_factory=dict)
    sections: dict[Path, set[str]] = field(default_factory=dict)
    adrs: set[str] = field(default_factory=set)

    @classmethod
    def load(cls, root: Path) -> "Docs":
        d = cls(root)
        for dirpath, dirnames, filenames in os.walk(root):
            dirnames[:] = [n for n in dirnames if n not in SKIP_DIRS and not n.startswith(".")]
            for name in filenames:
                if name.endswith(".md"):
                    d.by_name.setdefault(name, []).append(Path(dirpath) / name)
        adr_dir = root / "docs" / "adr"
        if adr_dir.is_dir():
            d.adrs = {m.group(1) for p in adr_dir.glob("ADR-*.md") if (m := re.match(r"ADR-(\d{4})", p.name))}
        return d

    def headings(self, doc: Path) -> set[str]:
        if doc not in self.sections:
            text = doc.read_text(encoding="utf-8", errors="replace")
            self.sections[doc] = {m.group("num") for m in HEADING_RE.finditer(text)}
        return self.sections[doc]

    def resolve(self, cited: str, citing: Path) -> tuple[Path | None, str]:
        """(document, "") or (None, why) for a cited path; (None, "") when the name is shared and unqualified."""
        if "/" in cited:
            for base in (self.root, citing.parent):
                p = (base / cited).resolve()
                if p.is_file():
                    return p, ""
            return None, f"{cited} does not exist"
        found = self.by_name.get(cited, [])
        if not found:
            return None, f"no document {cited} in the repository"
        if len(found) > 1:
            return None, ""  # README.md: several; cannot tell which one is meant
        return found[0].resolve(), ""


def check_section(report: Report, docs: Docs, doc: Path, sec: str | None, sec2: str | None, rel: str,
                  line: int, cited: str) -> None:
    for s in (sec, sec2):
        if s is None:
            continue
        report.count("sections")
        if s not in docs.headings(doc):
            report.add("missing-section", f"cites {cited} section {s}, which has no heading numbered {s}",
                       file=rel, line=line, expected=f"a heading '## {s}. ...' or '### {s} ...' in "
                                                         f"{doc.relative_to(docs.root).as_posix()}")


def comments(path: Path, text: str) -> list[tuple[int, str]]:
    """(first line, text) of every comment (and Python docstring) of a file."""
    if path.suffix in C_LIKE:
        lx = lex_cpp(text)
        return [(lx.line_of(off), raw) for off, raw in lx.comments]
    if path.suffix == ".py":
        out: list[tuple[int, str]] = []
        prev = tokenize.NEWLINE
        try:
            for tok in tokenize.generate_tokens(io.StringIO(text).readline):
                if tok.type == tokenize.COMMENT:
                    out.append((tok.start[0], tok.string))
                elif tok.type == tokenize.STRING and prev in (tokenize.NEWLINE, tokenize.INDENT, tokenize.DEDENT,
                                                              tokenize.NL):
                    out.append((tok.start[0], tok.string))  # a docstring (a string as a statement)
                if tok.type not in (tokenize.COMMENT, tokenize.NL):
                    prev = tok.type
        except (tokenize.TokenError, SyntaxError):
            pass
        return out
    # CMake: "#" to the end of the line, outside double quotes.
    out = []
    for lineno, ln in enumerate(text.splitlines(), 1):
        m = re.match(r'^(?:[^"#]|"[^"]*")*(#.*)$', ln)
        if m:
            out.append((lineno, m.group(1)))
    return out


def scan_line(report: Report, docs: Docs, path: Path, rel: str, lineno: int, ln: str) -> None:
    for m in DOC_RE.finditer(ln):
        report.count("citations")
        doc, why = docs.resolve(m.group("path"), path)
        if doc is None:
            if why:
                report.add("missing-document", f"cites {m.group('path')}: {why}", file=rel, line=lineno)
            continue
        check_section(report, docs, doc, m.group("sec"), m.group("sec2"), rel, lineno, m.group("path"))
    for m in PLAN_RE.finditer(ln):
        report.count("citations")
        plan = docs.root / "docs" / "PROJECT_PLAN.md"
        if plan.is_file():
            check_section(report, docs, plan, m.group("sec"), m.group("sec2"), rel, lineno, "PROJECT_PLAN")
    for m in ADR_RE.finditer(ln):
        report.count("citations")
        if docs.adrs and m.group("num") not in docs.adrs:
            report.add("missing-adr", f"cites ADR-{m.group('num')}, which has no file docs/adr/ADR-"
                                      f"{m.group('num')}-*.md", file=rel, line=lineno)


def scan_text(report: Report, docs: Docs, path: Path, text: str) -> None:
    rel = path.relative_to(docs.root).as_posix()
    for first, comment in comments(path, text):
        for i, ln in enumerate(comment.split("\n")):
            scan_line(report, docs, path, rel, first + i, ln)


def sources(root: Path, only: list[str]) -> list[Path]:
    tops = [root / p for p in only] if only else [root / d for d in SCAN_DIRS]
    out: list[Path] = []
    for top in tops:
        if top.is_file():
            out.append(top)
            continue
        for dirpath, dirnames, filenames in os.walk(top):
            dirnames[:] = sorted(n for n in dirnames if n not in SKIP_DIRS and not n.startswith("."))
            for name in sorted(filenames):
                if name.endswith(SCAN_SUFFIXES) or name == "CMakeLists.txt":
                    out.append(Path(dirpath) / name)
    return out


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0],
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("paths", nargs="*", help="files or directories to scan (default: the source directories)")
    ap.add_argument("--root", type=Path, default=ROOT, help="repository root")
    ap.add_argument("--json", help="write the JSON report here")
    ap.add_argument("-q", "--quiet", action="store_true", help="print the summary line only")
    args = ap.parse_args(argv)
    root = args.root.resolve()
    report = Report(TOOL)
    docs = Docs.load(root)
    files = sources(root, args.paths)
    for p in files:
        try:
            text = p.read_text(encoding="utf-8", errors="replace")
        except OSError as e:
            report.add("unreadable", str(e), file=p.relative_to(root).as_posix())
            continue
        scan_text(report, docs, p, text)
    c = report.counts
    summary = (f"{len(files)} files, {c.get('citations', 0)} citations, {c.get('sections', 0)} section numbers, "
               f"{report.errors()} error(s)")
    return report.finish(summary, args.json, args.quiet)


if __name__ == "__main__":
    sys.exit(main())
