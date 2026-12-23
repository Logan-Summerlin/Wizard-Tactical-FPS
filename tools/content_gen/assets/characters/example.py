"""Example character: a small worked example of every part of the kit (README.md walks
through it). She is not in the roster and not in the game; preview her with
    python3 tools/content_gen/preview.py character example --out <dir>

An apprentice witch: a pointed hat whose tip bobs, twin tails that swing, a short cape, a
sleeveless dress with a pleated skirt, long gloves and boots painted on the bare limbs.
"""

from __future__ import annotations

import math

import numpy as np

from .. import quat as Q
from . import glove, kit
from . import paint as P
from .rig import Dangle

NAME = "example"
TEAM = "covenant"
TITLE = "Apprentice"
BLURB = "The kit's worked example: hat, twin tails, cape, pleated dress."

BUILD = kit.Build(bust=0.95, waist=0.97, hips=1.0, head=1.04)

HAIR, HAIR_DARK, HAIR_LIGHT = (232, 120, 150), (176, 70, 116), (255, 196, 206)
SKIN, SKIN_SHADE = (255, 228, 208), (238, 186, 170)
DRESS, DRESS_DARK = P.COVENANT.cloth, P.COVENANT.cloth_shade      # her side's scheme (paint.py)
GOLD = (236, 190, 96)

# Flat colours for the small parts. team=True takes the team colour in the game.
SWATCHES = {
    "gold": P.Swatch(GOLD, spec=0.5),
    "ribbon": P.Swatch((0, 0, 0), team=True),
    "gem": P.Swatch((255, 210, 120), illum=1.0),
    "boot": P.COVENANT.second,
}
# Her gloves (glove.py): black leather with a gold rim and buckle.
GLOVES = glove.Look(DRESS, DRESS_DARK, (84, 76, 90), trim=GOLD, buckle=GOLD, seam=(84, 76, 90))

# Her own joints: (name, parent, bind position, how it swings).
JOINTS = [
    ("hat_tip", "head", (0.0, 77.5, -1.6), Dangle(tip=(0.0, 81.0, -5.5), stiffness=140.0, damping=7.0, hang=0.0,
                                                  limit=35.0)),
    ("tail_l", "head", (5.2, 68.6, -1.6), Dangle(stiffness=45.0, damping=4.5, hang=0.85)),
    ("tail_l2", "tail_l", (8.4, 58.0, -2.6), Dangle(tip=(8.8, 47.0, -2.2), stiffness=35.0, damping=4.0, hang=0.9)),
    ("tail_r", "head", (-5.2, 68.6, -1.6), Dangle(stiffness=45.0, damping=4.5, hang=0.85)),
    ("tail_r2", "tail_r", (-8.4, 58.0, -2.6), Dangle(tip=(-8.8, 47.0, -2.2), stiffness=35.0, damping=4.0, hang=0.9)),
    ("cape", "chest", (0.0, 57.0, -4.6), Dangle(tip=(0.0, 44.0, -6.4), stiffness=70.0, damping=6.0, hang=0.7,
                                                limit=50.0)),
]

# A little attitude in every clip: head tilted, chin down.
STANCE = {"head": Q.chain(Q.rz(4.0), Q.rx(3.0))}


# --------------------------------------------------------------------------- mesh

def _hair(fig: kit.Figure) -> None:
    fig.hair_cap(thick=0.5, hairline=70.6, temple=58.0, ear=74.0)
    # bangs: locks from the hairline down over the forehead, longer at the sides of the face
    for az, drop, width in ((-52, 5.6, 2.3), (-30, 3.4, 2.5), (-10, 3.0, 2.5), (10, 3.1, 2.5), (30, 3.3, 2.5),
                            (52, 5.6, 2.3)):
        root = fig.head_point(az * 0.8, 71.3, 0.5)
        mid = fig.head_point(az, 70.0 - drop * 0.35, 0.95)
        tip = fig.head_point(az * 1.05, 70.4 - drop, 0.55)
        fig.lock([root, mid, tip], width, 0.8, "head", up=(0, 0, 1), upto=1)
    # twin tails: a thick lock along each chain of swinging joints, tied with a ribbon
    for side, sgn in fig.sides:
        skin = fig.chain_skin("head", f"tail_{side}", f"tail_{side}2")
        base = fig.pos(f"tail_{side}")
        path = [fig.head_point(sgn * 62, 69.6, 0.2), base + (sgn * 0.8, 0.4, 0.0), base + (sgn * 2.6, -4.0, -0.6),
                (sgn * 8.4, 58.0, -2.6), (sgn * 9.2, 52.0, -2.6), (sgn * 8.8, 46.5, -2.2)]
        fig.lock(path, 4.4, 2.6, skin, sides=6, up=(0, 0, -1), root=0.45, v=(0.1, 1.0))
        fig.ball(base + (sgn * 0.5, 0.2, 0.0), 1.15, "ribbon", "head", sides=6, upto=1)


def _hat(fig: kit.Figure) -> None:
    tip = fig.chain_skin("head", "hat_tip")
    crown = [(0.0, 70.6, 0.1), (0.0, 73.4, -0.2), (0.0, 76.0, -1.0), (0.0, 78.4, -2.4), (0.0, 80.2, -4.2),
             (0.0, 81.0, -5.6)]
    radii = [(4.9, 5.1), (4.0, 4.2), (2.9, 3.0), (1.8, 1.9), (0.9, 0.9), (0.0, 0.0)]
    fig.sweep(crown, radii, "headgear", tip, sides=12, up=(0, 0, 1), cap_start=False)
    fig.disc((0.0, 70.7, 0.1), 4.7, 10.2, "brim", "head", under="shadow", droop=1.3,
             wave=lambda az: 0.9 * math.cos(math.radians(2 * az)))
    fig.tube([fig.ring((0, 70.7, 0.1), 5.05, 5.25, 0.0, "head"), fig.ring((0, 72.0, 0.0), 4.6, 4.8, 1.0, "head")],
             12, (0, 1, 0), (0, 0, 1), "ribbon", upto=1)
    fig.gem((0.0, 71.4, 5.3), 0.55, "gem", "head", axis=(0, 1, 0), length=1.5)


def _outfit(fig: kit.Figure) -> None:
    fig.shell("torso", 40.0, 57.2, "extra_a", offset=0.22, sides=14)             # the bodice of the dress
    fig.skirt([(42.0, 4.9, 3.7, 0.1), (38.0, 7.4, 5.6, 0.0), (33.0, 9.2, 7.2, 0.0), (28.5, 10.4, 8.3, 0.0)],
              hem=lambda az: 0.8 * abs(math.sin(math.radians(az * 4.5))))
    fig.shell("torso", 41.2, 43.2, "gold", offset=0.42, sides=14, upto=1)        # a belt
    for side, _ in fig.sides:
        fig.shell(f"arm_{side}", 16.5, 17.6, "gold", offset=0.3, sides=8, upto=1)       # glove cuffs
        fig.shell(f"leg_{side}", 21.5, 23.0, "gold", offset=0.35, sides=8, upto=1)      # boot cuffs
    fig.shell("torso", 57.0, 60.2, "ribbon", offset=lambda s: 0.5 + 0.9 * s, sides=12)  # a wide collar
    fig.cape([(58.6, 6.4, 9.0, 4.6), (53.0, 8.4, 11.0, 6.0), (47.0, 9.4, 12.0, 6.8), (41.5, 9.8, 12.4, 7.2)],
             lining="ribbon", skin=fig.chain_skin("chest", "cape"), point=2.5)


def build(fig: kit.Figure) -> None:
    fig.body()
    _hair(fig)
    _hat(fig)
    _outfit(fig)


# --------------------------------------------------------------------------- texture

def paint(canvas: P.Canvas, rng) -> None:
    P.paint_skin(canvas, SKIN, SKIN_SHADE)
    P.paint_face(canvas, P.Face(skin=SKIN, skin_shade=SKIN_SHADE, hair=HAIR, iris=(255, 150, 60), eye_shape="cat",
                                mouth="fang", blush=0.7))
    P.paint_hair(canvas, HAIR, HAIR_DARK, HAIR_LIGHT, rng=rng)
    P.paint_bands(canvas, "arm", [(0.5, 1.0, DRESS)])                 # long gloves
    glove.paint(canvas, GLOVES)
    P.paint_bands(canvas, "leg", [(0.44, 1.0, SWATCHES["boot"])])     # thigh boots
    P.paint_bands(canvas, "foot", [(0.0, 1.0, SWATCHES["boot"])])

    u, v = canvas.uv("torso")                                         # the body under the dress: skin
    canvas.put("torso", P.flat(u, SKIN), body=True)                  # skin: not part of the value rule
    u, v = canvas.uv("extra_a")                                       # bodice: dark, a gold seam down the front
    bodice = P.mix(P.flat(u, DRESS), DRESS_DARK, P.band(np.abs(u - 0.5), 0.3, 0.5))
    bodice = P.mix(bodice, GOLD, P.band(np.abs(u - 0.5), 0.0, 0.012) + P.band(v, 0.0, 0.03))
    canvas.put("extra_a", bodice)

    u, v = canvas.uv("skirt")                                         # pleats, a team-colour hem band
    skirt = P.mix(P.flat(u, DRESS), DRESS_DARK, P.folds(rng, u, v, 16))
    canvas.put("skirt", skirt)
    canvas.set_team("skirt", P.band(v, 0.78, 0.94))
    canvas.px("skirt")[...] = P.mix(canvas.px("skirt"), GOLD, P.band(v, 0.75, 0.78))

    for name in ("headgear", "brim", "cloak"):                        # hat and cape in the team colour
        u, v = canvas.uv(name)
        cloth = P.mix(P.flat(u, (200, 200, 200)), (150, 150, 150), P.folds(rng, u, v, 6, depth=0.9))
        canvas.put(name, cloth)
        canvas.set_team(name, np.ones_like(u))
    u, v = canvas.uv("cloak")                                         # gold stars, not team-coloured
    stars = P.scatter(rng, u, v, 7, 0.07, canvas.aspect("cloak"))
    canvas.px("cloak")[...] = P.mix(canvas.px("cloak"), GOLD, stars)
    canvas.masks("cloak")[..., 2] *= 1.0 - stars
