"""UV atlas layouts shared by the model builders (models.py) and the texture painters (modeltex.py). Rects are (x, y,
w, h) in pixels from the image's top-left, which is also glTF's UV origin."""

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

VSTAFF_SIZE = 1024
VSTAFF = {  # every viewmodel: materials on the left, the gloves on the right half; the rest is the item's own
    "sleeve":    (0, 0, 256, 128),       # wraps the forearm, elbow at top, wrist at bottom
    "wrap":      (0, 128, 128, 128),     # binding under the hand
    "metal":     (128, 128, 128, 128),   # the main metal: u runs round a part
    "crystal":   (0, 256, 128, 128),     # glowing stone, lower point at the bottom
    "trim":      (128, 256, 128, 128),   # the second metal: rings, settings, rims
    "wood":      (256, 0, 128, 512),     # shaft, butt at bottom, head at top
    "cap_wood":  (384, 0, 32, 32),
    "cap_metal": (416, 0, 32, 32),
    "ink":       (448, 0, 32, 32),       # the pen line round light parts
    "ink_glow":  (480, 0, 32, 32),       # ... round dark ones
    "glow":      (384, 32, 64, 32),      # plain light: filaments, slits, runes cut through
    "dark":      (448, 32, 64, 32),      # plain dark: hollows, insides
    # The gloves (viewmodels/glove.py). u runs round a part, u = 0.5 on its outer side.
    "glove_back":   (512, 0, 256, 256),    # the fist: palm and back of the hand, wrist at top, thumb side at bottom
    "glove_open":   (512, 640, 256, 256),  # the same of the open left hand, wrist at top, knuckles at bottom
    "glove_finger": (768, 0, 128, 256),    # knuckle at top, finger tip at bottom
    "glove_thumb":  (896, 0, 128, 256),    # wrist at top, tip at bottom
    "gauntlet":     (512, 256, 512, 256),  # the cuff, flared rim at top, wrist at bottom
    "glove_strap":  (512, 512, 256, 64),   # wrist strap, buckle at u = 0.5
    "glove_plate":  (768, 512, 128, 128),  # plate on the back of the hand, seen from above, wrist at top
    "glove_gem":    (896, 512, 64, 64),    # the gem in it: glows
    "glove_metal":  (960, 512, 64, 64),    # the buckle of the strap
}

PROPS_SIZE = 256
PROPS = {
    "crate":       (0, 0, 128, 128),
    "torch_wood":  (128, 0, 64, 128),
    "torch_iron":  (192, 0, 64, 64),
    "torch_head":  (192, 64, 64, 64),
    "crate_top":   (0, 128, 128, 128),
}

BARRIER_SIZE = 1024
BARRIER = {
    "barrier_face": (0, 0, 1024, 512),   # front and back: a violet field with a magic circle
    "barrier_edge": (0, 512, 1024, 64),  # top and sides: bright rim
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
