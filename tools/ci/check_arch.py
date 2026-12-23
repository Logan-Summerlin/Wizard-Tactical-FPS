#!/usr/bin/env python3
"""Architecture rules that the compiler cannot check: which module may include which, where platform and third-party
headers belong, and the constructs that runtime code and the deterministic simulation (game/shared) must not use.

A new module needs an entry in MODULES. An exception to a rule goes into the rule's `except_in`, with its reason.
Rules match code only: comments never count, string literals only where a rule says so.
"""
from __future__ import annotations

import re
import sys
from dataclasses import dataclass
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

HEADLESS = ("engine/formats", "engine/core", "engine/fs", "engine/bsp", "engine/collision", "engine/anim", "engine/net",
            "engine/nav")
ENGINE = (*HEADLESS, "engine/platform", "engine/render", "engine/audio")

# Module -> what its files may include besides the module itself. The longest matching path is a file's module.
MODULES: dict[str, tuple[str, ...]] = {
    "engine/formats": (),
    "engine/core": ("engine/formats",),
    "engine/fs": ("engine/formats", "engine/core"),
    "engine/bsp": ("engine/formats", "engine/core", "engine/fs"),
    "engine/collision": ("engine/formats", "engine/core", "engine/bsp"),
    "engine/anim": ("engine/formats", "engine/core", "engine/fs"),
    "engine/net": ("engine/formats", "engine/core"),
    "engine/nav": ("engine/formats", "engine/core"),
    "engine/platform": ("engine/formats", "engine/core"),
    "engine/audio": ("engine/formats", "engine/core", "engine/fs"),
    "engine/render": ("engine/formats", "engine/core", "engine/fs", "engine/bsp", "engine/collision", "engine/anim",
                      "engine/platform"),
    "game/shared": ("engine/formats", "engine/core", "engine/fs", "engine/bsp", "engine/collision", "engine/anim"),
    "game/server": (*HEADLESS, "game/shared"),
    "game/client_net": (*HEADLESS, "game/shared"),
    "game/client": (*ENGINE, "game/shared", "game/server", "game/client_net"),
    "apps/spellstrike": (*ENGINE, "game"),
    "apps/spellstrike_ds": (*HEADLESS, "game/shared", "game/server"),
    "apps/spike_netsim": (*HEADLESS, "game/shared", "game/server", "game/client_net"),
    "apps/modelview": ENGINE,
    "examples/sandbox/code": HEADLESS,
    "examples/sandbox/host": (*HEADLESS, "examples/sandbox/code"),
    "tools/movelab": (*HEADLESS, "game/shared", "game/server"),
    "tools/defc": HEADLESS,
    "tools/grimc": HEADLESS,
    "tools/modelc": HEADLESS,
    "tools/pakc": HEADLESS,
    "tools/texc": HEADLESS,
    "tests": HEADLESS,
    "tests/unit": (*HEADLESS, "game/shared", "game/server", "game/client_net", "tools", "tests",
                   "examples/sandbox/code"),
    "tests/client": (*ENGINE, "game", "tests"),
    "tests/fuzz": (*ENGINE, "game/shared", "tools"),
}

RUNTIME = r"(engine|game|apps|examples)/"
SHARED = r"game/shared/"


@dataclass(frozen=True)
class Rule:
    why: str
    pattern: str
    applies_to: str = ""  # regex at the start of the path
    except_in: str = ""   # regex anywhere in the path
    strings: bool = False  # string literals count too


# Matched against the path of an #include, in lower case.
HEADER_RULES = (
    Rule("only engine/platform uses SDL", r"sdl3?/|sdl", except_in="^engine/platform/"),
    Rule("Windows headers belong in *_win32 and *_d3d11 files",
         r"(windows|winsock2|ws2tcpip|win(base|user)|psapi|io|direct|conio|process|shlobj|shellapi|objbase|dbghelp|"
         r"timeapi|mmsystem|dwmapi|d3d\w*|dxgi\w*)\.h$", except_in=r"_win32\.|_d3d11\.|^tests/"),
    Rule("POSIX headers belong in *_posix files",
         r"(unistd|pthread|fcntl|dirent|poll|dlfcn|termios|sched|semaphore|spawn|netdb|execinfo|pwd|syslog)\.h$|"
         r"(sys|netinet|arpa|mach)/", except_in=r"_posix\.|^tests/"),
    Rule("OpenGL headers belong in *_gl files", r"(gl|opengl|gles\d*|egl|khr|glad)/|gl(ext|corearb)\.h$",
         except_in=r"_gl\."),
    Rule("only engine/render uses sokol", r"sokol_", except_in="^engine/render/"),
    Rule("only engine/audio uses miniaudio", r"miniaudio", except_in="^engine/audio/"),
    Rule("only engine/net uses the network libraries", r"(enet|steam)/", except_in="^engine/net/"),
    Rule("only engine/nav and grimc's navmesh bake use Detour and Recast", r"(detour|recast)",
         except_in=r"^engine/nav/|^tools/grimc/navmesh_bake\."),
    Rule("Tracy stays behind the macros of engine/core/profile.h", r"(client/|common/)?tracy",
         except_in=r"^engine/core/profile\."),
    Rule("runtime code has no streams, exceptions, regexes or locales",
         r"(iostream|sstream|fstream|iomanip|ostream|istream|stdexcept|exception|typeinfo|regex|locale)$", RUNTIME),
    Rule("the simulation reads no cvars, clocks or standard random engines",
         r"engine/core/(cvar|time)\.h$|(chrono|ctime|time\.h|random)$", SHARED),
)

ALLOCATING = (r"\bstd::(vector|w?string|basic_string|(unordered_)?(multi)?(map|set)|deque|(forward_)?list|function|"
              r"(shared|unique)_ptr|make_(shared|unique))\b")
LIBM = (r"(a?(sin|cos|tan)h?|atan2|exp(2|m1)?|log(2|10|1p)?|pow|cbrt|hypot|erf|tgamma)[fl]?\s*\(")
C_CALL = r"(?<![\w.>:])(?:std::)?"

# Matched against the code.
CODE_RULES = (
    # Exception: the Windows console cannot be polled, so the server reads it on a thread of its own.
    Rule("threads come from the platform layer",
         r"\bstd::j?thread\b(?!\s*::\s*hardware_concurrency)|\bstd::async\b|"
         r"\b(pthread_create|CreateThread|_beginthreadex)\s*\(",
         RUNTIME, r"^engine/platform/|^apps/spellstrike_ds/ds_sys_win32\.cpp$"),
    Rule("runtime memory comes from the tagged heaps (engine/core/memory.h)",
         r"((?<=return )|(?<!\w ))" + C_CALL + r"(malloc|calloc|realloc|free|aligned_alloc|posix_memalign|strdup)\s*\(|"
         r"(?<!<)\bnew\b(?!\s*\((?!\s*std::nothrow))|(?<!operator )\bdelete\b(?!\s*;)", RUNTIME,
         r"^engine/core/memory\.cpp$"),
    # Exception: the collision builder makes fixtures for tests and movelab, never per tick.
    Rule("runtime code uses the engine's containers, not allocating standard ones", ALLOCATING, RUNTIME,
         r"^engine/collision/collision_builder\."),
    Rule("the engine names no game: identity comes from the project manifest", r"(?i)spell\s*strike", "engine/",
         strings=True),
    Rule("a header opens no namespace for its includers", r"(?m)^using\s+namespace\b", r"(?!tests/).*\.h$"),
    Rule("the simulation reads no cvars", r"\bCvar\b|\bcvar_\w+\s*\(", SHARED),
    Rule("the simulation counts ticks and reads no clock",
         r"\bstd::chrono\b|\b(time_seconds|time_nanoseconds|sleep_ms|sleep_precise)\s*\(|" + C_CALL
         + r"(time|clock)\s*\(\s*(nullptr|NULL|0)?\s*\)", SHARED),
    Rule("randomness comes from grim::rng_stream(seed, keys)",
         C_CALL + r"(s?rand|s?random|[dl]rand48)\s*\(|"
         r"\b(random_device|mt19937\w*|\w+_random_engine|\w+_distribution)\b",
         SHARED),
    Rule("libm differs between platforms: use grim::det_* (engine/core/math_scalar.h)", C_CALL + LIBM, SHARED),
    Rule("the simulation has no mutable statics or globals: state lives in the world",
         r"(?m)^\s*(static|thread_local)\s+(?!const\b|constexpr\b|inline\b)[\w:<>,*& ]+?\s[*&]?\w+(\[[^\]]*\])*"
         r"\s*(=|;|\{[^}]*\};)|\bg_\w+", SHARED),
    Rule("std::hash differs between platforms", r"\bstd::hash\b", SHARED),
)

COMMENT = re.compile(r'//[^\n]*|/\*.*?\*/|(R"(\w*)\(.*?\)\2"|"(?:\\.|[^"\\\n])*"|(?<!\w)\'(?:\\.|[^\'\\\n])+\')', re.S)
INCLUDE = re.compile(r'^[ \t]*#[ \t]*include[ \t]*[<"]([^">]+)[">]', re.M)


def blank(text: str, strings: bool) -> str:
    """The code with comments (and, unless `strings`, literals) replaced by their newlines."""
    return COMMENT.sub(lambda m: m[0] if strings and m[1] else "\n" * m[0].count("\n") + ('""' if m[1] else " "), text)


def module_of(path: str) -> str | None:
    return max((m for m in MODULES if path.startswith(m + "/")), key=len, default=None)


def check_file(path: str, text: str) -> list[tuple[int, str]]:
    """(line, problem) of every violation in one source file."""
    module = module_of(path)
    if module is None:
        return [(1, "the file belongs to no module of tools/ci/check_arch.py")]
    found = []

    def line(offset: int, of: str) -> int:
        return of.count("\n", 0, offset) + 1

    def applies(rule: Rule) -> bool:
        return bool(re.match(rule.applies_to, path)) and not (rule.except_in and re.search(rule.except_in, path))

    with_strings = blank(text, strings=True)
    for m in INCLUDE.finditer(with_strings):
        header, at = m[1], line(m.start(1), with_strings)
        target = module_of(header)
        if target and target != module and not any(target == a or target.startswith(a + "/") for a in MODULES[module]):
            found.append((at, f"{module} must not include {target} ({header})"))
        found += [(at, f"{header}: {r.why}") for r in HEADER_RULES
                  if applies(r) and re.match(r.pattern, header.lower())]
    code = {True: with_strings, False: blank(text, strings=False)}
    for rule in filter(applies, CODE_RULES):
        source = code[rule.strings]
        found += [(line(m.start() + len(m[0]) - len(m[0].lstrip()), source), f"'{m[0].strip()}': {rule.why}")
                  for m in re.finditer(rule.pattern, source)]
    return found


def main() -> int:
    files = [f for d in ("engine", "game", "apps", "examples", "tools", "tests") for f in sorted((ROOT / d).rglob("*"))
             if f.suffix in (".h", ".cpp") and not f.is_relative_to(ROOT / "tools" / "bin")]
    problems = [f"{path}:{at}: {what}" for f in files for path in [f.relative_to(ROOT).as_posix()]
                for at, what in check_file(path, f.read_text(encoding="utf-8"))]
    print("\n".join([*problems, f"check_arch: {len(files)} files, {len(problems)} problems"]))
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
