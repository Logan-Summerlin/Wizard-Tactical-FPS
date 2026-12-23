"""Effect sprites (content/sprites/*.png) and content/sprites/sprites.gdf.

Magic is the most saturated and brightest thing on screen (PROJECT_PLAN
15.1); school colours follow 9.14 (fire orange-red, frost cyan-white, storm
electric blue-white, arcane violet, death sickly green).

Conventions
-----------
* All sprites are RGBA PNGs.
* Additive and glow sprites are premultiplied-friendly: black background,
  RGB already scaled by intensity, A = brightest channel (so either additive
  blending or premultiplied-alpha blending gives the same look).
* Alpha-blended sprites (smoke, decals, crosshair) store straight alpha with
  the RGB colour bled into transparent texels, so filtering never produces
  dark fringes and premultiplying in texc is exact.
* White sprites (glow_soft, flare_cast, pixel) are tinted at runtime with
  the school colour; fire and storm sprites are pre-coloured.
* Flipbook frames are laid out row-major (left to right, then top to
  bottom) starting at the top-left frame.
"""

from __future__ import annotations

from dataclasses import dataclass

import numpy as np

from . import common as C
from . import noise as N


@dataclass(frozen=True)
class SpriteSpec:
    name: str
    frames: int
    columns: int
    rows: int
    frame_w: int
    frame_h: int
    fps: float        # 0 = frames are random variants / static
    loop: bool
    render: str       # additive | alpha | alphatest | glow
    orientation: str  # facing | axial
    usage: str        # effect | particle | beam | decal | hud
    note: str

    @property
    def width(self):
        return self.columns * self.frame_w

    @property
    def height(self):
        return self.rows * self.frame_h


SPRITES = [
    SpriteSpec("fireball", 8, 8, 1, 64, 64, 15, True, "additive", "facing", "effect",
               "looping fireball core"),
    SpriteSpec("explosion_fire", 16, 4, 4, 64, 64, 24, False, "additive", "facing", "effect",
               "fire explosion, 16 frames row-major in a 4x4 grid"),
    SpriteSpec("glow_soft", 1, 1, 1, 64, 64, 0, False, "glow", "facing", "effect",
               "white radial glow, tinted at runtime"),
    SpriteSpec("flare_cast", 1, 1, 1, 64, 64, 0, False, "glow", "facing", "effect",
               "white star flare for cast flashes, tinted at runtime"),
    SpriteSpec("spark", 1, 1, 1, 16, 16, 0, False, "additive", "facing", "particle",
               "small hot spark"),
    SpriteSpec("pixel", 1, 1, 1, 4, 4, 0, False, "alpha", "facing", "particle",
               "solid white square for pixel particles, tinted from a palette"),
    SpriteSpec("smoke_puff", 4, 4, 1, 64, 64, 0, False, "alpha", "facing", "particle",
               "4 puff variants (pick one per particle)"),
    SpriteSpec("ember", 1, 1, 1, 16, 16, 0, False, "additive", "facing", "particle",
               "glowing ember"),
    SpriteSpec("flame", 8, 8, 1, 32, 64, 12, True, "additive", "facing", "effect",
               "looping flame of a torch, a brazier or a hearth, its foot at the bottom"),
    SpriteSpec("flame_cold", 8, 8, 1, 32, 64, 12, True, "additive", "facing", "effect",
               "the same flame in the cold blue of witch fire"),
    SpriteSpec("beam_lightning", 1, 1, 1, 128, 32, 0, False, "additive", "axial", "beam",
               "soft beam core along +u, tiles along u; geometry provides the jaggedness"),
    SpriteSpec("bolt_impact", 8, 8, 1, 32, 32, 20, False, "additive", "facing", "effect",
               "blue-white storm impact burst"),
    SpriteSpec("scorch", 1, 1, 1, 64, 64, 0, False, "alpha", "facing", "decal",
               "fire scorch mark decal"),
    SpriteSpec("frost_patch", 1, 1, 1, 64, 64, 0, False, "alpha", "facing", "decal",
               "frost patch decal"),
    SpriteSpec("crosshair", 1, 1, 1, 32, 32, 0, False, "alpha", "facing", "hud",
               "simple plus crosshair, centre at texel corner (16, 16)"),
]


# ---------------------------------------------------------------------------
# helpers
# ---------------------------------------------------------------------------

def _coords(n):
    """Centred coordinates in [-1, 1] for an n x n frame (texel centres)."""
    c = (np.arange(n, dtype=np.float32) + 0.5) / n * 2.0 - 1.0
    y, x = np.meshgrid(c, c, indexing="ij")
    return x, y, np.sqrt(x * x + y * y), np.arctan2(y, x)


FIRE_RAMP = [(0.0, (0, 0, 0)), (0.18, (110, 14, 0)), (0.42, (230, 72, 10)),
             (0.65, (255, 150, 30)), (0.85, (255, 222, 110)), (1.0, (255, 250, 230))]
STORM_RAMP = [(0.0, (0, 0, 0)), (0.3, (30, 60, 200)), (0.6, (110, 160, 255)),
              (0.85, (200, 225, 255)), (1.0, (255, 255, 255))]


def _additive(intensity, ramp_stops):
    """Colour an intensity field through a ramp; returns (rgb, alpha) with rgb
    premultiplied by construction (ramp starts at black)."""
    i = np.clip(intensity, 0, 1)
    rgb = C.ramp(i, ramp_stops)
    return rgb, _premul_alpha(rgb)


def _premul_alpha(rgb):
    """Alpha for black-background additive sprites: the brightest channel, so
    RGB <= A and premultiplied blending matches additive blending."""
    return rgb.max(axis=-1)


def _edge_fade(r):
    """Forces sprites to reach exactly zero before the frame border."""
    return C.smoothstep(1.0, 0.86, r)


# ---------------------------------------------------------------------------
# generators: each returns (rgb, alpha) for the whole sheet
# ---------------------------------------------------------------------------

def fireball(spec, rng):
    n = spec.frame_w
    x, y, r, th = _coords(n)
    period = 2   # noise lattice units per loop: small steps between frames
    noise = N.Noise3(rng, z_period=period)
    rgb = np.zeros((n, n * spec.frames, 3), np.float32)
    a = np.zeros((n, n * spec.frames), np.float32)
    for f in range(spec.frames):
        z = np.full_like(x, f * period / spec.frames)
        turb = noise.fbm(x * 2.2 + 5.0, y * 2.2 + 5.0, z, octaves=4)
        tongues = noise.fbm(np.cos(th) * 1.3 + 9.0, np.sin(th) * 1.3 + 9.0, z, octaves=3)
        edge = 0.6 + 0.3 * (tongues - 0.5) * 2.0
        body = C.smoothstep(edge, edge * 0.2, r)
        core = np.exp(-(r / 0.22) ** 2)
        inten = np.clip(body * (0.22 + 0.7 * turb) + core * 0.5, 0, 1) * _edge_fade(r)
        c, al = _additive(inten, FIRE_RAMP)
        rgb[:, f * n:(f + 1) * n] = c
        a[:, f * n:(f + 1) * n] = al
    return rgb, a


def explosion_fire(spec, rng):
    n = spec.frame_w
    x, y, r, th = _coords(n)
    noise = N.Noise3(rng)
    rgb = np.zeros((spec.height, spec.width, 3), np.float32)
    a = np.zeros((spec.height, spec.width), np.float32)
    for f in range(spec.frames):
        t = f / (spec.frames - 1)
        R = 0.22 + 0.68 * (1.0 - (1.0 - t) ** 2.2)
        z = np.full_like(x, t * 2.5)
        bill = noise.fbm(x * 3.0 / (0.5 + R) + 3.0, y * 3.0 / (0.5 + R) + 3.0, z, octaves=5)
        edge = R * (0.78 + 0.45 * (bill - 0.5))
        dens = C.smoothstep(edge, edge * 0.55, r)
        # late frames break up into burning tatters
        holes = C.smoothstep(0.25 + 0.5 * t, 0.4 + 0.5 * t, bill + 0.25 * (1 - r))
        dens = dens * (1.0 - 0.9 * t * (1.0 - holes))
        temp = (1.0 - t) ** 1.2 * (0.55 + 0.6 * bill) + 0.35 * (1.0 - t) * np.exp(-(r / (R * 0.5)) ** 2)
        inten = np.clip(dens * temp * 1.35, 0, 1) * _edge_fade(r) * (1.0 - t ** 3)
        c, al = _additive(inten, FIRE_RAMP)
        row, col = divmod(f, spec.columns)
        rgb[row * n:(row + 1) * n, col * n:(col + 1) * n] = c
        a[row * n:(row + 1) * n, col * n:(col + 1) * n] = al
    return rgb, a


def glow_soft(spec, rng):
    x, y, r, _ = _coords(spec.frame_w)
    i = np.clip(1.0 - r, 0, 1) ** 2.4
    i = i / i.max()
    return np.repeat(i[..., None], 3, axis=2), i


def flare_cast(spec, rng):
    x, y, r, th = _coords(spec.frame_w)
    core = np.exp(-(r / 0.16) ** 2)
    halo = np.clip(1.0 - r, 0, 1) ** 3 * 0.35
    long_rays = (np.exp(-np.abs(y) / 0.025) * np.clip(1 - np.abs(x), 0, 1) ** 2 +
                 np.exp(-np.abs(x) / 0.025) * np.clip(1 - np.abs(y), 0, 1) ** 2)
    u = (x + y) / np.sqrt(2)
    v = (x - y) / np.sqrt(2)
    diag = (np.exp(-np.abs(u) / 0.02) * np.clip(1 - np.abs(v) * 1.6, 0, 1) ** 2 +
            np.exp(-np.abs(v) / 0.02) * np.clip(1 - np.abs(u) * 1.6, 0, 1) ** 2)
    i = np.clip(core + halo + 0.8 * long_rays + 0.45 * diag, 0, 1) * _edge_fade(r)
    return np.repeat(i[..., None], 3, axis=2), i


def spark(spec, rng):
    x, y, r, _ = _coords(spec.frame_w)
    core = np.exp(-(r / 0.28) ** 2)
    cross = (np.exp(-np.abs(y) / 0.08) + np.exp(-np.abs(x) / 0.08)) * np.clip(1 - r, 0, 1) ** 2 * 0.5
    i = np.clip(core + cross, 0, 1) * _edge_fade(r)
    col = C.ramp(i, [(0.0, (0, 0, 0)), (0.4, (255, 170, 60)), (1.0, (255, 250, 220))])
    return col, _premul_alpha(col)


def pixel(spec, rng):
    n = spec.frame_w
    return np.ones((n, n, 3), np.float32), np.ones((n, n), np.float32)


def smoke_puff(spec, rng):
    n = spec.frame_w
    x, y, r, th = _coords(n)
    noise = N.Noise3(rng)
    rgb = np.zeros((n, spec.width, 3), np.float32)
    a = np.zeros((n, spec.width), np.float32)
    for f in range(spec.frames):
        z = np.full_like(x, f * 5.3)
        lobes = noise.fbm(np.cos(th) * 1.4 + f * 3.0, np.sin(th) * 1.4, z, octaves=3)
        edge = 0.62 + 0.3 * (lobes - 0.5)
        body = C.smoothstep(edge, edge * 0.3, r)
        wisp = noise.fbm(x * 3.5 + f, y * 3.5 - f, z, octaves=4)
        dens = np.clip(body * (0.5 + 0.9 * wisp), 0, 1) * _edge_fade(r) * 0.9
        tone = 0.5 + 0.12 * (wisp - 0.5)
        col = np.stack([tone * 1.02, tone, tone * 0.96], axis=-1)
        rgb[:, f * n:(f + 1) * n] = col
        a[:, f * n:(f + 1) * n] = dens
    return rgb, a


def ember(spec, rng):
    x, y, r, _ = _coords(spec.frame_w)
    i = np.clip(np.exp(-(r / 0.32) ** 2) * 1.1, 0, 1) * _edge_fade(r)
    col = C.ramp(i, [(0.0, (0, 0, 0)), (0.3, (160, 30, 0)), (0.7, (255, 120, 20)), (1.0, (255, 220, 120))])
    return col, _premul_alpha(col)


def flame(spec, rng):
    """A tongue of fire: a teardrop whose edge noise climbs by a whole number
    of noise periods per loop, so the last frame leads into the first."""
    w, h, n = spec.frame_w, spec.frame_h, spec.frames
    x, up = np.meshgrid((np.arange(w, dtype=np.float32) + 0.5) / w * 2.0 - 1.0,
                        1.0 - (np.arange(h, dtype=np.float32) + 0.5) / h)
    period = 3
    noise = N.Noise3(rng, z_period=period)
    frames = []
    for f in range(n):
        z = np.full_like(x, f * period / n)
        sway = 0.30 * up * (noise.fbm(np.zeros_like(x) + 3.0, up * 2.0 + 1.0, z, octaves=2) - 0.5) * 2.0
        lick = noise.fbm(x * 1.6 + 7.0, up * 2.6 + 4.0, z, octaves=3)
        half = 0.62 * np.sqrt(np.clip(up * 7.0, 0, 1)) * np.clip(1.0 - up / (0.70 + 0.45 * lick), 0, 1) ** 0.75
        body = np.clip(1.0 - np.abs(x - sway) / np.maximum(half, 1e-3), 0, 1)
        # Black by the centre of the first texel: a frame's border shows as a line beside its neighbour.
        fade = (C.smoothstep(0.5 / h, 0.06, up) * C.smoothstep(1.0 - 0.5 / h, 0.88, up)
                * C.smoothstep(1.0 - 1.0 / w, 0.82, np.abs(x)))
        frames.append(np.clip(body * (1.25 - 0.55 * up), 0, 1) ** 0.8 * fade)
    return _additive(np.concatenate(frames, axis=1), STORM_RAMP if spec.name == "flame_cold" else FIRE_RAMP)


def beam_lightning(spec, rng):
    h, w = spec.frame_h, spec.frame_w
    yc = (np.arange(h, dtype=np.float32) + 0.5) - h / 2
    core = np.exp(-(yc / 1.3) ** 2)
    glow = np.exp(-(yc / 5.0) ** 2) * 0.55
    outer = np.exp(-(yc / 10.0) ** 2) * 0.22
    fade = C.smoothstep(h / 2, h / 2 - 3, np.abs(yc))
    prof = np.clip(core + glow + outer, 0, 1) * fade
    i = np.repeat(prof[:, None], w, axis=1)
    col = C.ramp(i, [(0.0, (0, 0, 0)), (0.25, (60, 90, 230)), (0.6, (150, 190, 255)), (1.0, (255, 255, 255))])
    return col, _premul_alpha(col)


def bolt_impact(spec, rng):
    n = spec.frame_w
    x, y, r, th = _coords(n)
    rays = rng.uniform(0, 2 * np.pi, 7)
    lens = rng.uniform(0.55, 0.95, 7)
    rgb = np.zeros((n, spec.width, 3), np.float32)
    a = np.zeros((n, spec.width), np.float32)
    for f in range(spec.frames):
        t = f / (spec.frames - 1)
        flash = np.exp(-(r / (0.35 + 0.2 * t)) ** 2) * (1.0 - t) ** 1.5
        ring_r = 0.25 + 0.6 * t
        ring = np.exp(-((r - ring_r) / 0.07) ** 2) * (1.0 - t) * 0.8
        streak = np.zeros_like(r)
        for ang, ln in zip(rays, lens):
            d_ang = np.angle(np.exp(1j * (th - ang)))
            width = 0.05 + 0.04 * t
            reach = ln * min(1.0, 0.4 + 1.5 * t)
            streak += np.exp(-(d_ang * r / width) ** 2) * C.smoothstep(reach, reach * 0.4, r) * (1.0 - t) ** 1.2
        i = np.clip(flash + ring + 0.7 * streak, 0, 1) * _edge_fade(r)
        c, al = _additive(i, STORM_RAMP)
        rgb[:, f * n:(f + 1) * n] = c
        a[:, f * n:(f + 1) * n] = al
    return rgb, a


def scorch(spec, rng):
    n = spec.frame_w
    x, y, r, th = _coords(n)
    noise = N.Noise3(rng)
    rim = noise.fbm(np.cos(th) * 2.0 + 4, np.sin(th) * 2.0 + 4, np.zeros_like(x), octaves=4)
    edge = 0.78 + 0.28 * (rim - 0.5)
    body = C.smoothstep(edge, edge * 0.45, r)
    soot = noise.fbm(x * 4 + 11, y * 4 + 11, np.full_like(x, 3.0), octaves=4)
    alpha = np.clip(body * (0.55 + 0.6 * soot), 0, 0.95) * _edge_fade(r)
    t = np.clip(r / edge, 0, 1)
    col = C.ramp(t, [(0.0, (14, 12, 11)), (0.7, (24, 18, 14)), (1.0, (52, 34, 22))])
    return col, alpha


def frost_patch(spec, rng):
    n = spec.frame_w
    x, y, r, th = _coords(n)
    noise = N.Noise3(rng)
    rim = noise.fbm(np.cos(th) * 2.2 + 2, np.sin(th) * 2.2 + 2, np.zeros_like(x), octaves=4)
    edge = 0.8 + 0.25 * (rim - 0.5)
    film = C.smoothstep(edge, edge * 0.5, r) * (0.35 + 0.25 * noise.fbm(x * 5, y * 5, np.ones_like(x), octaves=3))
    # dendritic crystals: random branching strokes radiating from the centre
    from PIL import Image, ImageDraw
    ss = 4
    im = Image.new("L", (n * ss, n * ss), 0)
    dr = ImageDraw.Draw(im)
    c = n * ss / 2

    def branch(px, py, ang, length, depth):
        if depth == 0 or length < 2:
            return
        qx, qy = px + np.cos(ang) * length, py + np.sin(ang) * length
        dr.line([(px, py), (qx, qy)], fill=255, width=max(1, depth))
        for k in range(1, 3):
            t = k / 3.0
            bx, by = px + (qx - px) * t, py + (qy - py) * t
            for s in (-1, 1):
                branch(bx, by, ang + s * np.deg2rad(60), length * 0.38, depth - 1)

    for k in range(6):
        ang = k * np.pi / 3 + rng.uniform(-0.2, 0.2)
        branch(c, c, ang, n * ss * rng.uniform(0.30, 0.40), 3)
    cryst = C.downsample(np.asarray(im, np.float32) / 255.0, ss)
    alpha = np.clip(film + cryst * 0.8, 0, 0.92) * _edge_fade(r) * C.smoothstep(edge + 0.05, edge - 0.1, r)
    col = C.lerp(np.broadcast_to(C.rgb((170, 214, 240)), (n, n, 3)), C.rgb((245, 252, 255)), cryst[..., None])
    return col, alpha


def crosshair(spec, rng):
    n = spec.frame_w
    yy, xx = np.mgrid[0:n, 0:n]
    c = n // 2
    arm = ((np.abs(xx + 0.5 - c) < 1.0) & (np.abs(yy + 0.5 - c) >= 3) & (np.abs(yy + 0.5 - c) < 10)) | \
          ((np.abs(yy + 0.5 - c) < 1.0) & (np.abs(xx + 0.5 - c) >= 3) & (np.abs(xx + 0.5 - c) < 10))
    outline = np.zeros_like(arm)
    for dy in (-1, 0, 1):
        for dx in (-1, 0, 1):
            outline |= np.roll(arm, (dy, dx), axis=(0, 1))
    outline &= ~arm
    rgb = np.where(arm[..., None], 1.0, 0.0).astype(np.float32) * np.ones(3, np.float32)
    alpha = np.where(arm, 1.0, np.where(outline, 0.6, 0.0)).astype(np.float32)
    return rgb, alpha


GENERATORS = {
    "fireball": fireball, "explosion_fire": explosion_fire, "glow_soft": glow_soft,
    "flare_cast": flare_cast, "spark": spark, "pixel": pixel, "smoke_puff": smoke_puff,
    "ember": ember, "flame": flame, "flame_cold": flame,
    "beam_lightning": beam_lightning, "bolt_impact": bolt_impact,
    "scorch": scorch, "frost_patch": frost_patch, "crosshair": crosshair,
}


def _bleed_rgb(rgb, alpha):
    """For straight-alpha sprites: replace RGB under zero alpha with the
    alpha-weighted mean colour so bilinear filtering never darkens edges."""
    w = alpha[..., None]
    mean = (rgb * w).sum(axis=(0, 1)) / max(float(w.sum()), 1e-6)
    return np.where(w > 0.004, rgb, mean)


def write_gdf(path):
    lines = [
        "// sprites.gdf -- generated by tools/content_gen/generate_assets.py. Do not edit by hand.",
        "//",
        "// sprite <name> {",
        "//     texture      \"sprites/<name>\"   // relative to content/, no extension",
        "//     frames       <n>                // total frames",
        "//     columns      <n>                // frame grid; frames are row-major from the top-left",
        "//     rows         <n>",
        "//     frame_size   <w> <h>            // pixels",
        "//     fps          <f>                // 0 = static or random variant per particle",
        "//     loop         true|false",
        "//     render       additive|alpha|alphatest|glow",
        "//     orientation  facing|axial       // axial: rotates about its +u axis toward the camera",
        "//     usage        effect|particle|beam|decal|hud",
        "// }",
        "// Additive/glow sprites: black background, premultiplied-friendly (RGB <= A, A = brightest channel).",
        "// Alpha sprites: straight alpha, RGB bled into transparent texels (no dark fringes).",
        "// White sprites (glow_soft, flare_cast, pixel) are tinted at runtime with the school colour;",
        "// fireball/explosion_fire/ember/flame/spark are fire-coloured,",
        "// beam_lightning/bolt_impact/flame_cold storm blue-white.",
        "",
    ]
    for s in SPRITES:
        lines += [
            f"// {s.note}",
            f"sprite {s.name} {{",
            f"    texture      \"sprites/{s.name}\"",
            f"    frames       {s.frames}",
            f"    columns      {s.columns}",
            f"    rows         {s.rows}",
            f"    frame_size   {s.frame_w} {s.frame_h}",
            f"    fps          {s.fps:g}",
            f"    loop         {'true' if s.loop else 'false'}",
            f"    render       {s.render}",
            f"    orientation  {s.orientation}",
            f"    usage        {s.usage}",
            "}",
            "",
        ]
    path.write_text("\n".join(lines), encoding="utf-8", newline="\n")


def generate() -> list[str]:
    written = []
    for spec in SPRITES:
        rng = C.rng_for("sprite/" + spec.name)
        rgb, alpha = GENERATORS[spec.name](spec, rng)
        assert rgb.shape[:2] == (spec.height, spec.width), spec.name
        if spec.render == "alpha" and spec.name != "pixel":
            rgb = _bleed_rgb(rgb, alpha)
        path = C.out_path("sprites", spec.name + ".png")
        C.save_rgba(rgb, alpha, path)
        written.append(C.rel_content(path))
    gdf = C.out_path("sprites", "sprites.gdf")
    write_gdf(gdf)
    written.append(C.rel_content(gdf))
    return written
