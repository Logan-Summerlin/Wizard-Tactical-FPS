#!/usr/bin/env python3
"""Architecture checks (QA principles section 11; docs/design/architecture.md
sections 2-4; ADR-0001).

Every rule lives in tools/ci/arch_rules.json and carries a "why". Checks:

  layering           #include edges between components (engine/core, game/shared,
                     tools/grimc, ...) against the allowed dependency matrix.
  include-cycle      cycles in the component include graph.
  unknown-component  a source file outside every declared component (a new module
                     needs a component and a layering rule: an explicit decision).
  header rules       platform isolation and third-party ownership: SDL only in
                     engine/platform, windows.h / D3D in *_win32 / *_d3d11 files,
                     POSIX headers in *_posix files, GL headers in *_gl files,
                     sokol in engine/render, miniaudio in engine/audio, ENet in
                     engine/net, ...; game/shared determinism (no cvar / clock /
                     <random> headers).
  token rules        runtime subset (no throw/try/catch, no dynamic_cast/typeid,
                     threads only in the job system and platform layer, no raw
                     malloc/free/new/delete outside the allocator, no allocating
                     std containers outside load-time code); game/shared
                     determinism (no cvars, wall clock, rand()/std RNGs, libm
                     transcendental functions).
  statement rules    game/shared: mutable static / namespace-scope state and
                     default-constructed (unseeded) RNGs in function bodies
                     (heuristic parser: "where detectable").
  cmake-*            target graph parsed from grim_add_module / grim_add_executable /
                     grim_tool / add_library / add_executable / target_link_libraries
                     (DEPS / PRIVATE_DEPS): unknown dependencies, cycles, link edges
                     against the layering matrix, banned targets in link closures
                     (the dedicated server never links SDL3 / sokol / miniaudio), and
                     every #include of another target's header -- first or third
                     party -- backed by a (transitive) link dependency of the
                     including target, including third-party headers that leak
                     through a header from a PRIVATE dependency. A third-party
                     header belongs to the target whose include directory holds
                     it in the tree (third_party/<lib>/...), or, for libraries
                     from vcpkg (ADR-0015, not in the tree), to the target that
                     cmake.third_party_headers in arch_rules.json maps its
                     include path to.

Findings in files matched by an "allowlist" entry (rule + file glob + why) are
not reported; allowlist entries that no longer match anything are warnings.

Usage:
    python3 tools/ci/check_arch.py                    # whole tree, human output
    python3 tools/ci/check_arch.py --json out.json    # + machine-readable report
    python3 tools/ci/check_arch.py --only engine/render/render.cpp   # findings in a path
    python3 tools/ci/check_arch.py --check layering --check cmake-include-unlinked
    python3 tools/ci/check_arch.py --list-rules       # every rule id with its why
    python3 tools/ci/check_arch.py --root DIR --rules FILE   # another tree (tests)

Output: one line per finding "path:line: [check] message", then
"check_arch: OK (...)" or "check_arch: FAIL (...)". Exit code 0 = no errors
(warnings allowed), 1 = errors, 2 = usage / configuration error.

The C++ scanner is regex based: comments and string/character literals
(including raw strings) are blanked before token rules run, so text in comments
and strings never triggers a rule. Code inside "#if 0" is still scanned.
"""
from __future__ import annotations

import argparse
import bisect
import fnmatch
import json
import os
import re
import sys
import time
from dataclasses import dataclass, field
from pathlib import Path

TOOL = "check_arch"
SCRIPT_DIR = Path(__file__).resolve().parent
DEFAULT_ROOT = SCRIPT_DIR.parents[1]
DEFAULT_RULES = SCRIPT_DIR / "arch_rules.json"


# ---------------------------------------------------------------------------
# Output contract shared by the tools/ci check scripts (check_suppressions.py
# and check_goldens.py import Report from here).
# ---------------------------------------------------------------------------
class Report:
    """Collects findings and writes the human / JSON output of a check tool."""

    def __init__(self, tool: str):
        self.tool = tool
        self.t0 = time.monotonic()
        self.findings: list[dict] = []
        self.skipped: list[dict] = []
        self.counts: dict[str, int] = {}

    def add(self, check: str, message: str, *, file: str | None = None, line: int | None = None,
            severity: str = "error", subsystem: str | None = None, expected: str | None = None,
            actual: str | None = None, repro: str | None = None) -> None:
        if file is not None:
            file = file.replace("\\", "/")
        self.findings.append({
            "severity": severity,
            "subsystem": subsystem or subsystem_of(file),
            "file": file,
            "line": line,
            "check": check,
            "message": message,
            "expected": expected,
            "actual": actual,
            "repro": repro,
        })

    def skip(self, what: str, reason: str) -> None:
        self.skipped.append({"what": what, "reason": reason})

    def count(self, key: str, n: int = 1) -> None:
        self.counts[key] = self.counts.get(key, 0) + n

    def errors(self) -> int:
        return sum(1 for f in self.findings if f["severity"] == "error")

    @property
    def ok(self) -> bool:
        return self.errors() == 0

    def finish(self, summary: str, json_path: str | None = None, quiet: bool = False) -> int:
        self.findings.sort(key=lambda f: (f["file"] or "", f["line"] or 0, f["check"], f["message"]))
        for key in ("error", "warning", "info"):
            self.counts["findings_" + key] = sum(1 for f in self.findings if f["severity"] == key)
        status = "OK" if self.ok else "FAIL"
        if not quiet:
            for f in self.findings:
                where = f"{f['file'] or '.'}:{f['line'] or 0}"
                sev = "" if f["severity"] == "error" else f["severity"] + ": "
                print(f"{where}: [{f['check']}] {sev}{f['message']}")
            for s in self.skipped:
                print(f"{self.tool}: skipped: {s['what']}: {s['reason']}")
        print(f"{self.tool}: {status} ({summary})")
        if json_path:
            doc = {
                "tool": self.tool,
                "ok": self.ok,
                "summary": summary,
                "duration_s": round(time.monotonic() - self.t0, 3),
                "counts": self.counts,
                "findings": self.findings,
                "skipped": self.skipped,
            }
            Path(json_path).parent.mkdir(parents=True, exist_ok=True)
            Path(json_path).write_text(json.dumps(doc, indent=2) + "\n", encoding="utf-8")
        return 0 if self.ok else 1


def subsystem_of(path: str | None) -> str:
    if not path:
        return "repo"
    parts = path.replace("\\", "/").split("/")
    if parts[0] in ("engine", "game", "apps", "examples", "tools", "tests") and len(parts) > 2:
        return "/".join(parts[:2])
    if parts[0] == "cmake" or parts[-1] == "CMakeLists.txt":
        return "cmake"
    return parts[0] if len(parts) > 1 else "repo"


# ---------------------------------------------------------------------------
# Path globs: "**" matches any number of directories, "*" one path segment.
# ---------------------------------------------------------------------------
_glob_cache: dict[str, re.Pattern] = {}


def glob_re(pattern: str) -> re.Pattern:
    rx = _glob_cache.get(pattern)
    if rx is None:
        out = []
        i = 0
        while i < len(pattern):
            c = pattern[i]
            if pattern.startswith("**/", i):
                out.append("(?:.*/)?")
                i += 3
                continue
            if pattern.startswith("**", i):
                out.append(".*")
                i += 2
                continue
            if c == "*":
                out.append("[^/]*")
            elif c == "?":
                out.append("[^/]")
            else:
                out.append(re.escape(c))
            i += 1
        rx = re.compile("".join(out) + r"\Z")
        _glob_cache[pattern] = rx
    return rx


def path_matches(path: str, patterns) -> bool:
    if isinstance(patterns, str):
        patterns = [patterns]
    return any(glob_re(p).match(path) for p in patterns)


# ---------------------------------------------------------------------------
# C/C++ lexing: comments, string and character literals.
# ---------------------------------------------------------------------------
_CPP_TOKEN = re.compile(
    r"""
      (?P<raw>(?:u8|[uUL])?R"(?P<delim>[^ ()\\\t\n"]{0,16})\((?P<rawbody>.*?)\)(?P=delim)")
    | (?P<line_comment>//[^\n]*)
    | (?P<block_comment>/\*.*?(?:\*/|\Z))
    | (?P<string>(?:u8|[uUL])?"(?:\\.|[^"\\\n])*"?)
    | (?P<number>(?<![\w])\.?\d(?:[\w.]|'(?=\w)|[eEpP][+-])*)
    | (?P<char>(?:u8|[uUL])?'(?:\\.|[^'\\\n])*'?)
    """,
    re.X | re.S,
)


def _blank(text: str) -> str:
    """Replaces every character except newlines with a space."""
    return re.sub(r"[^\n]", " ", text)


@dataclass
class Lexed:
    code: str          # comments blanked, string literals kept
    blank: str         # comments and literal contents blanked (quotes kept)
    comments: list     # (offset, text) of every comment
    line_starts: list  # offsets of line starts

    def line_of(self, offset: int) -> int:
        return bisect.bisect_right(self.line_starts, offset)


def lex_cpp(text: str) -> Lexed:
    code_parts = []
    blank_parts = []
    comments = []
    pos = 0
    for m in _CPP_TOKEN.finditer(text):
        kind = m.lastgroup
        if kind in ("number", "delim", "rawbody"):
            continue
        s, e = m.span()
        code_parts.append(text[pos:s])
        blank_parts.append(text[pos:s])
        tok = m.group()
        if kind in ("line_comment", "block_comment"):
            comments.append((s, tok))
            code_parts.append(_blank(tok))
            blank_parts.append(_blank(tok))
        elif kind == "raw":
            code_parts.append(tok)
            q = tok.index('"')
            blank_parts.append(tok[: q + 1] + _blank(tok[q + 1 : -1]) + '"')
        else:  # string or char literal
            code_parts.append(tok)
            q = tok.index('"' if kind == "string" else "'")
            closed = len(tok) > q + 1 and tok[-1] == tok[q]
            inner = tok[q + 1 : -1] if closed else tok[q + 1 :]
            blank_parts.append(tok[: q + 1] + _blank(inner) + (tok[q] if closed else ""))
        pos = e
    code_parts.append(text[pos:])
    blank_parts.append(text[pos:])
    line_starts = [0] + [m.end() for m in re.finditer(r"\n", text)]
    return Lexed("".join(code_parts), "".join(blank_parts), comments, line_starts)


_PP_LINE = re.compile(r"^[ \t]*#(?:[^\n]*\\\n)*[^\n]*", re.M)
_INCLUDE_LINE = re.compile(r"^[ \t]*#[ \t]*include\b[^\n]*", re.M)
_PP_DIRECTIVE = re.compile(r"^[ \t]*#[ \t]*(\w+)((?:[^\n]*\\\n)*[^\n]*)", re.M)
_INCLUDE_ARG = re.compile(r'[ \t]*([<"])([^>"\n]+)[>"]')
_PLATFORM_GUARD = re.compile(
    r"\b(_WIN32|_WIN64|_MSC_VER|__MINGW32__|__MINGW64__|__unix__|__unix|__linux__|__APPLE__|"
    r"__MACH__|__FreeBSD__|__ANDROID__|__EMSCRIPTEN__|_POSIX_VERSION|GRIM_PLATFORM_\w+)\b"
)


def strip_preprocessor(blank: str) -> str:
    return _PP_LINE.sub(lambda m: _blank(m.group()), blank)


def strip_includes(blank: str) -> str:
    """Blanks #include lines (the header name is not a string literal, and
    "#include <new>" must not look like a new-expression)."""
    return _INCLUDE_LINE.sub(lambda m: _blank(m.group()), blank)


@dataclass
class Include:
    line: int
    delim: str        # '"' or '<'
    path: str         # as written
    guarded: bool     # inside an #if mentioning a platform macro


def parse_includes(lx: Lexed) -> list[Include]:
    out = []
    stack: list[str] = []
    for m in _PP_DIRECTIVE.finditer(lx.code):
        d = m.group(1)
        rest = m.group(2)
        if d in ("if", "ifdef", "ifndef"):
            stack.append(rest)
        elif d in ("elif", "else", "elifdef", "elifndef"):
            if stack:
                stack[-1] = stack[-1] + " " + rest
        elif d == "endif":
            if stack:
                stack.pop()
        elif d == "include":
            im = _INCLUDE_ARG.match(rest)
            if im:
                guarded = any(_PLATFORM_GUARD.search(c) for c in stack)
                out.append(Include(lx.line_of(m.start()), im.group(1), im.group(2).strip(), guarded))
    return out


# ---------------------------------------------------------------------------
# Statement-level heuristics (game/shared): mutable static state, unseeded RNGs.
# ---------------------------------------------------------------------------
_DECL_SKIP = re.compile(
    r"^(using|typedef|template|friend|return|static_assert|namespace|enum|struct|class|union|"
    r"extern|case|default|goto|break|continue|throw|delete|co_return|requires|concept|if|else|"
    r"for|while|do|switch)\b"
)
_ACCESS_LABEL = re.compile(r"^\s*(public|private|protected)\s*:(?!:)")
_ATTRS = re.compile(r"^\s*(\[\[.*?\]\]\s*|alignas\s*\([^)]*\)\s*)+")


@dataclass
class Decl:
    scope: str    # 'ns', 'class', 'func'
    text: str     # declaration text without the initializer body
    offset: int
    init: str | None = None   # brace initializer contents, when the declaration had one


def _top_level(text: str, ch: str) -> int:
    depth = 0
    for i, c in enumerate(text):
        if c in "(<[":
            depth += 1
        elif c in ")>]":
            depth = max(0, depth - 1)
        elif c == ch and depth == 0:
            return i
    return -1


def _classify_brace(head: str, cur: str) -> str:
    h = head.strip()
    h_noattr = _ATTRS.sub("", _ACCESS_LABEL.sub("", h)).strip()
    if cur in ("func", "block"):
        if re.match(r"(static|thread_local)\b", h_noattr) and "(" not in h_noattr.split("=")[0]:
            return "init"
        if re.search(r"(?:^|[^=!<>])=\s*$", h) or re.search(r"[\w\]>]\s*$", h) and \
                not re.search(r"\b(else|do|try|return)\s*$", h) and "(" not in h:
            return "init" if re.match(r"(?:const\s+)?(?:grim::)?\w+\s+\w+\s*=?\s*$", h_noattr) else "block"
        return "func" if cur == "func" else "block"
    if cur in ("init", "enum"):
        return "init"
    if re.search(r"\bnamespace\b", h) or re.match(r'extern\s*"', h):
        return "ns"
    if re.search(r"\boperator\b", h):
        return "func"   # "bool operator==(...) const {": the '=' is not an initializer
    paren = h.find("(")
    eq = _top_level(h, "=")
    if paren >= 0 and (eq < 0 or paren < eq):
        if re.search(r"\b(struct|class|union)\b", h[:paren]) and not re.search(r"\btemplate\b", h[:paren]):
            # "struct X : Base<decltype(f())>" is rare; treat as a class body.
            if not re.search(r"\)\s*(const|noexcept|override|final|->.*)?\s*$", h):
                return "class"
        return "func"
    if re.search(r"\benum\b", h):
        return "enum"
    if re.search(r"\b(struct|class|union)\b", h) and eq < 0:
        return "class"
    if eq >= 0 or re.search(r"[\w\]>]\s*$", h):
        return "init"
    return "block"


def iter_declarations(blank: str):
    """Yields Decl for statements ending in ';' and for heads of brace
    initializers, with the scope they appear in. Expects preprocessor lines
    to be blanked already."""
    stack: list[tuple[str, int, str]] = []   # (kind, open offset, head)
    head_start = 0
    pending_init: Decl | None = None
    for m in re.finditer(r"[{};]", blank):
        ch = m.group()
        pos = m.start()
        cur = stack[-1][0] if stack else "ns"
        if ch == "{":
            head = blank[head_start:pos]
            kind = _classify_brace(head, cur)
            if kind == "init" and cur in ("init", "enum"):
                stack.append(("nested", pos, head))
            else:
                stack.append((kind, pos, head))
            head_start = pos + 1
        elif ch == "}":
            if stack:
                kind, start, head = stack.pop()
                parent = stack[-1][0] if stack else "ns"
                if kind == "init" and parent in ("ns", "class", "func", "block"):
                    scope = "func" if parent == "block" else parent
                    off = start - len(head) + (len(head) - len(head.lstrip()))
                    pending_init = Decl(scope, head.strip(), off, blank[start + 1 : pos].strip())
                    yield pending_init
            head_start = pos + 1
        else:  # ';'
            if cur in ("init", "nested", "enum"):
                continue
            head = blank[head_start:pos]
            head_start = pos + 1
            text = head.strip()
            if not text:
                continue
            if pending_init is not None and text.startswith(","):
                pending_init = None
                continue
            pending_init = None
            scope = "func" if cur == "block" else cur
            off = pos - len(head) + (len(head) - len(head.lstrip()))
            yield Decl(scope, text, off)


def _decl_core(text: str) -> str:
    t = _ACCESS_LABEL.sub("", text)
    t = _ATTRS.sub("", t).strip()
    return t


def is_mutable_static(d: Decl) -> bool:
    t = _decl_core(d.text)
    if not t or _DECL_SKIP.match(t):
        return False
    is_static = re.match(r"(?:inline\s+)?(static|thread_local)\b", t) is not None or \
        re.match(r"(?:static\s+)?(?:inline\s+)?thread_local\b", t) is not None
    if d.scope in ("class", "func") and not is_static:
        return False
    if d.scope == "ns" and re.match(r"(inline\s+)?(constexpr|consteval)\b", t):
        return False
    decl = t
    eq = _top_level(t, "=")
    if eq >= 0:
        decl = t[:eq]
    if "(" in decl:
        return False   # function declaration (or direct-initialised object: not detectable)
    if "operator" in decl:
        return False
    words = re.findall(r"[A-Za-z_]\w*", decl)
    if len([w for w in words if w not in ("static", "inline", "thread_local", "const", "constexpr",
                                          "constinit", "volatile", "mutable")]) < 2:
        return False   # needs a type and a name
    if re.search(r"\bconstexpr\b", decl):
        return False
    if re.search(r"&\s*\w+\s*(\[.*\])?\s*$", decl):
        return False   # reference binding
    if re.search(r"\bconst\b", decl):
        if "*" in decl:
            return re.search(r"\*\s*const\b", decl) is None
        return False
    return True


def is_unseeded_rng(d: Decl, types: list[str], code: str = "") -> bool:
    """A function-local RNG that is default-constructed and not seeded or
    assigned in the next few statements ("Rng r; r.pcg.seed(a, b);" is fine)."""
    if d.scope != "func":
        return False
    t = _decl_core(d.text)
    alt = "|".join(re.escape(x) for x in types)
    m = re.match(rf"(?:static\s+)?(?:const\s+)?(?:grim::)?(?:{alt})\s+(?P<name>\w+)\s*(?P<rest>.*)$", t, re.S)
    if not m:
        return False
    rest = m.group("rest").strip()
    if d.init is not None:
        unseeded = rest in ("", "=") and d.init == ""
    elif rest == "":
        unseeded = True
    else:
        unseeded = re.fullmatch(rf"=\s*(?:grim::)?(?:{alt})\s*(\(\s*\)|\{{\s*\}})", rest) is not None
    if not unseeded:
        return False
    after = code[d.offset + len(d.text) : d.offset + len(d.text) + 600]
    name = re.escape(m.group("name"))
    seeded = re.search(rf"\b{name}\s*(?:\.\s*(?:pcg\s*\.\s*)?seed\s*\(|=(?!=))", after)
    return seeded is None


# ---------------------------------------------------------------------------
# Minimal CMake evaluator (enough for this repository's build files).
# ---------------------------------------------------------------------------
_CMAKE_TOKEN = re.compile(
    r"""
      (?P<bcomment>\#\[(?P<eq>=*)\[.*?\](?P=eq)\])
    | (?P<comment>\#[^\n]*)
    | (?P<quoted>"(?:\\.|[^"\\])*")
    | (?P<barg>\[(?P<eq2>=*)\[.*?\](?P=eq2)\])
    | (?P<lp>\()
    | (?P<rp>\))
    | (?P<nl>\n)
    | (?P<ws>[ \t\r]+)
    | (?P<word>(?:\\.|[^\s()#"\\])+)
    """,
    re.X | re.S,
)


@dataclass
class CMakeArg:
    text: str
    quoted: bool
    line: int


@dataclass
class CMakeCmd:
    name: str
    args: list
    line: int


def parse_cmake(text: str) -> list[CMakeCmd]:
    cmds = []
    line = 1
    name = None
    name_line = 0
    depth = 0
    args: list[CMakeArg] = []
    for m in _CMAKE_TOKEN.finditer(text):
        kind = m.lastgroup
        tok = m.group()
        if kind in ("eq", "eq2"):
            continue
        if kind == "nl":
            line += 1
            continue
        tok_line = line
        line += tok.count("\n")
        if kind in ("comment", "bcomment", "ws"):
            continue
        if depth == 0:
            if kind == "word":
                name = tok
                name_line = tok_line
            elif kind == "lp" and name is not None:
                depth = 1
                args = []
            else:
                name = None
            continue
        if kind == "lp":
            depth += 1
            args.append(CMakeArg("(", False, tok_line))
        elif kind == "rp":
            depth -= 1
            if depth == 0:
                cmds.append(CMakeCmd(name.lower(), args, name_line))
                name = None
            else:
                args.append(CMakeArg(")", False, tok_line))
        elif kind == "quoted":
            args.append(CMakeArg(tok[1:-1], True, tok_line))
        elif kind == "barg":
            args.append(CMakeArg(tok, True, tok_line))
        else:
            args.append(CMakeArg(tok, False, tok_line))
    return cmds


_VAR_REF = re.compile(r"\$\{([^${}]*)\}")


def expand(text: str, scope: dict) -> str:
    for _ in range(10):
        new = _VAR_REF.sub(lambda m: scope.get(m.group(1), ""), text)
        if new == text:
            break
        text = new
    return text


def expand_args(args: list, scope: dict) -> list[tuple[str, int]]:
    out = []
    for a in args:
        if a.quoted:
            out.append((expand(a.text, scope), a.line))
        else:
            for part in expand(a.text, scope).split(";"):
                if part:
                    out.append((part, a.line))
    return out


@dataclass
class Target:
    name: str
    kind: str                     # 'static', 'interface', 'exe'
    file: str                     # CMake file (repo-relative)
    line: int
    deps: list = field(default_factory=list)          # (name, visibility, file, line)
    include_dirs: list = field(default_factory=list)  # (abs dir, visibility)


@dataclass
class Owner:
    prefix: str                   # repo-relative dir with trailing '/', or a file path
    target: str
    exclude: re.Pattern | None = None
    sources_only: bool = False    # test dirs: headers are shared helpers


class CMakeModel:
    def __init__(self, root: Path, cfg: dict, report: Report):
        self.root = root
        self.cfg = cfg
        self.report = report
        self.targets: dict[str, Target] = {}
        self.owners: list[Owner] = []
        self.scopes: dict[str, dict] = {}
        self.files_read: list[str] = []
        self._closure_cache: dict[tuple[str, bool], set] = {}

    # -- evaluation -------------------------------------------------------
    def rel(self, p: Path | str) -> str:
        try:
            return Path(p).resolve().relative_to(self.root.resolve()).as_posix()
        except ValueError:
            return Path(p).as_posix()

    def load(self) -> None:
        entry = self.root / self.cfg.get("entry", "CMakeLists.txt")
        if not entry.is_file():
            raise FileNotFoundError(f"{entry} not found")
        root_s = self.root.resolve().as_posix()
        scope = {
            "CMAKE_SOURCE_DIR": root_s, "PROJECT_SOURCE_DIR": root_s,
            "CMAKE_BINARY_DIR": root_s + "/<build>", "CMAKE_DL_LIBS": "",
        }
        self._eval_file(entry, scope)
        self._apply_test_conventions()
        for d, tgt in self.cfg.get("dir_owners", {}).items():
            self.owners.append(Owner(d.rstrip("/") + "/", tgt))
        self.owners.sort(key=lambda o: -len(o.prefix))

    def _eval_file(self, path: Path, scope: dict) -> None:
        rel = self.rel(path)
        self.files_read.append(rel)
        cur_dir = path.parent.resolve().as_posix()
        scope = dict(scope)
        scope["CMAKE_CURRENT_SOURCE_DIR"] = cur_dir
        scope["CMAKE_CURRENT_LIST_DIR"] = cur_dir
        try:
            text = path.read_text(encoding="utf-8", errors="replace")
        except OSError as e:
            self.report.add("cmake-parse", f"cannot read {rel}: {e}", file=rel)
            return
        block = 0
        for cmd in parse_cmake(text):
            n = cmd.name
            if n in ("function", "macro", "foreach", "while"):
                block += 1
                continue
            if n in ("endfunction", "endmacro", "endforeach", "endwhile"):
                block = max(0, block - 1)
                continue
            if block:
                continue
            args = expand_args(cmd.args, scope)
            vals = [a for a, _ in args]
            handler = getattr(self, "_cmd_" + n, None)
            if handler is not None:
                handler(vals, args, cmd, rel, scope, cur_dir)
        self.scopes[rel] = scope

    def _cmd_set(self, vals, args, cmd, rel, scope, cur_dir):
        if not vals:
            return
        name, rest = vals[0], vals[1:]
        if "CACHE" in rest:
            rest = rest[: rest.index("CACHE")]
            if name in scope:
                return
        rest = [v for v in rest if v != "PARENT_SCOPE"]
        scope[name] = ";".join(rest)

    def _cmd_option(self, vals, args, cmd, rel, scope, cur_dir):
        if vals and vals[0] not in scope:
            scope[vals[0]] = vals[2] if len(vals) > 2 else "OFF"

    def _cmd_add_subdirectory(self, vals, args, cmd, rel, scope, cur_dir):
        if not vals:
            return
        sub = Path(vals[0])
        if not sub.is_absolute():
            sub = Path(cur_dir) / sub
        sub_rel = self.rel(sub)
        if path_matches(sub_rel, self.cfg.get("skip_subdirectories", [])):
            return
        lists = sub / "CMakeLists.txt"
        if lists.is_file():
            self._eval_file(lists, scope)

    def _define(self, name, kind, rel, line) -> Target:
        t = self.targets.get(name)
        if t is None:
            t = Target(name, kind, rel, line)
            self.targets[name] = t
        return t

    def _add_deps(self, t: Target, items, vis, rel):
        for item, line in items:
            t.deps.append((item, vis, rel, line))

    def _cmd_add_library(self, vals, args, cmd, rel, scope, cur_dir):
        if not vals:
            return
        kinds = {"STATIC", "SHARED", "MODULE", "OBJECT", "INTERFACE", "IMPORTED", "ALIAS", "UNKNOWN"}
        kind = "static"
        srcs = []
        for v in vals[1:]:
            if v in kinds:
                kind = "interface" if v in ("INTERFACE", "IMPORTED", "ALIAS") else "static"
            elif v not in ("EXCLUDE_FROM_ALL", "GLOBAL"):
                srcs.append(v)
        self._define(vals[0], kind, rel, cmd.line)
        self._own_sources(vals[0], srcs, cur_dir)

    def _cmd_add_executable(self, vals, args, cmd, rel, scope, cur_dir):
        if not vals:
            return
        self._define(vals[0], "exe", rel, cmd.line)
        srcs = [v for v in vals[1:] if v not in ("WIN32", "MACOSX_BUNDLE", "EXCLUDE_FROM_ALL")]
        self._own_sources(vals[0], srcs, cur_dir)

    def _own_sources(self, target, srcs, cur_dir):
        for s in srcs:
            if "$<" in s or "*" in s:
                continue
            p = Path(s) if Path(s).is_absolute() else Path(cur_dir) / s
            r = self.rel(p)
            if not r.startswith("third_party/") and not r.startswith(".."):
                self.owners.append(Owner(r, target))

    def _cmd_target_link_libraries(self, vals, args, cmd, rel, scope, cur_dir):
        if not args:
            return
        t = self.targets.get(args[0][0])
        if t is None:
            return
        vis = "PUBLIC"
        items = []
        for v, line in args[1:]:
            if v in ("PUBLIC", "PRIVATE", "INTERFACE", "LINK_PUBLIC", "LINK_PRIVATE", "LINK_INTERFACE_LIBRARIES"):
                if items:
                    self._add_deps(t, items, vis, rel)
                    items = []
                vis = {"LINK_PUBLIC": "PUBLIC", "LINK_PRIVATE": "PRIVATE",
                       "LINK_INTERFACE_LIBRARIES": "INTERFACE"}.get(v, v)
            else:
                items.append((v, line))
        self._add_deps(t, items, vis, rel)

    def _cmd_target_include_directories(self, vals, args, cmd, rel, scope, cur_dir):
        if not vals:
            return
        t = self.targets.get(vals[0])
        if t is None:
            return
        vis = "PUBLIC"
        for v in vals[1:]:
            if v in ("SYSTEM", "BEFORE", "AFTER"):
                continue
            if v in ("PUBLIC", "PRIVATE", "INTERFACE"):
                vis = v
                continue
            if "$<" in v:
                continue
            p = Path(v) if Path(v).is_absolute() else Path(cur_dir) / v
            t.include_dirs.append((p.resolve().as_posix(), vis))

    @staticmethod
    def _kw_args(vals, single, multi):
        out = {k: None for k in single}
        out.update({k: [] for k in multi})
        key = None
        for v in vals:
            if v in single or v in multi:
                key = v
                continue
            if key in single:
                out[key] = v
                key = None
            elif key in multi:
                out[key].append(v)
        return out

    def _module_like(self, vals, args, cmd, rel, cur_dir, kind):
        name = vals[0]
        kw = self._kw_args(vals[1:], ("KIND", "DIR", "EXCLUDE_REGEX"), ("DEPS", "PRIVATE_DEPS"))
        t = self._define(name, kind, rel, cmd.line)
        lines = {v: line for v, line in args}
        t.deps += [(d, "PUBLIC" if kind != "exe" else "PRIVATE", rel, lines.get(d, cmd.line)) for d in kw["DEPS"]]
        t.deps += [(d, "PRIVATE", rel, lines.get(d, cmd.line)) for d in kw["PRIVATE_DEPS"]]
        d = kw["DIR"] or cur_dir
        r = self.rel(d).rstrip("/") + "/"
        rx = None
        if kw["EXCLUDE_REGEX"]:
            try:
                rx = re.compile(kw["EXCLUDE_REGEX"])
            except re.error:
                rx = None
        self.owners.append(Owner(r, name, rx))
        t.include_dirs.append((self.root.resolve().as_posix(), "PUBLIC"))

    def _cmd_grim_add_module(self, vals, args, cmd, rel, scope, cur_dir):
        if vals:
            self._module_like(vals, args, cmd, rel, cur_dir, "static")

    def _cmd_grim_add_executable(self, vals, args, cmd, rel, scope, cur_dir):
        if vals:
            self._module_like(vals, args, cmd, rel, cur_dir, "exe")

    def _cmd_grim_tool(self, vals, args, cmd, rel, scope, cur_dir):
        if not vals:
            return
        name = vals[0]
        tool_dir = Path(cur_dir) / name
        r = self.rel(tool_dir).rstrip("/") + "/"
        has_lib = any(p.name != "main.cpp" for p in tool_dir.rglob("*.cpp")) if tool_dir.is_dir() else False
        deps = [(d, line) for d, line in args[1:]]
        exe = self._define(name, "exe", rel, cmd.line)
        if has_lib:
            lib = self._define(name + "_lib", "static", rel, cmd.line)
            lib.deps += [(d, "PUBLIC", rel, line) for d, line in deps]
            exe.deps.append((name + "_lib", "PRIVATE", rel, cmd.line))
            self.owners.append(Owner(r, name + "_lib"))
        else:
            exe.deps += [(d, "PRIVATE", rel, line) for d, line in deps]
            self.owners.append(Owner(r, name))
        self.owners.append(Owner(r + "main.cpp", name))

    def _apply_test_conventions(self) -> None:
        for conv in self.cfg.get("test_dirs", []):
            base = self.root / conv["dir"]
            if not base.is_dir():
                continue
            scope = self.scopes.get(conv.get("cmake_file", conv["dir"] + "/CMakeLists.txt"), {})
            rel_file = conv.get("cmake_file", conv["dir"] + "/CMakeLists.txt")
            for sub in sorted(p for p in base.iterdir() if p.is_dir()):
                if not any(sub.rglob("*.cpp")):
                    continue
                name = sub.name
                tname = conv["target"].format(name=name)
                links = None
                var = conv.get("links_var", "").format(name=name)
                if var and var in scope:
                    links = [x for x in scope[var].split(";") if x]
                if links is None and conv.get("tool_lib") and conv["tool_lib"].format(name=name) in self.targets:
                    links = [conv["tool_lib"].format(name=name)]
                if links is None and conv.get("default_var"):
                    links = [x for x in scope.get(conv["default_var"], "").split(";") if x]
                if links is None:
                    links = list(conv.get("default", []))
                t = self._define(tname, "exe", rel_file, 0)
                t.deps += [(d, "PRIVATE", rel_file, 0) for d in links + conv.get("always", [])]
                self.owners.append(Owner(self.rel(sub).rstrip("/") + "/", tname, sources_only=True))
            loose = conv.get("loose")
            if loose:
                t = self._define(loose["target"], "exe", rel_file, 0)
                deps = []
                for var in loose.get("vars", []):
                    deps += [x for x in scope.get(var, "").split(";") if x]
                deps += [x for x in loose.get("extra", []) if x in self.targets]
                t.deps += [(d, "PRIVATE", rel_file, 0) for d in deps + conv.get("always", [])]
                for f in sorted(base.glob("*.cpp")):
                    self.owners.append(Owner(self.rel(f), loose["target"], sources_only=True))

    # -- queries ----------------------------------------------------------
    def owner_of(self, rel: str) -> str | None:
        is_src = rel.endswith((".cpp", ".c", ".cc"))
        for o in self.owners:
            if o.prefix.endswith("/"):
                if not rel.startswith(o.prefix):
                    continue
            elif rel != o.prefix:
                continue
            if o.exclude is not None and o.exclude.search(str(self.root / rel)):
                continue
            if o.sources_only and not is_src:
                return None
            return o.target
        return None

    def is_external(self, name: str) -> bool:
        if "::" in name or name.startswith(("$<", "-")):
            return True
        return path_matches(name, self.cfg.get("external_libraries", []))

    def deps_of(self, name: str, public_only: bool = False) -> list[str]:
        t = self.targets.get(name)
        if t is None:
            return []
        return [d for d, vis, _, _ in t.deps
                if d in self.targets and (not public_only or vis in ("PUBLIC", "INTERFACE"))]

    def link_closure(self, name: str) -> set[str]:
        key = (name, False)
        if key not in self._closure_cache:
            seen: set[str] = set()
            todo = list(self.deps_of(name))
            while todo:
                d = todo.pop()
                if d in seen:
                    continue
                seen.add(d)
                todo.extend(self.deps_of(d))
            self._closure_cache[key] = seen
        return self._closure_cache[key]

    def usage_closure(self, name: str) -> set[str]:
        """Targets whose PUBLIC/INTERFACE usage requirements (include dirs) reach `name`."""
        key = (name, True)
        if key not in self._closure_cache:
            seen: set[str] = set()
            todo = list(self.deps_of(name))
            while todo:
                d = todo.pop()
                if d in seen:
                    continue
                seen.add(d)
                todo.extend(self.deps_of(d, public_only=True))
            self._closure_cache[key] = seen
        return self._closure_cache[key]

    def link_path(self, src: str, dst_patterns: list[str]) -> list[str] | None:
        """Shortest dependency chain from src to a target matching dst_patterns."""
        prev = {src: None}
        queue = [src]
        while queue:
            cur = queue.pop(0)
            if cur != src and any(fnmatch.fnmatchcase(cur, p) for p in dst_patterns):
                chain = [cur]
                while prev[chain[-1]] is not None:
                    chain.append(prev[chain[-1]])
                return list(reversed(chain))
            for d in self.deps_of(cur):
                if d not in prev:
                    prev[d] = cur
                    queue.append(d)
        return None


def tarjan_sccs(nodes, edges) -> list[list[str]]:
    """Strongly connected components with more than one node (or a self loop)."""
    index = {}
    low = {}
    on_stack = set()
    stack = []
    out = []
    counter = [0]
    sys.setrecursionlimit(max(10000, sys.getrecursionlimit()))

    def visit(v):
        index[v] = low[v] = counter[0]
        counter[0] += 1
        stack.append(v)
        on_stack.add(v)
        for w in edges.get(v, ()):
            if w not in index:
                visit(w)
                low[v] = min(low[v], low[w])
            elif w in on_stack:
                low[v] = min(low[v], index[w])
        if low[v] == index[v]:
            comp = []
            while True:
                w = stack.pop()
                on_stack.discard(w)
                comp.append(w)
                if w == v:
                    break
            if len(comp) > 1 or v in edges.get(v, ()):
                out.append(sorted(comp))

    for v in sorted(nodes):
        if v not in index:
            visit(v)
    return out


def find_cycle(comp: list[str], edges) -> list[str]:
    """One concrete cycle inside a strongly connected component."""
    members = set(comp)
    start = comp[0]
    prev = {start: None}
    queue = [start]
    while queue:
        cur = queue.pop(0)
        for w in sorted(edges.get(cur, ())):
            if w == start:
                chain = [cur]
                while prev[chain[-1]] is not None:
                    chain.append(prev[chain[-1]])
                return list(reversed(chain)) + [start]
            if w in members and w not in prev:
                prev[w] = cur
                queue.append(w)
    return comp + [comp[0]]


# ---------------------------------------------------------------------------
# The checker.
# ---------------------------------------------------------------------------
@dataclass
class SourceFile:
    rel: str
    lexed: Lexed
    includes: list
    component: str | None
    # (Include, resolved first-party rel path or None, third-party owner targets,
    #  third-party header spelled with a repo-rooted path)
    resolved: list = field(default_factory=list)
    _token_code: str | None = None

    @property
    def token_code(self) -> str:
        if self._token_code is None:
            self._token_code = strip_includes(self.lexed.blank)
        return self._token_code


class ArchChecker:
    def __init__(self, root: Path, rules: dict, report: Report):
        self.root = root
        self.rules = rules
        self.report = report
        self.files: dict[str, SourceFile] = {}
        self.allow_hits: dict[int, int] = {}
        self.only: list[str] = []
        self.checks: list[str] = []
        self.components = rules.get("components", [])
        self.groups = rules.get("groups", {})
        self.tp_dirs: list[tuple[str, str]] = []
        self.tp_headers: list[tuple[str, str]] = []   # (include-path glob, target): cmake.third_party_headers
        self.cmake: CMakeModel | None = None
        self.rule_ids: set[str] = set()

    # -- helpers ----------------------------------------------------------
    def emit(self, check: str, message: str, file: str | None, line: int | None, **kw) -> None:
        if self.checks and check not in self.checks:
            return
        if file is not None and self.only and not any(file == o or file.startswith(o.rstrip("/") + "/")
                                                      for o in self.only):
            return
        for i, a in enumerate(self.rules.get("allowlist", [])):
            if a.get("rule") == check and file is not None and path_matches(file, a.get("file", "")):
                self.allow_hits[i] = self.allow_hits.get(i, 0) + 1
                self.report.count("allowlisted")
                return
        kw.setdefault("repro", f"python3 tools/ci/check_arch.py --check {check}"
                      + (f" --only {file}" if file else ""))
        self.report.add(check, message, file=file, line=line, **kw)

    def component_of(self, rel: str) -> str | None:
        """Component of a repo-relative file: the declared component directory
        that contains it with the most path segments; a literal directory beats
        a wildcard one ("tools/movelab" before "tools/*"). The component name of
        a wildcard entry is the matched directory ("tools/grimc")."""
        parts = rel.split("/")
        best = None
        best_rank = (-1, -1)
        for c in self.components:
            segs = c["path"].rstrip("/").split("/")
            if len(parts) <= len(segs):
                continue
            if not all(fnmatch.fnmatchcase(parts[i], segs[i]) for i in range(len(segs))):
                continue
            rank = (len(segs), 0 if any("*" in s for s in segs) else 1)
            if rank > best_rank:
                best_rank = rank
                best = "/".join(parts[: len(segs)])
        return best

    def expand_targets(self, entries: list[str]) -> list[str]:
        out = []
        for e in entries:
            if e.startswith("@"):
                out += self.groups.get(e[1:], [])
            else:
                out.append(e)
        return out

    def layer_rule(self, comp: str) -> dict | None:
        for r in self.rules.get("layering", []):
            if any(fnmatch.fnmatchcase(comp, p) for p in r["from"]):
                return r
        return None

    def may_include(self, src: str, dst: str) -> tuple[bool, dict | None]:
        if src == dst:
            return True, None
        r = self.layer_rule(src)
        if r is None:
            return False, None
        return any(fnmatch.fnmatchcase(dst, p) for p in self.expand_targets(r["may_include"])), r

    # -- scanning ---------------------------------------------------------
    def scan(self) -> None:
        scan = self.rules["scan"]
        exts = tuple(scan["extensions"])
        excludes = scan.get("exclude", [])
        for top in scan["roots"]:
            base = self.root / top
            if not base.is_dir():
                self.report.skip(top, "directory does not exist")
                continue
            for dirpath, dirnames, filenames in os.walk(base):
                dirnames.sort()
                for fn in sorted(filenames):
                    if not fn.endswith(exts):
                        continue
                    p = Path(dirpath) / fn
                    rel = p.relative_to(self.root).as_posix()
                    if path_matches(rel, excludes):
                        continue
                    try:
                        text = p.read_text(encoding="utf-8", errors="replace")
                    except OSError:
                        # The tree may change under us (other agents writing game code).
                        self.report.skip(rel, "file vanished while scanning")
                        continue
                    lx = lex_cpp(text)
                    self.files[rel] = SourceFile(rel, lx, parse_includes(lx), self.component_of(rel))
        self.report.count("files_scanned", len(self.files))

    def load_third_party_dirs(self) -> None:
        if self.cmake is None:
            return
        root_s = self.root.resolve().as_posix() + "/"
        for t in self.cmake.targets.values():
            for d, _ in t.include_dirs:
                if d.startswith(root_s) and d[len(root_s):].startswith("third_party/"):
                    self.tp_dirs.append((d, t.name))
        for d, tgt in self.rules.get("cmake", {}).get("dir_owners", {}).items():
            if d.startswith("third_party/"):
                self.tp_dirs.append(((self.root / d).resolve().as_posix(), tgt))
        # Libraries outside the tree (vcpkg): include-path patterns -> owning target.
        for tgt, pats in self.rules.get("cmake", {}).get("third_party_headers", {}).items():
            if tgt not in self.cmake.targets:
                self.report.add("cmake-unknown-dep",
                                f"cmake.third_party_headers names target {tgt}, which the CMake files do not "
                                "define; the includes it maps would go unchecked",
                                file="tools/ci/arch_rules.json", line=None, subsystem="tools/ci")
                continue
            self.tp_headers.extend((p, tgt) for p in pats)

    def resolve_includes(self) -> None:
        extra = self.rules.get("extra_include_dirs", [])
        root_s = self.root.resolve().as_posix()
        cache: dict[tuple[str, str], tuple] = {}
        for sf in self.files.values():
            fdir = Path(sf.rel).parent.as_posix()
            extra_dirs = [d for e in extra if path_matches(sf.rel, e["files"]) for d in e["dirs"]]
            for inc in sf.includes:
                key = (inc.delim + inc.path, fdir if inc.delim == '"' else "", tuple(extra_dirs))
                res = cache.get(key)
                if res is None:
                    res = self._resolve(inc, fdir, extra_dirs, root_s)
                    cache[key] = res
                sf.resolved.append((inc, res[0], res[1], res[2]))

    def _resolve(self, inc: Include, fdir: str, extra_dirs: list[str], root_s: str):
        cands = []
        if inc.delim == '"':
            cands.append(os.path.normpath(os.path.join(fdir, inc.path)).replace("\\", "/"))
            cands.append(os.path.normpath(inc.path).replace("\\", "/"))
            for d in extra_dirs:
                cands.append(os.path.normpath(os.path.join(d, inc.path)).replace("\\", "/"))
        for c in cands:
            if c.startswith("../"):
                continue
            if (self.root / c).is_file():
                if c.startswith("third_party/"):
                    # Spelled with a repo-rooted path: compiles through the repo
                    # include root, so only the link dependency matters.
                    owners = tuple(sorted({t for d, t in self.tp_dirs if (root_s + "/" + c).startswith(d + "/")}))
                    return (None, owners, True)
                return (c, (), False)
        owners = tuple(sorted({t for d, t in self.tp_dirs if os.path.isfile(d + "/" + inc.path)}))
        if owners:
            return (None, owners, False)
        owners = tuple(sorted({t for p, t in self.tp_headers if fnmatch.fnmatchcase(inc.path, p)}))
        if owners:
            return (None, owners, False)
        if inc.delim == '"' and inc.path.split("/")[0] in self.rules["scan"]["roots"]:
            return (inc.path, (), False)   # first-party path that does not exist (yet): still layered
        return (None, (), False)

    # -- checks -----------------------------------------------------------
    def check_components(self) -> None:
        header_only = {c["path"].rstrip("/"): c for c in self.components if c.get("header_only")}
        for sf in self.files.values():
            ho = header_only.get(sf.component or "")
            if ho is not None and sf.rel.endswith((".c", ".cc", ".cpp")):
                self.emit("header-only", f"source file in header-only component {sf.component}: {ho['why']}",
                          sf.rel, None, expected="headers only", actual=sf.rel)
            if sf.component is None:
                self.emit("unknown-component",
                          "file is outside every component declared in tools/ci/arch_rules.json; "
                          "add a component and a layering rule for the new module",
                          sf.rel, None)
            elif self.layer_rule(sf.component) is None:
                self.emit("layering-no-rule", f"component {sf.component} has no layering rule",
                          sf.rel, None)

    def check_layering(self) -> None:
        graph: dict[str, dict[str, tuple[str, int]]] = {}
        for sf in self.files.values():
            if sf.component is None:
                continue
            for inc, rel, _, _ in sf.resolved:
                if rel is None:
                    continue
                dst = self.component_of(rel)
                if dst is None or dst == sf.component:
                    continue
                graph.setdefault(sf.component, {}).setdefault(dst, (sf.rel, inc.line))
                ok, rule = self.may_include(sf.component, dst)
                if not ok:
                    allowed = ", ".join(self.expand_targets(rule["may_include"])) if rule else "nothing"
                    self.emit("layering",
                              f"{sf.component} must not include {dst} (\"{inc.path}\")"
                              + (f": {rule['why']}" if rule else ""),
                              sf.rel, inc.line, expected=f"{sf.component} includes only: {allowed}",
                              actual=f"#include \"{inc.path}\"")
        self.report.count("component_edges", sum(len(v) for v in graph.values()))
        edges = {k: set(v) for k, v in graph.items()}
        for comp in tarjan_sccs(set(edges) | {d for v in edges.values() for d in v}, edges):
            cyc = find_cycle(comp, edges)
            ev = []
            for a, b in zip(cyc, cyc[1:]):
                f, ln = graph[a][b]
                ev.append(f"{a} -> {b} ({f}:{ln})")
            f0, l0 = graph[cyc[0]][cyc[1]]
            self.emit("include-cycle", "component include cycle: " + "; ".join(ev), f0, l0,
                      expected="acyclic component include graph", actual=" -> ".join(cyc))

    def check_headers(self) -> None:
        for rule in self.rules.get("header_rules", []):
            heads = [h.lower() for h in rule["headers"]]
            scope = rule.get("applies_to", ["**"])
            for sf in self.files.values():
                if not path_matches(sf.rel, scope):
                    continue
                for inc in sf.includes:
                    name = inc.path.lower()
                    if not any(fnmatch.fnmatchcase(name, h) for h in heads):
                        continue
                    if "only_in" in rule and path_matches(sf.rel, rule["only_in"]):
                        continue
                    if inc.guarded and path_matches(sf.rel, rule.get("allow_guarded_in", [])):
                        continue
                    if "only_in" in rule:
                        where = "only allowed in " + ", ".join(rule["only_in"])
                    else:
                        where = "not allowed in " + ", ".join(scope)
                    spelled = f"<{inc.path}>" if inc.delim == "<" else f'"{inc.path}"'
                    self.emit(rule["id"], f"#include {spelled} is {where}: {rule['why']}", sf.rel, inc.line,
                              expected=where, actual=f"#include {spelled}")

    def check_tokens(self) -> None:
        for rule in self.rules.get("token_rules", []):
            rx = re.compile(rule["regex"], re.M)
            scope = rule.get("applies_to", ["**"])
            exempt = rule.get("except_in", [])
            for sf in self.files.values():
                if not path_matches(sf.rel, scope) or path_matches(sf.rel, exempt):
                    continue
                code = sf.token_code
                for m in rx.finditer(code):
                    if rule.get("skip_declarations") and self._is_declaration(code, m):
                        continue
                    line = sf.lexed.line_of(m.start())
                    self.emit(rule["id"], f"'{m.group().strip()}': {rule['why']}", sf.rel, line,
                              expected=rule.get("expected"), actual=m.group().strip())

    @staticmethod
    def _is_declaration(code: str, m: re.Match) -> bool:
        """True when a function-call-looking match is the name in a declaration
        ("void free(void* p)", "virtual void* malloc(usize n)"): the text before
        it on the line ends with a type name (not 'return' and friends)."""
        if not re.match(r"(?:std::)?[A-Za-z_]\w*\s*\(", m.group()) or m.group().startswith(("new", "delete")):
            return False
        before = code[code.rfind("\n", 0, m.start()) + 1 : m.start()]
        dm = re.search(r"([A-Za-z_]\w*)\s*[*&]*\s*$", before)
        return dm is not None and dm.group(1) not in ("return", "co_return", "else", "case", "throw", "do")

    def check_statements(self) -> None:
        for rule in self.rules.get("statement_rules", []):
            scope = rule.get("applies_to", ["**"])
            for sf in self.files.values():
                if not path_matches(sf.rel, scope) or path_matches(sf.rel, rule.get("except_in", [])):
                    continue
                code = strip_preprocessor(sf.lexed.blank)
                for d in iter_declarations(code):
                    hit = False
                    if rule["kind"] == "mutable_static":
                        hit = is_mutable_static(d)
                    elif rule["kind"] == "unseeded_rng":
                        hit = is_unseeded_rng(d, rule.get("types", ["Rng"]), code)
                    if hit:
                        text = " ".join(d.text.split())
                        if len(text) > 100:
                            text = text[:97] + "..."
                        self.emit(rule["id"], f"'{text}' ({d.scope} scope): {rule['why']}", sf.rel,
                                  sf.lexed.line_of(d.offset), actual=text)

    def check_cmake(self) -> None:
        cfg = self.rules.get("cmake", {})
        cm = self.cmake
        if cm is None:
            return
        self.report.count("cmake_files", len(cm.files_read))
        self.report.count("cmake_targets", len(cm.targets))
        # Unknown dependencies.
        for t in cm.targets.values():
            for d, vis, f, line in t.deps:
                if d not in cm.targets and not cm.is_external(d):
                    self.emit("cmake-unknown-dep",
                              f"target {t.name} links '{d}', which is neither a target defined in the "
                              "build nor a known external library (cmake.external_libraries)", f, line or None)
        # Cycles.
        edges = {t.name: set(cm.deps_of(t.name)) for t in cm.targets.values()}
        for comp in tarjan_sccs(set(edges), edges):
            cyc = find_cycle(comp, edges)
            t0 = cm.targets[cyc[0]]
            self.emit("cmake-cycle", "target dependency cycle: " + " -> ".join(cyc), t0.file, t0.line or None,
                      expected="acyclic target graph", actual=" -> ".join(cyc))
        # Target components and layering of link edges.
        comp_of_target: dict[str, str] = {}
        for o in reversed(cm.owners):
            c = self.component_of(o.prefix + ("x.cpp" if o.prefix.endswith("/") else ""))
            if c is not None:
                comp_of_target[o.target] = c
        for t in cm.targets.values():
            src = comp_of_target.get(t.name)
            if src is None:
                continue
            for d, vis, f, line in t.deps:
                dst = comp_of_target.get(d)
                if dst is None or dst == src:
                    continue
                ok, rule = self.may_include(src, dst)
                if not ok:
                    self.emit("cmake-layering",
                              f"target {t.name} ({src}) links {d} ({dst})"
                              + (f": {rule['why']}" if rule else ""),
                              f, line or None, expected=f"{src} depends only on: "
                              + (", ".join(self.expand_targets(rule["may_include"])) if rule else "nothing"),
                              actual=f"{t.name} -> {d}")
        # Banned targets in link closures.
        for rule in cfg.get("link_bans", []):
            for t in sorted(cm.targets):
                if not any(fnmatch.fnmatchcase(t, p) for p in rule["targets"]):
                    continue
                if any(fnmatch.fnmatchcase(t, p) for p in rule.get("except", [])):
                    continue
                chain = cm.link_path(t, rule["banned"])
                if chain:
                    tt = cm.targets[t]
                    self.emit(rule["id"], f"target {t} links {chain[-1]} via " + " -> ".join(chain)
                              + f": {rule['why']}", tt.file, tt.line or None,
                              expected=f"{t} never links " + ", ".join(rule["banned"]),
                              actual=" -> ".join(chain))
        # Every include backed by a link dependency.
        exports = self._third_party_exports()
        for sf in self.files.values():
            owner = cm.owner_of(sf.rel)
            if owner is None or owner not in cm.targets:
                continue
            closure = cm.link_closure(owner) | {owner}
            usage = cm.usage_closure(owner) | {owner}
            for inc, rel, tp_owners, rooted in sf.resolved:
                if rel is not None:
                    u = cm.owner_of(rel)
                    if u is None or u == owner:
                        continue
                    self.report.count("cross_target_includes_checked")
                    if u not in closure:
                        why = "an executable cannot be linked" if cm.targets.get(u) and \
                            cm.targets[u].kind == "exe" else "add it to the target's DEPS"
                        self.emit("cmake-include-unlinked",
                                  f"{sf.rel} (target {owner}) includes \"{inc.path}\" of target {u}, "
                                  f"but {owner} does not link {u} directly or transitively ({why})",
                                  sf.rel, inc.line, expected=f"{u} in the link closure of {owner}",
                                  actual=f"{owner} links: " + (", ".join(sorted(closure - {owner})) or "nothing"))
                        continue
                    for tp, via in sorted(exports.get(rel, {}).items()):
                        if tp not in usage and tp != owner:
                            self.emit("cmake-private-leak",
                                      f"{sf.rel} (target {owner}) includes \"{inc.path}\", which pulls in "
                                      f"a header of {tp} ({via}); {tp} is not a PUBLIC dependency on the way "
                                      f"from {owner}, so its include directory is missing",
                                      sf.rel, inc.line, expected=f"{tp} reachable through PUBLIC deps of {owner}",
                                      actual=f"usage closure of {owner}: " + ", ".join(sorted(usage - {owner})))
                elif tp_owners:
                    self.report.count("third_party_includes_checked")
                    need = closure if rooted else usage
                    if not any(t in need for t in tp_owners):
                        spelled = f"<{inc.path}>" if inc.delim == "<" else f'"{inc.path}"'
                        self.emit("cmake-include-unlinked",
                                  f"{sf.rel} (target {owner}) includes {spelled} of "
                                  f"{' / '.join(tp_owners)}, which is not a dependency of {owner} "
                                  + ("(direct or transitive)" if rooted
                                     else "(direct, or PUBLIC through its dependencies)"),
                                  sf.rel, inc.line, expected=f"{tp_owners[0]} in the usage closure of {owner}",
                                  actual=f"{owner} links: " + (", ".join(sorted(closure - {owner})) or "nothing"))

    def _third_party_exports(self) -> dict[str, dict[str, str]]:
        """For every first-party header: third-party targets whose headers it
        includes, directly or through other first-party headers of the same
        target ({tp target: 'via path'})."""
        cm = self.cmake
        memo: dict[str, dict[str, str]] = {}

        def visit(rel: str, stack: set) -> dict[str, str]:
            if rel in memo:
                return memo[rel]
            sf = self.files.get(rel)
            out: dict[str, str] = {}
            if sf is None or rel in stack:
                return out
            stack.add(rel)
            owner = cm.owner_of(rel)
            for inc, r, tp_owners, rooted in sf.resolved:
                if tp_owners and not rooted:
                    for t in tp_owners[:1]:
                        out.setdefault(t, f"{rel}:{inc.line}")
                elif r is not None and r.endswith((".h", ".hpp", ".inl")) and cm.owner_of(r) == owner:
                    for t, via in visit(r, stack).items():
                        out.setdefault(t, via)
            stack.discard(rel)
            memo[rel] = out
            return out

        for rel in self.files:
            if rel.endswith((".h", ".hpp", ".inl")):
                visit(rel, set())
        return memo

    def check_allowlist(self) -> None:
        for i, a in enumerate(self.rules.get("allowlist", [])):
            if a.get("rule") not in self.rule_ids:
                self.report.add("allowlist-unknown-rule",
                                f"allowlist entry {i} names unknown rule '{a.get('rule')}'",
                                file="tools/ci/arch_rules.json", line=None, subsystem="tools/ci")
            elif not self.allow_hits.get(i) and not self.only and not self.checks:
                self.report.add("allowlist-stale",
                                f"allowlist entry {i} ({a.get('rule')} in {a.get('file')}) matches no finding; "
                                "remove it", file="tools/ci/arch_rules.json", line=None,
                                severity="warning", subsystem="tools/ci")

    def validate_rules(self) -> list[str]:
        errs = []
        ids = []
        for sec in ("layering", "header_rules", "token_rules", "statement_rules"):
            for r in self.rules.get(sec, []):
                if not r.get("why"):
                    errs.append(f"{sec} rule {r.get('id')} has no 'why'")
                ids.append(r.get("id"))
                if sec == "token_rules":
                    try:
                        re.compile(r["regex"])
                    except re.error as e:
                        errs.append(f"token rule {r.get('id')}: bad regex: {e}")
        for r in self.rules.get("cmake", {}).get("link_bans", []):
            if not r.get("why"):
                errs.append(f"link_bans rule {r.get('id')} has no 'why'")
            ids.append(r.get("id"))
        for i, a in enumerate(self.rules.get("allowlist", [])):
            if len(str(a.get("why", "")).strip()) < 8:
                errs.append(f"allowlist entry {i} ({a.get('rule')} {a.get('file')}) needs a 'why' (>= 8 chars)")
        dup = {x for x in ids if ids.count(x) > 1}
        if dup:
            errs.append("duplicate rule ids: " + ", ".join(sorted(map(str, dup))))
        for c in self.rules.get("components", []):
            if c.get("header_only") and not c.get("why"):
                errs.append(f"header-only component {c['path']} has no 'why'")
        builtin = ["layering", "include-cycle", "unknown-component", "layering-no-rule", "header-only",
                   "cmake-unknown-dep",
                   "cmake-cycle", "cmake-layering", "cmake-include-unlinked", "cmake-private-leak", "cmake-parse"]
        self.rule_ids = set(ids) | set(builtin)
        return errs

    def run(self) -> None:
        self.scan()
        try:
            self.cmake = CMakeModel(self.root, self.rules.get("cmake", {}), self.report)
            self.cmake.load()
        except FileNotFoundError as e:
            self.report.skip("cmake checks", str(e))
            self.cmake = None
        self.load_third_party_dirs()
        self.resolve_includes()
        self.check_components()
        self.check_layering()
        self.check_headers()
        self.check_tokens()
        self.check_statements()
        self.check_cmake()
        self.check_allowlist()


def list_rules(rules: dict) -> None:
    for c in rules.get("components", []):
        if c.get("header_only"):
            print(f"header-only ({c['path']}): {c['why']}")
    for sec in ("layering", "header_rules", "token_rules", "statement_rules"):
        for r in rules.get(sec, []):
            print(f"{r['id']}: {r['why']}")
    for r in rules.get("cmake", {}).get("link_bans", []):
        print(f"{r['id']}: {r['why']}")


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0],
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--root", default=str(DEFAULT_ROOT), help="repository root (default: this checkout)")
    ap.add_argument("--rules", default=None, help="rules file (default: <root>/tools/ci/arch_rules.json)")
    ap.add_argument("--json", metavar="PATH", help="write the JSON report here")
    ap.add_argument("--only", action="append", default=[], metavar="PATH",
                    help="report findings only for this file or directory (repeatable)")
    ap.add_argument("--check", action="append", default=[], metavar="ID",
                    help="report only this rule id (repeatable; see --list-rules)")
    ap.add_argument("--list-rules", action="store_true", help="print every rule id with its reason")
    ap.add_argument("-q", "--quiet", action="store_true", help="print only the summary line")
    args = ap.parse_args(argv)

    root = Path(args.root).resolve()
    rules_path = Path(args.rules) if args.rules else root / "tools/ci/arch_rules.json"
    report = Report(TOOL)
    try:
        rules = json.loads(rules_path.read_text(encoding="utf-8"))
    except (OSError, ValueError) as e:
        print(f"{TOOL}: cannot read rules {rules_path}: {e}", file=sys.stderr)
        report.add("config", f"cannot read rules: {e}", file=None, subsystem="tools/ci")
        report.finish("configuration error", args.json, args.quiet)
        return 2
    if args.list_rules:
        try:
            list_rules(rules)
        except BrokenPipeError:   # "| head"
            sys.stdout = None
        return 0
    checker = ArchChecker(root, rules, report)
    errs = checker.validate_rules()
    if errs:
        for e in errs:
            report.add("config", e, file=rules_path.name, subsystem="tools/ci")
        report.finish(f"{len(errs)} configuration error(s) in {rules_path.name}", args.json, args.quiet)
        return 2
    unknown = [c for c in args.check if c not in checker.rule_ids]
    if unknown:
        print(f"{TOOL}: unknown --check id(s): {', '.join(unknown)} (see --list-rules)", file=sys.stderr)
        return 2
    checker.only = [o.replace("\\", "/").rstrip("/") for o in args.only]
    checker.checks = args.check
    checker.run()
    n_err = report.errors()
    n_warn = sum(1 for f in report.findings if f["severity"] == "warning")
    summary = (f"{report.counts.get('files_scanned', 0)} files, "
               f"{report.counts.get('cmake_targets', 0)} targets, {n_err} error(s), {n_warn} warning(s), "
               f"{report.counts.get('allowlisted', 0)} allowlisted")
    return report.finish(summary, args.json, args.quiet)


if __name__ == "__main__":
    sys.exit(main())
