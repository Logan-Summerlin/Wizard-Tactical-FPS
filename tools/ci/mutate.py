#!/usr/bin/env python3
"""Mutation testing on a copy of the repository (QA principles section 13).

Creates a git worktree of a commit (default HEAD) outside the working tree,
configures a build there, and for each sampled mutant: applies ONE mutation
to the target source file, rebuilds only the test target, runs it, and
classifies the mutant as killed (a test failed or crashed), survived (all
tests passed), timeout (counted as killed) or build-failed (not counted),
then restores the file. The repository's own working tree is never touched:
mutants are applied to committed code in the worktree.

Usage:
    python3 tools/ci/mutate.py --file engine/collision/collision_trace.cpp --target grim_tests_collision \\
        --max 80 --seed 1 --worktree /tmp/grim-mutate-wt
    python3 tools/ci/mutate.py --file game/shared/pmove.cpp --target grim_tests_pmove --lines 100-400 --list
    # re-run chosen mutants with new tests copied from the working tree into the worktree:
    python3 tools/ci/mutate.py --file engine/collision/collision_trace.cpp --target grim_tests_collision \\
        --mutant L120C17-rel-0,L240C9-del-0 --overlay tests/unit/collision/trace_mutation_test.cpp

Options:
  --file PATH          repo-relative source file to mutate (required)
  --target NAME        CMake test target to rebuild and run (required), e.g. grim_tests_collision
  --rev REV            commit to check out in the worktree (default HEAD)
  --worktree DIR       worktree location (default: <tmp>/grim-mutate/<repo-name>); reused when it
                       already is a worktree of this repository at --rev
  --keep-worktree      keep the worktree and its build afterwards (default: removed)
  --preset NAME        CMake configure preset for the worktree build (default dev)
  --cmake-arg ARG      extra configure argument (repeatable), e.g. -DGRIM_USE_SYSTEM_SDL3=OFF
  --keep-werror        keep warnings as errors in the worktree build (default: -DGRIM_WERROR=OFF, so a
                       mutant that only provokes a warning, e.g. an assignment whose deletion leaves a
                       variable unused, is still compiled and tested instead of counted build-failed)
  --overlay PATH       copy this repo-relative file from the working tree into the worktree before
                       building (repeatable): new tests that are not committed yet. Overlaid files
                       are put back to their --rev state when the run ends. Overlaying the --file
                       itself mutates its working-tree version (mutant ids then refer to that text)
  --test-arg ARG       extra argument for the test executable (repeatable; doctest filters such as
                       -tce=*benchmark*). Always passed: --no-intro --abort-after=1
  --seed N             sampling seed (default 1)
  --max N              number of mutants to run (default 80; 0 = all)
  --lines A-B          only mutate lines A..B (1-based, inclusive)
  --operators LIST     comma-separated subset of: rel, arith, logic, const, del, bool (default all)
  --mutant IDS         run exactly these mutant ids (comma-separated, from an earlier report)
  --list               print the sampled mutants and exit (no build)
  -j N                 build jobs (default 3)
  --build-timeout S    per mutant rebuild (default 600)
  --test-timeout S     per test run (default: max(30, 5 x the unmutated run time))
  --out PATH           detailed results JSON (every mutant with diff and output tail;
                       default <worktree>/build/mutate/<file-stem>.json)
  --min-score PCT      fail (exit 1) when the mutation score is below PCT (default: report only)
  --json PATH          tools/ci output-contract report
  -q                   summary line only

Mutation operators (one change per mutant; comments, strings, preprocessor lines, asserts /
logs (GRIM_ASSERT*, assert, static_assert, log_*) and lines containing "// mutate: off"
are never mutated):
  rel    < <= > >= == != : boundary swaps (< <-> <=, > <-> >=), == <-> !=, direction flips (< <-> >,
         <= <-> >=); only operators with spaces around them (templates and -> are not touched)
  arith  binary + <-> -, * <-> /, and the compound forms += <-> -=, *= <-> /=
  logic  && <-> ||, deletion of a unary !
  const  integer literals: 0 <-> 1, n -> n+1, n -> n-1; float literals: x0.5, x2, sign flip
  del    deletion of a simple expression statement on one line: assignment, compound
         assignment, ++/--, or a call whose value is discarded
  bool   return true <-> return false
Mutant ids are "L<line>C<column>-<op>-<k>", stable for a given file content.

Score = (killed + timeout) / (killed + timeout + survived); build-failed mutants are excluded.
Survivors are reported as warnings (file, line, original, mutated, diff, test output tail);
classify each as equivalent (no observable behaviour change) or a test gap, and kill gaps with
new tests (re-run with --mutant ... --overlay <new test file>).

Output: one line per finding "path:line: [check] message", then "mutate: OK (summary)" or
"mutate: FAIL (summary)". Exit status: 0 ok, 1 score below --min-score, 2 usage or
infrastructure error (worktree, configure or unmutated build/test failure).

Python >= 3.10, stdlib only. Needs git, cmake and the toolchain of the preset.
"""
from __future__ import annotations

import argparse
import difflib
import json
import os
import random
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
import time
from dataclasses import dataclass, field
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from check_arch import Report  # noqa: E402  (shared output contract of the tools/ci checks)

TOOL = "mutate"
ROOT = Path(__file__).resolve().parents[2]
EXE = ".exe" if os.name == "nt" else ""
OPERATORS = ("rel", "arith", "logic", "const", "del", "bool")
SKIP_CALLS = ("GRIM_ASSERT", "GRIM_ASSERTF", "GRIM_ASSERT_MSG", "GRIM_VERIFY", "GRIM_UNREACHABLE", "assert",
              "static_assert", "log_trace", "log_debug", "log_info", "log_warn", "log_warning", "log_error",
              "log_fatal", "log_dev", "GRIM_LOG", "GRIM_UNUSED")
DECL_START = re.compile(
    r"^\s*(?:return|if|else|for|while|do|switch|case|default|goto|break|continue|const|constexpr|static|"
    r"auto|using|typedef|template|struct|class|enum|namespace|delete|new|throw|co_\w+)\b")


class InfraError(Exception):
    pass


@dataclass
class Mutant:
    id: str
    op: str
    line: int          # 1-based
    col: int           # 1-based column of the change
    start: int         # 0-based offset in the line
    end: int
    original: str      # replaced text
    replacement: str
    status: str = "pending"
    seconds: float = 0.0
    output_tail: str = ""
    original_line: str = ""
    mutated_line: str = ""
    diff: str = ""
    extra: dict = field(default_factory=dict)


# ---------------------------------------------------------------------------
# Source masking: comments, string / char literals, preprocessor lines and
# assert / log calls become spaces (offsets are preserved).
# ---------------------------------------------------------------------------
def mask_source(text: str) -> str:
    out = list(text)
    i, n = 0, len(text)
    line_start = True
    while i < n:
        c = text[i]
        if line_start:
            j = i
            while j < n and text[j] in " \t":
                j += 1
            if j < n and text[j] == "#":
                # Preprocessor line (with backslash continuations).
                k = j
                while k < n:
                    if text[k] == "\n" and text[k - 1] != "\\":
                        break
                    if text[k] != "\n":
                        out[k] = " "
                    k += 1
                i = k
                line_start = True
                continue
            line_start = False
        if c == "\n":
            line_start = True
            i += 1
            continue
        if text.startswith("//", i):
            while i < n and text[i] != "\n":
                out[i] = " "
                i += 1
            continue
        if text.startswith("/*", i):
            end = text.find("*/", i + 2)
            end = n if end < 0 else end + 2
            for k in range(i, end):
                if text[k] != "\n":
                    out[k] = " "
            i = end
            continue
        m = re.match(r'(?:u8|u|U|L)?R"([^()\\ ]{0,16})\(', text[i:i + 40])
        if m and (i == 0 or not (text[i - 1].isalnum() or text[i - 1] == "_")):
            close = text.find(")" + m.group(1) + '"', i + m.end())
            close = n if close < 0 else close + len(m.group(1)) + 2
            for k in range(i, close):
                if text[k] != "\n":
                    out[k] = " "
            i = close
            continue
        if c in "\"'":
            # A ' between digits is a digit separator (1'000), not a char literal.
            if c == "'" and i > 0 and text[i - 1].isalnum() and i + 1 < n and text[i + 1].isalnum():
                i += 1
                continue
            k = i + 1
            while k < n and text[k] != c and text[k] != "\n":
                k += 2 if text[k] == "\\" else 1
            for q in range(i, min(k + 1, n)):
                if text[q] != "\n":
                    out[q] = " "
            i = k + 1
            continue
        i += 1
    masked = "".join(out)
    # Assert / log calls: blank from the name to the matching ')'.
    rx = re.compile(r"\b(" + "|".join(SKIP_CALLS) + r")\s*\(")
    chars = list(masked)
    for m in rx.finditer(masked):
        depth = 0
        k = m.end() - 1
        while k < len(masked):
            if masked[k] == "(":
                depth += 1
            elif masked[k] == ")":
                depth -= 1
                if depth == 0:
                    break
            k += 1
        for q in range(m.start(), min(k + 1, len(chars))):
            if chars[q] != "\n":
                chars[q] = " "
    return "".join(chars)


# ---------------------------------------------------------------------------
# Mutant generation
# ---------------------------------------------------------------------------
INT_RX = re.compile(r"(?<![\w.])(\d+)([uU]?[lL]{0,2}|[lL]{0,2}[uU]?)(?![\w.'])")
FLOAT_RX = re.compile(r"(?<![\w.])((?:\d+\.\d*|\.\d+)(?:[eE][+-]?\d+)?|\d+[eE][+-]?\d+)([fFlL]?)(?![\w.])")


def fmt_float(v: float) -> str:
    s = repr(v)
    if "e" not in s and "." not in s:
        s += ".0"
    return s


def binary_op_at(mline: str, start: int, end: int) -> bool:
    """Operator token with whitespace on both sides (clang-format style binary operator)."""
    return start > 0 and end < len(mline) and mline[start - 1] in " \t" and mline[end] in " \t"


def generate(lines: list[str], masked_lines: list[str], ops: set[str], line_range) -> list[Mutant]:
    muts: list[Mutant] = []

    def add(op: str, ln: int, s: int, e: int, orig: str, rep: str) -> None:
        k = sum(1 for m in muts if m.line == ln and m.start == s and m.op == op)
        muts.append(Mutant(id=f"L{ln}C{s + 1}-{op}-{k}", op=op, line=ln, col=s + 1, start=s, end=e, original=orig,
                           replacement=rep))

    for idx, (raw, ml) in enumerate(zip(lines, masked_lines)):
        ln = idx + 1
        if line_range and not (line_range[0] <= ln <= line_range[1]):
            continue
        if "mutate: off" in raw or not ml.strip():
            continue
        if "rel" in ops:
            for m in re.finditer(r"<=>|<<=|>>=|<<|>>|->|<=|>=|==|!=|<|>", ml):
                tok = m.group(0)
                if tok in ("<=>", "<<=", ">>=", "<<", ">>", "->"):
                    continue
                if not binary_op_at(ml, m.start(), m.end()):
                    continue
                swaps = {"<": ["<=", ">"], "<=": ["<", ">="], ">": [">=", "<"], ">=": [">", "<="],
                         "==": ["!="], "!=": ["=="]}[tok]
                for r in swaps:
                    add("rel", ln, m.start(), m.end(), tok, r)
        if "arith" in ops:
            for m in re.finditer(r"\+=|-=|\*=|/=|\+\+|--|->|\+|-|\*|/", ml):
                tok = m.group(0)
                if tok in ("++", "--", "->"):
                    continue
                if not binary_op_at(ml, m.start(), m.end()):
                    continue
                r = {"+": "-", "-": "+", "*": "/", "/": "*", "+=": "-=", "-=": "+=", "*=": "/=", "/=": "*="}[tok]
                add("arith", ln, m.start(), m.end(), tok, r)
        if "logic" in ops:
            for m in re.finditer(r"&&|\|\|", ml):
                if binary_op_at(ml, m.start(), m.end()):
                    add("logic", ln, m.start(), m.end(), m.group(0), "||" if m.group(0) == "&&" else "&&")
            for m in re.finditer(r"!(?!=)", ml):
                nxt = ml[m.end():m.end() + 1]
                if nxt and (nxt.isalnum() or nxt in "_(*"):
                    add("logic", ln, m.start(), m.end(), "!", "")
        if "const" in ops:
            float_spans = []
            for m in FLOAT_RX.finditer(ml):
                num, suffix = m.group(1), m.group(2)
                try:
                    v = float(num)
                except ValueError:
                    continue
                float_spans.append((m.start(), m.end()))
                for label, nv in (("x0.5", v * 0.5), ("x2", v * 2.0)):
                    if nv != v:
                        add("const", ln, m.start(), m.end(), m.group(0), fmt_float(nv) + suffix)
                # Sign flip: "-x" -> "x" when preceded by a unary minus, else "x" -> "(-x)".
                pre = ml[:m.start()].rstrip()
                if pre.endswith("-") and not pre.endswith("--") and (len(pre) < 2 or pre[-2] in " (,=?:[{"):
                    s = len(pre) - 1
                    add("const", ln, s, m.end(), ml[s:m.end()], m.group(0))
                elif v != 0.0:
                    add("const", ln, m.start(), m.end(), m.group(0), "(-" + m.group(0) + ")")
            for m in INT_RX.finditer(ml):
                if any(a <= m.start() < b for a, b in float_spans):
                    continue
                if ml[max(0, m.start() - 2):m.start()].lower() == "0x" or ml[m.start():m.start() + 2].lower() == "0x":
                    continue
                num, suffix = m.group(1), m.group(2)
                v = int(num)
                cands = []
                if v == 0:
                    cands.append("1")
                elif v == 1:
                    cands += ["0", "2"]
                else:
                    cands += [str(v + 1), str(v - 1)]
                for r in cands:
                    add("const", ln, m.start(), m.end(), m.group(0), r + suffix)
        if "del" in ops:
            stmt = ml.strip()
            if stmt.endswith(";") and stmt.count(";") == 1 and stmt.count("(") == stmt.count(")") \
                    and stmt.count("{") == 0 and stmt.count("}") == 0 and not DECL_START.match(ml):
                lead = len(ml) - len(ml.lstrip())
                body = stmt[:-1].strip()
                lval = r"(?:\*\s*)?[A-Za-z_]\w*(?:(?:\.|->)[A-Za-z_]\w*|\[[^\]]*\])*"
                is_assign = re.fullmatch(lval + r"\s*(?:[-+*/|&^%]|<<|>>)?=\s*(?!=).+", body) is not None
                is_incdec = re.fullmatch(r"(?:\+\+|--)" + lval + r"|" + lval + r"(?:\+\+|--)", body) is not None
                is_call = re.fullmatch(r"[A-Za-z_][\w:]*(?:(?:\.|->)[A-Za-z_]\w*)*\s*\(.*\)", body) is not None
                if is_assign or is_incdec or is_call:
                    end = lead + len(stmt)
                    add("del", ln, lead, end, raw[lead:end], ";")
        if "bool" in ops:
            for m in re.finditer(r"\breturn\s+(true|false)\s*;", ml):
                s, e = m.start(1), m.end(1)
                add("bool", ln, s, e, m.group(1), "false" if m.group(1) == "true" else "true")
    return muts


def apply_mutant(lines: list[str], m: Mutant) -> list[str]:
    out = list(lines)
    src = out[m.line - 1]
    out[m.line - 1] = src[:m.start] + m.replacement + src[m.end:]
    return out


# ---------------------------------------------------------------------------
# Worktree / build helpers
# ---------------------------------------------------------------------------
def run(cmd: list[str], cwd: Path | None = None, timeout: float | None = None, env=None) -> tuple[int, str, float]:
    t0 = time.monotonic()
    try:
        p = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True, timeout=timeout, env=env,
                           errors="replace")
        return p.returncode, p.stdout + p.stderr, time.monotonic() - t0
    except subprocess.TimeoutExpired as ex:
        out = (ex.stdout or b"")
        if isinstance(out, bytes):
            out = out.decode(errors="replace")
        return -999, out + f"\n[timeout after {timeout} s]", time.monotonic() - t0


def git(*args: str, cwd: Path | None = None, check: bool = True) -> str:
    # cwd defaults to ROOT at call time (tests point ROOT at a throwaway repository).
    code, out, _ = run(["git", *args], cwd=cwd if cwd is not None else ROOT)
    if check and code != 0:
        raise InfraError(f"git {' '.join(args)} failed: {out.strip()[-500:]}")
    return out.strip()


def ensure_worktree(wt: Path, rev: str) -> bool:
    """Creates (or validates for reuse) a detached worktree at rev. Returns True if newly created."""
    sha = git("rev-parse", "--verify", rev + "^{commit}")
    if wt.exists():
        listing = git("worktree", "list", "--porcelain")
        registered = any(line == f"worktree {wt.resolve().as_posix()}" or line == f"worktree {wt.resolve()}"
                         for line in listing.splitlines())
        if not registered:
            raise InfraError(f"{wt} exists but is not a git worktree of this repository; choose another --worktree")
        head = git("rev-parse", "HEAD", cwd=wt)
        if head != sha:
            raise InfraError(f"worktree {wt} is at {head[:12]}, not {rev} ({sha[:12]}); remove it "
                             f"(git worktree remove --force {wt}) or pick another --worktree")
        return False
    wt.parent.mkdir(parents=True, exist_ok=True)
    git("worktree", "add", "--detach", str(wt), sha)
    return True


def repo_rel(path: str) -> str:
    """Repo-relative path with forward slashes and no leading "./"."""
    p = path.replace("\\", "/")
    while p.startswith("./"):
        p = p[2:]
    return p


def committed_bytes(rev: str, rel: str) -> bytes | None:
    """The content of repo-relative `rel` at `rev`, or None when the commit has no such file."""
    shown = subprocess.run(["git", "show", f"{rev}:{rel}"], cwd=ROOT, capture_output=True)
    return shown.stdout if shown.returncode == 0 else None


def remove_worktree(wt: Path) -> None:
    run(["git", "worktree", "remove", "--force", str(wt)], cwd=ROOT)


def tail(text: str, n: int = 25) -> str:
    return "\n".join(text.strip().splitlines()[-n:])


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0],
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--file", required=True)
    ap.add_argument("--target", required=True)
    ap.add_argument("--rev", default="HEAD")
    ap.add_argument("--worktree", default=None)
    ap.add_argument("--keep-worktree", action="store_true")
    ap.add_argument("--preset", default="dev")
    ap.add_argument("--cmake-arg", action="append", default=[])
    ap.add_argument("--keep-werror", action="store_true")
    ap.add_argument("--overlay", action="append", default=[])
    ap.add_argument("--test-arg", action="append", default=[])
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--max", type=int, default=80)
    ap.add_argument("--lines", default=None)
    ap.add_argument("--operators", default=",".join(OPERATORS))
    ap.add_argument("--mutant", default=None)
    ap.add_argument("--list", action="store_true")
    ap.add_argument("-j", "--jobs", type=int, default=3)
    ap.add_argument("--build-timeout", type=float, default=600.0)
    ap.add_argument("--test-timeout", type=float, default=None)
    ap.add_argument("--out", default=None)
    ap.add_argument("--min-score", type=float, default=None)
    ap.add_argument("--json", default=None)
    ap.add_argument("-q", "--quiet", action="store_true")
    try:
        args = ap.parse_args(argv)
    except SystemExit as ex:
        return 0 if ex.code == 0 else 2

    rep = Report(TOOL)
    rel = repo_rel(args.file)
    subsystem = "/".join(rel.split("/")[:2])

    def infra(msg: str, actual: str | None = None) -> int:
        rep.add("mutate-infra", msg, file=rel, severity="error", subsystem=subsystem, actual=actual)
        if actual and not args.quiet:
            print(actual, file=sys.stderr)
        rep.finish(f"infrastructure error: {msg}", args.json, args.quiet)
        return 2

    ops = {o.strip() for o in args.operators.split(",") if o.strip()}
    if not ops <= set(OPERATORS):
        return infra(f"unknown operator(s): {sorted(ops - set(OPERATORS))}; choose from {', '.join(OPERATORS)}")
    line_range = None
    if args.lines:
        m = re.fullmatch(r"(\d+)-(\d+)", args.lines)
        if not m:
            return infra("--lines must be A-B")
        line_range = (int(m.group(1)), int(m.group(2)))

    overlays = [repo_rel(ov) for ov in args.overlay]
    if rel in overlays:
        # The working-tree version of the file is mutated (e.g. with a fix that is not committed yet).
        if not (ROOT / rel).is_file():
            return infra(f"--overlay {rel}: no such file in the working tree")
        source = (ROOT / rel).read_bytes().decode("utf-8", errors="replace")
    else:
        # The file as committed at --rev (what the worktree will contain), byte-exact.
        shown = subprocess.run(["git", "show", f"{args.rev}:{rel}"], cwd=ROOT, capture_output=True)
        if shown.returncode != 0:
            return infra(f"{rel} is not in {args.rev}: {shown.stderr.decode(errors='replace').strip()}")
        source = shown.stdout.decode("utf-8", errors="replace")
    lines = source.split("\n")
    masked_lines = mask_source(source).split("\n")
    all_muts = generate(lines, masked_lines, ops, line_range)
    rep.count("candidates", len(all_muts))
    if args.mutant:
        wanted = [x.strip() for x in args.mutant.split(",") if x.strip()]
        by_id = {m.id: m for m in all_muts}
        missing = [w for w in wanted if w not in by_id]
        if missing:
            return infra(f"unknown mutant id(s) {missing} for {rel} at {args.rev}")
        muts = [by_id[w] for w in wanted]
    else:
        rng = random.Random(args.seed)
        muts = list(all_muts)
        rng.shuffle(muts)
        if args.max > 0:
            muts = muts[:args.max]
        muts.sort(key=lambda m: (m.line, m.col, m.id))
    for m in muts:
        m.original_line = lines[m.line - 1]
        m.mutated_line = apply_mutant(lines, m)[m.line - 1]
        m.diff = "".join(difflib.unified_diff([m.original_line + "\n"], [m.mutated_line + "\n"],
                                              f"a/{rel}", f"b/{rel}", lineterm="\n", n=0))
    if args.list:
        try:
            for m in muts:
                print(f"{rel}:{m.line}: [{m.op}] {m.id}: `{m.original}` -> `{m.replacement}`    | "
                      f"{m.mutated_line.strip()}")
            print(f"mutate: OK ({len(muts)} of {len(all_muts)} candidate mutants listed; nothing run)")
        except BrokenPipeError:
            pass
        return 0
    if not muts:
        return infra("no mutants were generated (check --lines / --operators)")

    wt = Path(args.worktree) if args.worktree else Path(tempfile.gettempdir()) / "grim-mutate" / ROOT.name
    wt = wt.resolve()
    if wt.is_relative_to(ROOT) and not wt.is_relative_to(ROOT / "build"):
        return infra("--worktree must not be inside the working tree (except under build/)")
    created = False
    target_path = wt / rel
    build_dir = wt / "build" / "mutate"
    replaced: list[tuple[Path, bytes | None]] = []  # overlaid files and their previous content
    try:
        created = ensure_worktree(wt, args.rev)
        for ov in overlays:
            src = ROOT / ov
            if not src.is_file():
                raise InfraError(f"--overlay {ov}: no such file in the working tree")
            dst = wt / ov
            replaced.append((dst, committed_bytes(args.rev, ov)))
            dst.parent.mkdir(parents=True, exist_ok=True)
            # copyfile, not copy2: the copy must get a fresh mtime, or the build (which compares
            # mtimes) keeps objects compiled from the older worktree version.
            shutil.copyfile(src, dst)
            rep.count("overlays", 1)
        target_path.write_text(source, encoding="utf-8")  # pristine copy (in case an earlier run was killed)

        # Configure every run (cheap when the cache exists) so changed arguments apply.
        cmake_args = ([] if args.keep_werror else ["-DGRIM_WERROR=OFF"]) + args.cmake_arg
        code, out, _ = run(["cmake", "--preset", args.preset, "-B", str(build_dir), *cmake_args], cwd=wt,
                           timeout=900)
        if code != 0:
            raise InfraError(f"configure (preset {args.preset}) failed in the worktree") from \
                RuntimeError(tail(out))
        build_cmd = ["cmake", "--build", str(build_dir), "-j", str(args.jobs), "--target", args.target]
        code, out, secs = run(build_cmd, cwd=wt, timeout=max(args.build_timeout, 3600))
        if code != 0:
            return infra(f"the unmutated {args.target} does not build in the worktree", tail(out, 40))
        exe = build_dir / "bin" / (args.target + EXE)
        if not exe.is_file():
            return infra(f"{exe} not found after building {args.target}")
        test_cmd = [str(exe), "--no-intro", "--abort-after=1", *args.test_arg]
        code, out, base_secs = run(test_cmd, cwd=wt, timeout=3600)
        if code != 0:
            return infra(f"the unmutated {args.target} fails ({code}); fix the tests first", tail(out, 40))
        test_timeout = args.test_timeout or max(30.0, 5.0 * base_secs)
        rep.count("baseline_test_ms", int(base_secs * 1000))

        mtime_ns = time.time_ns()
        for i, m in enumerate(muts, 1):
            mutated = "\n".join(apply_mutant(lines, m))
            target_path.write_text(mutated, encoding="utf-8")
            mtime_ns = max(mtime_ns + 1_000_000, time.time_ns())
            os.utime(target_path, ns=(mtime_ns, mtime_ns))
            t0 = time.monotonic()
            code, out, _ = run(build_cmd, cwd=wt, timeout=args.build_timeout)
            if code == -999:
                m.status, m.output_tail = "build-timeout", tail(out)
            elif code != 0:
                m.status, m.output_tail = "build-failed", tail(
                    "\n".join(ln for ln in out.splitlines() if "error" in ln.lower()) or out, 8)
            else:
                code, out, _ = run(test_cmd, cwd=wt, timeout=test_timeout)
                m.output_tail = tail(out)
                if code == -999:
                    m.status = "timeout"
                elif code == 0:
                    m.status = "survived"
                else:
                    m.status = "killed"
                    m.extra["exit_code"] = code
            m.seconds = round(time.monotonic() - t0, 2)
            if not args.quiet:
                print(f"[{i}/{len(muts)}] {m.id} {m.status} ({m.seconds:.1f} s): {m.mutated_line.strip()[:100]}",
                      file=sys.stderr, flush=True)
    except InfraError as ex:
        cause = ex.__cause__
        return infra(str(ex), str(cause) if cause else None)
    except KeyboardInterrupt:
        return infra("interrupted")
    finally:
        if target_path.parent.is_dir():
            target_path.write_text(source, encoding="utf-8")
        # Put overlaid files back to their --rev state, so that the next run in a kept worktree
        # starts from the commit (an earlier run's overlays must not leak into it).
        for dst, original in reversed(replaced):
            if not dst.parent.is_dir():
                continue
            if original is None:
                dst.unlink(missing_ok=True)
            else:
                dst.write_bytes(original)
        if created and not args.keep_worktree:
            remove_worktree(wt)
        elif not args.keep_worktree and wt.exists() and not args.worktree:
            remove_worktree(wt)

    counts = {s: sum(1 for m in muts if m.status == s) for s in
              ("killed", "survived", "timeout", "build-failed", "build-timeout")}
    detected = counts["killed"] + counts["timeout"]
    scored = detected + counts["survived"]
    score = 100.0 * detected / scored if scored else 0.0
    for k, v in counts.items():
        rep.count(k.replace("-", "_"), v)
    rep.count("mutants", len(muts))
    rep.count("score_pct", int(round(score)))
    for op in OPERATORS:
        n = [m for m in muts if m.op == op]
        if n:
            rep.count(f"{op}.mutants", len(n))
            rep.count(f"{op}.survived", sum(1 for m in n if m.status == "survived"))

    for m in muts:
        if m.status != "survived":
            continue
        repro = (f"python3 tools/ci/mutate.py --file {rel} --target {args.target} --rev {args.rev} --mutant {m.id}"
                 + "".join(f" --test-arg {shlex.quote(a)}" for a in args.test_arg))
        rep.add("mutant-survived", f"[{m.op}] `{m.original}` -> `{m.replacement}`: every test passed ({m.id})",
                file=rel, line=m.line, severity="warning", subsystem=subsystem,
                expected=f"a test of {args.target} fails", actual=m.diff + "--- test output tail ---\n" + m.output_tail,
                repro=repro)
    if args.min_score is not None and score < args.min_score:
        rep.add("mutation-score", f"mutation score {score:.1f}% is below --min-score {args.min_score:.1f}%",
                file=rel, severity="error", subsystem=subsystem, expected=f">= {args.min_score}%",
                actual=f"{score:.1f}%")

    out_path = Path(args.out) if args.out else build_dir / f"{Path(rel).stem}.json"
    if args.out or (args.keep_worktree or args.worktree):
        out_path.parent.mkdir(parents=True, exist_ok=True)
        out_path.write_text(json.dumps({
            "file": rel, "target": args.target, "rev": git("rev-parse", args.rev), "seed": args.seed,
            "max": args.max, "operators": sorted(ops), "lines": args.lines, "candidates": len(all_muts),
            "score_pct": round(score, 2), "counts": counts, "test_args": args.test_arg, "overlays": overlays,
            "source": "working tree" if rel in overlays else args.rev,
            "mutants": [{"id": m.id, "op": m.op, "line": m.line, "col": m.col, "original": m.original,
                         "mutated": m.replacement, "status": m.status, "seconds": m.seconds,
                         "original_line": m.original_line, "mutated_line": m.mutated_line, "diff": m.diff,
                         "output_tail": m.output_tail, **m.extra} for m in muts],
        }, indent=1) + "\n", encoding="utf-8")
    summary = (f"{rel} vs {args.target}: score {score:.1f}% ({detected}/{scored}: {counts['killed']} killed, "
               f"{counts['timeout']} timeout, {counts['survived']} survived; {counts['build-failed']} build-failed "
               f"excluded) of {len(muts)} mutants from {len(all_muts)} candidates, seed {args.seed}")
    return rep.finish(summary, args.json, args.quiet)


if __name__ == "__main__":
    sys.exit(main())
