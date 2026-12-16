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
# textures/models/v_staff.png, 256 x 256
# --------------------------------------------------------------------------
VSTAFF_SIZE = 256
VSTAFF = {
    "sleeve":   (0, 0, 128, 64),     # wraps the forearm, elbow at top, cuff at bottom
    "hand":     (0, 64, 64, 64),     # palm/back of hand
    "finger":   (64, 64, 64, 32),
    "wrap":     (64, 96, 64, 32),    # leather grip wrap on the shaft
    "wood":     (128, 0, 64, 256),   # staff shaft, butt at bottom, head at top
    "metal":    (192, 0, 64, 64),    # bands and prongs
    "crystal":  (192, 64, 64, 64),   # glowing focus crystal
    "cap_skin":  (0, 128, 16, 16),
    "cap_wood":  (16, 128, 16, 16),
    "cap_metal": (32, 128, 16, 16),
    "cap_cloth": (48, 128, 16, 16),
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
