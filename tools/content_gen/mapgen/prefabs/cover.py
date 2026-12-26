"""Cover: the only loose thing a floor may carry. Every piece is one plain box a player reads at a glance: 40 tall to
crouch behind and shoot over, 96 to stand behind, in the one material of its map with a bright line along its top edge.
A pier does the same job and carries the ceiling."""

from typing import NamedTuple, Sequence

from ..brushes import box
from ..geometry import Brush
from .base import Prefab
from .metrics import COVER_CROUCH, COVER_STAND, check_cover_height
from .signs import fitted_box

CAP = 4      # the board on top of a piece of cover ...
CAP_LIP = 2  # ... stands this far out all round


class Skin(NamedTuple):
    """What a map's cover is made of."""

    high: str  # one 64 wide side of standing cover
    low: str   # the same of crouch cover
    cap: str   # its top
    shaft: str  # a pier above its foot


GRAY_SKIN = Skin("gb_trim", "gb_trim", "gb_orange", "gb_trim")  # the gray boxes' cover: orange edges


def cover(corner: Sequence[float], opposite: Sequence[float], height: float, skin: Skin, z: float = 0) -> Prefab:
    """A box of cover between two corners (x, y) on the floor ``z``."""
    check_cover_height(height)
    (x0, x1), (y0, y1) = (sorted((corner[k], opposite[k])) for k in (0, 1))
    side = skin.low if height == COVER_CROUCH else skin.high
    body = fitted_box((x0 + CAP_LIP, y0 + CAP_LIP, z), (x1 - CAP_LIP, y1 - CAP_LIP, z + height), side, skin.cap,
                      high=height)
    return Prefab(detail=[body], ghost=[_cap(x0, y0, x1, y1, z + height, skin.cap)])


def pier(center: Sequence[float], size: Sequence[float], z0: float, z1: float, skin: Skin) -> Prefab:
    """A square pier from the floor to the ceiling: its foot looks like standing cover, because it is."""
    (x, y), (w, d) = center, size
    x0, y0, x1, y1 = x - w / 2, y - d / 2, x + w / 2, y + d / 2
    lip = CAP_LIP
    foot = fitted_box((x0 + lip, y0 + lip, z0), (x1 - lip, y1 - lip, z0 + COVER_STAND), skin.high, skin.cap,
                      high=COVER_STAND)
    shaft = fitted_box((x0 + lip, y0 + lip, z0 + COVER_STAND), (x1 - lip, y1 - lip, z1), skin.shaft, skin.cap)
    return Prefab(world=[foot, shaft], ghost=[_cap(x0, y0, x1, y1, z0 + COVER_STAND, skin.cap),
                                              box((x0 - 4, y0 - 4, z1 - 12), (x1 + 4, y1 + 4, z1), skin.cap)])


def _cap(x0: float, y0: float, x1: float, y1: float, top: float, texture: str) -> Brush:
    """The board round a top edge, a hair above it."""
    return box((x0, y0, top - CAP), (x1, y1, top + 0.5), texture)
