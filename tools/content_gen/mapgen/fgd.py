"""Checks a generated map against spellstrike.fgd: entity classes and keys the editor definitions do not declare."""

import re
from dataclasses import dataclass
from pathlib import Path
from typing import Iterable

# The FGD is written by `defc fgd`: a class ends with a "]" in the first column, one key per line.
_CLASS = re.compile(r"^@(\w+Class)(.*?) = (\w+)[^\n]*?(?:\[\]$|\n\[(.*?)^\])", re.M | re.S)
_BASES = re.compile(r"\bbase\((.*?)\)")
_KEY = re.compile(r"^\t(\w+)\(\w+\)", re.M)
# Keys every entity may carry without being declared.
_IMPLICIT_KEYS = {"classname", "origin", "mapversion", "spawnflags"}


@dataclass
class FgdClass:
    kind: str                      # BaseClass / PointClass / SolidClass
    keys: set[str]                 # its own and those of its bases


def load_fgd(path: Path) -> dict[str, FgdClass]:
    classes: dict[str, FgdClass] = {}
    for kind, attributes, name, body in _CLASS.findall(path.read_text(encoding="utf-8")):
        keys = set(_KEY.findall(body))
        for bases in _BASES.findall(attributes):
            keys.update(*(classes[b.strip()].keys for b in bases.split(",")))
        classes[name] = FgdClass(kind, keys)
    return classes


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
        problems += [f"'{classname}' uses key '{k}' that the FGD does not declare"
                     for k in keys if k not in c.keys | _IMPLICIT_KEYS and not k.startswith("_tb_")]
    return sorted(set(problems))
