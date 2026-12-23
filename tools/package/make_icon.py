#!/usr/bin/env python3
"""Draws the client's placeholder icon, apps/spellstrike/spellstrike.ico: a gold four-point spark in a violet ring on a
dark rounded square, at 16, 32 and 48 pixels. Uses only correctly rounded operations, so every platform writes the same
bytes."""
from __future__ import annotations

import math
import struct
from pathlib import Path

ICON = Path(__file__).resolve().parents[2] / "apps" / "spellstrike" / "spellstrike.ico"
SIZES = (16, 32, 48)
SAMPLES = 4  # per pixel and axis
BACKGROUND, RING, SPARK = (36, 20, 70), (155, 92, 255), (255, 215, 94)


def sample(x: float, y: float) -> tuple[int, int, int] | None:
    """The colour at (x, y) in the unit square, y down; None outside the rounded square."""
    dx, dy = abs(x - 0.5), abs(y - 0.5)
    qx, qy = max(dx - 0.3, 0.0), max(dy - 0.3, 0.0)
    if qx * qx + qy * qy > 0.2 * 0.2:
        return None
    if math.sqrt(dx) + math.sqrt(dy) <= math.sqrt(0.36):
        return SPARK
    return RING if abs(math.sqrt(dx * dx + dy * dy) - 0.33) <= 0.035 else BACKGROUND


def pixel(px: int, py: int, size: int) -> bytes:
    """The mean of the pixel's samples as BGRA."""
    steps = [(i + 0.5) / SAMPLES for i in range(SAMPLES)]
    colours = [c for sy in steps for sx in steps if (c := sample((px + sx) / size, (py + sy) / size))]
    r, g, b = (sum(c[i] for c in colours) // len(colours) if colours else 0 for i in range(3))
    return bytes((b, g, r, len(colours) * 255 // SAMPLES**2))


def bitmap(size: int) -> bytes:
    """A 32-bit icon image: BITMAPINFOHEADER (twice the height, for the mask), rows bottom-up, an empty mask."""
    mask = bytes((size + 31) // 32 * 4 * size)
    rows = b"".join(pixel(x, y, size) for y in reversed(range(size)) for x in range(size))
    return struct.pack("<IiiHHIIiiII", 40, size, size * 2, 1, 32, 0, len(rows) + len(mask), 0, 0, 0, 0) + rows + mask


def main() -> None:
    images = [bitmap(size) for size in SIZES]
    offset, header = 6 + 16 * len(images), struct.pack("<HHH", 0, 1, len(images))
    for size, image in zip(SIZES, images):
        header += struct.pack("<BBBBHHII", size, size, 0, 0, 1, 32, len(image), offset)
        offset += len(image)
    ICON.write_bytes(header + b"".join(images))


if __name__ == "__main__":
    main()
