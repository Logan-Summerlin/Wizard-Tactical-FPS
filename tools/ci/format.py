#!/usr/bin/env python3
"""clang-format check / fix for first-party C and C++ code (QA principles section 4).

Formats with the repository's .clang-format, pinned to clang-format 18 (other
major versions format differently, so they are refused with exit status 2).
First-party files: *.c *.cc *.cpp *.cxx *.h *.hh *.hpp *.inl under engine/,
game/, apps/, examples/, tools/, tests/ and editor/, never third_party/, build/,
engine/render/shaders_gen/ (generated) or tools/bin/ (fetched tools).

Usage:
  python3 tools/ci/format.py [--check]                 # default: check every first-party file
  python3 tools/ci/format.py --fix                     # rewrite files in place
  python3 tools/ci/format.py --changed [--base REF]    # only files changed vs REF (and untracked files)
  python3 tools/ci/format.py engine/core game/shared/pmove.cpp   # files or directories
  options: [--clang-format PATH] [--diff] [-j N] [--json PATH] [--quiet]

  --changed   files changed between the merge base of REF and HEAD and the
              working tree (committed, staged and unstaged), plus untracked
              first-party files. REF defaults to origin/main; if that does not
              exist, HEAD~1.
  --diff      print a unified diff per file that needs formatting (check mode).
  --clang-format  the binary; default: clang-format-18 on PATH, else
              clang-format; the environment variable CLANG_FORMAT overrides.

Output: one line per file needing formatting,
  "path:line: [clang-format] N line(s) differ from clang-format 18 output"
(line = first differing line), then "format: OK (...)" or "format: FAIL (...)".
With --fix every rewritten file is listed and the run is OK unless
clang-format failed. --json PATH writes {"tool", "ok", "summary",
"duration_s", "counts", "findings", "skipped"}. Exit status: 0 ok,
1 files need formatting (or clang-format failed on a file), 2 usage or
infrastructure error (clang-format missing or not version 18, git failure).

Line endings: files are compared with \\r\\n normalised to \\n, so a CRLF
checkout (git core.autocrlf on Windows) is not reported; --fix writes LF.

Requires Python >= 3.10; stdlib only.
"""
from __future__ import annotations

import argparse
import concurrent.futures as cf
import difflib
import json
import os
import re
import shutil
import subprocess
import sys
import time
from dataclasses import dataclass, field
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
TOOL = "format"
REQUIRED_MAJOR = 18
SOURCE_DIRS = ("engine", "game", "apps", "examples", "tools", "tests", "editor")
EXTENSIONS = (".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".inl")
# Repo-relative prefixes (forward slashes) that are never formatted.
EXCLUDED_PREFIXES = ("third_party/", "build/", "engine/render/shaders_gen/", "tools/bin/")


class InfraError(Exception):
    """Tool or environment problem: exit status 2."""


@dataclass
class Report:
    tool: str
    findings: list[dict] = field(default_factory=list)
    skipped: list[dict] = field(default_factory=list)
    counts: dict[str, int] = field(default_factory=dict)

    def add(self, severity: str, file: str | None, line: int | None, check: str, message: str,
            expected: str | None = None, actual: str | None = None, repro: str | None = None) -> None:
        self.findings.append({
            "severity": severity, "subsystem": subsystem_of(file), "file": file, "line": line,
            "check": check, "message": message, "expected": expected, "actual": actual, "repro": repro,
        })


def subsystem_of(rel: str | None) -> str:
    """'engine/core/log.cpp' -> 'engine/core', 'tests/unit/core/x.cpp' -> 'tests/unit/core'."""
    if not rel:
        return "tools/ci"
    parts = rel.split("/")
    depth = 3 if parts[0] == "tests" and len(parts) > 3 else 2
    return "/".join(parts[:min(depth, len(parts) - 1)]) or parts[0]


def rel_path(p: Path | str, root: Path = ROOT) -> str:
    """Repo-relative path with forward slashes ('' if outside the repo)."""
    path = Path(p)
    if not path.is_absolute():
        path = Path.cwd() / path
    try:
        return path.resolve().relative_to(root.resolve()).as_posix()
    except ValueError:
        return ""


def is_first_party(rel: str) -> bool:
    if not rel or not rel.endswith(EXTENSIONS):
        return False
    if rel.startswith(EXCLUDED_PREFIXES) or "/shaders_gen/" in rel:
        return False
    return rel.split("/", 1)[0] in SOURCE_DIRS


def parse_major_version(text: str) -> int | None:
    """'Ubuntu clang-format version 18.1.3 (1ubuntu1)' -> 18."""
    m = re.search(r"version\s+(\d+)\.(\d+)", text)
    return int(m.group(1)) if m else None


def find_clang_format(explicit: str | None) -> str:
    candidates = [explicit] if explicit else [os.environ.get("CLANG_FORMAT"), "clang-format-18", "clang-format"]
    for c in candidates:
        if not c:
            continue
        found = shutil.which(c) or (c if Path(c).is_file() else None)
        if found:
            return found
        if explicit:
            break
    raise InfraError(f"clang-format not found ({explicit or 'clang-format-18 / clang-format'}); "
                     f"install LLVM {REQUIRED_MAJOR} or pass --clang-format PATH")


def check_version(binary: str, run=subprocess.run) -> int:
    try:
        proc = run([binary, "--version"], capture_output=True, text=True)
    except OSError as e:
        raise InfraError(f"cannot run {binary}: {e}") from e
    major = parse_major_version(proc.stdout + proc.stderr)
    if major is None:
        raise InfraError(f"cannot parse the version of {binary}: {(proc.stdout + proc.stderr).strip()!r}")
    if major != REQUIRED_MAJOR:
        raise InfraError(f"{binary} is clang-format {major}; the repository pins clang-format {REQUIRED_MAJOR} "
                         f"(other versions format differently). Pass --clang-format PATH to a version {REQUIRED_MAJOR} binary")
    return major


def walk_sources(base: Path, root: Path = ROOT) -> list[str]:
    out: list[str] = []
    if base.is_file():
        rel = rel_path(base, root)
        return [rel] if is_first_party(rel) else []
    for dirpath, dirnames, filenames in os.walk(base):
        rel_dir = rel_path(dirpath, root)
        if rel_dir and (rel_dir + "/").startswith(EXCLUDED_PREFIXES) or "shaders_gen" in Path(dirpath).parts:
            dirnames[:] = []
            continue
        dirnames.sort()
        for name in sorted(filenames):
            rel = rel_path(Path(dirpath) / name, root)
            if is_first_party(rel):
                out.append(rel)
    return out


def all_sources(root: Path = ROOT) -> list[str]:
    out: list[str] = []
    for d in SOURCE_DIRS:
        if (root / d).is_dir():
            out += walk_sources(root / d, root)
    return out


def git_lines(args: list[str], root: Path = ROOT, run=subprocess.run) -> list[str]:
    try:
        proc = run(["git", *args], cwd=root, capture_output=True, text=True)
    except OSError as e:
        raise InfraError(f"cannot run git: {e}") from e
    if proc.returncode != 0:
        raise InfraError(f"git {' '.join(args)} failed: {proc.stderr.strip()}")
    return [ln for ln in proc.stdout.splitlines() if ln.strip()]


def ref_exists(ref: str, root: Path = ROOT, run=subprocess.run) -> bool:
    try:
        proc = run(["git", "rev-parse", "--verify", "--quiet", ref + "^{commit}"], cwd=root,
                   capture_output=True, text=True)
    except OSError:
        return False
    return proc.returncode == 0


def resolve_base(base: str | None, root: Path = ROOT, run=subprocess.run) -> str:
    """--base REF, else origin/main, else HEAD~1."""
    if base:
        if not ref_exists(base, root, run):
            raise InfraError(f"--base {base}: no such commit")
        return base
    for ref in ("origin/main", "HEAD~1"):
        if ref_exists(ref, root, run):
            return ref
    raise InfraError("--changed: neither origin/main nor HEAD~1 exists; pass --base REF")


def changed_files(base: str | None, root: Path = ROOT, run=subprocess.run) -> tuple[str, list[str]]:
    """First-party files changed vs the merge base of REF and HEAD, plus untracked ones."""
    ref = resolve_base(base, root, run)
    try:
        merge_base = git_lines(["merge-base", ref, "HEAD"], root, run)[0]
    except (InfraError, IndexError):
        merge_base = ref
    names = git_lines(["diff", "--name-only", "--diff-filter=ACMRT", merge_base], root, run)
    names += git_lines(["ls-files", "--others", "--exclude-standard"], root, run)
    seen: set[str] = set()
    out: list[str] = []
    for n in names:
        n = n.replace("\\", "/")
        if n not in seen and is_first_party(n) and (root / n).is_file():
            seen.add(n)
            out.append(n)
    return ref, sorted(out)


def normalise(text: str) -> str:
    return text.replace("\r\n", "\n")


def diff_stats(original: str, formatted: str) -> tuple[int, int | None, str | None, str | None]:
    """(changed line count, first differing original line (1-based), first original
    line of that hunk, first formatted line of that hunk). Changed lines = lines
    removed + lines added, like git's numstat."""
    a = normalise(original).split("\n")
    b = normalise(formatted).split("\n")
    changed = 0
    first: int | None = None
    actual = expected = None
    for tag, i1, i2, j1, j2 in difflib.SequenceMatcher(None, a, b, autojunk=False).get_opcodes():
        if tag == "equal":
            continue
        changed += (i2 - i1) + (j2 - j1)
        if first is None:
            first = min(i1 + 1, max(len(a), 1))
            actual = a[i1] if i1 < i2 else ""
            expected = b[j1] if j1 < j2 else ""
    return changed, first, actual, expected


def run_clang_format(binary: str, rel: str, root: Path = ROOT, run=subprocess.run) -> tuple[int, str, str]:
    proc = run([binary, "--style=file", "--fallback-style=none", rel], cwd=root, capture_output=True,
               text=True, encoding="utf-8", errors="surrogateescape")
    return proc.returncode, proc.stdout, proc.stderr


def process(binary: str, rel: str, fix: bool, root: Path = ROOT, run=subprocess.run) -> dict:
    path = root / rel
    try:
        original = path.read_bytes().decode("utf-8", errors="surrogateescape")
    except OSError as e:
        return {"file": rel, "error": f"cannot read: {e}"}
    rc, out, err = run_clang_format(binary, rel, root, run)
    if rc != 0:
        return {"file": rel, "error": (err.strip() or f"clang-format exit status {rc}")[:500]}
    changed, first, actual, expected = diff_stats(original, out)
    result = {"file": rel, "changed": changed, "line": first, "actual": actual, "expected": expected,
              "formatted": out if changed else None, "original": original if changed else None}
    if fix and changed:
        try:
            path.write_bytes(out.encode("utf-8", errors="surrogateescape"))
        except OSError as e:
            result["error"] = f"cannot write: {e}"
    return result


def parse_args(argv: list[str] | None) -> argparse.Namespace:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    mode = ap.add_mutually_exclusive_group()
    mode.add_argument("--check", action="store_true", help="report files that need formatting (default)")
    mode.add_argument("--fix", action="store_true", help="rewrite files in place")
    ap.add_argument("--changed", action="store_true", help="only files changed vs --base (and untracked files)")
    ap.add_argument("--base", metavar="REF", help="git ref for --changed (default origin/main, else HEAD~1)")
    ap.add_argument("--clang-format", dest="clang_format", metavar="PATH", help="clang-format binary (must be 18)")
    ap.add_argument("--diff", action="store_true", help="print a unified diff per file (check mode)")
    ap.add_argument("-j", "--jobs", type=int, default=os.cpu_count() or 2, help="parallel clang-format processes")
    ap.add_argument("--json", metavar="PATH", help="write the machine-readable report here")
    ap.add_argument("--quiet", action="store_true", help="print only findings and the summary line")
    ap.add_argument("paths", nargs="*", help="files or directories (default: every first-party file)")
    args = ap.parse_args(argv)
    if args.base and not args.changed:
        ap.error("--base needs --changed")
    if args.changed and args.paths:
        ap.error("--changed and explicit paths are mutually exclusive")
    if args.jobs < 1:
        ap.error("-j must be >= 1")
    return args


def select_files(args: argparse.Namespace, report: Report, root: Path = ROOT, run=subprocess.run) -> tuple[list[str], str]:
    if args.changed:
        ref, files = changed_files(args.base, root, run)
        return files, f"changed vs {ref}"
    if not args.paths:
        return all_sources(root), "all first-party files"
    files: list[str] = []
    for p in args.paths:
        path = Path(p) if Path(p).is_absolute() else Path.cwd() / p
        rel = rel_path(path, root)
        if not path.exists():
            raise InfraError(f"{p}: no such file or directory")
        if not rel:
            report.skipped.append({"what": p, "reason": "outside the repository"})
            continue
        found = walk_sources(path, root)
        if not found:
            report.skipped.append({"what": rel, "reason": "not a first-party C/C++ source (or excluded: "
                                   "third_party, build, shaders_gen, tools/bin)"})
        files += [f for f in found if f not in files]
    if not files:
        raise InfraError("no first-party C/C++ files in the given paths (" +
                         "; ".join(f"{s['what']}: {s['reason']}" for s in report.skipped) + ")")
    return files, f"{len(args.paths)} path argument(s)"


def write_json(path: str, report: Report, ok: bool, summary: str, duration: float) -> None:
    data = {"tool": report.tool, "ok": ok, "summary": summary, "duration_s": round(duration, 3),
            "counts": report.counts, "findings": report.findings, "skipped": report.skipped}
    Path(path).parent.mkdir(parents=True, exist_ok=True)
    Path(path).write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")


def main(argv: list[str] | None = None, run=subprocess.run) -> int:
    t0 = time.monotonic()
    args = parse_args(argv)
    report = Report(TOOL)
    try:
        binary = find_clang_format(args.clang_format)
        check_version(binary, run)
        if not (ROOT / ".clang-format").is_file():
            raise InfraError(f"{ROOT / '.clang-format'} is missing")
        files, scope = select_files(args, report, ROOT, run)
    except InfraError as e:
        summary = str(e)
        print(f"{TOOL}: FAIL ({summary})")
        if args.json:
            report.add("error", None, None, "infrastructure", summary)
            write_json(args.json, report, False, summary, time.monotonic() - t0)
        return 2

    with cf.ThreadPoolExecutor(max_workers=args.jobs) as ex:
        results = list(ex.map(lambda f: process(binary, f, args.fix, ROOT, run), files))

    need = changed_lines = errors = 0
    for r in sorted(results, key=lambda r: r["file"]):
        rel = r["file"]
        if "error" in r:
            errors += 1
            report.add("error", rel, None, "clang-format", f"clang-format failed: {r['error']}",
                       repro=f"{Path(binary).name} --style=file {rel}")
            print(f"{rel}:1: [clang-format] clang-format failed: {r['error'].splitlines()[0] if r['error'] else ''}")
            continue
        if not r["changed"]:
            continue
        need += 1
        changed_lines += r["changed"]
        if args.fix:
            msg = f"reformatted ({r['changed']} line(s) changed)"
            report.add("info", rel, r["line"], "clang-format", msg, repro=f"git diff -- {rel}")
        else:
            msg = f"{r['changed']} line(s) differ from clang-format {REQUIRED_MAJOR} output"
            report.add("error", rel, r["line"], "clang-format", msg, expected=r["expected"], actual=r["actual"],
                       repro=f"python3 tools/ci/format.py --diff {rel}")
        print(f"{rel}:{r['line']}: [clang-format] {msg}")
        if args.diff and not args.fix:
            sys.stdout.writelines(difflib.unified_diff(
                normalise(r["original"]).splitlines(keepends=True), normalise(r["formatted"]).splitlines(keepends=True),
                fromfile=f"a/{rel}", tofile=f"b/{rel}"))

    report.counts = {"files_checked": len(files), "files_need_format" if not args.fix else "files_reformatted": need,
                     "lines_changed": changed_lines, "errors": errors}
    if args.fix:
        ok = errors == 0
        summary = f"{len(files)} files ({scope}), {need} reformatted, {changed_lines} lines changed"
    else:
        ok = need == 0 and errors == 0
        summary = (f"{len(files)} files ({scope}), {need} need formatting, {changed_lines} lines differ"
                   if need else f"{len(files)} files ({scope}) formatted")
    if errors:
        summary += f", clang-format failed on {errors}"
    if report.skipped:
        summary += f", skipped {len(report.skipped)}: " + ", ".join(s["what"] for s in report.skipped)
    print(f"{TOOL}: {'OK' if ok else 'FAIL'} ({summary})")
    if args.json:
        write_json(args.json, report, ok, summary, time.monotonic() - t0)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
