"""Model texture atlases (content/textures/models/)."""

import numpy as np
from PIL import Image

from . import brushwork as B, common as C, font, layout as L, noise as N, surfaces as F

S = 2  # paint at 2x


def _canvas(size):
    return np.zeros((size * S, size * S, 3), np.float32)


def _region(rect):
    x, y, w, h = rect
    return slice(y * S, (y + h) * S), slice(x * S, (x + w) * S)


def _uv(rect):
    """Local (u, v) coordinate grids (texel centres) for a region."""
    _, _, w, h = rect
    v, u = np.mgrid[0:h * S, 0:w * S].astype(np.float32)
    return (u + 0.5) / (w * S), (v + 0.5) / (h * S)


def _cloth(rng, h, w, colour, var=0.12, weave=True):
    n = N.fbm(rng, h, w, 4, 5)
    img = C.rgb(colour) * (1.0 - var + 2 * var * n[..., None])
    if weave:
        yy, xx = np.mgrid[0:h, 0:w]
        img *= (0.97 + 0.03 * (((xx // S) + (yy // S)) % 2))[..., None]
    return img


def _leather(rng, h, w, colour):
    n = N.fbm(rng, h, w, 6, 5)
    cr = C.smoothstep(0.55, 0.7, N.fbm(rng, h, w, 12, 3))
    img = C.rgb(colour) * (0.82 + 0.3 * n[..., None])
    return img * (1.0 - 0.15 * cr)[..., None]


def _skin(rng, h, w, colour=(178, 134, 106)):
    n = N.fbm(rng, h, w, 3, 4)
    img = C.rgb(colour) * (0.93 + 0.12 * n[..., None])
    blush = C.smoothstep(0.55, 0.8, N.fbm(rng, h, w, 2, 3))
    return C.lerp(img, C.rgb((170, 110, 96)), (0.25 * blush)[..., None])


def _metal(rng, h, w, colour=(112, 112, 120)):
    n = N.fbm(rng, h, w, 5, 5)
    img = C.rgb(colour) * (0.78 + 0.35 * n[..., None])
    scr = N.spectral(rng, h, w, beta=0.5, fmin=0.2)
    return img * (1.0 + 0.04 * scr[..., None])


def _paint(img, rect, layer):
    ys, xs = _region(rect)
    img[ys, xs] = layer


def _hline(u, v, v0, v1):
    return ((v >= v0) & (v < v1)).astype(np.float32)


ROBE = (78, 66, 58)
ROBE_DARK = (58, 50, 46)
SLEEVE = (72, 62, 56)
LEATHER = (92, 66, 44)
BOOT = (62, 46, 34)
TROUSER = (62, 58, 54)
HAIR = (50, 38, 30)
BRASS = (150, 128, 80)
TEAM_GREY = (196, 196, 196)
BLOCKOUT_GLOVES = {"leather": (72, 54, 42), "shade": (40, 30, 26), "light": (112, 84, 60), "trim": BRASS,
                   "buckle": BRASS}
TEAM_SIGIL = (120, 120, 120)


def save_full_colour(img, path) -> None:
    """Writes an albedo painted at S times its size without a palette."""
    C.save_png(Image.fromarray(C.to_u8(C.downsample(np.clip(img, 0.0, 1.0), S)), "RGB"), path)


class _Atlas:
    """A character albedo atlas and its multipurpose map."""

    def __init__(self, size: int, rects: dict):
        self.rects = rects
        self.img = _canvas(size)
        self.mp = np.zeros((size * S, size * S, 4), np.float32)

    def put(self, name, layer, spec=0.04, illum=0.0, team=0.0, detail=1.0):
        rect = self.rects[name]
        _paint(self.img, rect, layer)
        ys, xs = _region(rect)
        for ch, val in enumerate((spec, illum, team, detail)):
            self.mp[ys, xs, ch] = val

    def masks(self, name) -> np.ndarray:
        """The multipurpose map of a rect (a view: assign channels in place)."""
        ys, xs = _region(self.rects[name])
        return self.mp[ys, xs]

    def save(self, name: str, quantise: bool = True) -> list[str]:
        """quantise=False keeps every colour (texc compresses either; painted half tones need them)."""
        path = C.out_path("textures", "models", f"{name}.png")
        if quantise:
            C.finish_rgb(self.img, path, supersample=S)
        else:
            save_full_colour(self.img, path)
        mp_im = Image.fromarray(C.to_u8(C.downsample(self.mp, S)), "RGBA")
        C.save_png(mp_im, C.out_path("textures", "models", f"{name}_mp.png"))
        return [f"textures/models/{name}.png", f"textures/models/{name}_mp.png"]


def _put_head(atlas: _Atlas, rng) -> None:
    """Hair cap + face at u = 0.5."""
    u, v = _uv(atlas.rects["head"])
    h, w = u.shape
    skin = _skin(rng, h, w)
    hair = _cloth(rng, h, w, HAIR, var=0.2, weave=False)
    hair *= (0.9 + 0.2 * C.normalize01(N.spectral(rng, h, w, beta=1.5, aniso=(6.0, 1.0))))[..., None]
    face_d = np.abs(u - 0.5)
    hairline = np.where(face_d < 0.2, 0.30 + 0.25 * (face_d / 0.2) ** 2, 0.55 + 0.25 * C.smoothstep(0.2, 0.3, face_d))
    hair_m = C.smoothstep(hairline + 0.02, hairline - 0.02, v)
    head = C.lerp(skin, hair, hair_m[..., None])
    # eyes, brows, nose and a short beard (painted definition, period style)
    for side in (-1, 1):
        ex = 0.5 + side * 0.065
        eye = ((np.abs(u - ex) < 0.022) & (np.abs(v - 0.47) < 0.035)).astype(np.float32)
        head = C.lerp(head, C.rgb((236, 228, 214)), eye[..., None])
        iris = ((np.abs(u - ex) < 0.009) & (np.abs(v - 0.47) < 0.03)).astype(np.float32)
        head = C.lerp(head, C.rgb((40, 52, 60)), iris[..., None])
        brow = ((np.abs(u - ex) < 0.026) & (np.abs(v - 0.405) < 0.011)).astype(np.float32)
        head = C.lerp(head, C.rgb(HAIR), brow[..., None])
        ear = np.exp(-(((u - (0.5 + side * 0.25)) / 0.03) ** 2 + ((v - 0.52) / 0.09) ** 2))
        head = C.lerp(head, C.rgb((150, 104, 84)), (0.5 * ear)[..., None])
    nose = np.exp(-(((u - 0.5) / 0.018) ** 2 + ((v - 0.6) / 0.06) ** 2))
    head = C.lerp(head, C.rgb((150, 104, 84)), (0.5 * nose)[..., None])
    stubble = C.smoothstep(0.68, 0.8, v) * C.smoothstep(0.16, 0.1, face_d)
    head = C.lerp(head, hair * 1.6, (0.35 * stubble)[..., None])
    mouth = ((np.abs(u - 0.5) < 0.028) & (np.abs(v - 0.735) < 0.007)).astype(np.float32)
    head = C.lerp(head, C.rgb((112, 66, 56)), mouth[..., None])
    atlas.put("head", head, spec=0.08, detail=0.35)
    atlas.masks("head")[..., 3] = np.where(hair_m > 0.5, 1.0, 0.35)


def _put_extremities(atlas: _Atlas, rng, gloves: dict) -> None:
    """Gloves (the arguments of a characters.glove.Look), feet (boots), neck and the end caps."""
    from .characters import glove  # imported here: characters/paint.py builds on this module
    R = atlas.rects
    u, v = _uv(R["hand"])
    atlas.put("hand", glove.picture(u, v, glove.Look(**gloves)), spec=0.12)
    u, v = _uv(R["foot"])
    h, w = u.shape
    foot = _leather(rng, h, w, BOOT)
    sole = (np.minimum(u, 1 - u) < 0.12).astype(np.float32)
    foot = C.lerp(foot, C.rgb((34, 28, 24)), sole[..., None])
    laces = (np.abs(u - 0.5) < 0.05) & (((v * 10) % 1.0) < 0.3) & (v < 0.6)
    foot[laces] = C.rgb((40, 30, 22))
    atlas.put("foot", foot, spec=0.2)
    atlas.put("neck", _skin(rng, *_uv(R["neck"])[0].shape), spec=0.08, detail=0.35)
    for name, col, fn in (("cap_cloth", ROBE_DARK, _cloth), ("cap_skin", None, None),
                          ("cap_leather", BOOT, _leather), ("cap_hair", HAIR, _cloth)):
        hh, ww = _uv(R[name])[0].shape
        if fn is None:
            layer = _skin(rng, hh, ww)
        else:
            layer = fn(rng, hh, ww, col)
        atlas.put(name, layer, detail=0.35 if name == "cap_skin" else 1.0)


def _put_belt(atlas: _Atlas, rng) -> None:
    """Leather belt with a buckle at the front (u = 0.5)."""
    u, v = _uv(atlas.rects["belt"])
    h, w = u.shape
    belt = _leather(rng, h, w, (70, 50, 34))
    buckle = (np.abs(u - 0.5) < 0.05) & (np.abs(v - 0.5) < 0.38)
    belt[buckle] = C.rgb((160, 140, 90))
    atlas.put("belt", belt, spec=0.25)
    atlas.masks("belt")[..., 0] = np.where(buckle, 1.0, 0.25)


def _sigil(u, v, centre_v: float):
    """The original team sigil: a rhombus over a vertical flame-stroke."""
    d = np.abs(u - 0.5) * 1.0 + np.abs(v - centre_v) * 0.62
    stroke = (np.abs(u - 0.5) < 0.035 * (0.9 + centre_v - v)) & (v > centre_v + 0.08) & (v < centre_v + 0.5)
    return ((d < 0.16) & ~(d < 0.11)) | stroke


def paint_blockout():
    rng = C.rng_for("modeltex/blockout")
    atlas = _Atlas(L.BLOCKOUT_SIZE, L.BLOCKOUT)
    R = L.BLOCKOUT
    _put_head(atlas, rng)
    # ---- torso: gambeson robe, collar, strap, front seam, rune pendant
    rect = R["torso"]
    u, v = _uv(rect)
    h, w = u.shape
    torso = _cloth(rng, h, w, ROBE)
    quilt = (np.abs(((u * 24) % 1.0) - 0.5) < 0.06) & (v > 0.12) & (v < 0.72)
    torso[quilt] *= 0.82
    collar = _hline(u, v, 0.0, 0.07)
    torso = C.lerp(torso, C.rgb(ROBE_DARK), collar[..., None])
    skirt = C.smoothstep(0.78, 0.82, v)
    torso = C.lerp(torso, _cloth(rng, h, w, ROBE_DARK), skirt[..., None])
    seam = (np.abs(u - 0.5) < 0.006) & (v > 0.07)
    torso[seam] = C.rgb((40, 34, 30))
    # diagonal strap across the front (model's left shoulder -> right hip)
    sd = np.abs((u - 0.5) * 2.2 - (0.55 - v) * 1.1) / 1.25
    strap = ((sd < 0.035) & (np.abs(u - 0.5) < 0.24) & (v < 0.72)).astype(np.float32)
    torso = C.lerp(torso, _leather(rng, h, w, LEATHER), strap[..., None])
    pend = np.sqrt(((u - 0.5) * 4.0) ** 2 + ((v - 0.24) * 2.6) ** 2)
    gem = (pend < 0.085).astype(np.float32)
    setting = ((pend >= 0.085) & (pend < 0.12)).astype(np.float32)
    torso = C.lerp(torso, C.rgb(BRASS), setting[..., None])
    torso = C.lerp(torso, C.rgb((200, 150, 255)), gem[..., None])
    atlas.put("torso", torso, spec=0.05)
    m = atlas.masks("torso")
    m[..., 0] = np.maximum(m[..., 0], np.maximum(setting * 0.8, strap * 0.25))
    m[..., 1] = gem
    # ---- arms: cloth sleeve, leather bracer with lacing
    rect = R["arm"]
    u, v = _uv(rect)
    h, w = u.shape
    arm = _cloth(rng, h, w, SLEEVE)
    folds = C.normalize01(N.spectral(rng, h, w, beta=2.0, aniso=(1.0, 6.0)))
    arm *= (0.88 + 0.2 * folds)[..., None]
    bracer = C.smoothstep(0.56, 0.58, v) * C.smoothstep(0.97, 0.95, v)
    arm = C.lerp(arm, _leather(rng, h, w, LEATHER), bracer[..., None])
    lace = ((np.abs(u - 0.5) < 0.03) & (((v * 40) % 1.0) < 0.35) & (bracer > 0.5)).astype(np.float32)
    arm = C.lerp(arm, C.rgb((44, 32, 24)), lace[..., None])
    edge = np.exp(-np.minimum(np.abs(v - 0.57), np.abs(v - 0.96)) / 0.01) * 0.3
    arm *= (1.0 - edge)[..., None]
    atlas.put("arm", arm, spec=0.05)
    atlas.masks("arm")[..., 0] = bracer * 0.25
    # ---- legs: trousers, knee patch, boots
    rect = R["leg"]
    u, v = _uv(rect)
    h, w = u.shape
    leg = _cloth(rng, h, w, TROUSER)
    knee = (np.abs(u - 0.5) < 0.16) & (np.abs(v - 0.47) < 0.06)
    leg[knee] = (leg * 0.82)[knee]
    boot = C.smoothstep(0.61, 0.63, v)
    leg = C.lerp(leg, _leather(rng, h, w, BOOT), boot[..., None])
    fold = (np.abs(v - 0.65) < 0.012).astype(np.float32)
    leg *= (1.0 - 0.35 * fold)[..., None]
    atlas.put("leg", leg, spec=0.04)
    atlas.masks("leg")[..., 0] = boot * 0.2

    _put_extremities(atlas, rng, BLOCKOUT_GLOVES)
    # ---- tabard: team change-colour panel with an original sigil
    rect = R["tabard"]
    u, v = _uv(rect)
    h, w = u.shape
    tab = _cloth(rng, h, w, TEAM_GREY, var=0.06)
    trim = (np.minimum(u, 1 - u) < 0.08) | (v > 0.93)
    tab[trim] = _cloth(rng, h, w, ROBE_DARK)[trim]
    tab[_sigil(u, v, 0.3)] = C.rgb(TEAM_SIGIL)
    atlas.put("tabard", tab, spec=0.02)
    atlas.masks("tabard")[..., 2] = np.where(trim, 0.0, 1.0)
    # ---- pauldrons: metal with a team-colour band and rivets
    rect = R["pauldron"]
    u, v = _uv(rect)
    h, w = u.shape
    pa = _metal(rng, h, w)
    band = (np.abs(v - 0.55) < 0.12)
    pa[band] = _cloth(rng, h, w, TEAM_GREY, var=0.05, weave=False)[band]
    riv = (np.abs(v - 0.85) < 0.05) & (np.abs(((u * 12) % 1.0) - 0.5) < 0.12)
    pa[riv] = C.rgb((150, 150, 156))
    atlas.put("pauldron", pa, spec=0.75, detail=0.6)
    m = atlas.masks("pauldron")
    m[..., 2] = band.astype(np.float32)
    m[..., 0] = np.where(band, 0.1, 0.75)

    _put_belt(atlas, rng)
    # ---- legend (documentation only; not referenced by any UV)
    rect = R["legend"]
    ys, xs = _region(rect)
    atlas.mp[ys, xs] = 0.0
    leg_img = np.zeros((rect[3], rect[2], 3), np.float32) + C.rgb((28, 28, 32))
    lines = [("BLOCKOUT ATLAS", (0.9, 0.85, 0.7)), ("HEAD TORSO ARM LEG", (0.7, 0.7, 0.7)),
             ("HAND FOOT NECK CAPS", (0.7, 0.7, 0.7)), ("TABARD+BAND = TEAM", (0.55, 0.75, 1.0)),
             ("MP: R SPEC G ILLUM", (0.7, 0.7, 0.7)), ("    B TEAM A DETAIL", (0.7, 0.7, 0.7))]
    for i, (txt, col) in enumerate(lines):
        font.draw_text(leg_img, txt, 4, 6 + i * 12, col)
    atlas.img[ys, xs] = np.kron(leg_img, np.ones((S, S, 1), np.float32))
    return atlas.save("blockout")


PINE = [(0.0, (96, 66, 42)), (0.5, (146, 106, 66)), (1.0, (182, 140, 90))]


def paint_props():
    """The crate and the wall torch."""
    rng = C.rng_for("modeltex/props")
    img = _canvas(L.PROPS_SIZE)
    R = L.PROPS
    _paint(img, R["crate"], F.crate(rng, 64, 64, stops=PINE, S=2 * S)[0])
    boards, _ = F.planks(rng, 64, 64, stops=PINE, S=2 * S, quiet=False)
    u, v = _uv(R["crate_top"])
    rim = np.minimum(np.minimum(u, 1 - u), np.minimum(v, 1 - v)) < 0.09
    _paint(img, R["crate_top"], B.carve(boards, rim.astype(np.float32), 2 * S, depth=1.6))
    _paint(img, R["torch_wood"], B.wood(rng, 64 * S, 128 * S, [(0.0, (56, 38, 30)), (1.0, (128, 90, 62))]))
    u, v = _uv(R["torch_iron"])
    iron = B.stone(rng, *u.shape[::-1], (84, 80, 94), 0.3)
    _paint(img, R["torch_iron"], B.tone(iron, 0.30 * ((u > 0.18) & (u < 0.34)) - 0.35 * (u > 0.66)))
    u, v = _uv(R["torch_head"])
    rag = B.stone(rng, *u.shape[::-1], (74, 50, 44), 0.3)
    lap = (u + 3.0 * v) % 0.5
    rag = B.tone(rag, -0.45 * (lap < 0.07) + 0.20 * ((lap > 0.07) & (lap < 0.16)))
    _paint(img, R["torch_head"], B.over(rag, (250, 140, 52), B.cut(B.cloud(rng, *u.shape[::-1], 6), 0.56) * (v < 0.4)))
    C.finish_rgb(img, C.out_path("textures", "models", "props.png"), supersample=S)
    return ["textures/models/props.png"]


def paint_barrier():
    """The Arcane Barrier: a violet field (Arcane school colour) with a great magic circle and a bright rim."""
    rng = C.rng_for("modeltex/barrier")
    img = _canvas(L.BARRIER_SIZE)
    rect = L.BARRIER["barrier_face"]
    u, v = _uv(rect)
    h, w = u.shape
    face = np.broadcast_to(C.rgb((98, 48, 178)), (h, w, 3)).astype(np.float32)
    face = B.daub(rng, B.daub(rng, face, 5, 0.16, 4), 14, 0.06, 3)
    face = F.magic_circle(face, w / 2, h / 2, 0.46 * h, (190, 130, 255), (250, 238, 255))
    for x in (0.115, 0.885):
        face = F.magic_circle(face, x * w, h / 2, 0.20 * h, (190, 130, 255), (242, 224, 255))
    rim = np.minimum(np.minimum(v, 1 - v) * h, np.minimum(u, 1 - u) * w) / h
    face = B.over(face, (196, 146, 255), 0.6 * B.cut(0.050 - rim, 0.0))
    _paint(img, rect, B.over(face, (248, 234, 255), B.cut(0.022 - rim, 0.0)))
    rect = L.BARRIER["barrier_edge"]
    u, _ = _uv(rect)
    edge = np.broadcast_to(C.rgb((232, 208, 255)), (*u.shape, 3)).astype(np.float32)
    _paint(img, rect, B.daub(rng, edge, 9, 0.05))
    C.finish_rgb(img, C.out_path("textures", "models", "barrier.png"), supersample=S)
    return ["textures/models/barrier.png"]


def generate() -> list[str]:
    from . import characters, viewmodels    # imported here: they build on this module
    return (paint_blockout() + characters.generate_textures() + viewmodels.generate_textures() + paint_props()
            + paint_barrier())
