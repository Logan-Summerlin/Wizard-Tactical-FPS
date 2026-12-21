"""Storm Oni (Ashen Covenant): a grinning, boisterous half-ogre storm warlock who laughs when the
thunder comes and beats it out of a ring of floating drums.
Covenant scheme (paint.COVENANT): black cloth, a dark navy underlayer and trousers, dark red trim,
the team's crimson on the coat's lapels and collar, the drum crest on her back, the coat's hem,
the thick twisted rope belt, the trousers' side panels, the drums' tomoe and her war paint. Her
lavender-grey oni skin, ivory horns, gold eyes and one electric-blue lock are her accents. She
holds a staff (her thunder rod).

Two ivory horns rise through a wild black mane; the right horn is snapped off and bound with
iron and a crimson cord. The mane goes up into a high, spiky ponytail that bounces on its own
joints, with spiky bangs (one of them electric blue), side locks and pointed oni ears. Gold cat
eyes with ring pupils, sharp brows, a wide fanged grin with a snaggletooth over her lip and two
crimson war-paint stripes on each cheek. She wears a black sleeveless happi coat cut to mid
thigh with crimson lapels and a stand-up collar, side slits and a crimson hem band, over a dark
navy wrapped top; a fat twisted crimson rope belt knotted on her left hip with two swinging
tassels; baggy navy hakama trousers with crimson side panels gathered at the calf into black
wraps; black-wrapped forearms and fingerless hands, a crimson cord round each upper arm; black
split-toe socks on dark lacquered sandals. Behind her shoulders a blackened iron half-ring
carries six small dark navy thunder drums with crimson tomoe faces; each bobs on its own joint.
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
FOCUS = "staff"

BUILD = kit.Build(bust=0.95, waist=1.04, hips=1.0, shoulders=1.06, arms=1.1, legs=1.06, head=1.0)

# Her palette: the Covenant's black, navy and dark red; lavender-grey oni skin, ivory horns, gold
# eyes and one electric-blue lock as accents.
SKIN, SKIN_SHADE = (156, 136, 178), (114, 94, 142)
HAIR, HAIR_SHADE, HAIR_LIGHT = (46, 42, 60), (24, 22, 34), (104, 110, 150)
STREAK, STREAK_LIGHT = (40, 150, 255), (150, 220, 255)
BLACK, BLACK_DARK, BLACK_LIGHT = P.COVENANT.cloth, P.COVENANT.cloth_shade, P.COVENANT.cloth_light
NAVY, NAVY_DARK = P.COVENANT.second, P.COVENANT.second_shade
RED, RED_DARK = P.COVENANT.trim, P.COVENANT.trim_shade
IRON, IRON_DARK = P.COVENANT.metal, P.COVENANT.metal_shade
IVORY, IVORY_SHADE, HORN_TIP = (230, 218, 196), (186, 166, 146), (110, 58, 60)
BRASS = (196, 150, 76)
IRIS = (255, 200, 40)
LACQUER = (40, 30, 34)

SWATCHES = {
    "iron": P.Swatch(IRON, spec=0.6),
    "team": P.Swatch(RED, team=True),
    "black": BLACK,
    "navy": NAVY,
    "lacquer": P.Swatch(LACQUER, spec=0.3),
    "brass": P.Swatch(BRASS, spec=0.6),
    "streak": P.Swatch(STREAK, illum=0.35),
    "spark": P.Swatch(STREAK_LIGHT, illum=1.0),
}

# --------------------------------------------------------------------------- her joints
PONY = ((0.0, 73.4, -3.0), (0.0, 76.6, -5.6), (0.0, 75.4, -8.2))     # tie, crest, back
PONY_END = (0.0, 71.6, -9.8)
PONY_LOCKS = (((0.0, 80.6, -6.6), 3.4), ((2.8, 79.4, -7.4), 3.2), ((-2.8, 79.4, -7.4), 3.2), ((4.6, 76.6, -7.8), 3.0),
              ((-4.6, 76.6, -7.8), 3.0), ((0.0, 72.2, -10.2), 3.4), ((1.6, 76.4, -9.8), 3.0), ((-1.6, 76.4, -9.8), 3.0),
              ((3.8, 72.8, -9.2), 2.8), ((-3.8, 72.8, -9.2), 2.8))
KNOT_AZ = 78.0                                   # the belt's knot, on her left hip
TASSEL = ((7.4, 41.6, 1.4), (8.4, 31.0, 1.6))     # left tassel: joint, tip (the right one is beside it)
RING_C, RING_R = np.array([0.0, 55.0, -12.2]), 14.6
DRUM_ANGLES = (6.0, 36.0, 64.0, 116.0, 144.0, 174.0)   # degrees round the ring from her left (0) over the top
DRUM_R, DRUM_DEPTH = 2.35, 1.0


def _ring_point(deg: float) -> np.ndarray:
    a = math.radians(deg)
    return RING_C + RING_R * np.array([math.cos(a), math.sin(a), 0.0])


def _drum_centre(deg: float) -> np.ndarray:
    a = math.radians(deg)
    return _ring_point(deg) + 1.9 * np.array([math.cos(a), math.sin(a), 0.0])


JOINTS = [
    ("pony_1", "head", PONY[0], Dangle(stiffness=80.0, damping=5.0, hang=0.15, limit=25.0, radius=1.2)),
    ("pony_2", "pony_1", PONY[1], Dangle(stiffness=55.0, damping=4.5, hang=0.35, limit=35.0, radius=1.4)),
    ("pony_3", "pony_2", PONY[2], Dangle(tip=PONY_END, stiffness=45.0, damping=4.0, hang=0.55, limit=40.0,
                                         radius=1.4)),
    ("tassel_l", "pelvis", TASSEL[0], Dangle(tip=TASSEL[1], stiffness=50.0, damping=4.5, hang=0.85, limit=50.0)),
    ("tassel_r", "pelvis", (TASSEL[0][0] - 0.2, TASSEL[0][1], TASSEL[0][2] - 1.6),
     Dangle(tip=(TASSEL[1][0] - 0.1, TASSEL[1][1] + 1.5, TASSEL[1][2] - 1.9), stiffness=55.0, damping=4.5, hang=0.85,
            limit=50.0)),
] + [
    (f"drum_{i}", "chest", tuple(_ring_point(a)),
     Dangle(tip=tuple(_drum_centre(a)), stiffness=110.0 + 14.0 * i, damping=3.5, hang=0.0, limit=22.0, radius=2.2))
    for i, a in enumerate(DRUM_ANGLES)
]

# Brash: chin up, head cocked, chest out.
STANCE = {"head": Q.chain(Q.rx(-1.5), Q.rz(-5.0)), "chest": Q.rx(-3.0)}


# --------------------------------------------------------------------------- helpers

def _unit(v) -> np.ndarray:
    v = np.asarray(v, np.float64)
    return v / max(float(np.linalg.norm(v)), 1e-9)


def _radial(az: float) -> np.ndarray:
    a = math.radians(az)
    return np.array([math.sin(a), 0.0, math.cos(a)])


# --------------------------------------------------------------------------- head: hair, horns, ears

def _spike(fig: kit.Figure, az, y, length, lift, back, width, thick=1.2, rect="hair", upto=2) -> None:
    """A short wild lock of the mane: from the skull outward, back and up or down, the tip curling."""
    d = _unit(_radial(az) + np.array([0.0, lift, -back]))
    root = fig.head_point(az, y, -0.2)
    side = _unit(np.cross(d, (0.0, 1.0, 0.0))) if abs(d[1]) < 0.95 else np.array([1.0, 0.0, 0.0])
    up = _unit(np.cross(side, d))
    path = [root, root + d * length * 0.5 + up * 0.15 * length, root + d * length + up * 0.05 * length]
    fig.lock(path, width, thick, "head", rect=rect, up=tuple(up), root=0.75, upto=upto)


# (az, root height, length, lift, back, width): wild locks at the temples, behind the ears and at the nape.
MANE = (
    (96, 68.8, 5.2, 0.15, 0.25, 3.0), (-96, 68.8, 5.2, 0.15, 0.25, 3.0), (112, 66.4, 5.6, -0.55, 0.45, 3.0),
    (-112, 66.4, 5.6, -0.55, 0.45, 3.0), (128, 69.6, 4.8, 0.4, 0.7, 2.8), (-128, 69.6, 4.8, 0.4, 0.7, 2.8),
    (142, 65.2, 5.0, -0.9, 0.45, 3.0), (-142, 65.2, 5.0, -0.9, 0.45, 3.0), (164, 64.6, 4.6, -1.2, 0.3, 3.0),
    (-164, 64.6, 4.6, -1.2, 0.3, 3.0), (180, 65.0, 4.2, -1.4, 0.25, 3.0), (80, 70.8, 4.4, 0.9, 0.35, 2.6),
    (-80, 70.8, 4.4, 0.9, 0.35, 2.6),
)
# Bangs: (az, drop, width, sweep); the one marked True is her electric-blue lock.
BANGS = ((-58, 6.4, 2.5, -6, False), (-36, 4.0, 2.7, -8, False), (-14, 3.2, 2.7, -6, False), (6, 4.6, 2.5, 4, False),
         (24, 3.6, 2.6, 8, True), (44, 4.4, 2.6, 7, False), (64, 6.6, 2.4, 4, False))


def _bangs(fig: kit.Figure) -> None:
    for az, drop, width, sweep, blue in BANGS:
        root = fig.head_point(az * 0.75, 71.8, 0.5)
        mid = fig.head_point(az + sweep * 0.4, 70.6 - drop * 0.4, 1.15)
        tip = fig.head_point(az + sweep, 70.8 - drop, 0.75 + 0.012 * abs(az))
        fig.lock([root, mid, tip], width * (0.8 if blue else 1.0), 0.95, "head", rect="streak" if blue else "hair", sides=4, up=(0, 0, 1),
                 root=0.7, v=(0.05, 0.62), upto=2 if abs(az) < 30 else 1)
    for side, sgn in fig.sides:                        # long side locks in front of the ears, down to the jaw
        path = [fig.head_point(sgn * 74, 70.4, 0.6), fig.head_point(sgn * 80, 66.6, 1.1),
                fig.head_point(sgn * 76, 63.2, 1.4), fig.head_point(sgn * 70, 60.6, 1.9)]
        fig.lock(path, 2.4, 1.0, "head", up=(sgn, 0, 0.3), root=0.8, v=(0.1, 0.9), upto=1)


def _ponytail(fig: kit.Figure) -> None:
    """A high ponytail: the hair swept up to a crimson tie on the crown, then a spray of spiky locks
    that rise back over the crest and fall behind her head."""
    skin = fig.chain_skin("head", "pony_1", "pony_2", "pony_3")
    tie = np.array(PONY[0])
    for az in (150, 180, 210, 125, 235):               # the swept-up back hair into the tie
        if fig.lod == 2 and az not in (180,):
            continue
        root = fig.head_point(az, 65.6, 0.55)
        mid = fig.head_point(az, 69.6, 0.9)
        fig.lock([root, mid, tie + (0.0, -0.3, 0.0)], 4.2, 1.2, "head", up=tuple(_radial(az)), root=1.0,
                 v=(0.3, 0.05), upto=2 if az == 180 else 1)
    axis = _unit(np.array(PONY[1]) - tie)
    fig.tube([fig.ring(tie - axis * 0.3, 1.25, 1.25, 0.0, skin), fig.ring(tie + axis * 0.9, 1.15, 1.15, 1.0, skin)],
             8, axis, (0, 0, -1), "team")
    # the spray: (end point, width), radiating up and back from the tie like a crackling flame
    for k, (end, width) in enumerate(PONY_LOCKS):
        if fig.lod == 2 and k > 4:
            break
        a = tie + axis * 0.6
        e = np.array(end)
        d = e - a
        b = a + d * 0.4 + (0.0, 1.3, 0.0) + _unit((e[0], 0.0, 0.0) if abs(e[0]) > 0.1 else (0, 0, 0.1)) * 0.6
        c = a + d * 0.78 + (0.0, 0.9 - 0.1 * k, 0.0)
        fig.lock([a, b, c, e], width, 1.5, skin, up=tuple(_unit(np.cross(d, (1.0, 0.0, 0.0)))), root=0.75,
                 v=(0.15, 1.0), upto=1 if k > 6 else 2)


def _horn(fig: kit.Figure, sgn: float, broken: bool) -> None:
    base = fig.head_point(sgn * 36, 71.2, -0.6)
    path = [base, base + (sgn * 0.7, 2.9, -0.3), base + (sgn * 1.7, 5.7, -0.2), base + (sgn * 2.8, 8.2, 0.3),
            base + (sgn * 3.4, 10.4, 1.3)]
    radii = [(1.5, 1.6), (1.26, 1.34), (0.94, 1.0), (0.54, 0.58), (0.0, 0.0)]
    if broken:                                  # snapped off above the middle, a splinter left
        path = path[:3] + [base + (sgn * 2.1, 6.6, -0.1), base + (sgn * 2.0, 7.5, -0.5)]
        radii = radii[:3] + [(0.8, 0.84), (0.0, 0.0)]
    fig.sweep(path, radii, "headgear", "head", sides=8, v=(0.0, 0.72 if broken else 1.0))
    if not broken:
        return
    for t, k in ((0.3, 0), (0.5, 1)):           # an iron band, then the crimson cord with a hanging end
        p = np.array(path[k]) + (np.array(path[k + 1]) - np.array(path[k])) * t
        q = np.array(path[k]) + (np.array(path[k + 1]) - np.array(path[k])) * (t + 0.3)
        r = radii[k][0] + (radii[k + 1][0] - radii[k][0]) * t + 0.22
        fig.sweep([p, q], (r, r), "iron" if k == 0 else "team", "head", sides=8, upto=0 if k == 0 else 2)
    p = np.array(path[1]) + (np.array(path[2]) - np.array(path[1])) * 0.6
    ends = [p + (sgn * 1.0, -0.2, 0.5), p + (sgn * 1.9, -1.7, 1.1), p + (sgn * 2.2, -3.2, 1.0)]
    fig.lock(ends, 0.9, 0.4, "head", rect="team", up=(0, 0, 1), root=1.0, upto=1)


def _ears(fig: kit.Figure) -> None:
    """Pointed oni ears poking out of the mane."""
    for side, sgn in fig.sides:
        root = fig.head_point(sgn * 92, 66.6, -0.3)
        path = [root, root + (sgn * 1.4, 0.7, -0.5), root + (sgn * 2.5, 1.9, -1.1)]
        fig.lock(path, 1.9, 0.6, "head", rect="skin", up=(0, 0, 1), root=1.0, upto=0)


def _head(fig: kit.Figure) -> None:
    fig.hair_cap(thick=0.6, hairline=70.4, temple=60.0, ear=80.0, nape=63.6, flare=0.3)
    for az, y, length, lift, back, width in MANE:
        _spike(fig, az, y, length, lift, back, width, upto=2 if abs(az) in (112, 164) else 1)
    _bangs(fig)
    _ponytail(fig)
    _ears(fig)
    _horn(fig, 1.0, broken=False)
    _horn(fig, -1.0, broken=True)


# --------------------------------------------------------------------------- the coat

COAT_TOP, COAT_WAIST = 60.0, 41.6
# (height, half-angle of the front opening, inches off the body)
COAT_ROWS = ((60.0, 60.0, 0.5), (59.0, 52.0, 0.55), (57.6, 42.0, 0.6), (55.0, 31.0, 0.55), (52.0, 21.0, 0.5),
             (48.5, 12.0, 0.55), (45.0, 7.0, 0.6), (41.6, 5.0, 0.65))


def _coat_skin(fig: kit.Figure):
    def skin(p):
        x, y = float(p[0]), float(p[1])
        if y > 53.0 and abs(x) > 5.0:
            side = "l" if x > 0 else "r"
            return fig.skin("chest", f"clavicle_{side}", 1.0 - 0.5 * min(1.0, (abs(x) - 5.0) / 2.5))
        if y > 50.0:
            return fig.skin("chest")
        return fig.skin("chest", "spine", float(np.clip((y - 44.0) / 6.0, 0.0, 1.0)))
    return skin


def _coat_rows(fig: kit.Figure, lapel: bool = False):
    """The coat's upper body, open in a V; lapel=True: the crimson band along each front edge."""
    n = fig.pick(18, 10, 6)
    rows = []
    for y, opening, out in fig._thin(list(COAT_ROWS)):
        v = (COAT_TOP - y) / (COAT_TOP - COAT_WAIST)
        if lapel:
            width = 13.0 + 6.0 * (1.0 - v)
            azs = [opening, opening + width, -opening - width, -opening]
            rows.append((v, [fig.torso_point(a, y, out + 0.16) for a in azs]))
            continue
        rows.append((v, [fig.torso_point(opening + (360.0 - 2.0 * opening) * k / n, y, out) for k in range(n + 1)]))
    return rows


def _coat(fig: kit.Figure) -> None:
    skin = _coat_skin(fig)
    centre = (0.0, 51.0, 0.0)
    fig.grid(_coat_rows(fig), "cloak", skin, outward=centre)
    rows = _coat_rows(fig, lapel=True)
    for cols in (slice(0, 2), slice(2, 4)):
        fig.grid([(v, pts[cols]) for v, pts in rows], "team", skin, outward=centre, upto=1)
    _collar(fig)
    _coat_skirt(fig)


def _collar(fig: kit.Figure) -> None:
    """A stiff stand-up crimson collar round the back of the neck."""
    n = fig.pick(10, 7, 5)
    rows = []
    for s, y, rr in ((0.0, 59.6, 3.4), (1.0, 62.4, 3.6)):
        pts = []
        for k in range(n + 1):
            a = math.radians(64.0 + 232.0 * k / n)
            pts.append((rr * 1.18 * math.sin(a), y - 0.7 * math.cos(a) * s, -0.1 + rr * math.cos(a)))
        rows.append((s, pts))
    fig.grid(rows, "team", "chest", outward=(0.0, 61.0, 0.0), back_rect="black")


# The coat below the belt: (height, half-width, half-depth, z of the centre), a front and a back panel
# with slits at the sides.
COAT_SKIRT = ((42.6, 5.7, 4.3, 0.1), (38.6, 8.0, 5.9, 0.0), (35.0, 9.1, 6.9, -0.2), (31.6, 9.8, 7.5, -0.4))
SLIT = 14.0                                      # half-angle of each side slit


def _coat_skirt(fig: kit.Figure) -> None:
    skin = fig.leg_skin(COAT_SKIRT[-1][0])
    n = fig.pick(10, 6, 4)
    y_top, y_hem = COAT_SKIRT[0][0], COAT_SKIRT[-1][0]
    for lo, hi, back in ((-90.0 + SLIT, 90.0 - SLIT, 0.0), (90.0 + SLIT, 270.0 - SLIT, 1.6)):
        rows = []
        for y, rs, rf, z in fig._thin(list(COAT_SKIRT)):
            s = (y_top - y) / (y_top - y_hem)
            pts = []
            for k in range(n + 1):
                a = math.radians(lo + (hi - lo) * k / n)
                pts.append((rs * math.sin(a), y - back * s, z + rf * math.cos(a)))
            rows.append((s, pts))
        fig.grid(rows, "extra_b", skin, outward=(0.0, 37.0, 0.0), back_rect="black")


# --------------------------------------------------------------------------- belt, trousers, limbs

def _belt(fig: kit.Figure) -> None:
    """A fat twisted crimson rope belt, knotted on her left hip, two tassels hanging from the knot."""
    fig.shell("torso", 40.8, 44.8, "extra_a", offset=lambda s: 0.95 + 0.6 * math.sin(math.pi * s), sides=16)
    knot = fig.torso_point(KNOT_AZ, 42.8, 2.0)
    fig.ball(knot, 1.35, "extra_a", "pelvis", sides=7, squash=(0.8, 1.0, 1.15))
    for dz in (1.5, -1.5):                          # the knot's two loops
        tip = knot + (1.0, 0.9, dz * 1.4)
        fig.lock([knot, (knot + tip) / 2.0 + (0.5, 0.6, 0.0), tip], 1.9, 0.9, "pelvis", rect="extra_a", sides=5,
                 up=(1, 0, 0), root=0.9, v=(0.3, 0.6), upto=1)
    for side in ("l", "r"):
        joint = f"tassel_{side}"
        skin = fig.chain_skin("pelvis", joint)
        top = np.array(fig.pos(joint))
        tip = np.array(fig.rig.dangles[joint][1])
        cord = [top + (tip - top) * t for t in (0.0, 0.35, 0.7)]
        fig.sweep(cord, (0.42, 0.42), "team", skin, sides=5, upto=1)
        fig.sweep([top + (tip - top) * t for t in (0.62, 0.68)], (0.62, 0.62), "brass", skin, sides=6, upto=0)
        tuft = [top + (tip - top) * t for t in (0.66, 0.74, 0.86, 1.0, 1.06)]
        fig.sweep(tuft, [(0.55, 0.55), (0.6, 0.6), (1.0, 1.0), (1.2, 1.2), (0.0, 0.0)], "team", skin, sides=6)


def _trouser_leg(fig: kit.Figure, side: str, sgn: float) -> None:
    th, sh = f"thigh_{side}", f"shin_{side}"
    rows = ((39.0, 4.1, 4.9, 0.0, ("pelvis", th, 0.6)), (36.0, 4.5, 5.2, 0.1, (th, "pelvis", 0.8)),
            (28.5, 5.0, 5.4, 0.25, th), (21.6, 5.2, 5.6, 0.4, (th, sh, 0.55)),
            (18.2, 4.9, 4.7, -0.2, (sh, th, 0.8)), (16.2, 3.6, 3.3, -0.3, sh), (15.2, 2.6, 2.9, -0.2, sh),
            (13.6, 2.45, 2.75, -0.2, sh))
    rings = [fig.ring((sgn * (kit.HIP_X + 0.5 * min(1.0, (39.0 - y) / 8.0)), y, z), rs, rf, (39.0 - y) / 25.4, sk)
             for y, rs, rf, z, sk in rows]
    fig.tube(rings, 12, (0, -1, 0), (0, 0, 1), "skirt", cap_end="navy")


def _trousers(fig: kit.Figure) -> None:
    fig.shell("torso", 33.2, 45.0, "skirt", offset=0.45, sides=12, v=(0.0, 0.25))
    for side, sgn in fig.sides:
        _trouser_leg(fig, side, sgn)


def _limbs(fig: kit.Figure) -> None:
    for side, sgn in fig.sides:
        fig.shell(f"arm_{side}", 11.0, 12.4, "team", offset=0.28, sides=9, upto=1)    # crimson cord armband
        # forearm and calf wraps: painted on the limbs, with a little thickness up close
        fig.shell(f"arm_{side}", 19.4, 27.6, "black", offset=lambda s: 0.22 + 0.12 * math.sin(math.pi * s), sides=9,
                  upto=0)
        fig.shell(f"leg_{side}", 3.9, 14.0, "black", offset=lambda s: 0.25 + 0.1 * s, sides=9, upto=0)
        fig.box((sgn * kit.HIP_X, 0.38, 2.0), (1.85, 0.38, 4.8), "lacquer", f"foot_{side}")              # sandal sole
        fig.box((sgn * kit.HIP_X, 1.0, 4.4), (1.7, 0.16, 0.24), "team", f"foot_{side}", upto=0)          # thong strap


# --------------------------------------------------------------------------- the drums

def _drums(fig: kit.Figure) -> None:
    """A blackened iron half-ring behind the shoulders carrying six small thunder drums; each bobs
    on its own joint."""
    arc = [_ring_point(a) for a in np.linspace(-4.0, 184.0, fig.pick(15, 13, 6))]
    fig.sweep(arc, (0.32, 0.32), "iron", "chest", sides=4, up=(0, 0, 1), upto=1)
    for i, a in enumerate(DRUM_ANGLES):
        joint = f"drum_{i}"
        c = _drum_centre(a)
        rings = [fig.ring(c + (0, 0, -DRUM_DEPTH), DRUM_R * 0.9, DRUM_R * 0.9, 0.0, joint),
                 fig.ring(c, DRUM_R, DRUM_R, 0.5, joint),
                 fig.ring(c + (0, 0, DRUM_DEPTH), DRUM_R * 0.9, DRUM_R * 0.9, 1.0, joint)]
        fig.tube(rings, 10, (0, 0, 1), (0, 1, 0), "brim", cap_start="extra_c", cap_end="extra_c")
        stem = [_ring_point(a), _ring_point(a) + (c - _ring_point(a)) * 0.6]
        fig.sweep(stem, (0.4, 0.4), "iron", fig.chain_skin(joint), sides=4, upto=0)


# --------------------------------------------------------------------------- the body

TORSO_LO = 44.0                       # the trousers cover the body below


def _body(fig: kit.Figure) -> None:
    """The bare body, without what the trousers hide."""
    fig.torso(lo=TORSO_LO)
    fig.neck()
    fig.head()
    for side, _ in fig.sides:
        fig.arm(side)
        fig.hand(side)
        fig.leg(side, hi=17.0)
        fig.foot(side)


def build(fig: kit.Figure) -> None:
    _body(fig)
    _head(fig)
    _coat(fig)
    _trousers(fig)
    _belt(fig)
    _limbs(fig)
    _drums(fig)


# --------------------------------------------------------------------------- texture

def _wraps(u, v, count: float, slope: float = 0.6):
    """Diagonal seams of a bandage wrap."""
    return P.stripes(v * count + u * slope * count * 0.25, 1.0, 0.16)


def _paint_body(canvas: P.Canvas) -> None:
    P.paint_skin(canvas, SKIN, SKIN_SHADE, nails=BLACK_DARK)
    u, v = canvas.uv("torso")                    # the navy wrapped top over the chest, skin above it
    y = 60.4 - v * (60.4 - TORSO_LO)
    img = P.mix(P.flat(u, SKIN), SKIN_SHADE, P.band(np.abs(u - 0.5), 0.36, 0.5))
    wrap = P.band(y, 0.0, 57.4 - 1.0 * np.abs(np.cos(math.pi * u)))
    img = P.mix(img, NAVY, wrap)
    img = P.mix(img, NAVY_DARK, wrap * P.stripes(y * 0.75 + u * 2.0, 1.0, 0.22))
    canvas.put("torso", img)
    canvas.set_body("torso", 1.0 - wrap)
    arm_wrap = (19.4 - 5.4) / (28.6 - 5.4)
    P.paint_bands(canvas, "arm", [(arm_wrap, 1.0, BLACK)])
    u, v = canvas.uv("arm")
    canvas.px("arm")[...] = P.mix(canvas.px("arm"), BLACK_DARK, P.band(v, arm_wrap, 1.0) * _wraps(u, v, 20.0))
    P.paint_bands(canvas, "leg", [(0.0, 1.0, BLACK)])     # the bare leg is built from the ankle to under the cuff
    u, v = canvas.uv("leg")
    canvas.px("leg")[...] = P.mix(canvas.px("leg"), BLACK_DARK, _wraps(u, v, 12.0))
    u, v = canvas.uv("hand")                     # fingerless black wraps
    canvas.px("hand")[...] = P.mix(canvas.px("hand"), BLACK, P.band(v, 0.0, 0.5))
    canvas.px("hand")[...] = P.mix(canvas.px("hand"), BLACK_DARK, P.band(v, 0.0, 0.5) * _wraps(u, v, 8.0))
    ys = canvas.uv("hand")[1]
    canvas.set_body("hand", 1.0 - P.band(ys, 0.0, 0.5))
    u, v = canvas.uv("foot")                     # black split-toe socks, crimson thong, bare toes
    img = P.mix(P.flat(u, BLACK), BLACK_DARK, P.band(np.abs(u - 0.5), 0.36, 0.5))
    img = P.mix(img, BLACK_DARK, P.band(np.abs(u - 0.5), 0.0, 0.015) * P.band(v, 0.75, 1.0))
    img = P.mix(img, RED, P.band(np.abs(u - 0.5), 0.0, 0.06) * P.band(v, 0.5, 0.78))
    canvas.put("foot", img)


def _paint_face(canvas: P.Canvas) -> None:
    P.paint_face(canvas, P.Face(skin=SKIN, skin_shade=SKIN_SHADE, hair=HAIR, iris=IRIS, iris_dark=(200, 100, 16),
                                iris_light=(255, 240, 150), eye_shape="cat", eye_size=1.04, pupil="ring",
                                lash=(26, 20, 32), lash_weight=1.25, eyeshadow=(110, 60, 110), brow="stern",
                                brow_colour=HAIR_SHADE, mouth="line", lip=SKIN_SHADE, blush=0.35,
                                blush_colour=(214, 130, 170), hairline=4.3))
    u, v = canvas.uv("face")
    X = (u - 0.5) * P.FACE_ARC
    Y = (P.FACE_TOP - P.FACE_EYES) - v * P.FACE_HEIGHT
    img = canvas.px("face")
    # the grin: wide, corners up, upper teeth, a fang each side and a snaggletooth over her lower lip
    x = X / 1.3
    top = -2.3 + 0.22 * x * x
    bottom = -2.3 - 0.66 * np.clip(1.0 - x * x, 0.0, 1.0) ** 0.8 + 0.18 * x * x
    mouth = (np.abs(x) < 1.0) & (Y < top) & (Y > bottom)
    img[...] = P.mix(img, (70, 22, 36), mouth)
    img[...] = P.mix(img, (196, 96, 120), mouth & (Y < bottom + 0.17))
    img[...] = P.mix(img, (252, 250, 246), mouth & (Y > top - 0.15))
    for fx in (0.6, -0.6):
        fang = (np.abs(X - fx) < 0.14 - (top - Y) * 0.3) & (Y < top) & (Y > top - 0.42)
        img[...] = P.mix(img, (252, 250, 246), fang)
    snag = (np.abs(X - 0.32) < 0.12 - (-2.3 - Y) * 0.16) & (Y < -2.3) & (Y > bottom - 0.32) & (X > 0.2)
    rim = (np.abs(x) < 1.06) & ((np.abs(Y - top) < 0.05) | (np.abs(Y - bottom) < 0.045) & (np.abs(x) < 0.92))
    img[...] = P.mix(img, (60, 20, 34), rim & ~snag)
    img[...] = P.mix(img, (252, 250, 246), snag)
    corners = (np.abs(np.abs(X) - 1.38) < 0.05) & (Y > top - 0.05) & (Y < top + 0.2 - 0.0 * X)
    img[...] = P.mix(img, (60, 20, 34), corners)
    # sharp brows: a thick angular wedge rising to the outer end
    for side in (-1.0, 1.0):
        bx = (X - side * 2.1) * side
        line = 1.72 - 0.26 * bx + 0.1 * (1.0 - bx * bx)
        brow = (np.abs(bx) < 1.15) & (Y > line - 0.06) & (Y < line + 0.12 + 0.06 * bx)
        img[...] = P.mix(img, HAIR_SHADE, brow)
    # war paint: two jagged stripes on each cheek in the team colour
    stripes = np.zeros_like(u)
    ax = np.abs(X)
    for dy in (-1.2, -1.75):
        stripes = np.maximum(stripes, ((ax > 2.1) & (ax < 4.1) & (np.abs(Y - dy - 0.16 * (ax - 2.1)) <
                                                                   0.05 + 0.07 * (ax - 2.1))).astype(np.float32))
    canvas.set_team("face", stripes, keep_shading=False)


def _paint_hair(canvas: P.Canvas, rng) -> None:
    P.paint_hair(canvas, HAIR, HAIR_SHADE, HAIR_LIGHT, ring=0.2, streaks=7, rng=rng)
    canvas.set_body("streak", 1.0)
    u, v = canvas.uv("headgear")                 # horn: ivory, darkening to a red-black tip, ring grooves
    img = P.steps(np.clip(v * 1.05, 0, 0.999), [IVORY, IVORY, (214, 196, 170), IVORY_SHADE, (160, 104, 92),
                                                 HORN_TIP])
    img = P.mix(img, IVORY_SHADE, P.stripes(v, 6, 0.08) * P.band(v, 0.05, 0.55))
    canvas.put("headgear", img, spec=0.25)


def _paint_coat(canvas: P.Canvas, rng) -> None:
    u, v = canvas.uv("cloak")                    # black coat: folds, a sheen line, the drum crest on the back
    img = P.mix(P.flat(u, BLACK), BLACK_DARK, P.folds(rng, u, v, 9, depth=0.8) + P.band(np.abs(u - 0.5), 0.0, 0.02))
    img = P.mix(img, BLACK_LIGHT, P.band(np.abs(np.abs(u - 0.5) - 0.3), 0.0, 0.008) * P.band(v, 0.1, 0.9))
    canvas.put("cloak", img)
    X, Y = (u - 0.5) * 34.0, (v - 0.42) * (COAT_TOP - COAT_WAIST)   # inches round the back and down
    r = np.hypot(X, Y)
    crest = (r < 6.0).astype(np.float32)               # the crest: a crimson disc across the shoulder blades
    canvas.set_team("cloak", crest, keep_shading=False)
    mark = _tomoe(0.5 + X / 11.0, 0.5 + Y / 11.0) * crest
    ring = P.band(np.abs(r - 5.0), 0.0, 0.22)
    img = canvas.px("cloak")
    img[...] = P.mix(img, BLACK_DARK, np.clip(mark + ring, 0.0, 1.0))
    canvas.masks("cloak")[..., 2] *= 1.0 - np.clip(mark + ring, 0.0, 1.0)

    u, v = canvas.uv("extra_b")                  # coat skirt: black folds, a crimson hem band, red piping
    img = P.mix(P.flat(u, BLACK), BLACK_DARK, P.folds(rng, u, v, 6, depth=0.9))
    canvas.put("extra_b", img)
    canvas.set_team("extra_b", P.band(v, 0.72, 1.0))
    img = canvas.px("extra_b")
    tooth = np.abs(((u * 8.0) % 1.0) - 0.5) * 2.0
    img[...] = P.mix(img, BLACK_DARK, np.abs(v - (0.79 + 0.12 * tooth)) < 0.025)      # a lightning zigzag
    canvas.masks("extra_b")[..., 2] *= 1.0 - (np.abs(v - (0.79 + 0.12 * tooth)) < 0.025)


def _paint_lower(canvas: P.Canvas, rng) -> None:
    u, v = canvas.uv("skirt")                    # trousers: navy folds, crimson side panels, gathered cuffs
    img = P.mix(P.flat(u, NAVY), NAVY_DARK, P.folds(rng, u, v, 10, depth=0.85))
    canvas.put("skirt", img)
    # u runs round each leg from her back; the side panel is the outer quarter (u ~0.25 or 0.75 by leg
    # winding: paint both, each a narrow wedge).
    side = np.maximum(P.band(np.abs(u - 0.25), 0.0, 0.125), P.band(np.abs(u - 0.75), 0.0, 0.125))
    canvas.set_team("skirt", side * P.band(v, 0.0, 0.86))
    img = canvas.px("skirt")
    img[...] = P.mix(img, BLACK, P.band(v, 0.9, 1.0))
    u, v = canvas.uv("extra_a")                  # twisted crimson rope
    img = P.mix(P.flat(u, (210, 210, 210)), (140, 140, 140), P.stripes(u * 3.0 + v * 2.0, 4.0, 0.35))
    canvas.put("extra_a", img)
    canvas.set_team("extra_a", np.ones_like(u))


def _paint_drums(canvas: P.Canvas) -> None:
    u, v = canvas.uv("brim")                     # drum shell: navy lacquer, brass tacks, crimson cords
    img = P.mix(P.flat(u, NAVY), NAVY_DARK, P.band(np.abs(v - 0.5), 0.0, 0.08))
    img = P.mix(img, BLACK_DARK, P.band(v, 0.0, 0.12) + P.band(v, 0.88, 1.0))
    tooth = np.abs(((u * 10) % 1.0) - 0.5)
    lace = np.abs(v - 0.5 - 0.6 * (tooth - 0.25)) < 0.05
    img = P.mix(img, RED, lace)
    tacks = (np.abs(((u * 20) % 1.0) - 0.5) < 0.18) & (np.abs(np.abs(v - 0.5) - 0.4) < 0.04)
    img = P.mix(img, BRASS, tacks)
    canvas.put("brim", img, spec=0.3)
    canvas.set_spec("brim", tacks, 0.7)
    u, v = canvas.uv("extra_c")                  # drum face: dark navy hide, a crimson tomoe, an iron rim
    r = np.hypot(u - 0.5, v - 0.5)
    img = P.mix(P.flat(u, NAVY_DARK), NAVY, P.band(r, 0.0, 0.3))
    img = P.mix(img, BLACK_DARK, P.band(r, 0.42, 1.0))
    canvas.put("extra_c", img)
    canvas.set_team("extra_c", _tomoe(u, v), keep_shading=False)
    canvas.set_glow("extra_c", _tomoe(u, v), 0.45)


def _tomoe(u, v):
    """Three commas chasing each other round a disc: a round head, a tail that thins."""
    x, y = u - 0.5, v - 0.5
    r, a = np.hypot(x, y), np.arctan2(y, x)
    out = np.zeros_like(u)
    for k in range(3):
        phi = 2.0 * math.pi * k / 3.0
        head = np.hypot(x - 0.15 * math.cos(phi), y - 0.15 * math.sin(phi)) < 0.085
        lag = (phi - a) % (2.0 * math.pi)                   # angle behind the head
        tail = (lag < 2.2) & (np.abs(r - 0.16 - 0.13 * lag / 2.2) < 0.07 * (1.0 - lag / 2.2))
        out = np.maximum(out, (head | tail).astype(np.float32))
    return out


def paint(canvas: P.Canvas, rng) -> None:
    _paint_body(canvas)
    _paint_face(canvas)
    _paint_hair(canvas, rng)
    _paint_coat(canvas, rng)
    _paint_lower(canvas, rng)
    _paint_drums(canvas)
