#!/usr/bin/env python3
"""Suppression policy check (QA principles section 4 and 13): every
suppression of a warning, lint check, sanitizer or test carries a written
reason.

What counts as a suppression, and the accepted justification syntax
(a reason is at least 8 characters of real text; "todo", "fixme", "tbd",
"n/a", "none", "reason" alone do not count):

  C/C++ (engine, game, apps, tools, tests; comments and literals are lexed, so
  text inside string literals never counts):
    clang-tidy NOLINT / NOLINTNEXTLINE / NOLINTBEGIN
        must name the checks and give the reason in the same comment:
            // NOLINT(google-explicit-constructor): implicit by design, Result<T> wraps T
            // NOLINTNEXTLINE(bugprone-branch-clone): both branches mirror the spec table
        or name the checks and have a "reason:" comment directly above:
            // reason: the D3D11 headers define these as macros
            // NOLINTNEXTLINE(cppcoreguidelines-macro-usage)
        A bare NOLINT (no check list, or "(*)") is always a finding: it silences
        every check on the line. NOLINTEND needs no reason.
    #pragma warning(disable|suppress: N), #pragma warning(push, 0..4),
    #pragma GCC|clang diagnostic ignored "-W...", _Pragma / __pragma forms,
    __attribute__((no_sanitize...)), [[clang::no_sanitize(...)]],
    __declspec(no_sanitize_address), disable_sanitizer_instrumentation,
    __lsan_ignore_object / __lsan_disable / ScopedDisabler / ANNOTATE_BENIGN_RACE,
    doctest decorators skip() / may_fail() / should_fail() / expected_failures():
        a trailing comment on the same line:
            #pragma warning(disable : 4996)  // CRT *_s functions are not portable
            TEST_CASE("x" * doctest::may_fail())  // flaky on llvmpipe, issue #12
        or a comment block directly above that contains "reason:":
            // reason: sokol_gfx.h shadows a local in an inline function
            #pragma GCC diagnostic ignored "-Wshadow"

  CMake (first-party: CMakeLists.txt files and cmake/*.cmake outside
  third_party/, plus third_party/CMakeLists.txt and the vcpkg overlay ports and
  triplets in third_party/vcpkg/, which are ours):
    -Wno-*, -w, /w, /W0, /wd<N>, -fno-sanitize=..., -fsanitize-ignorelist /
    -fsanitize-blacklist, and test properties DISABLED / WILL_FAIL set to true:
        a trailing "# reason" comment on the line, or a comment line directly
        above the line or directly above the command that contains it:
            -Wno-unused-parameter   # virtual seams and stubs keep named parameters

  Sanitizer suppression files (tools/ci/*.supp):
    every entry is preceded, within its paragraph, by a "#" comment line.

  .clang-tidy files (anywhere outside third_party/ and build directories):
    every disabled check ("-name" in Checks or WarningsAsErrors; the "-*" reset
    is exempt) needs a YAML comment on the same or the previous line. Use the
    YAML list form, because "#" inside a quoted or block scalar is not a YAML
    comment but part of the value (clang-tidy 18 then reads
    "# reason -next-check" as one glob and silently re-enables the next check;
    reported as clang-tidy-comment-in-value):
        Checks:
          - -*
          - bugprone-*
          # reason: engine handles are u32 pairs by design
          - -bugprone-easily-swappable-parameters

Usage:
    python3 tools/ci/check_suppressions.py [--json PATH] [--only PATH ...] [--root DIR] [-q]
    python3 tools/ci/check_suppressions.py --list     # every suppression found, with its reason

Output: one line per finding "path:line: [check] message", then
"check_suppressions: OK (...)" / "FAIL (...)". Exit code 0 = every suppression
is justified, 1 = findings, 2 = usage error.
"""
from __future__ import annotations

import argparse
import os
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from check_arch import Report, lex_cpp  # noqa: E402  (shared lexer and output contract)

TOOL = "check_suppressions"
DEFAULT_ROOT = Path(__file__).resolve().parents[2]

CPP_ROOTS = ["engine", "game", "apps", "examples", "tools", "tests"]
CPP_EXTS = (".h", ".hpp", ".hh", ".inl", ".c", ".cc", ".cpp")
CMAKE_ROOTS = ["CMakeLists.txt", "cmake", "engine", "game", "apps", "examples", "tools", "tests",
               "third_party/CMakeLists.txt", "third_party/vcpkg"]
SUPP_GLOB = "tools/ci/*.supp"
SKIP_DIRS = {".git", "third_party", "__pycache__", "node_modules"}
# Downloaded tools (tools/fetch_tools.py), among them the vcpkg registry clone: not ours.
SKIP_PATHS = {"tools/bin"}
MIN_REASON = 8
PLACEHOLDERS = {"todo", "fixme", "tbd", "n/a", "na", "none", "reason", "xxx", "wip", "temp", "hack"}


def reason_ok(text: str | None) -> bool:
    if text is None:
        return False
    t = text.strip().strip("*/#-:;,. \t")
    t = re.sub(r"^reason\s*:\s*", "", t, flags=re.I).strip()
    if len(t) < MIN_REASON:
        return False
    return t.lower().strip(".!") not in PLACEHOLDERS


def comment_text(raw: str) -> str:
    t = raw.strip()
    if t.startswith("//"):
        t = t[2:]
    elif t.startswith("/*"):
        t = t[2:]
        if t.endswith("*/"):
            t = t[:-2]
    return " ".join(line.strip().lstrip("*").strip() for line in t.splitlines()).strip()


# ---------------------------------------------------------------------------
# C / C++
# ---------------------------------------------------------------------------
_NOLINT = re.compile(r"\bNOLINT(NEXTLINE|BEGIN|END)?\b(\(([^)]*)\))?(.*)", re.S)
_PRAGMA = re.compile(
    r"^[ \t]*#[ \t]*pragma[ \t]+(?:"
    r"warning[ \t]*\([ \t]*(?:disable|suppress)\b[^)\n]*\)?"
    r"|warning[ \t]*\([ \t]*push[ \t]*,[ \t]*[0-4][ \t]*\)"
    r"|(?:GCC|clang)[ \t]+diagnostic[ \t]+ignored[^\n]*)",
    re.M,
)
_PRAGMA_OP = re.compile(
    r"\b_Pragma[ \t]*\([ \t]*\"[ \t]*(?:GCC|clang)[ \t]+diagnostic[ \t]+ignored[^\n]*"
    r"|\b__pragma[ \t]*\([ \t]*warning[ \t]*\([ \t]*(?:disable|suppress)[^\n]*"
)
_SANITIZE_ATTR = re.compile(
    r"__attribute__\s*\(\(\s*(?:no_sanitize\w*|disable_sanitizer_instrumentation)\b"
    r"|\[\[\s*(?:clang|gnu)\s*::\s*(?:no_sanitize\w*|disable_sanitizer_instrumentation)\b"
    r"|__declspec\s*\(\s*no_sanitize_address\b"
)
_SANITIZE_API = re.compile(
    r"\b(?:__lsan_ignore_object|__lsan_disable|ScopedDisabler|ANNOTATE_BENIGN_RACE\w*|AnnotateBenignRace\w*"
    r"|__tsan_ignore\w*)\b"
)
_DOCTEST = re.compile(r"\bdoctest\s*::\s*(skip|may_fail|should_fail|expected_failures)\s*\(([^)]*)\)")


class CppFile:
    def __init__(self, rel: str, text: str):
        self.rel = rel
        self.lx = lex_cpp(text)
        self.lines = text.split("\n")
        # line -> list of comment texts that start on that line
        self.comments_on: dict[int, list[str]] = {}
        self.comment_only: set[int] = set()
        code_lines = self.lx.code.split("\n")
        for off, raw in self.lx.comments:
            ln = self.lx.line_of(off)
            self.comments_on.setdefault(ln, []).append(raw)
            last = ln + raw.count("\n")
            for k in range(ln, last + 1):
                if k - 1 < len(code_lines) and not code_lines[k - 1].strip():
                    self.comment_only.add(k)

    def trailing_reason(self, line: int, exclude=None) -> str | None:
        for raw in self.comments_on.get(line, []):
            if exclude is not None and exclude(raw):
                continue
            t = comment_text(raw)
            if reason_ok(t):
                return t
        return None

    def block_reason_above(self, line: int) -> str | None:
        """Text from 'reason:' to the end of the comment block directly above."""
        k = line - 1
        block = []
        while k >= 1 and k in self.comment_only:
            block.append(self.lines[k - 1])
            k -= 1
        text = " ".join(re.sub(r"^\s*(//+|/\*+|\*+/?)", "", b).rstrip("*/ ").strip() for b in reversed(block))
        m = re.search(r"\breason\s*:\s*(.*)$", text, re.I)
        if m and reason_ok(m.group(1)):
            return m.group(1).strip()
        return None


def scan_cpp(cf: CppFile, report: Report, listing: list) -> None:
    rel = cf.rel

    def judge(check, line, what, reason, how):
        listing.append((rel, line, what, reason))
        report.count("suppressions_" + check.split("-")[0])
        if reason is None:
            report.add(check, f"{what} without a written reason: {how}", file=rel, line=line,
                       expected="a reason of >= 8 characters (see check_suppressions.py --help)",
                       actual=cf.lines[line - 1].strip()[:160] if line - 1 < len(cf.lines) else None,
                       repro=f"python3 tools/ci/check_suppressions.py --only {rel}")

    # NOLINT family (comments only).
    for off, raw in cf.lx.comments:
        for m in _NOLINT.finditer(raw):
            kind = m.group(1) or ""
            if kind == "END":
                continue
            line = cf.lx.line_of(off) + raw[: m.start()].count("\n")
            checks = (m.group(3) or "").strip()
            what = f"NOLINT{kind}" + (f"({checks})" if m.group(2) else "")
            if not checks or checks == "*":
                listing.append((rel, line, what, None))
                report.count("suppressions_nolint")
                report.add("nolint-no-checks",
                           f"{what} silences every clang-tidy check on the line; name the checks: "
                           f"// NOLINT{kind}(check-name): reason", file=rel, line=line,
                           expected=f"// NOLINT{kind}(check-name): reason", actual=raw.strip()[:160],
                           repro=f"python3 tools/ci/check_suppressions.py --only {rel}")
                continue
            tail = m.group(4).split("\n")[0]
            reason = None
            tm = re.match(r"\s*[:\-]\s*(.*)$", tail)
            if tm and reason_ok(tm.group(1)):
                reason = tm.group(1).strip()
            if reason is None:
                reason = cf.block_reason_above(cf.lx.line_of(off))
            judge("nolint-no-reason", line, what, reason,
                  f"write // {what}: <reason> or a '// reason: ...' comment directly above")

    # Pragmas (comments blanked, string arguments kept).
    for rx in (_PRAGMA, _PRAGMA_OP):
        for m in rx.finditer(cf.lx.code):
            line = cf.lx.line_of(m.start())
            what = " ".join(m.group().split())[:80]
            reason = cf.trailing_reason(line) or cf.block_reason_above(line)
            judge("pragma-no-reason", line, what, reason,
                  "add a trailing // comment or a '// reason: ...' comment directly above")

    blank = cf.lx.blank
    for rx, check, label in ((_SANITIZE_ATTR, "no-sanitize-no-reason", "sanitizer exclusion"),
                             (_SANITIZE_API, "sanitizer-annotation-no-reason", "sanitizer annotation"),
                             (_DOCTEST, "test-skip-no-reason", "test decorator")):
        for m in rx.finditer(blank):
            if check == "test-skip-no-reason" and m.group(1) == "skip" and m.group(2).strip() == "false":
                continue
            line = cf.lx.line_of(m.start())
            what = f"{label} {' '.join(m.group().split())}"
            reason = cf.trailing_reason(line, exclude=lambda r: _NOLINT.search(r) is not None) \
                or cf.block_reason_above(line)
            judge(check, line, what, reason,
                  "add a trailing // comment or a '// reason: ...' comment directly above")


# ---------------------------------------------------------------------------
# CMake
# ---------------------------------------------------------------------------
_CMAKE_FLAG = re.compile(
    r"(?<![\w\-/$}])(-Wno-[\w=+\-]+|-w(?![\w\-=])|/w(?![\w])|/W0\b|/wd\d+|-fno-sanitize=[\w,\-]+"
    r"|-fsanitize-(?:ignorelist|blacklist)=\S+)"
)
_CMAKE_TEST_PROP = re.compile(r"\b(DISABLED|WILL_FAIL)\s+\"?(?:TRUE|ON|YES|Y|1)\"?(?![\w])", re.I)


def split_cmake_line(line: str) -> tuple[str, str | None]:
    """Splits a CMake line into code and its '#' comment (quotes respected)."""
    in_q = False
    i = 0
    while i < len(line):
        c = line[i]
        if c == "\\" and in_q:
            i += 2
            continue
        if c == '"':
            in_q = not in_q
        elif c == "#" and not in_q and not line.startswith("#[[", i):
            return line[:i], line[i + 1 :].strip()
        i += 1
    return line, None


def scan_cmake(rel: str, text: str, report: Report, listing: list) -> None:
    lines = text.split("\n")
    codes = []
    comments = []
    for ln in lines:
        c, cm = split_cmake_line(ln)
        codes.append(c)
        comments.append(cm)
    # Start line of the command each line belongs to (paren depth tracking).
    start_of = [0] * len(lines)
    depth = 0
    start = 0
    for i, c in enumerate(codes):
        if depth == 0:
            start = i
        start_of[i] = start
        stripped = re.sub(r'"(?:\\.|[^"\\])*"', '""', c)
        depth = max(0, depth + stripped.count("(") - stripped.count(")"))

    def comment_only(i: int) -> bool:
        return 0 <= i < len(lines) and comments[i] is not None and not codes[i].strip()

    def block_above(i: int) -> str | None:
        k = i - 1
        texts = []
        while comment_only(k):
            texts.append(comments[k])
            k -= 1
        text = " ".join(reversed(texts))
        return text if reason_ok(text) else None

    for i, code in enumerate(codes):
        hits = [(m.group(1), "flag") for m in _CMAKE_FLAG.finditer(code)]
        hits += [(m.group(0), "test") for m in _CMAKE_TEST_PROP.finditer(code)]
        for what, kind in hits:
            line = i + 1
            reason = comments[i] if reason_ok(comments[i]) else None
            reason = reason or block_above(i) or (block_above(start_of[i]) if start_of[i] != i else None)
            listing.append((rel, line, what, reason))
            report.count("suppressions_cmake")
            if reason is None:
                check = "cmake-flag-no-reason" if kind == "flag" else "cmake-test-disabled-no-reason"
                report.add(check,
                           f"{what} without a written reason: add a trailing '# reason' comment or a "
                           "comment line directly above (the line or its command)",
                           file=rel, line=line, expected="# <reason of >= 8 characters>",
                           actual=lines[i].strip()[:160],
                           repro=f"python3 tools/ci/check_suppressions.py --only {rel}")


# ---------------------------------------------------------------------------
# Sanitizer suppression files
# ---------------------------------------------------------------------------
def scan_supp(rel: str, text: str, report: Report, listing: list) -> None:
    lines = text.split("\n")
    for i, raw in enumerate(lines):
        s = raw.strip()
        if not s or s.startswith("#"):
            continue
        k = i - 1
        reason = None
        while k >= 0 and lines[k].strip():
            if lines[k].strip().startswith("#"):
                block = []
                while k >= 0 and lines[k].strip().startswith("#"):
                    block.append(lines[k].strip().lstrip("#").strip())
                    k -= 1
                text_ = " ".join(reversed(block))
                reason = text_ if reason_ok(text_) else None
                break
            k -= 1
        listing.append((rel, i + 1, s, reason))
        report.count("suppressions_supp")
        if reason is None:
            report.add("supp-no-reason", f"suppression '{s}' has no '#' comment line above it in its paragraph",
                       file=rel, line=i + 1, expected="# <why this suppression is needed>", actual=s,
                       repro=f"python3 tools/ci/check_suppressions.py --only {rel}")


# ---------------------------------------------------------------------------
# .clang-tidy
# ---------------------------------------------------------------------------
def _yaml_comment(line: str) -> tuple[str, str | None]:
    """Splits a YAML line at a comment ('#' at line start or after whitespace,
    outside quotes)."""
    q = None
    for i, c in enumerate(line):
        if q:
            if c == q:
                q = None
            continue
        if c in "'\"":
            q = c
        elif c == "#" and (i == 0 or line[i - 1] in " \t"):
            return line[:i], line[i + 1 :].strip()
    return line, None


def scan_clang_tidy(rel: str, text: str, report: Report, listing: list) -> None:
    lines = text.split("\n")
    key_rx = re.compile(r"^(Checks|WarningsAsErrors)\s*:\s*(.*)$")
    i = 0
    while i < len(lines):
        m = key_rx.match(lines[i])
        if not m:
            i += 1
            continue
        key = m.group(1)
        first, first_comment = _yaml_comment(m.group(2))
        first = first.strip()
        entries: list[tuple[str, int, str | None]] = []   # (entry, line index, same-line comment)
        j = i + 1
        cont = []
        while j < len(lines) and (not lines[j].strip() or lines[j][:1] in " \t" or lines[j].lstrip().startswith("#")) \
                and not key_rx.match(lines[j]) and not re.match(r"^\S", lines[j]):
            cont.append(j)
            j += 1
        while cont and not lines[cont[-1]].strip():
            cont.pop()
        if first[:1] in (">", "|"):
            # Block scalar: every following line is content, '#' included.
            for k in cont:
                s = lines[k]
                if "#" in s:
                    report.add("clang-tidy-comment-in-value",
                               f"'#' inside the {key} block scalar is part of the value, not a YAML comment; "
                               "clang-tidy reads it as a check glob and the next entry changes meaning. "
                               "Use the YAML list form with '# reason' comments",
                               file=rel, line=k + 1, actual=s.strip(),
                               repro=f"python3 tools/ci/check_suppressions.py --only {rel}")
                for e in s.split(","):
                    if e.strip():
                        entries.append((e.strip(), k, None))
        elif first == "" and any(lines[k].strip().startswith("- ") or lines[k].strip() == "-" for k in cont):
            for k in cont:
                body, cm = _yaml_comment(lines[k])
                b = body.strip()
                if b.startswith("-"):
                    item = b[1:].strip().strip("'\"")
                    for e in item.split(","):
                        if e.strip():
                            entries.append((e.strip(), k, cm))
        else:
            quoted = first[:1] in "'\""
            value_lines = [(i, first, first_comment)]
            for k in cont:
                body, cm = (lines[k], None) if quoted else _yaml_comment(lines[k])
                if quoted and "#" in lines[k]:
                    report.add("clang-tidy-comment-in-value",
                               f"'#' inside the quoted {key} value is part of the value, not a YAML comment; "
                               "use the YAML list form with '# reason' comments",
                               file=rel, line=k + 1, actual=lines[k].strip(),
                               repro=f"python3 tools/ci/check_suppressions.py --only {rel}")
                value_lines.append((k, body, cm))
            for k, body, cm in value_lines:
                for e in body.strip().strip("'\"").split(","):
                    e = e.strip().strip("'\"")
                    if e:
                        entries.append((e, k, cm))
        for e, k, cm in entries:
            if not e.startswith("-") or e == "-*":
                continue
            reason = cm if reason_ok(cm) else None
            if reason is None and k >= 1:
                above = lines[k - 1].strip()
                if above.startswith("#") and reason_ok(above.lstrip("#")):
                    reason = above.lstrip("#").strip()
            listing.append((rel, k + 1, f"{key}: {e}", reason))
            report.count("suppressions_clang_tidy")
            if reason is None:
                report.add("clang-tidy-disabled-no-reason",
                           f"{key} disables '{e[1:]}' without a YAML comment giving the reason "
                           "(same line or the line above)", file=rel, line=k + 1,
                           expected=f"- {e}  # <reason>", actual=lines[k].strip(),
                           repro=f"python3 tools/ci/check_suppressions.py --only {rel}")
        i = j


# ---------------------------------------------------------------------------
# Driver
# ---------------------------------------------------------------------------
def keep_dir(root: Path, dirpath: str, name: str) -> bool:
    if name in SKIP_DIRS or name.startswith("build"):
        return False
    return (Path(dirpath) / name).relative_to(root).as_posix() not in SKIP_PATHS


def walk(root: Path, top: str):
    base = root / top
    if base.is_file():
        yield base
        return
    if not base.is_dir():
        return
    for dirpath, dirnames, filenames in os.walk(base):
        dirnames[:] = sorted(d for d in dirnames if keep_dir(root, dirpath, d))
        for fn in sorted(filenames):
            yield Path(dirpath) / fn


def collect(root: Path):
    cpp, cmake, supp, tidy = [], [], [], []
    for top in CPP_ROOTS:
        for p in walk(root, top):
            if p.name.endswith(CPP_EXTS):
                cpp.append(p)
    for top in CMAKE_ROOTS:
        for p in walk(root, top):
            if p.name == "CMakeLists.txt" or p.name.endswith(".cmake"):
                cmake.append(p)
    supp = sorted(root.glob(SUPP_GLOB))
    for dirpath, dirnames, filenames in os.walk(root):
        dirnames[:] = sorted(d for d in dirnames if keep_dir(root, dirpath, d))
        if ".clang-tidy" in filenames:
            tidy.append(Path(dirpath) / ".clang-tidy")
    return cpp, sorted(set(cmake)), supp, tidy


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0],
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--root", default=str(DEFAULT_ROOT), help="repository root (default: this checkout)")
    ap.add_argument("--json", metavar="PATH", help="write the JSON report here")
    ap.add_argument("--only", action="append", default=[], metavar="PATH",
                    help="check only this file or directory (repeatable)")
    ap.add_argument("--list", action="store_true", help="print every suppression found with its reason")
    ap.add_argument("-q", "--quiet", action="store_true", help="print only the summary line")
    args = ap.parse_args(argv)
    root = Path(args.root).resolve()
    if not root.is_dir():
        print(f"{TOOL}: root {root} is not a directory", file=sys.stderr)
        return 2
    report = Report(TOOL)
    only = [o.replace("\\", "/").rstrip("/") for o in args.only]

    def wanted(rel: str) -> bool:
        return not only or any(rel == o or rel.startswith(o + "/") for o in only)

    listing: list = []
    cpp, cmake, supp, tidy = collect(root)
    n = 0
    for group, fn in ((cpp, "cpp"), (cmake, "cmake"), (supp, "supp"), (tidy, "tidy")):
        for p in group:
            rel = p.relative_to(root).as_posix()
            if not wanted(rel):
                continue
            try:
                text = p.read_text(encoding="utf-8", errors="replace")
            except OSError:
                report.skip(rel, "file vanished while scanning")
                continue
            n += 1
            if fn == "cpp":
                scan_cpp(CppFile(rel, text), report, listing)
            elif fn == "cmake":
                scan_cmake(rel, text, report, listing)
            elif fn == "supp":
                scan_supp(rel, text, report, listing)
            else:
                scan_clang_tidy(rel, text, report, listing)
    report.count("files_scanned", n)
    report.count("suppressions_total", len(listing))
    if not tidy:
        report.skip(".clang-tidy", "no .clang-tidy file in the repository yet")
    if args.list:
        for rel, line, what, reason in sorted(listing, key=lambda x: (x[0], x[1])):
            print(f"{rel}:{line}: {what} -- {reason if reason else 'NO REASON'}")
    unjust = sum(1 for x in listing if x[3] is None)
    summary = (f"{n} files, {len(listing)} suppressions, {unjust} without a reason, "
               f"{report.errors()} error(s)")
    return report.finish(summary, args.json, args.quiet)


if __name__ == "__main__":
    sys.exit(main())
