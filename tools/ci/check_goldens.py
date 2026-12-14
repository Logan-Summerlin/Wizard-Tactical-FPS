#!/usr/bin/env python3
"""Change control for approved outputs and quality gates (QA principles
section 13; ADR-0012 "goldens change only with a sign-off").

Every commit in the checked range that touches a protected path must carry
the matching trailer in its commit message (git trailer block, i.e. the last
paragraph, next to Co-Authored-By and friends), with a reason of at least 8
characters:

  Golden-Update: <reason>     approved outputs: tests/golden/**,
                              tests/bench/baselines/**
  QA-Gate-Change: <reason>    gate configuration: .clang-tidy files, .clang-format,
                              tools/ci/*.supp, tools/ci/arch_rules.json,
                              cmake/GrimCompilerFlags.cmake, tools/ci/check_*.py,
                              and deletions under tests/fuzz/regressions/**

Example commit message:

    Pmove: step-up keeps horizontal speed

    Golden-Update: step-up now keeps speed (design sign-off in #123), 3 streams re-recorded
    Co-Authored-By: ...

Commits that predate the tool are exempt: commits reachable from --since REF
(default: GATE_SINCE below, the last commit before this tool was introduced)
are skipped.

Usage:
    python3 tools/ci/check_goldens.py --base REF --head REF   # CI: push before/after, PR base/head
    python3 tools/ci/check_goldens.py                          # HEAD against its merge-base with origin/main
    python3 tools/ci/check_goldens.py --commit SHA             # one commit
    python3 tools/ci/check_goldens.py --staged --message-file .git/COMMIT_EDITMSG   # commit-msg hook
    python3 tools/ci/check_goldens.py --list-protected
    options: --since REF (exemption boundary; "" = none), --fallback-ref REF (default origin/main),
             --json PATH, --root DIR, -q

An all-zero or unknown --base (new branch, force push, shallow clone) falls back
to the merge-base of --head with --fallback-ref if that ref exists, else to the
head commit alone; the fallback is reported under "skipped" and in the summary.
CI needs the history of the range: check out with fetch-depth 0 (or deep enough).

Output: one line per finding "path:line: [check] message", then
"check_goldens: OK (...)" / "FAIL (...)". Exit code 0 = ok, 1 = findings,
2 = usage / git error.
"""
from __future__ import annotations

import argparse
import re
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from check_arch import Report, path_matches  # noqa: E402  (shared output contract and globs)

TOOL = "check_goldens"
DEFAULT_ROOT = Path(__file__).resolve().parents[2]

# Exemption boundary: commits reachable from GATE_SINCE (itself included) are
# exempt; "" = no exemption. 9a80d5a is the last commit before the QA gates; the
# history up to it has no trailers. The commit that introduced this tool is itself
# checked (it carries the Golden-Update and QA-Gate-Change trailers). Moving this
# line is a gate change and needs a QA-Gate-Change trailer.
GATE_SINCE = "9a80d5aa0692b28fbd6eec1bdeb081c4a5c3eec8"

GOLDEN = "Golden-Update"
GATE = "QA-Gate-Change"

# (glob, trailer, change kinds that need it: "any" or a set of git status letters)
PROTECTED = [
    ("tests/golden/**", GOLDEN, "any"),
    ("tests/bench/baselines/**", GOLDEN, "any"),
    ("**/.clang-tidy", GATE, "any"),       # "**/" also matches the repository root
    ("**/.clang-format", GATE, "any"),
    ("tools/ci/*.supp", GATE, "any"),
    ("tools/ci/arch_rules.json", GATE, "any"),
    ("cmake/GrimCompilerFlags.cmake", GATE, "any"),
    ("tools/ci/check_*.py", GATE, "any"),
    ("tests/fuzz/regressions/**", GATE, {"D"}),
]
MIN_REASON = 8
PLACEHOLDERS = {"todo", "fixme", "tbd", "n/a", "na", "none", "reason", "xxx", "yes", "ok", "update"}
ZERO = re.compile(r"^0+$")
STATUS_WORD = {"A": "adds", "M": "modifies", "D": "deletes", "T": "changes the type of", "C": "copies to",
               "R": "renames"}


class GitError(Exception):
    pass


class Git:
    def __init__(self, root: Path):
        self.root = root

    def run(self, *args: str, input_text: str | None = None, check: bool = True) -> str:
        p = subprocess.run(["git", "-C", str(self.root), *args], input=input_text, capture_output=True,
                           text=True, encoding="utf-8", errors="replace")
        if check and p.returncode != 0:
            raise GitError(f"git {' '.join(args)}: {p.stderr.strip() or 'exit ' + str(p.returncode)}")
        return p.stdout

    def commit(self, ref: str) -> str | None:
        p = subprocess.run(["git", "-C", str(self.root), "rev-parse", "--verify", "--quiet", ref + "^{commit}"],
                           capture_output=True, text=True)
        return p.stdout.strip() if p.returncode == 0 and p.stdout.strip() else None

    def is_ancestor(self, a: str, b: str) -> bool:
        p = subprocess.run(["git", "-C", str(self.root), "merge-base", "--is-ancestor", a, b],
                           capture_output=True, text=True)
        return p.returncode == 0


def reason_ok(text: str | None) -> bool:
    if not text:
        return False
    t = text.strip()
    return len(t) >= MIN_REASON and t.lower().strip(".!") not in PLACEHOLDERS


def parse_trailers(block: str) -> dict[str, list[str]]:
    """'Key: value' lines (git's own trailer parsing output) -> {key.lower(): [values]}."""
    out: dict[str, list[str]] = {}
    for line in block.splitlines():
        m = re.match(r"^([A-Za-z0-9][A-Za-z0-9-]*)\s*:\s*(.*)$", line.strip())
        if m:
            out.setdefault(m.group(1).lower(), []).append(m.group(2).strip())
    return out


def required_trailer(path: str, status: str) -> str | None:
    for glob, trailer, kinds in PROTECTED:
        if path_matches(path, glob) and (kinds == "any" or status in kinds):
            return trailer
    return None


def parse_name_status(out: str, combined: bool = False) -> list[tuple[str, str]]:
    """Parses 'git diff-tree -z --name-status' output into (status, path)."""
    parts = out.split("\0")
    res = []
    i = 0
    while i < len(parts):
        st = parts[i].strip()
        if not st:
            i += 1
            continue
        if i + 1 >= len(parts):
            break
        path = parts[i + 1]
        letter = st[0] if not combined else ("D" if set(st) == {"D"} else ("A" if "A" in st else st[0]))
        res.append((letter, path))
        i += 2
    return res


def commit_changes(git: Git, sha: str, parents: list[str]) -> list[tuple[str, str]]:
    if len(parents) > 1:
        # Merge: only paths that differ from every parent (conflict resolutions, evil merges);
        # the merged-in commits are checked on their own.
        out = git.run("diff-tree", "-r", "-z", "--no-commit-id", "--no-renames", "--name-status", "-c", sha)
        return parse_name_status(out, combined=True)
    args = ["diff-tree", "-r", "-z", "--no-commit-id", "--no-renames", "--name-status"]
    if not parents:
        args.append("--root")
    return parse_name_status(git.run(*args, sha))


def check_change_set(report: Report, ident: str, short: str, subject: str, changes, trailers,
                     repro: str) -> int:
    n_protected = 0
    for status, path in changes:
        need = required_trailer(path, status)
        if need is None:
            continue
        n_protected += 1
        report.count("protected_changes")
        report.count("golden_changes" if need == GOLDEN else "gate_changes")
        values = trailers.get(need.lower(), [])
        if any(reason_ok(v) for v in values):
            continue
        check = "golden-update-trailer" if need == GOLDEN else "gate-change-trailer"
        verb = STATUS_WORD.get(status, "changes")
        actual = "no trailer" if not values else "; ".join(f"'{need}: {v}' (reason too short)" for v in values)
        report.add(check, f"{ident} ({subject[:60].rstrip()}) {verb} {path} without a '{need}: <reason>' trailer",
                   file=path, line=None, subsystem="tests/golden" if need == GOLDEN else "tools/ci",
                   expected=f"commit message trailer '{need}: <reason of >= {MIN_REASON} characters>'",
                   actual=actual, repro=repro)
    return n_protected


def range_commits(git: Git, report: Report, head: str, base: str, exclude: list[str]) -> list[str]:
    """Commits in base..head, oldest first, minus those reachable from the --since boundary."""
    commits = git.run("rev-list", "--reverse", head, "^" + base, *exclude).split()
    if exclude:
        total = len(git.run("rev-list", head, "^" + base).split())
        report.count("commits_exempt", total - len(commits))
    return commits


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0],
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--root", default=str(DEFAULT_ROOT), help="repository root (default: this checkout)")
    ap.add_argument("--base", help="range start (exclusive): push 'before' or PR base")
    ap.add_argument("--head", default="HEAD", help="range end (inclusive), default HEAD")
    ap.add_argument("--commit", help="check exactly this commit")
    ap.add_argument("--staged", action="store_true", help="check the index (commit-msg hook); needs --message-file")
    ap.add_argument("--message-file", help="commit message to take the trailers from (with --staged)")
    ap.add_argument("--since", default=None,
                    help=f"exempt commits reachable from this ref (default: GATE_SINCE = '{GATE_SINCE}')")
    ap.add_argument("--fallback-ref", default="origin/main",
                    help="ref whose merge-base with --head replaces an unknown base (default origin/main)")
    ap.add_argument("--list-protected", action="store_true", help="print the protected paths and trailers")
    ap.add_argument("--json", metavar="PATH", help="write the JSON report here")
    ap.add_argument("-q", "--quiet", action="store_true", help="print only the summary line")
    args = ap.parse_args(argv)

    if args.list_protected:
        for glob, trailer, kinds in PROTECTED:
            what = "any change" if kinds == "any" else "status " + "/".join(sorted(kinds))
            print(f"{glob:34} {trailer}: <reason>   ({what})")
        return 0

    report = Report(TOOL)
    git = Git(Path(args.root).resolve())
    try:
        git.run("rev-parse", "--git-dir")
    except (GitError, FileNotFoundError) as e:
        print(f"{TOOL}: not a git repository or git missing: {e}", file=sys.stderr)
        report.add("git", f"not a git repository or git missing: {e}", subsystem="tools/ci")
        report.finish("infrastructure error", args.json, args.quiet)
        return 2

    try:
        if args.staged:
            if not args.message_file:
                print(f"{TOOL}: --staged needs --message-file", file=sys.stderr)
                return 2
            msg = Path(args.message_file).read_text(encoding="utf-8", errors="replace")
            trailers = parse_trailers(git.run("interpret-trailers", "--parse", input_text=msg))
            changes = parse_name_status(git.run("diff", "--cached", "-z", "--no-renames", "--name-status"))
            n = check_change_set(report, "staged change", "staged", msg.strip().split("\n")[0], changes,
                                 trailers, f"git diff --cached --name-status; cat {args.message_file}")
            report.count("commits_checked", 1)
            return report.finish(f"staged change, {n} protected path(s), {report.errors()} finding(s)",
                                 args.json, args.quiet)

        head = git.commit(args.head)
        if head is None:
            print(f"{TOOL}: unknown --head '{args.head}'", file=sys.stderr)
            report.add("git", f"unknown --head '{args.head}'", subsystem="tools/ci")
            report.finish("infrastructure error", args.json, args.quiet)
            return 2

        notes = []
        exclude = []
        commits: list[str]
        since_ref = GATE_SINCE if args.since is None else args.since
        since = None
        if since_ref:
            since = git.commit(since_ref)
            if since is None:
                report.skip(f"exemption boundary {since_ref}",
                            "ref not found (shallow clone or wrong hash): no commits exempted")
                notes.append("since-ref unknown")
            else:
                exclude.append("^" + since)

        if args.commit:
            c = git.commit(args.commit)
            if c is None:
                print(f"{TOOL}: unknown --commit '{args.commit}'", file=sys.stderr)
                return 2
            commits = [c]
            range_desc = f"commit {c[:12]}"
        else:
            base = None
            reason = None
            if args.base is None:
                reason = "no --base given"
            elif ZERO.match(args.base.strip()):
                reason = f"base {args.base[:12]} is all-zero (new branch or first push)"
            else:
                base = git.commit(args.base)
                if base is None:
                    reason = f"base {args.base[:12]} is not in this repository (force push or shallow clone)"
            if base is not None:
                commits = range_commits(git, report, head, base, exclude)
                range_desc = f"{base[:12]}..{head[:12]}"
            else:
                fb = git.commit(args.fallback_ref) if args.fallback_ref else None
                mb = None
                if fb is not None:
                    out = git.run("merge-base", head, fb, check=False).strip()
                    mb = out or None
                if mb is not None and mb != head:
                    commits = range_commits(git, report, head, mb, exclude)
                    range_desc = f"{mb[:12]}..{head[:12]} (merge-base with {args.fallback_ref})"
                    report.skip("requested range", f"{reason}; checked {range_desc} instead")
                else:
                    commits = [head]
                    if since is not None and git.is_ancestor(head, since):
                        commits = []
                    why = (f"{args.fallback_ref} not found" if fb is None
                           else f"head is already contained in {args.fallback_ref}")
                    range_desc = f"head commit {head[:12]} only"
                    report.skip("requested range", f"{reason}; {why}: checked the head commit only")
                notes.append("fallback range")

        if args.commit and since is not None and git.is_ancestor(commits[0], since):
            report.count("commits_exempt", 1)
            commits = []

        checked = 0
        if commits:
            fmt = "%H%x00%P%x00%s%x00%(trailers:only,unfold)%x1e"
            out = git.run("log", "--no-walk=unsorted", "--stdin", f"--format={fmt}",
                          input_text="\n".join(commits) + "\n")
            for rec in out.split("\x1e"):
                rec = rec.strip("\n")
                if not rec:
                    continue
                fields = rec.split("\x00")
                if len(fields) < 4:
                    continue
                sha, parents, subject, trailer_block = fields[0], fields[1].split(), fields[2], fields[3]
                checked += 1
                changes = commit_changes(git, sha, parents)
                check_change_set(report, f"commit {sha[:12]}", sha[:12], subject, changes,
                                 parse_trailers(trailer_block),
                                 f"git show --stat {sha[:12]}; python3 tools/ci/check_goldens.py --commit {sha[:12]}")
        report.count("commits_checked", checked)
    except GitError as e:
        print(f"{TOOL}: {e}", file=sys.stderr)
        report.add("git", str(e), subsystem="tools/ci")
        report.finish("git error", args.json, args.quiet)
        return 2

    summary = (f"{range_desc}: {checked} commit(s) checked, {report.counts.get('commits_exempt', 0)} exempt "
               f"(--since), {report.counts.get('protected_changes', 0)} protected change(s), "
               f"{report.errors()} without the required trailer")
    if notes:
        summary += " [" + ", ".join(notes) + "]"
    return report.finish(summary, args.json, args.quiet)


if __name__ == "__main__":
    sys.exit(main())
