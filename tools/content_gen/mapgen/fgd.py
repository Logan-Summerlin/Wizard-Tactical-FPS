"""Minimal Valve FGD parser used to validate maps against spellstrike.fgd.

It understands the subset of the format used by editor/trenchbroom/
spellstrike.fgd: ``@BaseClass``, ``@PointClass`` and ``@SolidClass`` with
header attributes (``base(...)``, ``size(...)``, ``color(...)``,
``model(...)``), and properties with optional display name, default and
description, plus ``choices`` and ``flags`` item lists.

:func:`check_map` reports entity classes or keys that the FGD does not
declare, which catches typos in generated maps and keeps the FGD complete.
"""

from __future__ import annotations

import re
from dataclasses import dataclass, field
from pathlib import Path
from typing import Iterable

_TOKEN_RE = re.compile(r'''
    (?P<ws>\s+|//[^\n]*)
  | (?P<string>"(?:[^"\\]|\\.)*")
  | (?P<number>-?\d+(?:\.\d+)?)
  | (?P<word>[@A-Za-z_][A-Za-z0-9_]*)
  | (?P<sym>[()\[\]=:,{}])
''', re.X)


@dataclass
class FgdClass:
    kind: str                      # BaseClass / PointClass / SolidClass
    name: str
    bases: list[str] = field(default_factory=list)
    keys: dict[str, str] = field(default_factory=dict)   # key -> type
    attributes: dict[str, str] = field(default_factory=dict)


def _tokens(text: str) -> list[tuple[str, str]]:
    out: list[tuple[str, str]] = []
    pos = 0
    while pos < len(text):
        m = _TOKEN_RE.match(text, pos)
        if not m:
            line = text.count("\n", 0, pos) + 1
            raise ValueError(f"FGD line {line}: unexpected character {text[pos]!r}")
        pos = m.end()
        kind = m.lastgroup or ""
        if kind != "ws":
            out.append((kind, m.group(kind)))
    return out


class _Parser:
    def __init__(self, text: str) -> None:
        self.toks = _tokens(text)
        self.i = 0

    def peek(self, k: int = 0) -> tuple[str, str]:
        j = self.i + k
        return self.toks[j] if j < len(self.toks) else ("eof", "")

    def take(self, value: str | None = None, kind: str | None = None) -> str:
        t = self.peek()
        if (value is not None and t[1] != value) or (kind is not None and t[0] != kind):
            raise ValueError(f"FGD: expected {value or kind}, got {t[1]!r} (token {self.i})")
        self.i += 1
        return t[1]

    def balanced(self) -> str:
        """Consume '( ... )' with nesting and return the raw inner text."""
        self.take("(")
        depth = 1
        parts: list[str] = []
        while depth:
            kind, val = self.peek()
            if kind == "eof":
                raise ValueError("FGD: unbalanced parentheses")
            self.i += 1
            if val == "(":
                depth += 1
            elif val == ")":
                depth -= 1
                if depth == 0:
                    break
            parts.append(val)
        return " ".join(parts)

    def parse(self) -> dict[str, FgdClass]:
        classes: dict[str, FgdClass] = {}
        while self.peek()[0] != "eof":
            kind = self.take(kind="word")
            if not kind.startswith("@"):
                raise ValueError(f"FGD: expected @Class, got {kind}")
            cls = FgdClass(kind[1:], "")
            while self.peek()[1] != "=":
                attr = self.take(kind="word")
                raw = self.balanced()
                cls.attributes[attr] = raw
                if attr == "base":
                    cls.bases = [b.strip() for b in raw.split(",") if b.strip()]
            self.take("=")
            cls.name = self.take(kind="word")
            if self.peek()[1] == ":":
                self.take(":")
                self.take(kind="string")
            self.take("[")
            while self.peek()[1] != "]":
                key = self.take(kind="word")
                ktype = self.balanced()
                cls.keys[key] = ktype
                for _ in range(3):  # display : default : description
                    if self.peek()[1] != ":":
                        break
                    self.take(":")
                    if self.peek()[0] in ("string", "number"):
                        self.i += 1
                if self.peek()[1] == "=":
                    self.take("=")
                    self.take("[")
                    while self.peek()[1] != "]":
                        if self.peek()[0] not in ("string", "number"):
                            raise ValueError(f"FGD {cls.name}.{key}: bad choice value {self.peek()[1]!r}")
                        self.i += 1
                        self.take(":")
                        self.take(kind="string")
                        if self.peek()[1] == ":":
                            self.take(":")
                            self.take(kind="number")
                    self.take("]")
            self.take("]")
            if cls.name in classes:
                raise ValueError(f"FGD: duplicate class {cls.name}")
            classes[cls.name] = cls
        for c in classes.values():
            for b in c.bases:
                if b not in classes:
                    raise ValueError(f"FGD: class {c.name} uses unknown base {b}")
        return classes


def parse_fgd(text: str) -> dict[str, FgdClass]:
    return _Parser(text).parse()


def load_fgd(path: Path) -> dict[str, FgdClass]:
    return parse_fgd(path.read_text(encoding="utf-8"))


def all_keys(classes: dict[str, FgdClass], name: str) -> dict[str, str]:
    """Keys of a class including everything inherited from its bases."""
    c = classes[name]
    keys: dict[str, str] = {}
    for b in c.bases:
        keys.update(all_keys(classes, b))
    keys.update(c.keys)
    return keys


# Keys every entity may carry without being declared.
_IMPLICIT_KEYS = {"classname", "origin", "mapversion", "spawnflags"}


def check_entities(classes: dict[str, FgdClass], entities: Iterable[tuple[str, Iterable[str], bool]]) -> list[str]:
    """Validate (classname, keys, has_brushes) triples. Returns problems."""
    problems: list[str] = []
    for classname, keys, has_brushes in entities:
        c = classes.get(classname)
        if c is None or c.kind == "BaseClass":
            problems.append(f"entity class '{classname}' is not defined in the FGD")
            continue
        if has_brushes != (c.kind == "SolidClass"):
            problems.append(f"'{classname}' is a {c.kind} but the map gives it {'brushes' if has_brushes else 'none'}")
        declared = all_keys(classes, classname)
        for k in keys:
            if k in _IMPLICIT_KEYS or k.startswith("_tb_") or k in declared:
                continue
            problems.append(f"'{classname}' uses key '{k}' that the FGD does not declare")
    return sorted(set(problems))
