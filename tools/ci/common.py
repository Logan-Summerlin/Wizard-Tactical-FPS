"""Helpers shared by the tools/ci programs: finding binaries and content, running a process with a log, reporting."""
from __future__ import annotations

import argparse
import json
import os
import re
import shlex
import subprocess
import sys
import time
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any, Callable, Sequence

ROOT = Path(__file__).resolve().parents[2]
CONTENT = ROOT / "content"
ERICW = ROOT / "tools" / "bin" / "ericw-tools"
EXE = ".exe" if os.name == "nt" else ""
XVFB = ["xvfb-run", "-a", "-s", "-screen 0 1280x720x24"]

ANSI = re.compile(r"\x1b\[[0-9;]*m")
MISSING_ASSET = re.compile(r"^WARNING: (?:render: texture|world: sky cube map|materials: detail texture) '([^']+)'"
                           r"[^\n]* not found", re.M)


class InfraError(Exception):
    """A missing build, tool, display or a bad argument: exit status 2, not a failed check."""


@dataclass
class Proc:
    argv: list[str]
    code: int | None = None  # None: killed after the timeout
    log: str = ""
    seconds: float = 0.0
    rss_mb: float | None = None  # peak resident memory (POSIX)

    @property
    def errors(self) -> list[str]:
        return [ln for ln in self.log.splitlines() if ln.startswith(("ERROR: ", "FATAL: "))]

    @property
    def gfx_errors(self) -> int | None:
        """The client's count of graphics validation errors at shutdown (None: it printed none)."""
        m = re.search(r"render: shut down \((\d+) graphics validation error", self.log)
        return int(m.group(1)) if m else None

    @property
    def missing_assets(self) -> list[str]:
        return MISSING_ASSET.findall(self.log)

    def problems(self, code: int = 0) -> list[str]:
        """What every run must satisfy: it ends in time with the exit status `code` and logs no error."""
        if self.code is None:
            return [f"did not finish within {self.seconds:.0f} s"]
        out = [f"exit status {self.code}, expected {code}"] if self.code != code else []
        return out + ([f"error line: {e}" for e in self.errors[:5]] if code == 0 else [])

    def render_problems(self) -> list[str]:
        out = [] if self.gfx_errors == 0 else [f"graphics validation errors: {self.gfx_errors}"]
        return out + [f"missing asset '{a}'" for a in self.missing_assets[:5]]


def run(argv: Sequence[Any], out: Path, timeout: float = 600, env: dict[str, str] | None = None) -> Proc:
    """Runs a process in the directory `out`, which keeps its command line and output (cmd.txt, log.txt, stderr.txt).
    Two files, because the processes buffer stdout only: in one file an error would land in the middle of a line."""
    p = Proc([str(a) for a in argv])
    out.mkdir(parents=True, exist_ok=True)
    (out / "cmd.txt").write_text(shlex.join(p.argv) + "\n", encoding="utf-8")
    t0 = time.monotonic()
    logs = [out / "log.txt", out / "stderr.txt"]
    with open(logs[0], "wb") as stdout, open(logs[1], "wb") as stderr:
        child = subprocess.Popen(p.argv, stdin=subprocess.DEVNULL, stdout=stdout, stderr=stderr, cwd=out,
                                 env={**os.environ, **(env or {})})
        while p.code is None and time.monotonic() - t0 < timeout:
            if hasattr(os, "wait4"):
                pid, status, usage = os.wait4(child.pid, os.WNOHANG)
                if pid:
                    p.code = child.returncode = os.waitstatus_to_exitcode(status)
                    p.rss_mb = usage.ru_maxrss / 1024.0
            else:
                p.code = child.poll()
            if p.code is None:
                time.sleep(0.05)
        if p.code is None:
            child.kill()
            child.wait()
    p.seconds = time.monotonic() - t0
    p.log = "\n".join(ANSI.sub("", f.read_text(encoding="utf-8", errors="replace")) for f in logs)
    return p


def binary(build: Path, name: str) -> Path:
    for sub in ("bin", "bin/RelWithDebInfo", "bin/Release", "bin/Debug", "."):  # the last: an unpacked package
        if (build / sub / (name + EXE)).is_file():
            return (build / sub / (name + EXE)).resolve()
    raise InfraError(f"{name}{EXE} is not built in {build}/bin")


def cmake_cache(build: Path) -> dict[str, str]:
    cache = build / "CMakeCache.txt"
    if not cache.is_file():
        raise InfraError(f"{build} is not a configured CMake build directory")
    return dict(re.findall(r"^([\w.+-]+):[A-Z_]+=(.*)$", cache.read_text(encoding="utf-8", errors="replace"), re.M))


def need_display() -> None:
    if sys.platform.startswith("linux") and not (os.environ.get("DISPLAY") or os.environ.get("WAYLAND_DISPLAY")):
        raise InfraError("no display: run under xvfb-run -a -s '-screen 0 1280x720x24'")


def shipped_maps() -> list[str]:
    """The maps of the Play Offline picker (content/defs/maps.gdf), in file order."""
    text = re.sub(r"//[^\n]*", "", (CONTENT / "defs" / "maps.gdf").read_text(encoding="utf-8"))
    return re.findall(r"^\s*map\s+(\w+)\s*\{", text, re.M)


def map_list(spec: str, bases: Sequence[Path]) -> list[str]:
    """`shipped` or a comma-separated list of maps; every one must be compiled in one of the content directories."""
    names = shipped_maps() if spec == "shipped" else [n for n in spec.split(",") if n]
    missing = [n for n in names if not any((b / "maps" / f"{n}.gbsp").is_file() for b in bases)]
    if missing or not names:
        raise InfraError(f"maps not compiled in {bases[0]}: {', '.join(missing) or spec} (tools/build_content.py)")
    return names


@dataclass
class Report:
    """Findings of one check, printed as they appear; finish() gives the exit status."""
    tool: str
    json_path: Path | None = None
    findings: list[str] = field(default_factory=list)

    def fail(self, message: str) -> None:
        self.findings.append(message)
        print(f"{self.tool}: FAIL {message}", flush=True)

    def say(self, message: str) -> None:
        print(f"  {message}", flush=True)

    def finish(self, summary: str, **data: Any) -> int:
        ok = not self.findings
        print(f"{self.tool}: {'OK' if ok else 'FAIL'} ({summary})")
        if self.json_path:
            self.json_path.parent.mkdir(parents=True, exist_ok=True)
            doc = {"tool": self.tool, "ok": ok, "summary": summary, "findings": self.findings, **data}
            self.json_path.write_text(json.dumps(doc, indent=1) + "\n", encoding="utf-8")
        return 0 if ok else 1


def absolute(path: str) -> Path:
    return Path(path).resolve()


def arguments(doc: str | None) -> argparse.ArgumentParser:
    ap = argparse.ArgumentParser(description=doc, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--build", type=absolute, default=ROOT / "build" / "linux-gcc",
                    help="build directory with bin/ and base/ (default build/linux-gcc)")
    ap.add_argument("--out", type=absolute, help="directory for logs and results (default <build>/<tool>)")
    ap.add_argument("--json", type=absolute, help="also write the result to this file")
    return ap


def parse(ap: argparse.ArgumentParser) -> tuple[argparse.Namespace, Report]:
    a = ap.parse_args()
    tool = Path(sys.argv[0]).stem
    a.out = a.out or a.build / tool
    a.out.mkdir(parents=True, exist_ok=True)
    return a, Report(tool, a.json)


def main_status(main: Callable[[], int]) -> None:
    """Runs a tool's main(): exit status 0 ok, 1 findings, 2 usage or infrastructure error."""
    try:
        sys.exit(main())
    except InfraError as e:
        print(f"{Path(sys.argv[0]).stem}: error: {e}", file=sys.stderr)
        sys.exit(2)
