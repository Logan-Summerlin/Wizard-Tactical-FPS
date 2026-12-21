"""Tiny GDF reader used by the validator (not the engine's parser).

Grammar handled (PROJECT_PLAN 10.2 style):
    <type> <name|"name"> { <entries> }
    entry       := key value* NEWLINE  |  key value* { ... }  |  key [ ... ]
                   (a block after values is named by its first value)
    single-line braces: inside { } on one line, the first token after a key
    is a value and every further unquoted token starting with a letter or
    underscore starts a new key.
Comments: // to end of line. Repeated keys are kept in order.
"""

from __future__ import annotations

import re
from dataclasses import dataclass, field

_TOKEN = re.compile(r'"(?:[^"\\]|\\.)*"|//[^\n]*|[{}\[\]]|\n|[^\s{}\[\]"]+')


@dataclass
class Token:
    text: str
    quoted: bool
    line: int


@dataclass
class Block:
    type: str
    name: str
    entries: list = field(default_factory=list)   # [(key, values|Block)]

    def get_all(self, key):
        return [v for k, v in self.entries if k == key]

    def get(self, key, default=None):
        vals = self.get_all(key)
        return vals[0] if vals else default


def tokenize(text: str) -> list[Token]:
    out = []
    line = 1
    for m in _TOKEN.finditer(text):
        t = m.group(0)
        if t.startswith("//"):
            continue
        if t == "\n":
            out.append(Token("\n", False, line))
            line += 1
            continue
        if t.startswith('"'):
            out.append(Token(t[1:-1], True, line))
        else:
            out.append(Token(t, False, line))
    return out


def _is_key(tok: Token) -> bool:
    return not tok.quoted and (tok.text[0].isalpha() or tok.text[0] == "_")


def _value(tok: Token):
    if tok.quoted:
        return tok.text
    try:
        if re.fullmatch(r"[-+]?\d+", tok.text):
            return int(tok.text)
        return float(tok.text)
    except ValueError:
        return tok.text


class ParseError(Exception):
    pass


def _parse_body(toks, i, name="") -> tuple[list, int]:
    """Parse entries until the matching '}'. Returns (entries, index after '}')."""
    entries = []
    open_line = toks[i - 1].line if i > 0 else 0
    while i < len(toks):
        t = toks[i]
        if t.text == "\n" and not t.quoted:
            i += 1
            continue
        if t.text == "}" and not t.quoted:
            return entries, i + 1
        if not _is_key(t):
            raise ParseError(f"line {t.line}: expected key in {name!r}, got {t.text!r}")
        key = t.text
        i += 1
        single_line = (t.line == open_line)
        if i < len(toks) and toks[i].text == "{" and not toks[i].quoted:
            sub, i = _parse_body(toks, i + 1, key)
            entries.append((key, Block(key, "", sub)))
            continue
        if i < len(toks) and toks[i].text == "[" and not toks[i].quoted:
            vals = []
            i += 1
            while toks[i].text != "]":
                if toks[i].text != "\n":
                    vals.append(_value(toks[i]))
                i += 1
            entries.append((key, vals))
            i += 1
            continue
        vals = []
        first = True
        while i < len(toks):
            u = toks[i]
            if u.text == "\n" and not u.quoted:
                break
            if u.text in ("}", "{", "[", "]") and not u.quoted:
                break
            if single_line and not first and _is_key(u):
                break
            vals.append(_value(u))
            first = False
            i += 1
        if vals and i < len(toks) and toks[i].text == "{" and not toks[i].quoted:
            # `key value { ... }` (e.g. voices.gdf `line kill { ... }`): a block named by its first value
            sub, i = _parse_body(toks, i + 1, key)
            entries.append((key, Block(key, str(vals[0]), sub)))
            continue
        entries.append((key, vals))
    raise ParseError(f"unterminated block {name!r}")


def parse(text: str) -> list[Block]:
    toks = tokenize(text)
    blocks = []
    i = 0
    while i < len(toks):
        t = toks[i]
        if t.text == "\n" and not t.quoted:
            i += 1
            continue
        if i + 2 >= len(toks):
            raise ParseError(f"line {t.line}: dangling tokens")
        typ, name = t.text, toks[i + 1].text
        if toks[i + 2].text != "{":
            raise ParseError(f"line {t.line}: expected '{{' after {typ} {name}")
        body, i = _parse_body(toks, i + 3, name)
        blocks.append(Block(typ, name, body))
    return blocks
