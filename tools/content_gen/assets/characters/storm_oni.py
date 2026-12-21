"""Storm Oni (Ashen Covenant): a grinning brawler of a storm warlock with ogre blood, who
laughs when the thunder comes.

Two bone horns rise through a wild storm-white mane of big pointed locks with charcoal tips; the
right horn is broken off and bound with iron and a team-coloured rope. A thin rat-tail braid
runs down her back to a glowing thunder-stone that swings. Tanned skin, yellow ring-pupilled cat
eyes, stern brows, a wide fanged grin and team-coloured war paint on the cheeks. She wears a
short open jacket in the team colour with a stand-up charcoal collar and huge bell sleeves that
end at the elbows, a bandage chest wrap, a fat straw rope belt knotted at the back with two
swinging team-coloured tassels, wide charcoal trousers gathered below the knee, wrapped forearms
with iron bracers, wrapped shins and thick-soled sandals. Behind her shoulders floats a rigid
half-ring of six thunder drums whose faces glow straw yellow.
"""

from __future__ import annotations

import math

import numpy as np

from .. import quat as Q
from . import kit
from . import paint as P
from .rig import Dangle

NAME = "storm_oni"
TEAM = "covenant"
TITLE = "Storm Oni"
BLURB = "A grinning half-ogre storm warlock who beats the thunder out of a ring of floating drums."
SCHEME_PENDING = True     # not yet in her side's new colours: delete this line when she passes the value rule

BUILD = kit.Build(bust=0.95, waist=1.04, hips=1.0, shoulders=1.06, arms=1.1, legs=1.06, head=1.0)

SKIN, SKIN_SHADE = (226, 168, 124), (182, 120, 98)
HAIR, HAIR_SHADE, HAIR_LIGHT, HAIR_TIP = (238, 238, 234), (184, 186, 196), (255, 255, 252), (62, 56, 66)
CHARCOAL, CHARCOAL_DARK = (64, 58, 64), (40, 35, 42)
BONE, BONE_SHADE = (236, 224, 194), (192, 174, 142)
IRON = (104, 104, 110)
STRAW, STRAW_SHADE = (222, 186, 96), (170, 132, 64)
GLOW = (255, 234, 120)
IRIS = (255, 206, 46)

SWATCHES = {
    "iron": P.Swatch(IRON, spec=0.6),
    "charcoal": CHARCOAL,
    "bone": BONE,
    "sole": (78, 58, 46),
    "glow": P.Swatch(GLOW, illum=1.0),
    "team": P.Swatch((0, 0, 0), team=True),
    "rope": STRAW,
}

BRAID = ((0.0, 64.2, -4.9), (0.0, 55.5, -6.6), (0.0, 47.0, -6.9))
BRAID_END = (0.0, 40.5, -6.9)
TASSEL = ((1.6, 41.6, -5.6), (2.4, 31.0, -6.4))

JOINTS = [
    ("braid_1", "chest", BRAID[0], Dangle(stiffness=70.0, damping=5.0, hang=0.2, limit=30.0)),
    ("braid_2", "braid_1", BRAID[1], Dangle(stiffness=50.0, damping=4.5, hang=0.3, limit=40.0)),
    ("braid_3", "braid_2", BRAID[2], Dangle(tip=BRAID_END, stiffness=40.0, damping=4.0, hang=0.45, limit=50.0,
                                           radius=1.0)),
    ("tassel_l", "pelvis", TASSEL[0], Dangle(tip=TASSEL[1], stiffness=50.0, damping=4.5, hang=0.85, limit=55.0)),
    ("tassel_r", "pelvis", (-TASSEL[0][0], *TASSEL[0][1:]),
     Dangle(tip=(-TASSEL[1][0], *TASSEL[1][1:]), stiffness=55.0, damping=4.5, hang=0.85, limit=55.0)),
]

# Brash: chin up, head cocked, chest out.
STANCE = {"head": Q.chain(Q.rx(-1.5), Q.rz(-5.0)), "chest": Q.rx(-3.0)}


# --------------------------------------------------------------------------- helpers

def _unit(v) -> np.ndarray:
    v = np.asarray(v, np.float64)
    return v / max(float(np.linalg.norm(v)), 1e-9)


def _facing(rows, ref, closed: bool) -> float:
    """Sum of the grid's default-winding normals against `ref` (as kit.Figure.grid computes it)."""
    pts = [list(map(np.asarray, r[1])) + ([np.asarray(r[1][0])] if closed else []) for r in rows]
    ref, total = np.asarray(ref, np.float64), 0.0
    for r in range(len(pts) - 1):
        for c in range(len(pts[r]) - 1):
            a, b, d = pts[r][c], pts[r + 1][c], pts[r + 1][c + 1]
            total += float(np.cross(b - a, d - a) @ ((a + b + d) / 3.0 - ref))
    return total


def _lining(fig: kit.Figure, rows, rect: str, skin, ref, closed: bool = False, upto: int = 1) -> None:
    """A sheet that faces toward `ref` (the inside of a sleeve or a jacket), without an outline."""
    if _facing(rows, ref, closed) > 0.0:
        rows = [(v, list(points)[::-1]) for v, points in rows]
    with fig.no_outline():
        fig.grid(rows, rect, skin, closed=closed, upto=upto)


# --------------------------------------------------------------------------- head

def _spike(fig: kit.Figure, az, y, length, lift, back, width, thick=1.3, curl=0.25, out=1.0, upto=2) -> None:
    """A big pointed lock of the mane: from the skull outward, back and up, the tip curling up."""
    a = math.radians(az)
    radial = np.array([math.sin(a), 0.0, math.cos(a)])
    d = _unit(radial * out + np.array([0.0, lift, -back]))
    root = fig.head_point(az, y, -0.2)
    side = _unit(np.cross(d, (0.0, 1.0, 0.0))) if abs(d[1]) < 0.95 else np.array([1.0, 0.0, 0.0])
    up = _unit(np.cross(side, d))
    path = [root, root + d * length * 0.5 - up * curl * 0.5, root + d * length + up * curl * length * 0.25]
    fig.lock(path, width, thick, "head", up=tuple(up), root=0.75, upto=upto)


MANE = (   # (az, root height, length, lift, back, width)
    (180, 71.6, 7.0, 0.75, 0.9, 3.4), (150, 71.0, 7.4, 0.45, 0.7, 3.4), (-150, 71.0, 7.4, 0.45, 0.7, 3.4),
    (118, 70.2, 7.0, 0.35, 0.35, 3.2), (-118, 70.2, 7.0, 0.35, 0.35, 3.2), (92, 68.6, 5.8, 0.05, 0.2, 3.0),
    (-92, 68.6, 5.8, 0.05, 0.2, 3.0), (162, 67.6, 7.0, -0.2, 1.0, 3.6), (-162, 67.6, 7.0, -0.2, 1.0, 3.6),
    (126, 66.2, 5.6, -0.45, 0.6, 3.2), (-126, 66.2, 5.6, -0.45, 0.6, 3.2), (100, 70.8, 6.0, 0.5, 0.4, 3.1),
    (-100, 70.8, 6.0, 0.5, 0.4, 3.1), (140, 68.8, 6.4, 0.15, 0.8, 3.1), (-140, 68.8, 6.4, 0.15, 0.8, 3.1),
    (64, 72.0, 5.2, 1.3, 0.3, 2.8), (-64, 72.0, 5.2, 1.3, 0.3, 2.8), (0, 72.6, 4.6, 1.6, -0.45, 2.8),
)
BANGS = ((-44, 6.2), (-22, 4.0), (0, 3.4), (20, 4.4), (42, 6.0), (-70, 7.4), (70, 7.4))     # (az, drop)


def _hair(fig: kit.Figure) -> None:
    fig.hair_cap(thick=0.7, hairline=70.4, temple=62.0, ear=82.0, nape=63.6, flare=0.4)
    for az, y, length, lift, back, width in MANE:
        _spike(fig, az, y, length, lift, back, width, upto=2 if width >= 3.3 or az == 0 else 1)
    for az, drop in BANGS:                     # spiky bangs and side locks, clear of the eyes
        root = fig.head_point(az * 0.8, 71.6, 0.6)
        mid = fig.head_point(az * 1.02, 71.0 - drop * 0.45, 1.25)
        tip = fig.head_point(az * 1.12 + (6 if az > 0 else -6), 71.2 - drop, 0.7 + 0.08 * abs(az) / 10)
        fig.lock([root, mid, tip], 2.7, 1.0, "head", sides=4, up=(0, 0, 1), root=0.7, upto=1)
    _braid(fig)


def _braid(fig: kit.Figure) -> None:
    """A thin rat-tail braid down the back, tied off with iron above a glowing thunder-stone."""
    skin = fig.chain_skin("head", "braid_1", "braid_2", "braid_3")
    start = fig.head_point(180, 65.0, 0.4)
    knots = fig.pick(8, 5, 3)
    path = [start + (np.array(BRAID[0]) - start) * 0.5]
    path += [np.array(BRAID[0]) + (np.array(BRAID_END) + (0.0, 2.2, 0.0) - np.array(BRAID[0])) * (i / knots)
             for i in range(knots + 1)]
    radii = [(0.55, 0.55)] + [((0.62, 0.5) if i % 2 == 0 else (0.42, 0.36)) for i in range(knots + 1)]
    fig.sweep(path, radii, "hair", skin, sides=5, v=(0.0, 0.7))
    end = np.array(BRAID_END)
    fig.tube([fig.ring(end + (0, 2.6, 0), 0.62, 0.62, 0.0, skin), fig.ring(end + (0, 1.6, 0), 0.62, 0.62, 1.0, skin)],
             8, (0, -1, 0), (0, 0, -1), "iron", cap_start="iron", cap_end="iron")
    with fig.no_outline():
        fig.gem(end + (0, 0.1, 0), 1.0, "glow", skin, length=1.5, sides=fig.pick(6, 4, 4), upto=2)


def _horn(fig: kit.Figure, sgn: float, broken: bool) -> None:
    base = fig.head_point(sgn * 34, 71.0, -0.6)
    path = [base, base + (sgn * 0.5, 2.8, -0.4), base + (sgn * 1.4, 5.5, -0.45), base + (sgn * 2.5, 8.0, 0.0),
            base + (sgn * 3.3, 10.0, 0.9)]
    radii = [(1.45, 1.55), (1.22, 1.3), (0.9, 0.96), (0.52, 0.56), (0.0, 0.0)]
    if broken:                                  # snapped off above the second band, a splinter left
        path = path[:3] + [base + (sgn * 1.8, 6.4, -0.3), base + (sgn * 1.7, 7.3, -0.6)]
        radii = radii[:3] + [(0.78, 0.82), (0.0, 0.0)]
    fig.sweep(path, radii, "headgear", "head", sides=7, v=(0.0, 0.72 if broken else 1.0))
    if broken:
        for t, k in ((0.25, 0), (0.55, 1)):    # iron bands, then the team-coloured rope
            p = np.array(path[k]) + (np.array(path[k + 1]) - np.array(path[k])) * t
            q = np.array(path[k]) + (np.array(path[k + 1]) - np.array(path[k])) * (t + 0.32)
            r = radii[k][0] + (radii[k + 1][0] - radii[k][0]) * t + 0.2
            fig.sweep([p, q], (r, r), "iron", "head", sides=8, upto=1)
        p = np.array(path[1]) + (np.array(path[2]) - np.array(path[1])) * 0.7
        fig.sweep([p - (0, 0.4, 0), p + (0, 0.4, 0)], (1.4, 1.4), "team", "head", sides=8)
        ends = [p + (sgn * 0.9, -0.2, 0.6), p + (sgn * 1.8, -1.6, 1.3), p + (sgn * 2.1, -3.0, 1.2)]
        fig.lock(ends, 0.9, 0.35, "head", rect="team", up=(0, 0, 1), root=1.0, upto=1)


def _head(fig: kit.Figure) -> None:
    _hair(fig)
    _horn(fig, 1.0, broken=False)
    _horn(fig, -1.0, broken=True)


# --------------------------------------------------------------------------- jacket

def _jacket_skin(fig: kit.Figure):
    def skin(p):
        x, y = float(p[0]), float(p[1])
        if y > 53.0 and abs(x) > 5.0:
            side = "l" if x > 0 else "r"
            return fig.skin("chest", f"clavicle_{side}", 1.0 - 0.5 * min(1.0, (abs(x) - 5.0) / 2.5))
        if y > 50.0:
            return fig.skin("chest")
        return fig.skin("chest", "spine", float(np.clip((y - 44.0) / 6.0, 0.0, 1.0)))
    return skin


JACKET_ROWS = (60.2, 59.2, 57.6, 54.6, 51.2, 48.0, 45.2)


def _jacket_rows(fig: kit.Figure, extra: float = 0.0):
    rows = []
    n = fig.pick(16, 10, 6)
    for i, y in enumerate(JACKET_ROWS):
        s = i / (len(JACKET_ROWS) - 1)
        opening = 46.0 - 18.0 * math.sin(math.pi * min(1.0, s * 1.5) / 2.0) + 10.0 * max(0.0, s - 0.6)
        out = 0.55 + 1.5 * s * s + extra + (0.5 if y > 57.0 else 0.0) * (1.0 - s)
        pts = [fig.torso_point(opening + (360.0 - 2.0 * opening) * k / n, y, out) for k in range(n + 1)]
        rows.append((s, pts))
    return rows


def _jacket(fig: kit.Figure) -> None:
    skin = _jacket_skin(fig)
    rows = _jacket_rows(fig)
    fig.grid(rows, "cloak", skin, outward=(0.0, 52.0, 0.0))
    lining = _jacket_rows(fig, -0.12)
    k = len(lining[0][1]) // 3 + 1              # the lining shows only near the front opening
    for cols in (slice(0, k), slice(-k, None)):
        _lining(fig, [(v, pts[cols]) for v, pts in lining], "brim", skin, (0.0, 52.0, 0.0))
    for k in (0, -1):                           # piping down both front edges
        edge = [r[1][k] for r in rows]
        fig.sweep(edge, (0.34, 0.34), "charcoal", skin, sides=4, upto=1)
    _collar(fig, skin)


def _collar(fig: kit.Figure, skin) -> None:
    """A stiff stand-up collar round the back of the neck, flaring outward."""
    n = fig.pick(10, 7, 5)
    rows = []
    for s, y, out in ((0.0, 59.8, 0.9), (0.5, 61.6, 1.4), (1.0, 63.5, 2.4)):
        pts = []
        for k in range(n + 1):
            az = 60.0 + 240.0 * k / n
            a = math.radians(az)
            rr = 2.2 + out
            pts.append((rr * 1.15 * math.sin(a), y - 0.6 * math.cos(a) * s, 0.2 + rr * math.cos(a)))
        rows.append((s, pts))
    fig.grid(rows, "charcoal", "chest", outward=(0.0, 61.0, 0.0), back_rect="team")


def _sleeve_rows(fig: kit.Figure, sgn: float, extra: float = 0.0):
    n = fig.pick(12, 8, 6)
    rows = []
    stations = ((5.4, 3.1, 0.0), (9.0, 3.3, 0.1), (13.0, 4.1, 0.6), (16.5, 5.4, 1.3), (19.2, 6.6, 2.0))
    for i, (x, r, drop) in enumerate(stations):
        pts = []
        for k in range(n):
            th = 2.0 * math.pi * k / n
            ry = r * (1.0 + 0.18 * max(0.0, -math.cos(th)))         # fuller at the bottom: it hangs
            pts.append((sgn * (x + 0.25 * r * max(0.0, -math.cos(th)) * (i / (len(stations) - 1))),
                        kit.SHOULDER_Y - drop + (ry + extra) * math.cos(th), (r + extra) * math.sin(th)))
        rows.append((i / (len(stations) - 1), pts))
    return rows


def _sleeve(fig: kit.Figure, side: str, sgn: float) -> None:
    def skin(p):
        x = abs(float(p[0]))
        if x < 8.5:
            return fig.skin(f"upper_arm_{side}", f"clavicle_{side}", float(np.clip((x - 4.5) / 4.0, 0.3, 1.0)))
        return fig.skin(f"upper_arm_{side}")
    centre = (sgn * 12.0, kit.SHOULDER_Y - 0.5, 0.0)
    fig.grid(_sleeve_rows(fig, sgn), "sleeve", skin, outward=centre, closed=True)
    _lining(fig, _sleeve_rows(fig, sgn, -0.14), "team", skin, centre, closed=True)


# --------------------------------------------------------------------------- lower body

def _trouser_leg(fig: kit.Figure, side: str, sgn: float) -> None:
    th, sh = f"thigh_{side}", f"shin_{side}"
    rows = ((39.0, 4.1, 4.9, 0.0, ("pelvis", th, 0.6)), (36.0, 4.4, 5.1, 0.1, (th, "pelvis", 0.8)),
            (28.5, 4.8, 5.25, 0.25, th), (21.6, 5.0, 5.4, 0.4, (th, sh, 0.55)),
            (18.4, 4.7, 4.5, -0.2, (sh, th, 0.8)), (16.4, 3.6, 3.3, -0.3, sh), (15.4, 2.55, 2.85, -0.2, sh),
            (13.4, 2.45, 2.75, -0.2, sh))
    rings = [fig.ring((sgn * (kit.HIP_X + 0.5 * min(1.0, (39.0 - y) / 8.0)), y, z), rs, rf, (39.0 - y) / 25.6, sk)
             for y, rs, rf, z, sk in rows]
    fig.tube(rings, 12, (0, -1, 0), (0, 0, 1), "skirt", cap_end="charcoal")


def _trousers(fig: kit.Figure) -> None:
    fig.shell("torso", 33.2, 45.0, "skirt", offset=0.45, sides=12, v=(0.0, 0.25))
    for side, sgn in fig.sides:
        _trouser_leg(fig, side, sgn)


def _belt(fig: kit.Figure) -> None:
    """A fat straw rope belt, knotted at the back with two hanging tassels."""
    fig.shell("torso", 41.0, 44.6, "extra_a", offset=lambda s: 0.85 + 0.55 * math.sin(math.pi * s), sides=16)
    knot = fig.torso_point(180, 42.8, 1.9)
    fig.ball(knot, 1.3, "extra_a", "pelvis", sides=6, squash=(1.2, 1.0, 0.8))
    for side, sgn in fig.sides:
        joint = f"tassel_{side}"
        skin = fig.chain_skin("pelvis", joint)
        top = np.array(fig.pos(joint))
        tip = np.array((sgn * TASSEL[1][0], *TASSEL[1][1:]))
        cord = [top + (tip - top) * t for t in (0.0, 0.35, 0.7)]
        fig.sweep(cord, (0.36, 0.36), "rope", skin, sides=5, upto=1)
        tuft = [top + (tip - top) * t for t in (0.66, 0.74, 0.86, 1.0, 1.08)]
        fig.sweep(tuft, [(0.6, 0.6), (0.55, 0.55), (0.95, 0.95), (1.2, 1.2), (0.0, 0.0)], "team", skin, sides=6)


def _limbs(fig: kit.Figure) -> None:
    for side, sgn in fig.sides:
        fig.shell(f"arm_{side}", 23.6, 26.8, "iron", offset=lambda s: 0.3 + 0.15 * math.sin(math.pi * s), sides=9,
                  upto=1)
        fig.box((sgn * kit.HIP_X, 0.42, 2.0), (1.75, 0.42, 4.7), "sole", f"foot_{side}")


def _drums(fig: kit.Figure) -> None:
    """A rigid half-ring of six thunder drums floating behind the shoulders."""
    c, r = np.array([0.0, 53.0, -9.0]), 13.5
    arc = [c + r * np.array([math.cos(math.radians(a)), math.sin(math.radians(a)), 0.0])
           for a in np.linspace(4.0, 176.0, fig.pick(13, 9, 7))]
    fig.sweep(arc, (0.3, 0.3), "iron", "chest", sides=4, up=(0, 0, 1))
    for a in (8.0, 34.0, 60.0, 120.0, 146.0, 172.0):
        p = c + r * np.array([math.cos(math.radians(a)), math.sin(math.radians(a)), 0.0])
        rings = [fig.ring(p + (0, 0, -0.9), 2.5, 2.5, 0.0, "chest"), fig.ring(p + (0, 0, 0.9), 2.5, 2.5, 1.0, "chest")]
        fig.tube(rings, 8, (0, 0, 1), (0, 1, 0), "extra_b", cap_start="extra_c", cap_end="extra_c")


TORSO_LO = 44.0                       # the trousers cover the body below


def _body(fig: kit.Figure) -> None:
    """The bare body, without what the trousers and the sleeves hide."""
    fig.torso(lo=TORSO_LO)
    fig.neck()
    fig.head()
    for side, _ in fig.sides:
        fig.arm(side, lo=14.0)
        fig.hand(side)
        fig.leg(side, hi=18.0)
        fig.foot(side)


def build(fig: kit.Figure) -> None:
    _body(fig)
    _head(fig)
    _jacket(fig)
    for side, sgn in fig.sides:
        _sleeve(fig, side, sgn)
    _trousers(fig)
    _belt(fig)
    _limbs(fig)
    _drums(fig)


# --------------------------------------------------------------------------- texture

def _wraps(u, v, count: float, slope: float = 0.6):
    """Diagonal seams of a bandage wrap."""
    return P.stripes(v * count + u * slope * count * 0.25, 1.0, 0.16)


def _paint_body(canvas: P.Canvas) -> None:
    P.paint_skin(canvas, SKIN, SKIN_SHADE, nails=CHARCOAL)
    u, v = canvas.uv("torso")
    y = 60.4 - v * (60.4 - TORSO_LO)
    img = P.flat(u, SKIN)
    wrap = P.band(y, 43.0, 56.4 - 1.2 * np.abs(np.cos(math.pi * u)))
    img = P.mix(img, BONE, wrap)
    img = P.mix(img, BONE_SHADE, wrap * P.stripes(y * 0.9 + u * 2.0, 1.0, 0.18))
    img = P.mix(img, CHARCOAL, P.band(y, 0.0, 43.0))
    canvas.put("torso", img)
    for name, lo in (("arm", 0.6), ("leg", 0.62)):
        u, v = canvas.uv(name)
        img = canvas.px(name)
        if name == "leg":
            img = P.mix(img, CHARCOAL, P.band(v, 0.0, lo))
        wrap = P.band(v, lo, 0.985)
        img = P.mix(img, BONE, wrap)
        img = P.mix(img, BONE_SHADE, wrap * _wraps(u, v, 22.0))
        canvas.px(name)[...] = img
    u, v = canvas.uv("hand")                     # fingerless wraps
    canvas.px("hand")[...] = P.mix(canvas.px("hand"), BONE, P.band(v, 0.0, 0.42))
    u, v = canvas.uv("foot")                     # wrapped feet, a straw thong
    img = P.mix(P.flat(u, BONE), BONE_SHADE, _wraps(u, v, 10.0))
    img = P.mix(img, SKIN, P.band(v, 0.86, 1.0))
    img = P.mix(img, STRAW, P.band(np.abs(u - 0.5), 0.0, 0.07) * P.band(v, 0.45, 0.9))
    canvas.put("foot", img)


def _paint_face(canvas: P.Canvas) -> None:
    P.paint_face(canvas, P.Face(skin=SKIN, skin_shade=SKIN_SHADE, hair=HAIR, iris=IRIS, iris_dark=(196, 112, 20),
                                eye_shape="cat", pupil="ring", lash=(40, 32, 40), lash_weight=1.15,
                                brow="stern", brow_colour=HAIR_TIP, mouth="line", lip=SKIN_SHADE, blush=0.0,
                                hairline=4.3))
    u, v = canvas.uv("face")
    X = (u - 0.5) * P.FACE_ARC
    Y = (P.FACE_TOP - P.FACE_EYES) - v * P.FACE_HEIGHT
    img = canvas.px("face")
    # the grin: wide, corners up, upper teeth and a fang on her left
    x = X / 1.25
    top = -2.3 + 0.2 * x * x
    bottom = -2.3 - 0.62 * np.clip(1.0 - x * x, 0.0, 1.0) ** 0.8 + 0.16 * x * x
    mouth = (np.abs(x) < 1.0) & (Y < top) & (Y > bottom)
    img[...] = P.mix(img, (96, 30, 40), mouth)
    img[...] = P.mix(img, (220, 110, 110), mouth & (Y < bottom + 0.16))
    img[...] = P.mix(img, (255, 252, 246), mouth & (Y > top - 0.14))
    for fx in (0.55, -0.55):
        fang = (np.abs(X - fx) < 0.13 - (top - Y) * 0.3) & (Y < top) & (Y > top - 0.4)
        img[...] = P.mix(img, (255, 252, 246), fang)
    rim = (np.abs(x) < 1.05) & ((np.abs(Y - top) < 0.045) | (np.abs(Y - bottom) < 0.04) & (np.abs(x) < 0.9))
    img[...] = P.mix(img, (80, 30, 36), rim)
    # war paint: two jagged stripes on each cheek in the team colour
    stripes = np.zeros_like(u)
    ax = np.abs(X)
    for dy in (-1.2, -1.75):                     # tapering toward the nose
        stripes = np.maximum(stripes, ((ax > 2.0) & (ax < 4.0) & (np.abs(Y - dy - 0.16 * (ax - 2.0)) <
                                                                   0.05 + 0.07 * (ax - 2.0))).astype(np.float32))
    canvas.set_team("face", stripes, keep_shading=False)


def _paint_hair(canvas: P.Canvas, rng) -> None:
    P.paint_hair(canvas, HAIR, HAIR_SHADE, HAIR_LIGHT, ring=0.2, streaks=7, rng=rng)
    u, v = canvas.uv("hair")
    img = canvas.px("hair")
    tips = v > 0.82 + 0.05 * np.abs(((u * 7) % 1.0) - 0.5)
    img[...] = P.mix(img, HAIR_TIP, tips)
    u, v = canvas.uv("headgear")                 # horn: bone, darker toward the tip, ring grooves
    img = P.steps(np.clip(v * 1.1, 0, 0.999), [BONE, BONE, (220, 204, 170), BONE_SHADE, (120, 100, 84)])
    img = P.mix(img, BONE_SHADE, P.stripes(v, 5, 0.08) * P.band(v, 0.05, 0.6))
    canvas.put("headgear", img, spec=0.2)


def _cloth(canvas: P.Canvas, rng, name: str, hem: float, emblem: bool) -> None:
    """Team-coloured jacket cloth with a charcoal hem band and a bone lightning zigzag."""
    u, v = canvas.uv(name)
    img = P.mix(P.flat(u, (210, 210, 210)), (150, 150, 150), P.folds(rng, u, v, 8, depth=0.7))
    canvas.put(name, img)
    canvas.set_team(name, P.band(v, 0.0, hem))
    img = canvas.px(name)
    img[...] = P.mix(img, CHARCOAL, P.band(v, hem, 1.0))
    tooth = np.abs(((u * 12.0) % 1.0) - 0.5) * 2.0
    img[...] = P.mix(img, BONE, np.abs(v - (hem + (1.0 - hem) * (0.3 + 0.35 * tooth))) < 0.022)
    if emblem:                                   # the drum crest on the back: a charcoal disc, a glowing bolt
        aspect = canvas.aspect(name)
        disc = P.disc(u, v * (1.0 / aspect), 0.5, 0.42 / aspect, 0.15)
        img[...] = P.mix(img, CHARCOAL, disc)
        canvas.masks(name)[..., 2] *= 1.0 - disc
        bolt = np.zeros_like(u)
        for a, b in (((0.53, 0.3), (0.46, 0.42)), ((0.46, 0.42), (0.54, 0.43)), ((0.54, 0.43), (0.47, 0.55))):
            bolt = np.maximum(bolt, P.segment(u, v, a, b, 0.04, aspect))
        img[...] = P.mix(img, GLOW, bolt)
        canvas.set_glow(name, bolt)


def _paint_outfit(canvas: P.Canvas, rng) -> None:
    _cloth(canvas, rng, "cloak", 0.86, emblem=True)
    _cloth(canvas, rng, "sleeve", 0.8, emblem=False)
    u, v = canvas.uv("brim")                     # linings
    canvas.put("brim", P.mix(P.flat(u, CHARCOAL_DARK), CHARCOAL, P.stripes(u, 6, 0.5)))
    u, v = canvas.uv("skirt")                    # trousers: charcoal, folds, team cuffs
    img = P.mix(P.flat(u, (80, 72, 78)), CHARCOAL_DARK, P.folds(rng, u, v, 8, depth=0.8))
    canvas.put("skirt", img)
    canvas.set_team("skirt", P.band(v, 0.90, 1.0))
    u, v = canvas.uv("extra_a")                  # twisted straw rope
    canvas.put("extra_a", P.mix(P.flat(u, STRAW), STRAW_SHADE, P.stripes(u * 3.0 + v * 2.0, 4.0, 0.35)))
    u, v = canvas.uv("extra_b")                  # drum shell: charcoal lacquer, a bone lacing
    img = P.mix(P.flat(u, CHARCOAL), CHARCOAL_DARK, P.band(np.abs(v - 0.5), 0.3, 0.5))
    img = P.mix(img, BONE, P.zigzag(u, v, 10, 0.0, 0.0) * (np.abs(v - 0.5 - 0.3 * (np.abs(((u * 10) % 1.0) - 0.5)
                                                                                   - 0.25)) < 0.06))
    canvas.put("extra_b", img, spec=0.3)
    u, v = canvas.uv("extra_c")                  # drum face: bone hide, a glowing triple comma
    canvas.put("extra_c", _drum_face(u, v))
    canvas.set_glow("extra_c", _tomoe(u, v))


def _tomoe(u, v):
    """Three commas chasing each other round the drum face: a round head, a tail that thins."""
    x, y = u - 0.5, v - 0.5
    r, a = np.hypot(x, y), np.arctan2(y, x)
    out = np.zeros_like(u)
    for k in range(3):
        phi = 2.0 * math.pi * k / 3.0
        head = np.hypot(x - 0.14 * math.cos(phi), y - 0.14 * math.sin(phi)) < 0.075
        lag = (phi - a) % (2.0 * math.pi)                   # angle behind the head
        tail = (lag < 2.2) & (np.abs(r - 0.15 - 0.12 * lag / 2.2) < 0.06 * (1.0 - lag / 2.2))
        out = np.maximum(out, (head | tail).astype(np.float32))
    return out


def _drum_face(u, v):
    r = np.hypot(u - 0.5, v - 0.5)
    img = P.mix(P.flat(u, (128, 100, 66)), (84, 66, 52), P.band(r, 0.33, 0.37))
    img = P.mix(img, CHARCOAL, P.band(r, 0.4, 1.0))
    return P.mix(img, GLOW, _tomoe(u, v))


def paint(canvas: P.Canvas, rng) -> None:
    _paint_body(canvas)
    _paint_face(canvas)
    _paint_hair(canvas, rng)
    _paint_outfit(canvas, rng)
