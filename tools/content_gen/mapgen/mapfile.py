"""Valve 220 .map writer (TrenchBroom's "Valve" format) and a small reader."""

import re
from dataclasses import dataclass, field
from pathlib import Path
from typing import Iterable, Sequence

from .geometry import Brush, Face, Vec3

GAME_NAME = "Spellstrike"


def fmt_num(x: float) -> str:
    """Format a number compactly: integers without a decimal point, other values with up to 6 decimals and no
    trailing zeros; never '-0'."""
    if abs(x - round(x)) < 1e-9:
        r = int(round(x))
        return "0" if r == 0 else str(r)
    s = f"{x:.6f}".rstrip("0").rstrip(".")
    return "0" if s in ("-0", "") else s


def fmt_vec(v: Sequence[float]) -> str:
    return " ".join(fmt_num(c) for c in v)


def face_line(f: Face) -> str:
    p = " ".join(f"( {fmt_vec(pt)} )" for pt in f.points)
    return (f"{p} {f.texture} [ {fmt_vec(f.u_axis)} {fmt_num(f.u_offset)} ] "
            f"[ {fmt_vec(f.v_axis)} {fmt_num(f.v_offset)} ] {fmt_num(f.rotation)} "
            f"{fmt_num(f.scale_u)} {fmt_num(f.scale_v)}")


@dataclass
class Entity:
    """A map entity: ordered key/values plus optional brushes."""

    classname: str
    keys: dict[str, str] = field(default_factory=dict)
    brushes: list[Brush] = field(default_factory=list)

    def set(self, key: str, value: object) -> "Entity":
        if key == "classname":
            raise ValueError("use Entity.classname")
        if isinstance(value, (tuple, list)):
            value = fmt_vec(value)
        elif isinstance(value, float):
            value = fmt_num(value)
        self.keys[key] = str(value)
        return self

    def add(self, brushes: Brush | Iterable[Brush]) -> "Entity":
        if isinstance(brushes, Brush):
            self.brushes.append(brushes)
        else:
            self.brushes.extend(brushes)
        return self

    @property
    def is_brush_entity(self) -> bool:
        return bool(self.brushes)


def point_entity(classname: str, origin: Vec3, **keys: object) -> Entity:
    """Point entity at ``origin``; keyword arguments become key/values."""
    e = Entity(classname)
    e.set("origin", tuple(origin))
    for k, v in keys.items():
        e.set(k, v)
    return e


def brush_entity(classname: str, brushes: Brush | Iterable[Brush], **keys: object) -> Entity:
    e = Entity(classname)
    for k, v in keys.items():
        e.set(k, v)
    e.add(brushes)
    return e


class MapFile:
    """A whole map: worldspawn plus other entities, written as Valve 220."""

    def __init__(self, message: str = "") -> None:
        self.worldspawn = Entity("worldspawn")
        self.worldspawn.set("mapversion", "220")
        if message:
            self.worldspawn.set("message", message)
        self.entities: list[Entity] = []

    # -- building -----------------------------------------------------------
    def world(self, brushes: Brush | Iterable[Brush]) -> None:
        self.worldspawn.add(brushes)

    def add(self, entity: Entity) -> Entity:
        if entity.classname == "worldspawn":
            raise ValueError("worldspawn is implicit")
        self.entities.append(entity)
        return entity

    def all_entities(self) -> list[Entity]:
        return [self.worldspawn, *self.entities]

    def brush_count(self) -> int:
        return sum(len(e.brushes) for e in self.all_entities())

    def textures(self) -> set[str]:
        out: set[str] = set()
        for e in self.all_entities():
            for b in e.brushes:
                out |= b.textures()
        return out

    # -- output -------------------------------------------------------------
    def to_text(self) -> str:
        lines = [f"// Game: {GAME_NAME}", "// Format: Valve"]
        for ei, e in enumerate(self.all_entities()):
            lines.append(f"// entity {ei}")
            lines.append("{")
            lines.append(f'"classname" "{e.classname}"')
            for k, v in e.keys.items():
                if '"' in k or '"' in v:
                    raise ValueError(f"entity key/value may not contain quotes: {k!r} {v!r}")
                lines.append(f'"{k}" "{v}"')
            for bi, b in enumerate(e.brushes):
                lines.append(f"// brush {bi}")
                lines.append("{")
                lines.extend(face_line(f) for f in b.faces)
                lines.append("}")
            lines.append("}")
        return "\n".join(lines) + "\n"

    def write(self, path: Path) -> None:
        path.parent.mkdir(parents=True, exist_ok=True)
        # newline="\n": identical bytes on every OS (the outputs are committed).
        with open(path, "w", encoding="ascii", newline="\n") as fh:
            fh.write(self.to_text())


@dataclass
class ParsedEntity:
    keys: list[tuple[str, str]]          # in file order, duplicates preserved
    brushes: list[list[str]]             # raw face lines per brush

    def get(self, key: str, default: str | None = None) -> str | None:
        for k, v in reversed(self.keys):
            if k == key:
                return v
        return default

    def set(self, key: str, value: str) -> None:
        for i, (k, _) in enumerate(self.keys):
            if k == key:
                self.keys[i] = (key, value)
                return
        self.keys.append((key, value))

    @property
    def classname(self) -> str:
        return self.get("classname", "") or ""


_KV_RE = re.compile(r'^"([^"]*)"\s+"([^"]*)"\s*$')


def parse_map(text: str) -> list[ParsedEntity]:
    """Parse a Quake/Valve .map into entities with raw brush face lines."""
    entities: list[ParsedEntity] = []
    depth = 0
    cur: ParsedEntity | None = None
    brush: list[str] | None = None
    for lineno, raw in enumerate(text.splitlines(), 1):
        line = raw.strip()
        if not line or line.startswith("//"):
            continue
        if line == "{":
            depth += 1
            if depth == 1:
                cur = ParsedEntity([], [])
            elif depth == 2:
                brush = []
            else:
                raise ValueError(f"line {lineno}: unsupported nesting (brush primitives / patches)")
            continue
        if line == "}":
            if depth == 2 and cur is not None and brush is not None:
                cur.brushes.append(brush)
                brush = None
            elif depth == 1 and cur is not None:
                entities.append(cur)
                cur = None
            depth -= 1
            if depth < 0:
                raise ValueError(f"line {lineno}: unbalanced braces")
            continue
        if depth == 1 and cur is not None:
            m = _KV_RE.match(line)
            if not m:
                raise ValueError(f"line {lineno}: expected a key/value pair: {line}")
            cur.keys.append((m.group(1), m.group(2)))
        elif depth == 2 and brush is not None:
            brush.append(line)
        else:
            raise ValueError(f"line {lineno}: unexpected text outside an entity")
    if depth != 0:
        raise ValueError("unbalanced braces at end of file")
    return entities
