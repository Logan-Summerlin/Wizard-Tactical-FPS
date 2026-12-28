"""How the surfaces of the world are drawn, like the painted backgrounds of a hand-drawn film: flat tones in hard-edged
brush patches, a light along the edges that face the upper left, a drawn shadow on the others, pen lines in the joints.
Light is warmer and shadow cooler than the flat tone. Fields and images have S samples per unit and tile."""

import numpy as np
from PIL import Image, ImageDraw

from . import common as C, noise as N
from .paint import calm, grid, per_id, pick, sheet

_LIGHT = np.array([1.0, 0.94, 0.78], np.float32)      # how much a light lifts red, green and blue
_SHADE = np.array([1.12, 1.0, 0.76], np.float32)      # how much a shadow takes from them
TO_LIGHT = (0.55, 0.83)                               # a slope that rises this way (x right, y down) is lit


def cut(field, at):
    """1 where ``field`` is above ``at``, with an edge one sample wide whatever its slope."""
    gy = np.abs(np.roll(field, -1, 0) - np.roll(field, 1, 0))
    gx = np.abs(np.roll(field, -1, 1) - np.roll(field, 1, 1))
    return np.clip((field - at) / (0.5 * np.maximum(gx, gy) + 1e-5) + 0.5, 0.0, 1.0).astype(np.float32)


def tone(img, amount):
    """``img`` lighter and warmer (amount > 0) or darker and cooler (< 0); amount is a number or a field."""
    a = np.asarray(amount, np.float32)
    a = a[..., None] if a.ndim == 2 else a
    return img * (1.0 + np.maximum(a, 0.0) * _LIGHT + np.minimum(a, 0.0) * _SHADE)


def over(img, colour, m):
    """``colour`` (0-255) laid over ``img`` where the field ``m`` is 1."""
    return C.lerp(img, C.rgb(colour), np.asarray(m, np.float32)[..., None])


def _enlarged(a, k):
    """A tiling field at k times its size (bicubic)."""
    h, w = a.shape
    pad = 4
    im = Image.fromarray(np.pad(a, pad, mode="wrap").astype(np.float32), "F")
    big = np.asarray(im.resize(((w + 2 * pad) * k, (h + 2 * pad) * k), Image.BICUBIC))
    return big[pad * k:(pad + h) * k, pad * k:(pad + w) * k]


def cloud(rng, w, h, cells, stretch=1.0, octaves=3, gain=0.45):
    """A soft shape field (0..1) with ``cells`` bumps across, each ``stretch`` times as long sideways as high."""
    high = max(1, round(cells * h / w * stretch))
    fine = 2 ** (octaves - 1)                       # painted no larger than its finest bumps need
    k = 1
    while w % (2 * k) == 0 and h % (2 * k) == 0 and min(w / (cells * fine), h / (high * fine)) >= 16 * k:
        k *= 2
    f = N.fbm(rng, h // k, w // k, high, octaves, gain=gain, aspect=cells / high)
    return f if k == 1 else _enlarged(f, k)


def blur(a, sigma):
    """N.blur_wrap for one real field, in half the time."""
    h, w = a.shape
    fy, fx = np.fft.fftfreq(h)[:, None], np.fft.rfftfreq(w)[None, :]
    g = np.exp(-2.0 * np.pi ** 2 * sigma ** 2 * (fy ** 2 + fx ** 2)).astype(np.float32)
    return np.fft.irfft2(np.fft.rfft2(a.astype(np.float32)) * g, s=(h, w)).astype(np.float32)


def steps(field, n):
    """``field`` in n flat levels of equal area, -1..1, with hard edges."""
    qs = np.quantile(field[::4, ::4], [(i + 1) / n for i in range(n - 1)])
    return sum(cut(field, float(q)) for q in qs) * (2.0 / (n - 1)) - 1.0


def daub(rng, img, cells, amount, levels=3, stretch=1.6):
    """Brush patches: the tone of ``img`` steps up and down in hard-edged shapes."""
    h, w = img.shape[:2]
    return tone(img, amount * steps(cloud(rng, w, h, cells, stretch), levels))


def facing(height):
    """(slope toward the light, -1..1; length of the slope) of a height or distance field."""
    gy = np.roll(height, -1, 0) - np.roll(height, 1, 0)
    gx = np.roll(height, -1, 1) - np.roll(height, 1, 1)
    size = np.hypot(gx, gy)
    return ((TO_LIGHT[0] * gx + TO_LIGHT[1] * gy) / np.maximum(size, 1e-6)).astype(np.float32), size


def _shift(a, S, dx, dy):
    return np.roll(a, (round(dy * S), round(dx * S)), (0, 1))


def carve(img, height, S, depth=3.0, light=0.55, occlusion=0.35):
    """``img`` drawn as a relief of ``height`` (0..1, ``depth`` units high): lit and shaded edges in two steps, a cast
    shadow to the lower right, a pen line under what stands out."""
    soft = blur(height.astype(np.float32), 0.45 * S)
    gy = np.roll(soft, -1, 0) - np.roll(soft, 1, 0)
    gx = np.roll(soft, -1, 1) - np.roll(soft, 1, 1)
    slope = (TO_LIGHT[0] * gx + TO_LIGHT[1] * gy) * 0.5 * S
    reach = 0.30 * depth
    cast = np.maximum(_shift(soft, S, 0.5 * reach, 0.8 * reach), _shift(soft, S, reach, 1.6 * reach)) - soft
    img = tone(img, -0.55 * occlusion * cut(cast, 0.22))
    img = tone(img, light * (0.24 * cut(slope, 0.10) + 0.22 * cut(slope, 0.32)))
    return tone(img, -light * (0.30 * cut(-slope, 0.10) + 0.46 * cut(-slope, 0.34)))


def stone(rng, w, h, base, grain=0.18):
    """Dressed stone of one colour: what friezes, panels and columns are cut from."""
    img = np.broadcast_to(C.rgb(base), (h, w, 3)).astype(np.float32)
    img = daub(rng, img, 4, 0.30 * grain, 3, 1.5)
    img = daub(rng, img, 9, 0.16 * grain, 3, 2.0)
    pits = cloud(rng, w, h, 34, 1.4, 2)
    return tone(img, -0.55 * grain * cut(pits, float(np.quantile(pits, 0.985))))


def metal(rng, w, h, base):
    """Polished metal of one colour: slanting glints in two strengths over a flat tone."""
    yy, xx = grid(h, w)
    img = np.broadcast_to(C.rgb(base), (h, w, 3)).astype(np.float32)
    wave = xx / w + yy / h + 0.22 * cloud(rng, w, h, 3, 1.0, 2)
    t = wave % 1.0
    img = tone(img, 0.13 * cut(0.13 - np.abs(t - 0.30), 0.0) + 0.10 * cut(0.02 - np.abs(t - 0.50), 0.0))
    return tone(img, -0.11 * cut(0.12 - np.abs(t - 0.78), 0.0))


def _knots(rng, along, across, length, width, count):
    """Bumps that part the grain: a field to add to the across coordinate, in units; it wraps."""
    out = np.zeros_like(along)
    for _ in range(count):
        a0, c0 = rng.uniform(0, length), rng.uniform(0, width)
        da = np.abs(along - a0)
        dc = np.abs(across - c0)
        da, dc = np.minimum(da, length - da), np.minimum(dc, width - dc)
        out += rng.uniform(1.6, 2.6) * np.exp(-(da / rng.uniform(5.0, 8.0)) ** 2 - (dc / rng.uniform(2.0, 3.0)) ** 2)
    return out


def grain(rng, img, S, along_x, spacing=2.6, amount=0.13, knots=3, offset=None):
    """Drawn wood grain: long pen lines that part round knots, a lighter streak here and there. offset shifts the lines
    per board."""
    h, w = img.shape[:2]
    yy, xx = grid(h, w)
    along, across = (xx / S, yy / S) if along_x else (yy / S, xx / S)
    length, width = (w / S, h / S) if along_x else (h / S, w / S)
    wave = cloud(rng, w, h, 2, 1.0, 3) if along_x else cloud(rng, h, w, 2, 1.0, 3).T
    long = cloud(rng, w, h, 1, 3.0 * w / h, 2) if along_x else cloud(rng, h, w, 1, 3.0 * h / w, 2).T
    f = across / spacing + 1.8 * wave + 2.2 * long + _knots(rng, along, across, length, width, knots)
    f = f + (0.0 if offset is None else offset)
    lane = np.floor(f)
    t = f - lane
    weight = 0.5 + 0.5 * np.sin(lane * 12.9898)                                  # every line has its own strength
    breaks = cloud(rng, w, h, 7, 1.0, 2)
    line = cut(0.11 * (0.45 + weight) * (0.4 + 1.2 * breaks) - np.abs(t - 0.5), 0.0)
    img = tone(img, -amount * (0.6 + weight) * line)
    return tone(img, 0.45 * amount * cut(weight - np.abs(t - 0.05) * 3.0, 0.72))


def wood(rng, w, h, stops, S=None):
    """Plain wood without joints, the grain running down: panels, coffers. S: samples per unit (default: 64 units
    wide)."""
    S = S or w / 64.0
    img = np.broadcast_to(C.ramp(np.full((1, 1), 0.55, np.float32), stops), (h, w, 3)).astype(np.float32)
    img = daub(rng, img.transpose(1, 0, 2), 4, 0.05, 3, 1.0).transpose(1, 0, 2)
    return grain(rng, img, S, False, spacing=3.4, amount=0.075, knots=max(1, round(w * h / S / S / 4000)))


def crack(rng, img, S, count, length=16, amount=0.42):
    """Cracks drawn with a pen: thin to a point, a light along their lower side."""
    h, w = img.shape[:2]
    im = Image.new("L", (w, h), 0)
    dr = ImageDraw.Draw(im)
    for _ in range(count):
        x, y, a = rng.random() * w, rng.random() * h, rng.random() * 2 * np.pi
        n = int(length * rng.uniform(0.5, 1.4))
        for i in range(n):
            a += rng.uniform(-0.75, 0.75)
            x1, y1 = x + np.cos(a) * 1.7 * S, y + np.sin(a) * 1.7 * S
            thick = max(1, round(0.85 * S * (1.0 - i / n)))
            for oy in (-h, 0, h):
                for ox in (-w, 0, w):
                    dr.line([(x + ox, y + oy), (x1 + ox, y1 + oy)], fill=255, width=thick)
            x, y = x1, y1
    m = np.asarray(im, np.float32) / 255.0
    return tone(tone(img, 0.10 * np.clip(_shift(m, S, 0.5, 0.6) - m, 0.0, 1.0)), -amount * m)


def laid(rng, ids, dist, S, palette, mortar, *, joint=0.9, vary=0.07, patch=0.045, cells=5, edge=(1.2, 2.0),
         rough=0.5, relief=1.0):
    """Stones, bricks, tiles or slabs: ``ids`` numbers them, ``dist`` is the distance to the nearest joint in units.
    Each has its own flat tone, brush patches, a lit and a shaded edge (``edge``: their widths) and a pen line where it
    meets the joint; ``rough`` is how far the edges wander."""
    h, w = dist.shape
    face, _ = facing(blur(dist.astype(np.float32), 0.2 * S))
    wander = cloud(rng, w, h, 26, 1.0, 3) - 0.5
    d = dist + 2.6 * rough * wander
    img = pick(rng, ids, palette) * (1.0 + per_id(rng, ids, -vary, vary))[..., None]
    img = daub(rng, img, cells, patch, 3, 1.6)
    img = daub(rng, img, cells * 3, 0.45 * patch, 3, 2.4)
    broken = 0.55 + 1.0 * cloud(rng, w, h, 14, 1.0, 2)                           # the edges come and go
    lit = cut(joint + edge[0] * broken - d, 0.0) * cut(face, 0.30)
    dark = cut(joint + edge[1] * broken - d, 0.0) * cut(-face, 0.20)
    body = cut(joint + 3.6 * edge[1] * broken - d, 0.0) * cut(-face, 0.35)       # the turn away from the light
    img = tone(img, relief * (0.13 * lit - 0.055 * body))
    img = tone(img, -0.17 * relief * dark)
    gap = np.broadcast_to(C.rgb(mortar), img.shape) * (1.0 + 0.10 * steps(cloud(rng, w, h, 12, 1.0, 2), 3))[..., None]
    img = C.lerp(img, gap.astype(np.float32), cut(joint - d, 0.0)[..., None])
    line = cut(0.34 * broken * (1.0 - 0.45 * cut(face, 0.3)) - np.abs(d - joint), 0.0)
    return tone(img, -0.42 * line)


def growth(rng, img, S, colour, where, amount=0.6, cells=7):
    """Moss, frost or soot that creeps from ``where`` (0..1) in hard-edged tufts with a lighter rim."""
    h, w = img.shape[:2]
    f = cloud(rng, w, h, cells, 1.0, 5) * 0.75 + 0.42 * where
    at = float(np.quantile(f, 1.0 - 0.42 * amount))
    body = np.broadcast_to(C.rgb(colour), img.shape).astype(np.float32)
    body = tone(body, 0.10 * steps(cloud(rng, w, h, cells * 3, 1.0, 3), 3))
    m = cut(f, at)
    img = tone(img, -0.20 * cut(_shift(f, S, 0.5, 0.9), at) * (1.0 - m))
    img = C.lerp(img, body, (0.88 * m)[..., None])
    return tone(img, 0.14 * m * (1.0 - cut(f, at + 0.016)))


def planks(rng, W, H, *, stops, plank=16, vertical=False, gap=(40, 26, 22), tones=(0.34, 0.72), nails=True, value=0.45,
           contrast=0.06, S=2, quiet=True):
    """Wooden boards with drawn grain; ``vertical`` runs them along Y of the image. quiet: floors and walls, kept
    calm."""
    w, h, yy, xx = sheet(W, H, S)
    a, b = (xx, yy) if vertical else (yy, xx)
    span = w if not vertical else h
    ph = plank * S
    row = (a // ph).astype(int)
    la = a - row * ph
    joints = rng.integers(0, span // S, int(row.max()) + 1) * S
    ub = (b - joints[row]) % span
    ids = row * 2 + (ub > span / 2).astype(int)
    img = C.ramp(per_id(rng, ids, *tones), stops)
    img = daub(rng, img, 5, 0.035, 3, 0.25 if vertical else 5.0)
    img = grain(rng, img, S, not vertical, amount=0.12 if quiet else 0.16, offset=per_id(rng, ids, 0, 60),
                knots=max(2, W * H // 5000))
    ends = np.minimum(ub % (span / 2), span / 2 - ub % (span / 2)) / S
    d = np.minimum(np.minimum(la, ph - la) / S, ends)
    rough = 0.35 * cloud(rng, w, h, 18, 1.0, 2)
    img = tone(img, 0.15 * cut(1.45 + rough - la / S, 0.0) - 0.17 * cut(1.7 + rough - (ph - la) / S, 0.0))
    img = over(img, gap, 0.85 * cut(0.55 + rough - d, 0.0))
    if nails:
        side = np.abs(ends - 3.2) * S
        up = np.minimum(np.abs(la - 0.24 * ph), np.abs(la - 0.76 * ph))
        r = np.hypot(side, up) / S
        img = over(img, (44, 38, 44), cut(0.95 - r, 0.0))
        img = tone(img, 1.1 * cut(0.45 - np.hypot(side, up + 0.25 * S) / S, 0.0))
    return (calm(img, value, contrast) if quiet else img), S
