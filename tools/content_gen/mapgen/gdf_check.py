#!/usr/bin/env python3
"""Syntax and cross-reference checks for the GDF files in content/defs.

This is a lightweight stand-in for the CI "GDF validator" (PROJECT_PLAN §10.6,
§16) covering the files owned by the map/data pipeline. It parses GDF with
the documented rules:

* ``//`` comments; ``type name { ... }`` blocks; entries are
  ``key value...`` up to the end of the line, ``key { ... }`` (nested block)
  or ``key [ ... ]`` (list);
* inside braces on ONE line the first token after a key is always a value;
  after that every unquoted token starting with a letter or underscore
  begins a new key, numbers and quoted strings are values.

and then checks references: every map texture has a material, material
albedo files exist, surfaces exist, sounds exist in sounds.gdf, drift
patterns exist, spellbook page tables agree, light styles are well formed.

Usage: python3 tools/content_gen/mapgen/gdf_check.py [--content DIR]
Exit status 0 when every check passes.
"""

from __future__ import annotations

import argparse
import re
import sys
from dataclasses import dataclass, field
from pathlib import Path
from typing import Union

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
    from mapgen import textures as texdb  # type: ignore
else:
    from . import textures as texdb

_TOKEN = re.compile(r'"(?:[^"\\]|\\.)*"|//[^\n]*|[{}\[\]]|\n|[^\s{}\[\]"]+')
_NUMBER = re.compile(r"^-?\d+(\.\d+)?$")

Value = Union[str, float, list, "Block"]


@dataclass
class Tok:
    text: str
    quoted: bool
    line: int

    @property
    def is_word(self) -> bool:
        return not self.quoted and bool(re.match(r"^[A-Za-z_]", self.text))


@dataclass
class Block:
    type: str
    name: str | None
    entries: list[tuple[str, list[Value]]] = field(default_factory=list)
    line: int = 0

    def get(self, key: str) -> list[Value] | None:
        for k, v in self.entries:
            if k == key:
                return v
        return None

    def scalar(self, key: str, default: Value | None = None) -> Value | None:
        v = self.get(key)
        return v[0] if v else default


def _tokenize(text: str) -> list[Tok]:
    out: list[Tok] = []
    line = 1
    for m in _TOKEN.finditer(text):
        t = m.group(0)
        if t.startswith("//"):
            continue
        if t == "\n":
            out.append(Tok("\n", False, line))
            line += 1
            continue
        if t.startswith('"'):
            out.append(Tok(t[1:-1], True, line))
        else:
            out.append(Tok(t, False, line))
    return out


def _scalar(t: Tok) -> Value:
    if not t.quoted and _NUMBER.match(t.text):
        return float(t.text)
    return t.text


class GdfError(ValueError):
    pass


class _Parser:
    def __init__(self, text: str, source: str) -> None:
        self.toks = _tokenize(text)
        self.i = 0
        self.source = source

    def err(self, msg: str) -> GdfError:
        line = self.toks[min(self.i, len(self.toks) - 1)].line if self.toks else 0
        return GdfError(f"{self.source}:{line}: {msg}")

    def peek(self) -> Tok | None:
        return self.toks[self.i] if self.i < len(self.toks) else None

    def skip_newlines(self) -> None:
        while self.peek() is not None and self.peek().text == "\n" and not self.peek().quoted:
            self.i += 1

    def same_line_close(self) -> bool:
        """True if the '{' at self.i is closed on the same line."""
        depth = 0
        for t in self.toks[self.i:]:
            if t.text == "\n" and not t.quoted:
                return False
            if not t.quoted and t.text == "{":
                depth += 1
            elif not t.quoted and t.text == "}":
                depth -= 1
                if depth == 0:
                    return True
        return False

    def parse_file(self) -> list[Block]:
        blocks: list[Block] = []
        while True:
            self.skip_newlines()
            t = self.peek()
            if t is None:
                return blocks
            if not t.is_word:
                raise self.err(f"expected a block type, got {t.text!r}")
            self.i += 1
            # Every top-level block is "type name {" (the engine parser and the
            # asset validator both require the name).
            nt = self.peek()
            if nt is None or (nt.text in ("{", "\n") and not nt.quoted):
                raise self.err(f"block '{t.text}' needs a name: {t.text} <name> {{")
            name = nt.text
            self.i += 1
            b = Block(t.text, name, line=t.line)
            nt = self.peek()
            if nt is None or nt.text != "{" or nt.quoted:
                raise self.err(f"expected '{{' after {t.text} {name or ''}")
            self.i += 1
            b.entries = self.parse_multiline_body()
            blocks.append(b)

    def parse_list(self) -> list[Value]:
        self.i += 1  # '['
        out: list[Value] = []
        while True:
            t = self.peek()
            if t is None:
                raise self.err("unterminated list")
            if t.text == "\n" and not t.quoted:
                raise self.err("lists must close on the line they open")
            if t.text == "]" and not t.quoted:
                self.i += 1
                return out
            if not t.quoted and t.text in "{}[":
                raise self.err(f"unexpected {t.text!r} in list")
            out.append(_scalar(t))
            self.i += 1

    def parse_single_line_block(self, key: str) -> Block:
        self.i += 1  # '{'
        b = Block(key, None)
        cur: list[Value] | None = None
        fresh = False  # True right after a key: the next token is a value
        while True:
            t = self.peek()
            if t is None or (t.text == "\n" and not t.quoted):
                raise self.err("single-line block must close on its line")
            self.i += 1
            if t.text == "}" and not t.quoted:
                return b
            if t.text == "[" and not t.quoted:
                self.i -= 1
                lst = self.parse_list()
                if cur is None:
                    raise self.err("list before any key in a single-line block")
                cur.append(lst)
                fresh = False
                continue
            if t.text == "{" and not t.quoted:
                raise self.err("nested braces in a single-line block")
            if cur is None or (t.is_word and not fresh):
                cur = []
                b.entries.append((t.text, cur))
                fresh = True
                continue
            cur.append(_scalar(t))
            fresh = False

    def parse_multiline_body(self) -> list[tuple[str, list[Value]]]:
        entries: list[tuple[str, list[Value]]] = []
        while True:
            self.skip_newlines()
            t = self.peek()
            if t is None:
                raise self.err("unterminated block")
            if t.text == "}" and not t.quoted:
                self.i += 1
                return entries
            if not t.is_word:
                raise self.err(f"expected a key, got {t.text!r}")
            key = t.text
            self.i += 1
            values: list[Value] = []
            while True:
                nt = self.peek()
                if nt is None:
                    raise self.err("unterminated entry")
                if nt.text == "\n" and not nt.quoted:
                    break
                if nt.text == "}" and not nt.quoted:
                    break
                if nt.text == "[" and not nt.quoted:
                    values.append(self.parse_list())
                    continue
                if nt.text == "{" and not nt.quoted:
                    if self.same_line_close():
                        values.append(self.parse_single_line_block(key))
                    else:
                        self.i += 1
                        nested = Block(key, None, line=nt.line)
                        nested.entries = self.parse_multiline_body()
                        values.append(nested)
                        break
                    continue
                values.append(_scalar(nt))
                self.i += 1
            entries.append((key, values))


def parse_gdf(text: str, source: str = "<gdf>") -> list[Block]:
    return _Parser(text, source).parse_file()


def load(path: Path) -> list[Block]:
    return parse_gdf(path.read_text(encoding="utf-8"), str(path))


# ---------------------------------------------------------------------------
# Checks
# ---------------------------------------------------------------------------

def _named(blocks: list[Block], type_: str) -> dict[str, Block]:
    return {str(b.name): b for b in blocks if b.type == type_}


def _walk_strings(values: list[Value]):
    for v in values:
        if isinstance(v, Block):
            for _, vs in v.entries:
                yield from _walk_strings(vs)
        elif isinstance(v, list):
            yield from _walk_strings(v)
        elif isinstance(v, str):
            yield v


def check(content: Path) -> list[str]:
    problems: list[str] = []
    defs = content / "defs"
    parsed: dict[str, list[Block]] = {}
    for f in sorted(defs.glob("*.gdf")):
        try:
            parsed[f.name] = load(f)
        except GdfError as exc:
            problems.append(str(exc))
    if problems:
        return problems

    # Known sounds and sprites from the asset pipeline (if present).
    sounds: set[str] = set()
    sounds_gdf = content / "sounds" / "sounds.gdf"
    if sounds_gdf.exists():
        sounds = {str(b.name) for b in load(sounds_gdf) if b.type == "sound"}

    # Materials: one per map texture, albedo files exist, surfaces exist.
    materials = _named(parsed.get("materials.gdf", []), "material")
    surfaces = _named(parsed.get("surfaces.gdf", []), "surface")
    for name in texdb.ALL_TEXTURES:
        if name not in materials:
            problems.append(f"materials.gdf: no material for map texture '{name}'")
    for name, b in materials.items():
        texdb.validate_name(name)
        albedo = b.scalar("albedo")
        if not isinstance(albedo, str) or not (content / f"{albedo}.png").exists():
            problems.append(f"materials.gdf: {name}: albedo '{albedo}' has no PNG in {content}")
        if albedo != f"textures/{texdb.texture_file(name)}":
            problems.append(f"materials.gdf: {name}: albedo should be textures/{texdb.texture_file(name)}")
        surf = b.scalar("surface")
        if surf not in surfaces:
            problems.append(f"materials.gdf: {name}: unknown surface '{surf}'")
        detail = b.scalar("detail")
        if isinstance(detail, str) and not (content / f"{detail}.png").exists():
            problems.append(f"materials.gdf: {name}: detail texture '{detail}' missing")
        flags = [str(f) for f in _walk_strings(b.get("flags") or [])]
        expect = ("sky" if texdb.is_sky(name) else "liquid" if texdb.is_liquid(name) else
                  "alphatest" if texdb.is_alpha_tested(name) else "nodraw" if texdb.is_tool(name) else None)
        if expect and expect not in flags:
            problems.append(f"materials.gdf: {name}: expected flags {expect}")

    # Surfaces: footstep and impact sounds exist.
    if sounds:
        for name, b in surfaces.items():
            for key in ("footsteps", "land_sound", "impact_sound"):
                for s in _walk_strings(b.get(key) or []):
                    if s and s not in sounds:
                        problems.append(f"surfaces.gdf: {name}: unknown sound '{s}' in {key}")

    # Light styles: indices 0..11 present, patterns a-z.
    styles = {int(float(str(b.name))): b for b in parsed.get("lightstyles.gdf", []) if b.type == "lightstyle"}
    for idx in range(12):
        if idx not in styles:
            problems.append(f"lightstyles.gdf: style {idx} missing")
    for idx, b in styles.items():
        pat = b.scalar("pattern")
        if not isinstance(pat, str) or not re.fullmatch(r"[a-z]+", pat):
            problems.append(f"lightstyles.gdf: style {idx} has a bad pattern {pat!r}")
        if not 0 <= idx <= 31:
            problems.append(f"lightstyles.gdf: style {idx} is outside the fixed range 0-31")

    # Items: drift references, page table agreement, utility rules.
    item_blocks = parsed.get("items.gdf", [])
    items = _named(item_blocks, "item")
    drifts = _named(item_blocks, "drift")
    minions = _named(item_blocks, "minion")
    for name, b in items.items():
        for cast in ("primary_cast", "alt_cast"):
            c = b.scalar(cast)
            if isinstance(c, Block):
                d = c.scalar("drift")
                if d is not None and d not in drifts:
                    problems.append(f"items.gdf: {name}.{cast}: unknown drift '{d}'")
                summon = c.scalar("summon")
                if isinstance(summon, Block) and summon.scalar("minion") not in minions:
                    problems.append(f"items.gdf: {name}: unknown minion {summon.scalar('minion')}")
        if b.scalar("slot") is None or b.scalar("cost") is None:
            problems.append(f"items.gdf: {name}: slot and cost are required")
    for name, b in drifts.items():
        pat = b.scalar("pattern")
        if not isinstance(pat, list) or len(pat) != 40:
            problems.append(f"items.gdf: drift {name}: pattern needs 20 up/right pairs")
    modes = parsed.get("modes.gdf", [])
    page_tables = [b for b in modes if b.type == "spellbook_pages"]
    if page_tables:
        table = {k: v[0] for k, v in page_tables[0].entries}
        for k, pages in table.items():
            if k not in items:
                problems.append(f"modes.gdf: spellbook_pages lists unknown item '{k}'")
            elif items[k].scalar("spellbook_pages") != pages:
                problems.append(f"modes.gdf/items.gdf: {k} pages {pages} != {items[k].scalar('spellbook_pages')}")
        utility = {n for n, b in items.items() if b.scalar("slot") == "utility"}
        for b in modes:
            if b.type != "spellbook_default":
                continue
            lst = b.scalar("items")
            if not isinstance(lst, list):
                problems.append(f"modes.gdf: spellbook {b.name}: items list missing")
                continue
            total = sum(float(table.get(str(i), 0)) for i in lst)
            if total != 10:
                problems.append(f"modes.gdf: spellbook {b.name}: {total:g} pages (budget 10)")
            if sum(1 for i in lst if i in utility) > 4:
                problems.append(f"modes.gdf: spellbook {b.name}: more than 4 utility items")
            for i in lst:
                if i not in items:
                    problems.append(f"modes.gdf: spellbook {b.name}: unknown item {i}")
    archetypes = parsed.get("archetypes.gdf", [])
    signatures = _named(archetypes, "signature")
    for b in archetypes:
        if b.type == "archetype":
            if b.scalar("signature") not in signatures:
                problems.append(f"archetypes.gdf: {b.name}: unknown signature {b.scalar('signature')}")
            if b.scalar("melee") not in items:
                problems.append(f"archetypes.gdf: {b.name}: unknown melee item {b.scalar('melee')}")
    return problems


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--content", default=str(Path(__file__).resolve().parents[3] / "content"))
    args = ap.parse_args()
    content = Path(args.content)
    problems = check(content)
    files = sorted(p.name for p in (content / "defs").glob("*.gdf"))
    if problems:
        print("\n".join(problems))
        print(f"GDF check FAILED: {len(problems)} problem(s) in {', '.join(files)}")
        return 1
    print(f"GDF check passed: {', '.join(files)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
