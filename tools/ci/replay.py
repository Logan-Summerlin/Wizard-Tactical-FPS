#!/usr/bin/env python3
"""Replay regression checks (QA principles sections 7 and 16;
tests/golden/replay/README.md).

Two parts, both run by default:

  ctest     the replay golden tests in the build (bin/grim_tests_replay, the
            ctest "unit_replay"): programmatic scenarios, no compiled content
            needed. Every scenario's committed demo is re-simulated and its
            canonical state dumps compared with the committed checkpoints
            within tolerance (gate); per-tick world hashes against the
            recorded ones are informational (ADR-0012).
  content   the committed content demos tests/golden/replay/content/*.gdem
            (bunny-hop bots on the compiled maps) are re-simulated by
            bin/spellstrike_ds (console command replay_check) against their
            .checkpoints. A demo whose map is not compiled in --base is
            SKIPPED (never passed). A map whose geometry or entities changed
            is refused (check map-changed): re-record the golden. A relit
            build of the same map (ericw's light and vis are not deterministic)
            plays.

Usage:
    python3 tools/ci/replay.py --build build/dev [--base build/dev/base]
        [--only ctest|content] [--keep-actual DIR] [--json PATH] [--timeout S] [-q]
    python3 tools/ci/replay.py --build build/dev --update --reason "why the goldens change"
        [--content content] [--only ctest|content]

  --base     compiled content (maps/*.gbsp, defs/); default <build>/base
  --update   re-records the goldens explicitly (never automatically): the
             ctest scenarios (grim_tests_replay --update-goldens with
             GRIM_REPLAY_UPDATE_REASON) and the content demos
             (spellstrike_ds +demo_bot <map> bhop 20 <name> with -content, then
             +replay_checkpoints), keeps every golden whose re-recording differs
             only in its `reason` / `recorded_by` header lines, appends an entry
             naming the changed files to tests/golden/replay/CHANGELOG.md (none
             when nothing changed) and verifies the result. Commit
             with the trailer "Golden-Update: <reason>" and get an
             independent review of the diff (tools/ci/check_goldens.py).
  --keep-actual DIR   keep the actual checkpoint files of this run (diagnosis).

Output: one line per finding "path:line: [check] message", then
"replay: OK (summary)" or "replay: FAIL (summary)". --json PATH writes
{"tool","ok","summary","duration_s","counts","findings","skipped"}; skipped
work is listed under "skipped", never counted as passed. Exit status: 0 ok,
1 failures, 2 usage or infrastructure error.

Python >= 3.10, stdlib only.
"""
from __future__ import annotations

import argparse
import datetime as _dt
import hashlib
import os
import re
import shlex
import shutil
import struct
import subprocess
import sys
import tempfile
from dataclasses import dataclass
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from check_arch import Report  # noqa: E402  (shared output contract of the tools/ci checks)

TOOL = "replay"
ROOT = Path(__file__).resolve().parents[2]
GOLDEN_DIR = ROOT / "tests" / "golden" / "replay"
CONTENT_DIR = GOLDEN_DIR / "content"
CHANGELOG = GOLDEN_DIR / "CHANGELOG.md"
EXE = ".exe" if os.name == "nt" else ""

# Content goldens: (name, map, route, seconds). Generated with
# spellstrike_ds -content content +demo_bot <map> <route> <seconds> <name>.
CONTENT_DEMOS = [
    ("bhop_ashford_keep", "ashford_keep", "bhop", 16),  # 16 s: the golden set budget (README.md)
    ("bhop_lab_movement", "lab_movement", "bhop", 20),
]
CONTENT_INTERVAL = 256  # checkpoint interval of the content goldens (ticks)

GDEM_MAGIC = 0x4D454447


# ---------------------------------------------------------------------------
# Parsing
# ---------------------------------------------------------------------------
def read_gdem_map(path: Path) -> tuple[str, int]:
    """Map name and checksum from a GDEM header (game/shared/demo.h layout)."""
    data = path.read_bytes()[:128]
    if len(data) < 120:
        raise ValueError(f"{path}: too short for a GDEM header")
    magic, version = struct.unpack_from("<2I", data, 0)
    if magic != GDEM_MAGIC:
        raise ValueError(f"{path}: not a GDEM demo (magic {magic:#010x})")
    if version != 1:
        raise ValueError(f"{path}: GDEM version {version}, this tool reads version 1")
    # u32 magic, version, header_bytes, sim_version, tick_rate, start_tick; u64 rng_seed, map_checksum, ...
    checksum = struct.unpack_from("<Q", data, 24 + 8)[0]
    name = data[56:120].split(b"\0", 1)[0].decode("ascii", "replace")
    return name, checksum


def parse_kv(text: str) -> dict[str, str]:
    """'a=1 b=x' -> {'a': '1', 'b': 'x'} (values have no spaces)."""
    out: dict[str, str] = {}
    for tok in text.split():
        if "=" in tok:
            k, v = tok.split("=", 1)
            out[k] = v
    return out


def checkpoint_header(path: Path) -> dict[str, str]:
    """Header lines of a .checkpoints file (up to the first state dump)."""
    out: dict[str, str] = {}
    try:
        with path.open(encoding="utf-8", errors="replace") as f:
            for line in f:
                line = line.strip()
                if not line or line.startswith("#"):
                    continue
                if line.startswith("statedump"):
                    break
                key, _, value = line.partition(" ")
                out[key] = value.strip()
    except OSError:
        pass
    return out


_SUMMARY_RE = re.compile(
    r"\[doctest\] test cases:\s*(\d+)\s*\|\s*(\d+) passed\s*\|\s*(\d+) failed\s*\|\s*(\d+) skipped")
_TEST_CASE_RE = re.compile(r"^TEST CASE:\s+(.*)$")
_ERROR_RE = re.compile(r"^(?P<file>.+?):(?P<line>\d+): (?P<kind>FATAL ERROR|ERROR): (?P<msg>.*)$")
_MESSAGE_RE = re.compile(r": MESSAGE: (?P<tag>REPLAY(?:-UPDATED|-UNCHANGED|-HASH|-NOTE)?) (?P<rest>.*)$")


@dataclass
class DoctestFailure:
    file: str
    line: int
    test_case: str
    message: str


@dataclass
class DoctestResult:
    cases: int = 0
    passed: int = 0
    failed: int = 0
    skipped: int = 0
    have_summary: bool = False
    failures: list[DoctestFailure] | None = None
    scenarios: list[dict[str, str]] | None = None   # REPLAY lines
    updated: list[dict[str, str]] | None = None     # REPLAY-UPDATED lines
    unchanged: list[dict[str, str]] | None = None   # REPLAY-UNCHANGED lines (update kept the files)
    notes: list[str] | None = None                  # REPLAY-HASH / REPLAY-NOTE lines


def parse_doctest(output: str) -> DoctestResult:
    r = DoctestResult(failures=[], scenarios=[], updated=[], unchanged=[], notes=[])
    test_case = ""
    lines = output.splitlines()
    i = 0
    while i < len(lines):
        line = lines[i]
        m = _TEST_CASE_RE.match(line)
        if m:
            test_case = m.group(1).strip()
        m = _ERROR_RE.match(line)
        if m:
            detail = [m.group("msg").strip()]
            j = i + 1
            while j < len(lines) and lines[j].startswith("  "):
                text = lines[j].strip()
                if text and not text.startswith("values:"):
                    detail.append(text[len("logged:"):].strip() if text.startswith("logged:") else text)
                j += 1
            r.failures.append(DoctestFailure(m.group("file"), int(m.group("line")), test_case, " | ".join(detail)))
            i = j
            continue
        m = _MESSAGE_RE.search(line)
        if m:
            tag, rest = m.group("tag"), m.group("rest")
            if tag == "REPLAY":
                r.scenarios.append(parse_kv(rest))
            elif tag == "REPLAY-UPDATED":
                r.updated.append(parse_kv(rest))
            elif tag == "REPLAY-UNCHANGED":
                r.unchanged.append(parse_kv(rest))
            else:
                r.notes.append(f"{tag} {rest}")
        m = _SUMMARY_RE.search(line)
        if m:
            r.cases, r.passed, r.failed, r.skipped = (int(x) for x in m.groups())
            r.have_summary = True
        i += 1
    return r


@dataclass
class DsCheck:
    result: dict[str, str]
    first: str = ""
    error: str = ""
    notes: list[str] | None = None


def parse_ds(output: str) -> list[DsCheck]:
    """replay_check lines of a spellstrike_ds run, one DsCheck per RESULT line."""
    checks: list[DsCheck] = []
    pending_first: dict[str, str] = {}
    pending_error: dict[str, str] = {}
    pending_notes: dict[str, list[str]] = {}
    for line in output.splitlines():
        idx = line.find("replay_check: ")
        if idx < 0:
            continue
        body = line[idx + len("replay_check: "):]
        if body.startswith("RESULT "):
            kv = parse_kv(body[len("RESULT "):])
            demo = kv.get("demo", "")
            checks.append(DsCheck(kv, pending_first.pop(demo, ""), pending_error.pop(demo, ""),
                                  pending_notes.pop(demo, [])))
            continue
        for tag, store in (("FIRST ", pending_first), ("ERROR ", pending_error)):
            if body.startswith(tag):
                demo, _, msg = body[len(tag):].partition(": ")
                store[demo.replace(" ", "_")] = msg.strip()
        for tag in ("NOTE ", "DRIFT ", "SKIPPED "):
            if body.startswith(tag):
                demo, _, msg = body[len(tag):].partition(": ")
                pending_notes.setdefault(demo.replace(" ", "_"), []).append(tag.strip() + ": " + msg.strip())
    return checks


# ---------------------------------------------------------------------------
# Running
# ---------------------------------------------------------------------------
def rel(path: Path | str) -> str:
    p = Path(path)
    try:
        return p.resolve().relative_to(ROOT).as_posix()
    except ValueError:
        return p.as_posix()


def run(cmd: list[str], timeout: float, env: dict | None = None, cwd: Path | None = None) -> tuple[int, str]:
    try:
        proc = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=timeout,
                              env=env, cwd=str(cwd or ROOT), text=True, errors="replace")
        return proc.returncode, proc.stdout
    except subprocess.TimeoutExpired as e:
        out = e.stdout.decode("utf-8", "replace") if isinstance(e.stdout, bytes) else (e.stdout or "")
        return -1, out + f"\n<timed out after {timeout:.0f} s>"
    except OSError as e:
        return -2, str(e)


def find_binary(build: Path, name: str) -> Path | None:
    for cand in (build / "bin" / (name + EXE), build / (name + EXE), build / "bin" / "RelWithDebInfo" / (name + EXE)):
        if cand.is_file():
            return cand
    return None


def run_ctest_part(rep: Report, args, actual_dir: Path) -> None:
    exe = find_binary(Path(args.build), "grim_tests_replay")
    if exe is None:
        rep.skip("ctest replay goldens", f"{rel(Path(args.build))}/bin/grim_tests_replay is not built "
                                         "(cmake --build <dir> --target grim_tests_replay)")
        return
    env = dict(os.environ)
    env["GRIM_REPLAY_ACTUAL_DIR"] = str(actual_dir)
    cmd = [str(exe), "--no-intro"]
    if args.update:
        cmd.append("--update-goldens")
        env["GRIM_REPLAY_UPDATE_REASON"] = args.reason
    code, out = run(cmd, args.timeout, env=env)
    r = parse_doctest(out)
    repro = f"{rel(exe)} -tc=\"replay:*\""
    if not r.have_summary:
        rep.add("ctest-run", f"grim_tests_replay did not finish (exit {code}): {out.strip().splitlines()[-1:] or ''}",
                file=rel(exe), subsystem="tests/replay", repro=repro)
        return
    rep.count("ctest_cases", r.cases)
    rep.count("ctest_failed_cases", r.failed)
    rep.count("ctest_scenarios", len(r.scenarios))
    for f in r.failures:
        rep.add("ctest-replay", f"{f.test_case}: {f.message}", file=rel(f.file), line=f.line,
                subsystem="tests/replay", repro=repro)
    for s in r.scenarios:
        name = s.get("scenario", "?")
        golden = rel(GOLDEN_DIR / f"{name}.checkpoints")
        if s.get("status") == "pass":
            rep.count("ctest_scenarios_passed")
        mism = int(s.get("hash_mismatches", "0") or 0)
        if mism:
            rep.count("hash_mismatch_ticks", mism)
            rep.add("hash-informational",
                    f"{name}: {mism} of {s.get('ticks')} tick hashes differ from the recording "
                    f"(recorded by {s.get('recorded_by')}, built by {s.get('built_by')}); checkpoints are the gate",
                    file=golden, line=1, severity="info", subsystem="tests/replay")
        else:
            rep.count("ctest_hash_identical")
    for n in r.notes or []:
        # REPLAY-NOTE: an input changed since the recording (e.g. the spell table); the gate is
        # its effect on the checkpoints. (REPLAY-HASH lines are summarised per scenario above.)
        if n.startswith("REPLAY-NOTE "):
            msg = n[len("REPLAY-NOTE "):]
            m = re.match(r"scenario=(\S+): ", msg)
            golden = rel(GOLDEN_DIR / f"{m.group(1)}.checkpoints") if m else rel(GOLDEN_DIR)
            rep.add("replay-note", msg, file=golden, line=1, severity="info", subsystem="tests/replay")
    for _ in r.updated:
        rep.count("ctest_updated")
    for _ in r.unchanged:
        rep.count("ctest_unchanged")
    if code != 0 and not r.failures:
        rep.add("ctest-run", f"grim_tests_replay exited with {code} ({r.failed} failed test cases)",
                file=rel(exe), subsystem="tests/replay", repro=repro)


def content_specs() -> list[tuple[Path, Path]]:
    demos = sorted(CONTENT_DIR.glob("*.gdem")) if CONTENT_DIR.is_dir() else []
    return [(d, d.with_suffix(".checkpoints")) for d in demos]


def run_content_part(rep: Report, args, actual_dir: Path) -> None:
    build, base = Path(args.build), Path(args.base)
    ds = find_binary(build, "spellstrike_ds")
    specs = content_specs()
    if not specs:
        rep.skip("content replays", f"no demos in {rel(CONTENT_DIR)}")
        return
    runnable: list[tuple[Path, Path, str]] = []
    for demo, cp in specs:
        if not cp.is_file():
            rep.add("content-golden", f"{demo.name} has no checkpoint file {cp.name}", file=rel(demo),
                    subsystem="tests/replay")
            continue
        try:
            map_name, _ = read_gdem_map(demo)
        except (OSError, ValueError) as e:
            rep.add("content-golden", str(e), file=rel(demo), subsystem="tests/replay")
            continue
        if not (base / "maps" / f"{map_name}.gbsp").is_file():
            rep.skip(f"content replay {demo.name}",
                     f"map {map_name} is not compiled in {rel(base)}/maps (build the content: tools/build_content.py)")
            continue
        runnable.append((demo, cp, map_name))
    if not runnable:
        return
    if ds is None:
        for demo, _, _ in runnable:
            rep.skip(f"content replay {demo.name}", f"{rel(build)}/bin/spellstrike_ds is not built")
        return
    with tempfile.TemporaryDirectory(prefix="replay_user_") as user:
        cmd = [str(ds), "-basedir", str(base), "-userdir", user, "-nonet", "-fast"]
        for demo, cp, _ in runnable:
            cmd += ["+replay_check", str(demo), str(cp), str(actual_dir / f"{demo.stem}.actual.checkpoints")]
        cmd += ["+quit"]
        code, out = run(cmd, args.timeout)
    checks = {c.result.get("demo", ""): c for c in parse_ds(out)}
    no_result = False
    for demo, cp, map_name in runnable:
        key = str(demo).replace(" ", "_")
        c = checks.get(key)
        repro = shlex.join([rel(ds), "-basedir", rel(base), "-nonet", "-fast", "+replay_check", rel(demo), rel(cp),
                            "actual.checkpoints", "+quit"])
        if c is None:
            no_result = True
            rep.add("content-run", f"{demo.name}: spellstrike_ds produced no result (exit {code})", file=rel(demo),
                    subsystem="tests/replay", repro=repro)
            continue
        kv = c.result
        status, check = kv.get("status", "error"), kv.get("check", "?")
        rep.count("content_demos")
        for note in c.notes or []:
            if note.startswith("NOTE"):
                rep.add("content-note", f"{demo.name}: {note}", file=rel(cp), line=1, severity="info",
                        subsystem="tests/replay")
        if status == "skipped":
            rep.count("content_demos", -1)
            why = next((n[len("SKIPPED: "):] for n in (c.notes or []) if n.startswith("SKIPPED")), "")
            rep.skip(f"content replay {demo.name}", why or f"{check} (map {map_name})")
            continue
        if status == "pass":
            rep.count("content_passed")
        elif status == "error":
            rep.add(check if check in ("map-changed",) else "content-error",
                    f"{demo.name}: {c.error or 'replay failed'}", file=rel(demo), subsystem="tests/replay",
                    repro=repro)
        else:
            if check == "settings-drift":
                drift = "; ".join(n for n in (c.notes or []) if n.startswith("DRIFT"))
                rep.add("settings-drift", f"{demo.name}: recorded settings are not the server defaults: {drift}",
                        file=rel(demo), subsystem="tests/replay", repro=repro)
            else:
                rep.add("content-checkpoints",
                        f"{demo.name}: {kv.get('failed', '?')}/{kv.get('checkpoints', '?')} checkpoints beyond "
                        f"tolerance, {kv.get('missing', '0')} missing; first difference: {c.first or '-'}",
                        file=rel(cp), line=1, subsystem="tests/replay", repro=repro,
                        expected="checkpoints within tolerance", actual=c.first or None)
        mism = int(kv.get("hash_mismatches", "0") or 0)
        if mism and status != "error":
            rep.count("hash_mismatch_ticks", mism)
            why = "relit map: the world hash covers the map checksum" if kv.get("map_relit") == "1" else \
                f"recorded by {kv.get('recorded_by')}, built by {kv.get('built_by')}"
            rep.add("hash-informational", f"{demo.name}: {mism} of {kv.get('ticks')} tick hashes differ ({why}); "
                    "checkpoints are the gate", file=rel(demo), severity="info", subsystem="tests/replay")
        elif status != "error":
            rep.count("content_hash_identical")
    if code != 0 and not no_result:
        # The server exits 0 after its checks; anything else is a crash, a sanitizer report
        # (e.g. LeakSanitizer at exit) or a timeout, even when every check printed a result.
        tail = " | ".join([ln.strip() for ln in out.strip().splitlines() if ln.strip()][-3:])
        rep.add("content-run", f"spellstrike_ds exited with {code} after the checks: {tail}", file=rel(ds),
                subsystem="tests/replay", repro=shlex.join([rel(ds), "-basedir", rel(base), "-nonet", "-fast",
                                                            "+replay_check", "<demo>", "<checkpoints>", "+quit"]))


# ---------------------------------------------------------------------------
# Updates
# ---------------------------------------------------------------------------
def final_hashes() -> dict[str, str]:
    out = {}
    for cp in sorted(GOLDEN_DIR.glob("*.checkpoints")) + sorted(CONTENT_DIR.glob("*.checkpoints")):
        out[rel(cp)] = checkpoint_header(cp).get("final_hash", "-")
    return out


def update_content(rep: Report, args) -> None:
    build, base = Path(args.build), Path(args.base)
    ds = find_binary(build, "spellstrike_ds")
    if ds is None:
        rep.skip("content golden update", f"{rel(build)}/bin/spellstrike_ds is not built")
        return
    CONTENT_DIR.mkdir(parents=True, exist_ok=True)
    for name, map_name, route, seconds in CONTENT_DEMOS:
        if not (base / "maps" / f"{map_name}.gbsp").is_file():
            rep.skip(f"content golden update {name}", f"map {map_name} is not compiled in {rel(base)}/maps")
            continue
        with tempfile.TemporaryDirectory(prefix="replay_update_") as user:
            demo_tmp = Path(user) / "demos" / f"{name}.gdem"
            cp = CONTENT_DIR / f"{name}.checkpoints"
            cmd = [str(ds), "-basedir", str(base), "-userdir", user, "-content", str(args.content), "-nonet", "-fast",
                   "+demo_bot", map_name, route, str(seconds), name,
                   "+replay_checkpoints", str(demo_tmp), str(cp) + ".new", str(CONTENT_INTERVAL), args.reason, "+quit"]
            code, out = run(cmd, args.timeout)
            if not demo_tmp.is_file() or not Path(str(cp) + ".new").is_file() or "DETERMINISTIC" not in out:
                rep.add("update", f"{name}: demo_bot/replay_checkpoints failed (exit {code}): "
                        f"{' | '.join(out.strip().splitlines()[-3:])}", file=rel(cp), subsystem="tests/replay")
                Path(str(cp) + ".new").unlink(missing_ok=True)
                continue
            new_cp = Path(str(cp) + ".new")
            demo = CONTENT_DIR / f"{name}.gdem"
            if (demo.is_file() and cp.is_file() and demo.read_bytes() == demo_tmp.read_bytes()
                    and same_golden_content(cp.read_text(encoding="utf-8"), new_cp.read_text(encoding="utf-8"))):
                new_cp.unlink()  # only the reason or the recording compiler would change: keep the golden
                rep.count("content_unchanged")
                continue
            shutil.copyfile(demo_tmp, demo)
            os.replace(new_cp, cp)
            rep.count("content_updated")


def same_golden_content(old: str, new: str) -> bool:
    """Whether two checkpoint files differ only in the header lines that say who recorded them and why
    (`reason`, `recorded_by`): an update keeps such a file (the C++ side does the same for the scenarios)."""
    def strip(text: str) -> list[str]:
        lines = text.replace("\r\n", "\n").split("\n")
        cut = next((i for i, ln in enumerate(lines) if ln.startswith("statedump")), len(lines))
        head = [ln for ln in lines[:cut] if not ln.startswith(("reason ", "recorded_by "))]
        return head + lines[cut:]
    return strip(old) == strip(new)


def golden_digests() -> dict[str, str]:
    """sha256 of every golden file (demos and checkpoints), by repository-relative path."""
    files = [p for p in sorted(GOLDEN_DIR.glob("*")) + sorted(CONTENT_DIR.glob("*"))
             if p.suffix in (".gdem", ".checkpoints") and p.is_file()]
    return {rel(p): hashlib.sha256(p.read_bytes()).hexdigest() for p in files}


def append_changelog(reason: str, before: dict[str, str], after: dict[str, str], changed: set[str], compiler: str,
                     build: str) -> None:
    """One entry per update: the checkpoint files whose contents changed (`changed`, repository-relative
    paths of .gdem/.checkpoints files) with their final hashes; unchanged goldens are counted only."""
    stamp = _dt.datetime.now(_dt.timezone.utc).strftime("%Y-%m-%d %H:%M UTC")
    lines = [f"\n## {stamp}: {reason}", "",
             f"- recorded by: {compiler or 'unknown compiler'} (build directory `{build}`)"]
    kept = 0
    for path in sorted(set(before) | set(after)):
        if path not in changed and path.replace(".checkpoints", ".gdem") not in changed:
            kept += 1
            continue
        old, new = before.get(path, "-"), after.get(path, "-")
        if old == "-":
            lines.append(f"- `{path}`: new, final hash {new}")
        else:
            lines.append(f"- `{path}`: final hash {old} -> {new} ({'unchanged' if old == new else 'changed'})")
    if kept:
        lines.append(f"- {kept} other golden(s) unchanged (files kept)")
    lines.append(f"- commit trailer: `Golden-Update: {reason}`; independent review required (README.md)")
    if not CHANGELOG.exists():
        CHANGELOG.write_text("# Replay golden changelog\n\nAppended by `tools/ci/replay.py --update --reason`.\n",
                             encoding="utf-8")
    with CHANGELOG.open("a", encoding="utf-8") as f:
        f.write("\n".join(lines) + "\n")


# ---------------------------------------------------------------------------
def build_parser() -> argparse.ArgumentParser:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--build", required=True, help="build directory (bin/grim_tests_replay, bin/spellstrike_ds)")
    ap.add_argument("--base", default="", help="compiled content directory (default <build>/base)")
    ap.add_argument("--content", default=str(ROOT / "content"), help="source content (route files) for --update")
    ap.add_argument("--only", choices=("ctest", "content"), help="run one part only")
    ap.add_argument("--update", action="store_true", help="re-record the goldens (requires --reason)")
    ap.add_argument("--reason", default="", help="why the goldens change (CHANGELOG.md, commit trailer)")
    ap.add_argument("--keep-actual", default="", help="keep the actual checkpoint files in this directory")
    ap.add_argument("--timeout", type=float, default=900.0, help="seconds per subprocess")
    ap.add_argument("--json", default="", help="write the JSON report here")
    ap.add_argument("-q", "--quiet", action="store_true", help="print the summary line only")
    return ap


def main(argv: list[str] | None = None) -> int:
    ap = build_parser()
    try:
        args = ap.parse_args(argv)
    except SystemExit as e:
        return 0 if e.code == 0 else 2
    rep = Report(TOOL)
    build = Path(args.build)
    if not build.is_dir():
        print(f"replay: build directory '{args.build}' does not exist", file=sys.stderr)
        return 2
    args.base = args.base or str(build / "base")
    args.reason = " ".join(args.reason.split())
    if args.update and len(args.reason) < 8:
        print("replay: --update needs --reason \"...\" (at least 8 characters): goldens change only on purpose",
              file=sys.stderr)
        return 2
    if args.reason and not args.update:
        print("replay: --reason is only used with --update", file=sys.stderr)
        return 2
    if args.update and '"' in args.reason:
        print("replay: --reason must not contain double quotes", file=sys.stderr)
        return 2

    keep = Path(args.keep_actual) if args.keep_actual else None
    tmp = tempfile.TemporaryDirectory(prefix="replay_actual_")
    actual_dir = keep or Path(tmp.name)
    actual_dir.mkdir(parents=True, exist_ok=True)
    try:
        if args.update:
            before = final_hashes()
            digests_before = golden_digests()
            urep = Report(TOOL)  # the update runs: their errors count, their scenario lines do not
            if args.only in (None, "ctest"):
                run_ctest_part(urep, args, actual_dir)
            if args.only in (None, "content"):
                update_content(urep, args)
            rep.findings += [f for f in urep.findings if f["severity"] == "error"]
            rep.skipped += urep.skipped
            for key in ("ctest_updated", "ctest_unchanged", "content_updated", "content_unchanged"):
                if urep.counts.get(key):
                    rep.count(key, urep.counts[key])
            after = final_hashes()
            compiler = ""
            for cp in sorted(GOLDEN_DIR.glob("*.checkpoints")):
                compiler = checkpoint_header(cp).get("recorded_by", "")
                if compiler:
                    break
            digests_after = golden_digests()
            changed = {k for k in digests_after if digests_before.get(k) != digests_after[k]}
            if changed:
                append_changelog(args.reason, before, after, changed, compiler, rel(build))
            else:
                print("replay: no golden changed (every re-recording matched the committed files)")
            rep.count("golden_files_changed", len(changed))
            # Verify what was written.
            args.update = False
            vrep = Report(TOOL)
            if args.only in (None, "ctest"):
                run_ctest_part(vrep, args, actual_dir)
            if args.only in (None, "content"):
                run_content_part(vrep, args, actual_dir)
            rep.findings += vrep.findings
            rep.skipped += vrep.skipped
            for k, v in vrep.counts.items():
                rep.count(k, v)
            if changed:
                print("replay: goldens updated; commit with the trailer "
                      f"'Golden-Update: {args.reason}' and get an independent review (tests/golden/replay/README.md)")
        else:
            if args.only in (None, "ctest"):
                run_ctest_part(rep, args, actual_dir)
            if args.only in (None, "content"):
                run_content_part(rep, args, actual_dir)
    finally:
        tmp.cleanup()
    c = rep.counts
    parts = []
    if args.only in (None, "ctest"):
        parts.append(f"ctest {c.get('ctest_scenarios_passed', 0)}/{c.get('ctest_scenarios', 0)} scenarios passed, "
                     f"{c.get('ctest_failed_cases', 0)} failed test cases")
    if args.only in (None, "content"):
        parts.append(f"content {c.get('content_passed', 0)}/{c.get('content_demos', 0)} demos passed")
    parts.append(f"{c.get('hash_mismatch_ticks', 0)} informational hash mismatch ticks")
    if rep.skipped:
        parts.append(f"{len(rep.skipped)} skipped")
    ran = c.get("ctest_scenarios", 0) + c.get("content_demos", 0)
    if ran == 0 and not rep.findings:
        parts.append("nothing ran")
    if keep:
        parts.append(f"actual checkpoints in {rel(keep)}")
    return rep.finish(", ".join(parts), args.json or None, quiet=args.quiet)


if __name__ == "__main__":
    sys.exit(main())
