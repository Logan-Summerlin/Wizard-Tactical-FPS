#!/usr/bin/env python3
"""Fuzz testing driver (QA principles section 5; tests/fuzz/README.md).

Two modes:

  fuzz (default)  runs each target's libFuzzer binary for --seconds against a
                  scratch corpus (<build>/fuzz/work/<target>/, seeded from the
                  committed corpus and regressions), with the target's
                  dictionary and input size limit. Needs a GRIM_FUZZ=ON build
                  (linux-fuzz preset). New crashes, leaks, timeouts and OOMs
                  are saved under <build>/fuzz/crashes/<target>/ -- never into
                  the repository -- and reported with a repro command.
  --replay        runs tests/fuzz/corpus/<target> and tests/fuzz/regressions/
                  <target> once through each target, with any build (what the
                  ctest tests fuzz_replay_<target> do).

Usage:
    python3 tools/ci/fuzz.py --build build/linux-fuzz [--targets gdf,gbsp] [--seconds 60] [--jobs 2]
    python3 tools/ci/fuzz.py --build build/dev --replay
    python3 tools/ci/fuzz.py --build build/linux-fuzz --merge [--targets ...]
    python3 tools/ci/fuzz.py --list

  --targets LIST    comma-separated target names (default: every target built in --build)
  --seconds N       fuzzing time per target (default 60; CI per push 60, nightly 600)
  --jobs N          targets fuzzed in parallel (default 1)
  --rss-limit-mb N  libFuzzer -rss_limit_mb (default 2048)
  --timeout S       libFuzzer -timeout per input in seconds (default 5)
  --nice N          run fuzzers under `nice -n N` (POSIX; default 10, 0 = off)
  --merge           after fuzzing (or alone with --seconds 0): minimise the committed
                    corpus plus the scratch corpus into <build>/fuzz/merged/<target>/:
                    seed_* files are always kept, other inputs are picked by a greedy
                    set cover of libFuzzer's edge features (-set_cover_merge=1 -use_counters=0)
                    within a per-target byte budget (CORPUS_BUDGET, default 96 KiB)
  --update-corpus   with --merge: replace the non-seed files of tests/fuzz/corpus/<target>
                    with the merged set (explicit: the only way this tool writes to the repo)
  --keep-work       keep <build>/fuzz/work/<target>/ from earlier runs (default: restart
                    it from the committed corpus)
  --json PATH       machine-readable report (tools/ci output contract)
  -q                summary line only

Per-target stats (fuzz mode) are reported as info findings and in counts:
execs.<t>, exec_per_sec.<t>, cov_start.<t>, cov_end.<t>, ft_start.<t>, ft_end.<t>,
corpus_end.<t>, peak_rss_mb.<t>.

Output: one line per finding "path:line: [check] message", then
"fuzz: OK (summary)" or "fuzz: FAIL (summary)". Exit status: 0 ok, 1 findings
(crashes, replay failures), 2 usage or infrastructure error (build or binary
missing, fuzzing requested on a build without libFuzzer).

Python >= 3.10, stdlib only.
"""
from __future__ import annotations

import argparse
import concurrent.futures
import os
import re
import shlex
import shutil
import subprocess
import sys
import time
from dataclasses import dataclass, field
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from check_arch import Report  # noqa: E402  (shared output contract of the tools/ci checks)

TOOL = "fuzz"
ROOT = Path(__file__).resolve().parents[2]
FUZZ_DIR = ROOT / "tests" / "fuzz"
EXE = ".exe" if os.name == "nt" else ""

# Input size limit per target (-max_len): a little above the largest seed so
# seeds are never truncated, small enough to keep mutations effective.
MAX_LEN = {
    "gdf": 32768, "cmd": 16384, "console": 4096, "cmdline": 4096, "cvar": 4096, "bitstream": 4096,
    "string_util": 4096, "project": 4096, "gpk": 65536, "gbsp": 131072, "entities": 32768, "entity_schema": 65536, "gmdl": 32768, "net": 4096,
    "gtex": 32768, "image": 65536, "sound": 65536, "grimc_map": 32768, "grimc_bsp2": 98304,
    "modelc_gqc": 8192, "texc_info": 32768,
    "netproto": 16384, "snapshot": 8192, "usercmd": 4096, "demo": 16384, "itemdefs": 65536, "archetypedefs": 16384, "sunder_hud": 512,
    "navmesh": 16384,
}
DEFAULT_MAX_LEN = 16384

# Byte budget of the non-seed files each target keeps in tests/fuzz/corpus
# (--merge), so the committed corpus stays under ~3 MB in total. Map formats
# get more: a single valid .gbsp / BSP2 input is 10-30 KB.
# sunder_hud: config strings of at most 96 bytes need far less than the default; navmesh:
# one small Detour tile per input; archetypedefs: one small definitions file.
CORPUS_BUDGET = {"gbsp": 384 * 1024, "grimc_bsp2": 256 * 1024, "sound": 160 * 1024, "sunder_hud": 32 * 1024,
                 "navmesh": 24 * 1024, "archetypedefs": 6 * 1024}
DEFAULT_CORPUS_BUDGET = 96 * 1024

ARTIFACT_KINDS = ("crash", "leak", "timeout", "oom", "slow-unit")


@dataclass
class FuzzStats:
    cov_start: int = 0
    ft_start: int = 0
    cov_end: int = 0
    ft_end: int = 0
    corpus_end: int = 0
    execs: int = 0
    exec_per_sec: int = 0
    peak_rss_mb: int = 0
    seconds: float = 0.0


@dataclass
class TargetResult:
    target: str
    ok: bool
    returncode: int
    stats: FuzzStats = field(default_factory=FuzzStats)
    artifacts: list[Path] = field(default_factory=list)
    output_tail: str = ""
    error: str = ""


# ---------------------------------------------------------------------------
# Discovery
# ---------------------------------------------------------------------------
def source_targets(fuzz_dir: Path = FUZZ_DIR) -> list[str]:
    """Targets defined in tests/fuzz (<name>_fuzz.cpp), sorted."""
    return sorted(p.name[: -len("_fuzz.cpp")] for p in fuzz_dir.glob("*_fuzz.cpp"))


def binary_path(build: Path, target: str) -> Path | None:
    for sub in ("bin", "bin/RelWithDebInfo", "bin/Debug", "bin/Release"):
        p = build / sub / f"grim_fuzz_{target}{EXE}"
        if p.is_file():
            return p
    return None


def cmake_cache(build: Path) -> dict[str, str]:
    out: dict[str, str] = {}
    cache = build / "CMakeCache.txt"
    if not cache.is_file():
        return out
    for line in cache.read_text(encoding="utf-8", errors="replace").splitlines():
        m = re.match(r"^([A-Za-z0-9_]+):[A-Z]+=(.*)$", line)
        if m:
            out[m.group(1)] = m.group(2)
    return out


def is_libfuzzer_build(build: Path) -> bool:
    return cmake_cache(build).get("GRIM_FUZZ", "OFF").upper() in ("ON", "1", "TRUE", "YES")


def parse_targets(spec: str, known: list[str]) -> list[str]:
    """'a,b' -> ['a', 'b'] (validated against `known`; order kept, duplicates removed)."""
    out: list[str] = []
    for t in (s.strip() for s in spec.split(",")):
        if not t:
            continue
        if t not in known:
            raise ValueError(f"unknown fuzz target '{t}' (known: {', '.join(known)})")
        if t not in out:
            out.append(t)
    return out


# ---------------------------------------------------------------------------
# libFuzzer output
# ---------------------------------------------------------------------------
_RE_STATUS = re.compile(r"#(\d+)\s+(INITED|DONE|NEW|REDUCE|pulse|RELOAD)\s+cov: (\d+) ft: (\d+)(?: corp: (\d+)/)?")
_RE_STAT = re.compile(r"^stat::(\w+):\s*(\d+)", re.M)
_RE_ARTIFACT = re.compile(r"Test unit written to (\S+)")
# Sanitizer stack frame: "    #3 0x55d... in grim::Foo::bar(...) /path/engine/bsp/bsp_map.cpp:123:45"
_RE_FRAME = re.compile(r"^\s*#\d+ 0x[0-9a-f]+ in (.+?) (\S+?):(\d+)(?::\d+)?\s*$", re.M)


def parse_libfuzzer_output(text: str) -> FuzzStats:
    st = FuzzStats()
    first = True
    for m in _RE_STATUS.finditer(text):
        cov, ft = int(m.group(3)), int(m.group(4))
        if m.group(2) == "INITED" or first:
            st.cov_start, st.ft_start = cov, ft
            first = False
        st.cov_end, st.ft_end = cov, ft
        if m.group(5):
            st.corpus_end = int(m.group(5))
    stats = {k: int(v) for k, v in _RE_STAT.findall(text)}
    st.execs = stats.get("number_of_executed_units", 0)
    st.exec_per_sec = stats.get("average_exec_per_sec", 0)
    st.peak_rss_mb = stats.get("peak_rss_mb", 0)
    return st


def artifacts_in_output(text: str) -> list[Path]:
    return [Path(p) for p in _RE_ARTIFACT.findall(text)]


def first_party_frame(text: str, root: Path = ROOT) -> tuple[str | None, int | None, str | None]:
    """(repo-relative file, line, function) of the first stack frame in our code
    (engine/, game/, apps/, tools/), skipping sanitizer, libFuzzer, third-party
    and harness frames. (None, None, None) when there is none."""
    root_s = str(root).replace("\\", "/").rstrip("/") + "/"
    for m in _RE_FRAME.finditer(text):
        func, path, line = m.group(1), m.group(2).replace("\\", "/"), int(m.group(3))
        rel = path[len(root_s):] if path.startswith(root_s) else path
        if rel.startswith(("engine/", "game/", "apps/", "tools/")):
            return rel, line, func
    return None, None, None


def sanitizer_summary(text: str) -> str:
    for pat in (r"SUMMARY: (\w+Sanitizer: .+)", r"==\d+==\s*ERROR: (libFuzzer: .+)", r"==\d+==\s*ERROR: (.+)",
                r"(runtime error: .+)", r"(deadly signal)", r"(ALARM: working on the last Unit for \d+ seconds)",
                r"(out-of-memory \(.+\))"):
        m = re.search(pat, text)
        if m:
            return m.group(1).strip()[:300]
    return ""


def artifact_kind(path: Path) -> str:
    name = path.name
    for k in ARTIFACT_KINDS:
        if name.startswith(k + "-"):
            return k
    return "crash"


# ---------------------------------------------------------------------------
# Running
# ---------------------------------------------------------------------------
def sanitizer_env() -> dict[str, str]:
    env = dict(os.environ)
    env.setdefault("ASAN_OPTIONS", "detect_leaks=1:abort_on_error=1")
    env.setdefault("UBSAN_OPTIONS", "halt_on_error=1:print_stacktrace=1:suppressions="
                   + str(ROOT / "tools" / "ci" / "ubsan.supp"))
    return env


def nice_prefix(level: int) -> list[str]:
    if level > 0 and os.name == "posix" and shutil.which("nice"):
        return ["nice", "-n", str(level)]
    return []


def replay_command(binary: Path, target: str, libfuzzer: bool, artifacts: Path | None = None) -> list[str]:
    """Replay command, run in tests/fuzz. libFuzzer writes the input of a failing
    replay to ./crash-* unless given -artifact_prefix: point it into the build."""
    cmd = [str(binary)]
    if libfuzzer:
        cmd.append("-runs=0")
        if artifacts is not None:
            cmd.append(f"-artifact_prefix={artifacts}{os.sep}")
    cmd += [f"corpus/{target}", f"regressions/{target}"]
    return cmd


def fuzz_command(binary: Path, target: str, work: Path, crashes: Path, seconds: int, rss_mb: int, timeout: int,
                 fuzz_dir: Path = FUZZ_DIR) -> list[str]:
    cmd = [str(binary), f"-max_total_time={seconds}", f"-rss_limit_mb={rss_mb}", f"-timeout={timeout}",
           f"-max_len={MAX_LEN.get(target, DEFAULT_MAX_LEN)}", "-print_final_stats=1",
           f"-artifact_prefix={crashes}{os.sep}"]
    d = fuzz_dir / "dict" / f"{target}.dict"
    if d.is_file():
        cmd.append(f"-dict={d}")
    cmd += [str(work), str(fuzz_dir / "corpus" / target), str(fuzz_dir / "regressions" / target)]
    return cmd


def tail(text: str, lines: int = 40) -> str:
    return "\n".join(text.splitlines()[-lines:])


def run_replay(binary: Path, target: str, libfuzzer: bool, timeout_s: float, build: Path) -> TargetResult:
    artifacts = build / "fuzz" / "crashes" / target
    if libfuzzer:
        artifacts.mkdir(parents=True, exist_ok=True)
    cmd = replay_command(binary, target, libfuzzer, artifacts)
    try:
        p = subprocess.run(cmd, cwd=FUZZ_DIR, env=sanitizer_env(), capture_output=True, text=True,
                           errors="replace", timeout=timeout_s)
    except subprocess.TimeoutExpired:
        return TargetResult(target, False, -1, error=f"replay timed out after {timeout_s:.0f} s")
    out = (p.stdout or "") + (p.stderr or "")
    return TargetResult(target, p.returncode == 0, p.returncode, output_tail=tail(out))


def run_fuzz(binary: Path, target: str, build: Path, seconds: int, rss_mb: int, timeout: int, nice: int,
             keep_work: bool) -> TargetResult:
    work = build / "fuzz" / "work" / target
    crashes = build / "fuzz" / "crashes" / target
    logs = build / "fuzz" / "logs"
    if work.exists() and not keep_work:
        shutil.rmtree(work)
    for d in (work, crashes, logs):
        d.mkdir(parents=True, exist_ok=True)
    before = {p.name for p in crashes.iterdir()}
    cmd = nice_prefix(nice) + fuzz_command(binary, target, work, crashes, seconds, rss_mb, timeout)
    t0 = time.monotonic()
    try:
        p = subprocess.run(cmd, cwd=FUZZ_DIR, env=sanitizer_env(), capture_output=True, text=True,
                           errors="replace", timeout=seconds * 3 + 120)
        out = (p.stdout or "") + (p.stderr or "")
        rc = p.returncode
    except subprocess.TimeoutExpired as e:
        out = ((e.stdout or b"").decode(errors="replace") if isinstance(e.stdout, bytes) else (e.stdout or ""))
        rc = -1
    (logs / f"{target}.log").write_text(out, encoding="utf-8")
    st = parse_libfuzzer_output(out)
    st.seconds = time.monotonic() - t0
    new = sorted(p for p in crashes.iterdir() if p.name not in before and p.name.startswith(ARTIFACT_KINDS))
    for a in artifacts_in_output(out):
        if a.exists() and a not in new:
            new.append(a)
    res = TargetResult(target, rc == 0 and not new, rc, st, new, tail(out, 60))
    if rc == -1:
        res.error = "fuzzer did not exit in time"
    return res


def parse_control_file(text: str) -> tuple[list[str], dict[int, int], dict[int, set[int]]]:
    """libFuzzer -merge_control_file: (paths, size per input, features per input).
    Layout: file count, count in the first dir, the paths, then per input
    "STARTED <i> <size>", "FT <i> <features...>", "COV <i> <edges...>"."""
    lines = text.splitlines()
    n = int(lines[0])
    paths = lines[2:2 + n]
    sizes: dict[int, int] = {}
    feats: dict[int, set[int]] = {}
    for line in lines[2 + n:]:
        parts = line.split()
        if len(parts) < 2:
            continue
        if parts[0] == "STARTED" and len(parts) >= 3:
            sizes[int(parts[1])] = int(parts[2])
        elif parts[0] == "FT":
            feats.setdefault(int(parts[1]), set()).update(int(x) for x in parts[2:])
    return paths, sizes, feats


def greedy_select(candidates: dict[str, tuple[int, set[int]]], covered: set[int], budget: int) -> list[str]:
    """Budgeted greedy set cover: repeatedly takes the input with the most new
    features per byte that still fits into `budget` bytes. Ties break on the
    name, so the result is deterministic. `covered` is updated in place."""
    import heapq
    heap = [(-len(f - covered) / max(size, 1), name) for name, (size, f) in candidates.items() if f - covered]
    heapq.heapify(heap)
    chosen: list[str] = []
    remaining = budget
    while heap:
        neg, name = heapq.heappop(heap)
        size, f = candidates[name]
        new = f - covered
        if not new:
            continue
        score = len(new) / max(size, 1)
        if score < -neg - 1e-12:  # stale priority: other inputs covered part of it meanwhile
            heapq.heappush(heap, (-score, name))
            continue
        if size > remaining:
            continue
        chosen.append(name)
        covered |= new
        remaining -= size
    return chosen


def run_merge(binary: Path, target: str, build: Path, update: bool, nice: int, rss_mb: int, timeout: int) -> str:
    """Minimises committed corpus + scratch corpus into <build>/fuzz/merged/<target>/:
    seeds (seed_*) are always kept; other inputs are chosen by a budgeted greedy
    set cover over libFuzzer's edge features (-use_counters=0) within
    CORPUS_BUDGET bytes, so the committed corpus stays small."""
    import hashlib
    import tempfile
    merged = build / "fuzz" / "merged" / target
    if merged.exists():
        shutil.rmtree(merged)
    merged.mkdir(parents=True)
    corpus = FUZZ_DIR / "corpus" / target
    work = build / "fuzz" / "work" / target
    sources = [str(corpus)] + ([str(work)] if work.is_dir() else [])
    with tempfile.TemporaryDirectory(prefix=f"grim_merge_{target}_") as tmp:
        control = Path(tmp) / "control.txt"
        (Path(tmp) / "out").mkdir()
        # -set_cover_merge (not -merge): its control file lists every feature of each
        # input, not only the ones new at that point, which the greedy selection needs.
        cmd = nice_prefix(nice) + [str(binary), "-set_cover_merge=1", "-use_counters=0", f"-merge_control_file={control}",
                                   f"-rss_limit_mb={rss_mb}", f"-timeout={timeout}",
                                   f"-max_len={MAX_LEN.get(target, DEFAULT_MAX_LEN)}", str(Path(tmp) / "out")] + sources
        p = subprocess.run(cmd, cwd=FUZZ_DIR, env=sanitizer_env(), capture_output=True, text=True, errors="replace")
        if p.returncode != 0 or not control.is_file():
            raise RuntimeError(f"merge of {target} failed ({p.returncode}): {tail(p.stdout + p.stderr, 10)}")
        paths, sizes, feats = parse_control_file(control.read_text(encoding="utf-8", errors="replace"))
    all_features: set[int] = set()
    covered: set[int] = set()
    candidates: dict[str, tuple[int, set[int]]] = {}
    sources_by_name: dict[str, Path] = {}
    seeds = sorted(corpus.glob("seed_*"))
    for i, path in enumerate(paths):
        f = feats.get(i, set())
        all_features |= f
        src = Path(path) if Path(path).is_absolute() else FUZZ_DIR / path
        if src.name.startswith("seed_"):
            covered |= f
            continue
        if src.name == ".keep" or not src.is_file():
            continue
        name = hashlib.sha1(src.read_bytes()).hexdigest()
        if name not in candidates:
            candidates[name] = (sizes.get(i, src.stat().st_size), f)
            sources_by_name[name] = src
    seed_features = len(covered)
    chosen = greedy_select(candidates, covered, CORPUS_BUDGET.get(target, DEFAULT_CORPUS_BUDGET))
    for seed in seeds:
        shutil.copy2(seed, merged / seed.name)
    for name in chosen:
        shutil.copy2(sources_by_name[name], merged / name)
    if update:
        for f in corpus.iterdir():
            if f.is_file() and not f.name.startswith("seed_") and f.name != ".keep":
                f.unlink()
        for name in chosen:
            shutil.copy2(merged / name, corpus / name)
        (corpus / ".keep").touch()
    total = sum(f.stat().st_size for f in merged.iterdir())
    pct = 100.0 * len(covered) / len(all_features) if all_features else 100.0
    return (f"{len(seeds)} seeds + {len(chosen)} inputs, {total} bytes; features {len(covered)} of {len(all_features)} "
            f"({pct:.1f}%, seeds alone {seed_features})")


# ---------------------------------------------------------------------------
# Reporting
# ---------------------------------------------------------------------------
def report_artifact(rep: Report, res: TargetResult, artifact: Path, binary: Path, crash_text: str) -> None:
    kind = artifact_kind(artifact)
    file, line, func = first_party_frame(crash_text)
    summary = sanitizer_summary(crash_text) or kind
    where = f" in {func}" if func else ""
    rep.add(f"fuzz-{kind}", f"{res.target}: {summary}{where}; input saved to {artifact} (minimise with -minimize_crash=1, "
            f"then add it to tests/fuzz/regressions/{res.target}/)",
            file=file or f"tests/fuzz/{res.target}_fuzz.cpp", line=line,
            subsystem=None if file else "tests/fuzz",
            expected="no crash, leak, timeout or OOM", actual=summary or kind,
            repro=f"cd {shlex.quote(str(FUZZ_DIR))} && {shlex.quote(str(binary))} "
                  f"{shlex.quote(f'-artifact_prefix={artifact.parent}{os.sep}repro-')} {shlex.quote(str(artifact))}")


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--build", help="build directory (bin/grim_fuzz_*)")
    ap.add_argument("--targets", default="", help="comma-separated targets (default: all built)")
    ap.add_argument("--seconds", type=int, default=60, help="fuzzing seconds per target (default 60)")
    ap.add_argument("--jobs", type=int, default=1, help="targets in parallel (default 1)")
    ap.add_argument("--rss-limit-mb", type=int, default=2048)
    ap.add_argument("--timeout", type=int, default=5, help="libFuzzer -timeout per input (s)")
    ap.add_argument("--nice", type=int, default=10, help="nice level for fuzzers (POSIX; 0 = off)")
    ap.add_argument("--replay", action="store_true", help="replay corpora and regressions once (any build)")
    ap.add_argument("--merge", action="store_true",
                    help="minimise corpora into <build>/fuzz/merged/<target>/ after fuzzing (--seconds 0: merge only)")
    ap.add_argument("--update-corpus", action="store_true", help="with --merge: write the merged corpus to tests/fuzz")
    ap.add_argument("--keep-work", action="store_true", help="continue from the existing scratch corpus")
    ap.add_argument("--list", action="store_true", help="list the targets defined in tests/fuzz and exit")
    ap.add_argument("--json", default="", help="write the JSON report here")
    ap.add_argument("-q", "--quiet", action="store_true")
    try:
        args = ap.parse_args(argv)
    except SystemExit as e:
        return 2 if e.code else 0

    known = source_targets()
    if args.list:
        for t in known:
            print(f"{t}  max_len={MAX_LEN.get(t, DEFAULT_MAX_LEN)}")
        return 0

    rep = Report(TOOL)

    def usage(msg: str) -> int:
        # Usage / infrastructure problem: exit 2, and the report says FAIL (never OK).
        print(f"{TOOL}: {msg}", file=sys.stderr)
        rep.add("usage", msg, subsystem="tools/ci")
        rep.finish(f"usage or infrastructure error: {msg}", args.json or None, quiet=True)
        return 2

    if not args.build:
        return usage("--build is required")
    if args.jobs < 1 or args.seconds < 0 or args.timeout < 1 or args.rss_limit_mb < 64:
        return usage("--jobs >= 1, --seconds >= 0, --timeout >= 1 and --rss-limit-mb >= 64 are required")
    if args.update_corpus and not args.merge:
        return usage("--update-corpus needs --merge")
    if args.replay and args.merge:
        return usage("--replay and --merge are separate modes")
    build = Path(args.build).resolve()
    if not build.is_dir():
        return usage(f"build directory {build} does not exist")
    try:
        targets = parse_targets(args.targets, known) if args.targets else list(known)
    except ValueError as e:
        return usage(str(e))

    libfuzzer = is_libfuzzer_build(build)
    if not args.replay and not libfuzzer:
        return usage(f"{build} is not a GRIM_FUZZ=ON build (linux-fuzz preset); fuzzing needs libFuzzer "
                     "(use --replay to only run the corpora)")

    binaries: dict[str, Path] = {}
    for t in targets:
        b = binary_path(build, t)
        if b is None:
            if args.targets:
                return usage(f"grim_fuzz_{t} is not built in {build} (cmake --build {build} --target grim_fuzz_{t})")
            rep.skip(f"target {t}", f"grim_fuzz_{t} not built in {build} (client or tool target disabled?)")
            continue
        binaries[t] = b
    if not binaries:
        return usage(f"no fuzz binaries in {build} (configure with GRIM_BUILD_TESTS=ON and build grim_fuzz_*)")

    failures = 0
    if args.replay:
        with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as pool:
            futs = {t: pool.submit(run_replay, b, t, libfuzzer, 600.0, build) for t, b in binaries.items()}
            for t, fut in futs.items():
                res = fut.result()
                rep.count("replayed")
                if res.ok:
                    continue
                failures += 1
                file, line, func = first_party_frame(res.output_tail)
                summary = sanitizer_summary(res.output_tail) or res.error or f"exit code {res.returncode}"
                rep.add("fuzz-replay", f"{t}: corpus/regression replay failed: {summary}" + (f" in {func}" if func else ""),
                        file=file or f"tests/fuzz/{t}_fuzz.cpp", line=line, subsystem=None if file else "tests/fuzz",
                        expected="every corpus and regression input runs cleanly", actual=summary,
                        repro=f"cd {shlex.quote(str(FUZZ_DIR))} && " + " ".join(
                            shlex.quote(c) for c in replay_command(binaries[t], t, libfuzzer)))
        summary = f"{len(binaries)} target(s) replayed, {failures} failed"
        return rep.finish(summary, args.json or None, args.quiet)

    total_execs = 0
    if args.seconds > 0:
        with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as pool:
            futs = {t: pool.submit(run_fuzz, b, t, build, args.seconds, args.rss_limit_mb, args.timeout, args.nice,
                                   args.keep_work) for t, b in binaries.items()}
            for t, fut in futs.items():
                res = fut.result()
                st = res.stats
                total_execs += st.execs
                for key, val in (("execs", st.execs), ("exec_per_sec", st.exec_per_sec), ("cov_start", st.cov_start),
                                 ("cov_end", st.cov_end), ("ft_start", st.ft_start), ("ft_end", st.ft_end),
                                 ("corpus_end", st.corpus_end), ("peak_rss_mb", st.peak_rss_mb)):
                    rep.counts[f"{key}.{t}"] = val
                rep.add("fuzz-stats", f"{t}: {st.execs} execs in {st.seconds:.0f} s ({st.exec_per_sec}/s), "
                        f"cov {st.cov_start} -> {st.cov_end}, ft {st.ft_start} -> {st.ft_end}, "
                        f"corpus {st.corpus_end}, peak RSS {st.peak_rss_mb} MB",
                        file=f"tests/fuzz/{t}_fuzz.cpp", severity="info", subsystem="tests/fuzz")
                if res.ok:
                    continue
                failures += 1
                log = build / "fuzz" / "logs" / f"{t}.log"
                text = log.read_text(encoding="utf-8", errors="replace") if log.exists() else res.output_tail
                if res.artifacts:
                    for a in res.artifacts:
                        report_artifact(rep, res, a, binaries[t], text)
                else:
                    summary = sanitizer_summary(text) or res.error or f"exit code {res.returncode}"
                    file, line, func = first_party_frame(text)
                    rep.add("fuzz-error", f"{t}: fuzzer failed without a saved input: {summary}; log {log}",
                            file=file or f"tests/fuzz/{t}_fuzz.cpp", line=line, subsystem=None if file else "tests/fuzz",
                            actual=summary, repro=" ".join(shlex.quote(c) for c in fuzz_command(
                                binaries[t], t, build / "fuzz" / "work" / t, build / "fuzz" / "crashes" / t,
                                args.seconds, args.rss_limit_mb, args.timeout)))
        rep.count("execs_total", total_execs)
    if args.merge:
        for t, b in binaries.items():
            try:
                msg = run_merge(b, t, build, args.update_corpus, args.nice, args.rss_limit_mb, args.timeout)
                rep.add("fuzz-merge", f"{t}: merged corpus {msg}" + (" (written to tests/fuzz/corpus)"
                                                                      if args.update_corpus else ""),
                        file=f"tests/fuzz/{t}_fuzz.cpp", severity="info", subsystem="tests/fuzz")
            except RuntimeError as e:
                failures += 1
                rep.add("fuzz-merge", str(e), file=f"tests/fuzz/{t}_fuzz.cpp", subsystem="tests/fuzz")
    summary = (f"{len(binaries)} target(s), {args.seconds} s each, {total_execs} execs, {failures} with findings"
               if args.seconds > 0 else f"{len(binaries)} target(s) merged, {failures} failed")
    return rep.finish(summary, args.json or None, args.quiet)


if __name__ == "__main__":
    sys.exit(main())
