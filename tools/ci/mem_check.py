#!/usr/bin/env python3
"""Memory check of the 2 GB principle (PREALPHA_PLAN §7, PROJECT_PLAN §3.3,
docs/design/quality.md §2, docs/design/hardware-lab.md).

For every map it runs the client's benchmark with a full match present: ten
players, so every roster model, its textures and the HUD of a Sunder match
are loaded while the benchmark camera flies the map:

    spellstrike -benchmap <map> -benchseconds N +mp_mode sunder +mp_bots 1 +mp_team_size 5

(the client joins a team; `mp_bots` fills both teams to five with bots). It
then checks the benchmark JSON (benchmarks/<map>.json) and the process:

  peak RSS        <= 640 MB  (the §3.3 hard ceiling; os.wait4 rusage of the
                             client, else the JSON's rss_peak_mb. Under Xvfb the
                             software renderer's frame buffers count here, so
                             the lab's number is lower)
  tracked memory  <= 480 MB  (the §3.3 typical match target; the larger of
                             mem_tracked_mb and peak_mem_mb)
  each category   <= its §3.3 budget, from the engine's memory tags (CATEGORIES)

and prints one table per map. The numbers of CI and of this VM are
informational about speed but not about memory: memory does not depend on the
machine's speed, so this check gates.

Usage:
    xvfb-run -a -s "-screen 0 1280x720x24" python3 tools/ci/mem_check.py --build build/linux-gcc
    python3 tools/ci/mem_check.py --build build/dev --maps ashford_keep,ashford_gb --seconds 3 --json mem.json
    python3 tools/ci/mem_check.py --from-json <dir or benchmark JSON>   # check existing results (no client run)

Options:
  --build DIR        build directory with bin/ (or bin/<config>/) and base/
  --config NAME      multi-config generators: binaries in DIR/bin/NAME
  --maps LIST        comma-separated maps (default: the shipped maps of content/defs/maps.gdf
                     that are compiled in <build>/base; the others are skipped with a note)
  --seconds N        benchmark seconds per map (default 5)
  --players N        players of the match (default 10: the client and N - 1 bots)
  --out DIR          output directory (default <build>/mem_check)
  --from-json PATH   check benchmark JSON files instead of running the client
  --timeout S        per client run (default 120 + seconds)
  --json PATH        tools/ci output-contract report
  -q, --quiet        no table

Output: one line per finding "path:line: [check] message", then
"mem_check: OK (summary)" or "mem_check: FAIL (summary)". Exit status: 0 ok,
1 over a budget or a failed run, 2 usage or infrastructure error (build or
content missing, no display).

Python >= 3.10, stdlib only.
"""
from __future__ import annotations

import argparse
import json
import os
import re
import shlex
import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from check_arch import Report  # noqa: E402  (shared output contract of the tools/ci checks)
from smoke import rel, run  # noqa: E402  (child runner with the peak RSS of the child)

TOOL = "mem_check"
ROOT = Path(__file__).resolve().parents[2]
EXE_SUFFIX = ".exe" if os.name == "nt" else ""
SUBSYSTEM = "engine/core/memory"

# The shipped maps: content/defs/maps.gdf (the Play Offline map picker reads the same file,
# game/client/cl_maps.h).
MAPS_GDF = ROOT / "content" / "defs" / "maps.gdf"


def shipped_maps(path: Path = MAPS_GDF) -> list[str]:
    """The names of the `map <name> { ... }` statements of maps.gdf, in file order."""
    if not path.is_file():
        return []
    text = re.sub(r"//[^\n]*", "", path.read_text(encoding="utf-8"))
    return re.findall(r"^\s*map\s+([A-Za-z0-9_]+)\s*\{", text, flags=re.MULTILINE)

RSS_CEILING_MB = 640.0     # PROJECT_PLAN §3.3 hard ceiling
TRACKED_TARGET_MB = 480.0  # PROJECT_PLAN §3.3 typical match target

# PROJECT_PLAN §3.3 categories and the engine memory tags (engine/core/memory.h,
# mem_tag_name) that count against each. "temp" and "tools" are not checked:
# transient load buffers (drained after a load) and offline tools.
CATEGORIES: tuple[tuple[str, float, tuple[str, ...]], ...] = (
    ("engine core", 32.0, ("core", "console")),
    ("map data", 64.0, ("map",)),  # a listen server holds the map twice
    ("world textures", 64.0, ("render.textures",)),
    ("lightmaps", 32.0, ("render.lightmaps",)),
    ("models", 64.0, ("models",)),
    ("effects", 24.0, ("effects",)),
    ("audio", 64.0, ("audio.sfx", "audio.stream")),
    ("ui", 16.0, ("ui",)),
    ("network", 8.0, ("network", "demo")),
    # Not §3.3 rows: the engine's own budgets, carved from "driver and
    # miscellaneous" (render buffers) and the headroom (game).
    ("render buffers", 32.0, ("render.buffers",)),
    ("game", 16.0, ("game",)),
)
UNCHECKED_TAGS = ("temp", "tools")
SKY_LINE = re.compile(r"^world: sky (\S+) \((\d+)x\d+ faces, (\d+) mips\)", re.M)


def sky_from_log(log: str) -> dict | None:
    """The sky the client loaded (engine/render/sky.cpp log line): name, face size and its GPU
    memory (six RGBA8 faces with mips), which counts in "world textures" (render.textures)."""
    m = None
    for m in SKY_LINE.finditer(log):
        pass
    if m is None:
        return None
    n, mips = int(m.group(2)), int(m.group(3))
    texels = sum(max(1, n >> k) ** 2 for k in range(mips))
    return {"name": m.group(1), "face": n, "mb": round(6 * 4 * texels / (1024.0 * 1024.0), 2)}


def categorize(tags: dict[str, float]) -> tuple[list[tuple[str, float, float]], list[str]]:
    """(category, used MB, budget MB) per category, and the tags no category knows."""
    known = {t for _, _, ts in CATEGORIES for t in ts} | set(UNCHECKED_TAGS)
    rows = [(name, round(sum(float(tags.get(t, 0.0)) for t in ts), 2), budget) for name, budget, ts in CATEGORIES]
    return rows, sorted(t for t in tags if t not in known)


def check_result(rep: Report, map_name: str, bench: dict, rss_mb: float | None, repro: str | None = None) -> dict:
    """Adds the findings of one map's benchmark and returns its table entry."""
    tracked = max(float(bench.get("mem_tracked_mb", 0.0)), float(bench.get("peak_mem_mb", 0.0)))
    if rss_mb is None and "rss_peak_mb" in bench:
        rss_mb = float(bench["rss_peak_mb"])
    rows, unknown = categorize(bench.get("mem_tags_mb", {}) or {})
    entry = {"map": map_name, "rss_peak_mb": rss_mb, "tracked_mb": round(tracked, 2),
             "categories": {name: {"mb": used, "budget_mb": budget} for name, used, budget in rows}}
    if rss_mb is None:
        rep.add("mem-rss", f"{map_name}: no peak RSS (no rusage and no rss_peak_mb in the benchmark JSON)",
                subsystem=SUBSYSTEM, repro=repro)
    elif rss_mb > RSS_CEILING_MB:
        rep.add("mem-rss", f"{map_name}: peak RSS {rss_mb:.1f} MB over the {RSS_CEILING_MB:.0f} MB ceiling",
                subsystem=SUBSYSTEM, expected=f"<= {RSS_CEILING_MB:.0f} MB", actual=f"{rss_mb:.1f} MB", repro=repro)
    if tracked > TRACKED_TARGET_MB:
        rep.add("mem-tracked", f"{map_name}: tracked memory {tracked:.1f} MB over the {TRACKED_TARGET_MB:.0f} MB target",
                subsystem=SUBSYSTEM, expected=f"<= {TRACKED_TARGET_MB:.0f} MB", actual=f"{tracked:.1f} MB",
                repro=repro)
    for name, used, budget in rows:
        if used > budget:
            rep.add("mem-category", f"{map_name}: {name} {used:.2f} MB over its {budget:.0f} MB budget",
                    subsystem=SUBSYSTEM, expected=f"<= {budget:.0f} MB", actual=f"{used:.2f} MB", repro=repro)
    for tag in unknown:
        rep.add("mem-unknown-tag", f"{map_name}: memory tag '{tag}' belongs to no category (add it to CATEGORIES)",
                file="tools/ci/mem_check.py", severity="warning", subsystem=SUBSYSTEM)
    return entry


def sky_cell(sky: dict | None) -> str:
    return f"{sky['mb']:.2f} ({sky['face']}px)" if sky else "-"


def format_table(entries: list[dict]) -> str:
    """One column per map: categories, tracked and RSS against their budgets."""
    if not entries:
        return ""
    names = [e["map"] for e in entries]
    width = max(14, *(len(n) for n in names))
    lines = [f"{'category':16s} {'budget':>7s}  " + "  ".join(f"{n:>{width}s}" for n in names)]
    for cat, budget, _ in CATEGORIES:
        cells = "  ".join(f"{e['categories'][cat]['mb']:>{width}.2f}" for e in entries)
        lines.append(f"{cat:16s} {budget:>7.0f}  {cells}")
    lines.append(f"{'tracked':16s} {TRACKED_TARGET_MB:>7.0f}  " +
                 "  ".join(f"{e['tracked_mb']:>{width}.2f}" for e in entries))
    skies = [e.get("sky") for e in entries]
    if any(skies):
        lines.append(f"{'  of which sky':16s} {'':>7s}  " +
                     "  ".join(f"{sky_cell(s):>{width}s}" for s in skies))
    rss = "  ".join(f"{e['rss_peak_mb']:>{width}.1f}" if e["rss_peak_mb"] is not None else f"{'?':>{width}s}"
                    for e in entries)
    lines.append(f"{'peak RSS':16s} {RSS_CEILING_MB:>7.0f}  {rss}")
    return "\n".join(lines)


def find_exe(build: Path, name: str, config: str | None) -> Path | None:
    for c in ([build / "bin" / config / (name + EXE_SUFFIX)] if config else []) + [build / "bin" / (name + EXE_SUFFIX)]:
        if c.is_file():
            return c
    return None


def match_commands(players: int) -> list[str]:
    """Console commands for a Sunder match of `players` (the client plus bots)."""
    per_team = max(1, (players + 1) // 2)
    return ["+mp_mode", "sunder", "+mp_bots", "1" if players > 1 else "0", "+mp_team_size", str(per_team)]


def run_map(rep: Report, client: Path, base: Path, out: Path, map_name: str, args: argparse.Namespace) -> dict | None:
    d = out / map_name
    shutil.rmtree(d, ignore_errors=True)
    user = d / "user"
    user.mkdir(parents=True)
    argv = [str(client), "-basedir", str(base), "-userdir", str(user), "-width", "1280", "-height", "720",
            "-windowed", "-nomessagebox", "-benchmap", map_name, "-benchseconds", f"{args.seconds:g}",
            *match_commands(args.players)]
    repro = " ".join(shlex.quote(a) for a in argv)
    p = run(argv, d, args.timeout or 120.0 + args.seconds)
    if p.timed_out or p.exit_code != 0:
        rep.add("mem-run", f"{map_name}: client {'timed out' if p.timed_out else f'exited with {p.exit_code}'} "
                f"(log {rel(d / 'log.txt')})", subsystem=SUBSYSTEM, repro=repro)
        return None
    bench_json = user / "benchmarks" / f"{map_name}.json"
    try:
        bench = json.loads(bench_json.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as ex:
        rep.add("mem-run", f"{map_name}: no benchmark JSON ({ex})", subsystem=SUBSYSTEM, repro=repro)
        return None
    bots = p.log.count("bot_add: ")
    if bots + 1 < args.players:
        rep.add("mem-players", f"{map_name}: {bots} bot(s) joined, the match needs {args.players - 1}",
                subsystem=SUBSYSTEM, severity="warning", repro=repro)
    entry = check_result(rep, map_name, bench, p.max_rss_mb, repro)
    entry["bots"] = bots
    entry["sky"] = sky_from_log(p.log)
    entry["benchmark_json"] = rel(bench_json)
    return entry


def from_json(rep: Report, path: Path) -> list[dict]:
    files = sorted(path.rglob("*.json")) if path.is_dir() else [path]
    entries = []
    for f in files:
        try:
            bench = json.loads(f.read_text(encoding="utf-8"))
        except (OSError, json.JSONDecodeError):
            continue
        if "mem_tags_mb" in bench:
            entries.append(check_result(rep, str(bench.get("map", f.stem)), bench, None))
    return entries


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0],
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--build")
    ap.add_argument("--config", default=None)
    ap.add_argument("--maps", default=None)
    ap.add_argument("--seconds", type=float, default=5.0)
    ap.add_argument("--players", type=int, default=10)
    ap.add_argument("--out", default=None)
    ap.add_argument("--from-json", default=None)
    ap.add_argument("--timeout", type=float, default=None)
    ap.add_argument("--json", default=None)
    ap.add_argument("-q", "--quiet", action="store_true")
    try:
        args = ap.parse_args(argv)
    except SystemExit as ex:
        return 0 if ex.code == 0 else 2
    rep = Report(TOOL)

    def infra(msg: str) -> int:
        rep.add("mem-infra", msg, subsystem=SUBSYSTEM)
        rep.finish(f"infrastructure error: {msg}", args.json)
        return 2

    entries: list[dict] = []
    if args.from_json:
        entries = from_json(rep, Path(args.from_json))
        if not entries:
            return infra(f"no benchmark JSON with mem_tags_mb under {args.from_json}")
    else:
        if not args.build:
            return infra("--build or --from-json is required")
        if args.seconds <= 0 or args.players < 1:
            return infra("--seconds and --players must be positive")
        build = Path(args.build).resolve()
        client = find_exe(build, "spellstrike", args.config)
        base = build / "base"
        if client is None:
            return infra(f"no spellstrike{EXE_SUFFIX} in {build}/bin (cmake --build {args.build} --target spellstrike)")
        if args.maps is None:
            listed = shipped_maps()
            maps = [m for m in listed if (base / "maps" / f"{m}.gbsp").is_file()]
            skipped = [m for m in listed if m not in maps]
            if skipped and not args.quiet:
                print(f"mem_check: not compiled yet, skipped: {', '.join(skipped)}")
            if not maps:
                return infra(f"none of the shipped maps of {rel(MAPS_GDF)} is compiled in {base} "
                             "(tools/build_content.py)")
        else:
            maps = [m.strip() for m in args.maps.split(",") if m.strip()]
        missing = [m for m in maps if not (base / "maps" / f"{m}.gbsp").is_file()]
        if missing:
            return infra(f"maps not compiled in {base}: {', '.join(missing)} (tools/build_content.py)")
        if os.name != "nt" and sys.platform != "darwin" and not os.environ.get("DISPLAY") and \
                not os.environ.get("WAYLAND_DISPLAY"):
            return infra("no display: run under xvfb-run -a -s \"-screen 0 1280x720x24\"")
        out = Path(args.out) if args.out else build / "mem_check"
        out.mkdir(parents=True, exist_ok=True)
        for m in maps:
            e = run_map(rep, client, base, out, m, args)
            if e:
                entries.append(e)
        (out / "results.json").write_text(json.dumps(entries, indent=1) + "\n", encoding="utf-8")
    if not args.quiet and entries:
        print(format_table(entries))
    worst = max((e["rss_peak_mb"] or 0.0 for e in entries), default=0.0)
    rep.count("maps", len(entries))
    rep.count("rss_peak_mb_max", int(round(worst)))
    return rep.finish(f"{len(entries)} map(s), peak RSS max {worst:.0f} MB (ceiling {RSS_CEILING_MB:.0f}), "
                      f"tracked max {max((e['tracked_mb'] for e in entries), default=0.0):.0f} MB "
                      f"(target {TRACKED_TARGET_MB:.0f})", args.json)


if __name__ == "__main__":
    sys.exit(main())
