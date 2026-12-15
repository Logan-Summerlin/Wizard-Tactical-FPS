#!/usr/bin/env python3
"""Generate the Windows icon of the client, apps/spellstrike/spellstrike.ico
(docs/design/packaging.md): an original placeholder drawn from code, a gold
four-point spark inside a violet ring on a dark rounded square, at 16, 32 and
48 pixels (32-bit BMP entries, readable by every Windows version and rc.exe).
Final key art replaces it (MVP_PLAN §4.5).

  python3 tools/package/make_icon.py            rewrite the committed icon
  python3 tools/package/make_icon.py --check    exit 1 if it is out of date

Deterministic: only +, *, / and sqrt (correctly rounded in IEEE 754), so
every platform writes the same bytes. Python >= 3.10, stdlib only.
"""
from __future__ import annotations

import argparse
import math
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
ICON = ROOT / "apps" / "spellstrike" / "spellstrike.ico"
SIZES = (16, 32, 48)
SUPERSAMPLE = 4
BACKGROUND = (36, 20, 70)
RING = (155, 92, 255)
SPARK = (255, 215, 94)


def sample(x: float, y: float) -> tuple[int, int, int, int]:
    """Colour at (x, y) in [0, 1]^2, y down; alpha 0 outside the rounded square."""
    corner = 0.2
    qx = max(abs(x - 0.5) - (0.5 - corner), 0.0)
    qy = max(abs(y - 0.5) - (0.5 - corner), 0.0)
    if qx * qx + qy * qy > corner * corner:
        return (0, 0, 0, 0)
    dx, dy = abs(x - 0.5), abs(y - 0.5)
    if math.sqrt(dx) + math.sqrt(dy) <= math.sqrt(0.36):
        return (*SPARK, 255)
    r = math.sqrt(dx * dx + dy * dy)
    if abs(r - 0.33) <= 0.035:
        return (*RING, 255)
    return (*BACKGROUND, 255)


def render(size: int) -> list[tuple[int, int, int, int]]:
    """size*size RGBA pixels, rows top to bottom, each the mean of SUPERSAMPLE^2 samples."""
    n = SUPERSAMPLE * SUPERSAMPLE
    pixels = []
    for py in range(size):
        for px in range(size):
            acc = [0, 0, 0, 0]
            for sy in range(SUPERSAMPLE):
                for sx in range(SUPERSAMPLE):
                    r, g, b, a = sample((px + (sx + 0.5) / SUPERSAMPLE) / size, (py + (sy + 0.5) / SUPERSAMPLE) / size)
                    acc[0] += r * a
                    acc[1] += g * a
                    acc[2] += b * a
                    acc[3] += a
            alpha = acc[3] // n
            colour = [c // acc[3] if acc[3] else 0 for c in acc[:3]]
            pixels.append((colour[0], colour[1], colour[2], alpha))
    return pixels


def bmp_entry(size: int) -> bytes:
    """BITMAPINFOHEADER (height doubled for the AND mask), BGRA rows bottom-up, an empty AND mask."""
    pixels = render(size)
    mask_row = ((size + 31) // 32) * 4
    header = struct.pack("<IiiHHIIiiII", 40, size, size * 2, 1, 32, 0, size * size * 4 + mask_row * size, 0, 0, 0, 0)
    rows = bytearray()
    for y in reversed(range(size)):
        for r, g, b, a in pixels[y * size:(y + 1) * size]:
            rows += bytes((b, g, r, a))
    return header + bytes(rows) + bytes(mask_row * size)


def build_icon() -> bytes:
    entries = [bmp_entry(s) for s in SIZES]
    out = bytearray(struct.pack("<HHH", 0, 1, len(entries)))
    offset = 6 + 16 * len(entries)
    for size, data in zip(SIZES, entries):
        out += struct.pack("<BBBBHHII", size, size, 0, 0, 1, 32, len(data), offset)
        offset += len(data)
    for data in entries:
        out += data
    return bytes(out)


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--check", action="store_true", help="exit 1 if the committed icon differs")
    ap.add_argument("--out", type=Path, default=ICON, help=f"output file (default {ICON.relative_to(ROOT)})")
    args = ap.parse_args(argv)
    data = build_icon()
    if args.check:
        if not args.out.is_file() or args.out.read_bytes() != data:
            print(f"make_icon: {args.out} is out of date: run python3 tools/package/make_icon.py", file=sys.stderr)
            return 1
        return 0
    args.out.write_bytes(data)
    print(f"make_icon: wrote {args.out} ({len(data)} bytes)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
