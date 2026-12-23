"""UV atlas layouts shared by the model builders (models.py) and the model
texture painters (modeltex.py). Rects are (x, y, w, h) in pixels with the
origin at the image's top-left, which is also glTF's UV origin (u right,
v down)."""

from __future__ import annotations

# --------------------------------------------------------------------------
# textures/models/blockout.png (+ blockout_mp.png), 256 x 256
# --------------------------------------------------------------------------
BLOCKOUT_SIZE = 256
BLOCKOUT = {
    "head":     (0, 0, 128, 64),     # wraps around the head, face at u = 0.5
    "torso":    (0, 64, 128, 96),    # wraps around the torso, front at u = 0.5
    "arm":      (128, 0, 64, 112),   # wraps around the arm, shoulder at top
    "leg":      (192, 0, 64, 128),   # wraps around the leg, hip at top
    "hand":     (128, 112, 64, 32),  # wrist at top, finger tips at bottom
    "foot":     (128, 144, 64, 32),  # heel at top, toes at bottom
    "neck":     (0, 160, 64, 16),
    "cap_cloth":   (64, 160, 16, 16),
    "cap_skin":    (80, 160, 16, 16),
    "cap_leather": (96, 160, 16, 16),
    "cap_hair":    (112, 160, 16, 16),
    "tabard":   (0, 176, 64, 80),    # team change-colour panel (front)
    "pauldron": (64, 192, 64, 32),   # metal with a team-colour band
    "belt":     (64, 224, 64, 16),
    "legend":   (128, 176, 128, 80), # painted region legend (unused by UVs)
}

# --------------------------------------------------------------------------
# textures/models/covenant.png and warden.png (+ *_mp.png), 256 x 256: the
# robed faction mages. Both atlases use this layout; the body rects have the
# blockout's names, so the shared body parts map into either atlas.
# --------------------------------------------------------------------------
MAGE_SIZE = 256
MAGE = {
    "head":     (0, 0, 128, 64),     # as the blockout's
    "torso":    (0, 64, 128, 80),    # robe from the neck (top) to the waist, front at u = 0.5
    "skirt":    (0, 144, 128, 112),  # waist (top) to hem, from the model's right side: front at u = 0.25
    "sleeve":   (128, 0, 64, 96),    # wraps the arm, shoulder at top, cuff at bottom
    "cloak":    (192, 0, 64, 128),   # outside of the cloak or cape, shoulders at top
    "headgear": (128, 96, 64, 80),   # hood: tip (top) to cowl, back at u = 0.5; hat crown: tip to band
    "hand":     (128, 176, 64, 32),
    "foot":     (128, 208, 64, 32),
    "neck":     (128, 240, 64, 16),  # skin: the neck and the wrists inside the cuffs
    "mantle":   (192, 128, 64, 48),  # shoulder mantle, neck at top, front at u = 0.5
    "brim":     (192, 176, 64, 24),  # top of the hat brim, rim at top
    "belt":     (192, 200, 64, 16),
    "lining":   (192, 216, 32, 24),  # team colour: inside of the cloak or cape, underside of the hat brim
    "shadow":   (224, 216, 32, 24),  # unlit insides: hood, cuffs, under the hem and the mantle
    "cap_cloth":   (192, 240, 16, 16),
    "cap_skin":    (208, 240, 16, 16),
    "cap_leather": (224, 240, 16, 16),
    "cap_hair":    (240, 240, 16, 16),
}

# --------------------------------------------------------------------------
# textures/models/v_staff.png and v_<item>.png, 512 x 512: the object in the top left quarter, the
# gloved arms in the rest
# --------------------------------------------------------------------------
VSTAFF_SIZE = 512
VSTAFF = {
    "sleeve":   (0, 0, 128, 64),     # wraps the forearm, elbow at top, wrist at bottom
    "wrap":     (64, 96, 64, 32),    # leather grip wrap on the shaft
    "wood":     (128, 0, 64, 256),   # staff shaft, butt at bottom, head at top
    "metal":    (192, 0, 64, 64),    # bands and prongs
    "crystal":  (192, 64, 64, 64),   # glowing focus crystal
    "cap_wood":  (16, 128, 16, 16),
    "cap_metal": (32, 128, 16, 16),
    # The gloves (viewmodels/glove.py). u runs round a part, u = 0.5 on its outer side.
    "glove_back":   (256, 0, 128, 128),    # the fist: palm and back of the hand, wrist at top, thumb side at bottom
    "glove_open":   (256, 320, 128, 128),  # the same of the open left hand, wrist at top, knuckles at bottom
    "glove_finger": (384, 0, 64, 128),     # knuckle at top, finger tip at bottom
    "glove_thumb":  (448, 0, 64, 128),     # wrist at top, tip at bottom
    "gauntlet":     (256, 128, 256, 128),  # the cuff, flared rim at top, wrist at bottom
    "glove_strap":  (256, 256, 128, 32),   # wrist strap, buckle at u = 0.5
    "glove_plate":  (384, 256, 64, 64),    # plate on the back of the hand, seen from above, wrist at top
    "glove_gem":    (448, 256, 32, 32),    # the gem in it: glows
    "glove_metal":  (480, 256, 32, 32),    # the buckle of the strap
}

# --------------------------------------------------------------------------
# textures/models/props.png, 128 x 128
# --------------------------------------------------------------------------
PROPS_SIZE = 128
PROPS = {
    "crate":       (0, 0, 64, 64),
    "torch_wood":  (64, 0, 32, 64),
    "torch_iron":  (96, 0, 32, 32),
    "torch_head":  (96, 32, 32, 32),
    "crate_top":   (0, 64, 64, 64),
}

# --------------------------------------------------------------------------
# textures/models/barrier.png, 128 x 128 (the Arcane Barrier, MVP M8)
# --------------------------------------------------------------------------
BARRIER_SIZE = 128
BARRIER = {
    "barrier_face": (0, 0, 128, 64),   # front and back: violet glyph field
    "barrier_edge": (0, 64, 128, 16),  # top and sides: bright rim
}

INSET_PX = 1.0   # keep UVs this far inside a rect so mips/bilinear never bleed


def uv_in(rect, size: int, u: float, v: float) -> tuple[float, float]:
    """Map local (u, v) in [0, 1]^2 into atlas UVs inside rect (with inset)."""
    x, y, w, h = rect
    x0 = (x + INSET_PX) / size
    y0 = (y + INSET_PX) / size
    sw = (w - 2 * INSET_PX) / size
    sh = (h - 2 * INSET_PX) / size
    return x0 + u * sw, y0 + v * sh
