"""Model texture atlases (content/textures/models/):

blockout.png     256x256  character blockout albedo (readable body regions)
blockout_mp.png  256x256  multipurpose map (PROJECT_PLAN 6.5):
                          R = specular/reflection mask, G = self-illumination,
                          B = team change-colour mask, A = detail-texture mask
v_staff.png      256x256  first-person arm, gloved hand and staff
props.png        128x128  crate + wall torch atlas

UV regions come from layout.py, shared with models.py. Albedo maps are
painted at 2x, downsampled and quantised to <= 64 colours; the multipurpose
map is stored unquantised (it is a set of masks)."""

from __future__ import annotations

import numpy as np
from PIL import Image, ImageDraw

from . import common as C
from . import font
from . import layout as L
from . import noise as N
from .textures import _crate_face, _grain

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


# ===========================================================================
# Character blockout
# ===========================================================================

ROBE = (78, 66, 58)
ROBE_DARK = (58, 50, 46)
SLEEVE = (72, 62, 56)
LEATHER = (92, 66, 44)
BOOT = (62, 46, 34)
TROUSER = (62, 58, 54)
HAIR = (50, 38, 30)
TEAM_GREY = (196, 196, 196)
TEAM_SIGIL = (120, 120, 120)


def paint_blockout():
    rng = C.rng_for("modeltex/blockout")
    size = L.BLOCKOUT_SIZE
    img = _canvas(size)
    mp = np.zeros((size * S, size * S, 4), np.float32)   # R spec, G illum, B team, A detail
    R = L.BLOCKOUT

    def put(name, layer, spec=0.04, illum=0.0, team=0.0, detail=1.0):
        rect = R[name]
        _paint(img, rect, layer)
        ys, xs = _region(rect)
        for ch, val in enumerate((spec, illum, team, detail)):
            mp[ys, xs, ch] = val

    # ---- head: hair cap + face at u = 0.5
    rect = R["head"]
    u, v = _uv(rect)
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
    put("head", head, spec=0.08, detail=0.35)
    ys, xs = _region(rect)
    mp[ys, xs, 3] = np.where(hair_m > 0.5, 1.0, 0.35)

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
    torso = C.lerp(torso, C.rgb((150, 128, 80)), setting[..., None])
    torso = C.lerp(torso, C.rgb((200, 150, 255)), gem[..., None])
    put("torso", torso, spec=0.05)
    ys, xs = _region(rect)
    mp[ys, xs, 0] = np.maximum(mp[ys, xs, 0], np.maximum(setting * 0.8, strap * 0.25))
    mp[ys, xs, 1] = gem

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
    put("arm", arm, spec=0.05)
    ys, xs = _region(rect)
    mp[ys, xs, 0] = bracer * 0.25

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
    put("leg", leg, spec=0.04)
    ys, xs = _region(rect)
    mp[ys, xs, 0] = boot * 0.2

    # ---- hands (skin), feet (boots), neck, caps
    rect = R["hand"]
    u, v = _uv(rect)
    h, w = u.shape
    hand = _skin(rng, h, w)
    knuck = (np.abs(v - 0.55) < 0.03) | ((v > 0.6) & (np.abs(((u * 8) % 1.0) - 0.5) < 0.05))
    hand[knuck] *= 0.82
    put("hand", hand, spec=0.08, detail=0.35)

    rect = R["foot"]
    u, v = _uv(rect)
    h, w = u.shape
    foot = _leather(rng, h, w, BOOT)
    sole = (np.minimum(u, 1 - u) < 0.12).astype(np.float32)
    foot = C.lerp(foot, C.rgb((34, 28, 24)), sole[..., None])
    laces = (np.abs(u - 0.5) < 0.05) & (((v * 10) % 1.0) < 0.3) & (v < 0.6)
    foot[laces] = C.rgb((40, 30, 22))
    put("foot", foot, spec=0.2)

    rect = R["neck"]
    put("neck", _skin(rng, *_uv(rect)[0].shape), spec=0.08, detail=0.35)
    for name, col, fn in (("cap_cloth", ROBE_DARK, _cloth), ("cap_skin", None, None),
                          ("cap_leather", BOOT, _leather), ("cap_hair", HAIR, _cloth)):
        hh, ww = _uv(R[name])[0].shape
        if fn is None:
            layer = _skin(rng, hh, ww)
        else:
            layer = fn(rng, hh, ww, col)
        put(name, layer, detail=0.35 if name == "cap_skin" else 1.0)

    # ---- tabard: team change-colour panel with an original sigil
    rect = R["tabard"]
    u, v = _uv(rect)
    h, w = u.shape
    tab = _cloth(rng, h, w, TEAM_GREY, var=0.06)
    trim = (np.minimum(u, 1 - u) < 0.08) | (v > 0.93)
    tab[trim] = _cloth(rng, h, w, ROBE_DARK)[trim]
    # sigil: a rhombus over a vertical flame-stroke
    sig = (np.abs(u - 0.5) * 1.0 + np.abs(v - 0.3) * 0.62 < 0.16) & ~(np.abs(u - 0.5) * 1.0 + np.abs(v - 0.3) * 0.62 < 0.11)
    stroke = (np.abs(u - 0.5) < 0.035 * (1.2 - v)) & (v > 0.38) & (v < 0.8)
    tab[sig | stroke] = C.rgb(TEAM_SIGIL)
    put("tabard", tab, spec=0.02)
    ys, xs = _region(rect)
    mp[ys, xs, 2] = np.where(trim, 0.0, 1.0)

    # ---- pauldrons: metal with a team-colour band and rivets
    rect = R["pauldron"]
    u, v = _uv(rect)
    h, w = u.shape
    pa = _metal(rng, h, w)
    band = (np.abs(v - 0.55) < 0.12)
    pa[band] = _cloth(rng, h, w, TEAM_GREY, var=0.05, weave=False)[band]
    riv = (np.abs(v - 0.85) < 0.05) & (np.abs(((u * 12) % 1.0) - 0.5) < 0.12)
    pa[riv] = C.rgb((150, 150, 156))
    put("pauldron", pa, spec=0.75, detail=0.6)
    ys, xs = _region(rect)
    mp[ys, xs, 2] = band.astype(np.float32)
    mp[ys, xs, 0] = np.where(band, 0.1, 0.75)

    # ---- belt with a buckle at the front (u = 0.5)
    rect = R["belt"]
    u, v = _uv(rect)
    h, w = u.shape
    belt = _leather(rng, h, w, (70, 50, 34))
    buckle = (np.abs(u - 0.5) < 0.05) & (np.abs(v - 0.5) < 0.38)
    belt[buckle] = C.rgb((160, 140, 90))
    put("belt", belt, spec=0.25)
    ys, xs = _region(rect)
    mp[ys, xs, 0] = np.where(buckle, 1.0, 0.25)

    # ---- legend (documentation only; not referenced by any UV)
    rect = R["legend"]
    ys, xs = _region(rect)
    img[ys, xs] = C.rgb((28, 28, 32))
    mp[ys, xs] = 0.0
    leg_img = np.zeros((rect[3], rect[2], 3), np.float32) + C.rgb((28, 28, 32))
    lines = [("BLOCKOUT ATLAS", (0.9, 0.85, 0.7)), ("HEAD TORSO ARM LEG", (0.7, 0.7, 0.7)),
             ("HAND FOOT NECK CAPS", (0.7, 0.7, 0.7)), ("TABARD+BAND = TEAM", (0.55, 0.75, 1.0)),
             ("MP: R SPEC G ILLUM", (0.7, 0.7, 0.7)), ("    B TEAM A DETAIL", (0.7, 0.7, 0.7))]
    for i, (txt, col) in enumerate(lines):
        font.draw_text(leg_img, txt, 4, 6 + i * 12, col)
    img[ys, xs] = np.kron(leg_img, np.ones((S, S, 1), np.float32))

    alb = C.finish_rgb(img, C.out_path("textures", "models", "blockout.png"), supersample=S)
    mp_ds = C.downsample(mp, S)
    mp_im = Image.fromarray(C.to_u8(mp_ds), "RGBA")
    C.save_png(mp_im, C.out_path("textures", "models", "blockout_mp.png"))
    return ["textures/models/blockout.png", "textures/models/blockout_mp.png"]


# ===========================================================================
# Staff viewmodel
# ===========================================================================

def paint_v_staff():
    rng = C.rng_for("modeltex/v_staff")
    size = L.VSTAFF_SIZE
    img = _canvas(size)
    R = L.VSTAFF

    rect = R["sleeve"]
    u, v = _uv(rect)
    h, w = u.shape
    sl = _cloth(rng, h, w, (64, 56, 62))
    folds = C.normalize01(N.spectral(rng, h, w, beta=2.2, aniso=(1.0, 5.0)))
    sl *= (0.82 + 0.3 * folds)[..., None]
    cuff = C.smoothstep(0.80, 0.82, v)
    sl = C.lerp(sl, _cloth(rng, h, w, (48, 40, 48)), cuff[..., None])
    emb = ((np.abs(v - 0.88) < 0.025) & (np.abs(((u * 16) % 1.0) - 0.5) < 0.3)).astype(np.float32)
    sl = C.lerp(sl, C.rgb((156, 124, 64)), emb[..., None])
    _paint(img, rect, sl)

    rect = R["hand"]
    u, v = _uv(rect)
    h, w = u.shape
    glove = _leather(rng, h, w, (76, 54, 40))
    stitch = ((np.abs(u - 0.5) < 0.01) | (np.abs(v - 0.15) < 0.01)) & (((u + v) * 40 % 1.0) < 0.5)
    glove[stitch] = C.rgb((120, 96, 70))
    _paint(img, rect, glove)

    rect = R["finger"]
    u, v = _uv(rect)
    h, w = u.shape
    fing = _skin(rng, h, w)
    crease = (np.abs(v - 0.35) < 0.02) | (np.abs(v - 0.68) < 0.02)
    fing[crease] *= 0.8
    nail = (v > 0.86) & (np.abs(u - 0.5) < 0.18)
    fing[nail] = C.lerp(fing[nail], C.rgb((206, 170, 150)), 0.6)
    _paint(img, rect, fing)

    rect = R["wrap"]
    u, v = _uv(rect)
    h, w = u.shape
    wrap = _leather(rng, h, w, (98, 70, 46))
    spiral = ((u + v * 3.0) % 0.25) / 0.25
    wrap *= (0.75 + 0.3 * np.sin(spiral * np.pi))[..., None]
    _paint(img, rect, wrap)

    rect = R["wood"]
    u, v = _uv(rect)
    h, w = u.shape
    grain = _grain(rng, h, w, along_x=False, stretch=16.0, rings=2 * np.pi / (3.0 * S))
    wood = C.ramp(np.clip(0.4 + (grain - 0.5) * 0.8, 0, 1),
                  [(0.0, (36, 24, 18)), (0.4, (66, 44, 30)), (0.75, (92, 64, 42)), (1.0, (116, 84, 56))])
    for k in range(4):
        ku, kv = rng.uniform(0.1, 0.9), rng.uniform(0.1, 0.9)
        r = np.sqrt(((u - ku) * w) ** 2 + ((v - kv) * h / 3.0) ** 2) / S
        wood *= (1.0 - 0.45 * np.exp(-(r / 4.0) ** 2))[..., None]
    _paint(img, rect, wood)

    rect = R["metal"]
    u, v = _uv(rect)
    h, w = u.shape
    met = _metal(rng, h, w, (96, 84, 64))
    eng = (np.abs(((v * 6) % 1.0) - 0.5) < 0.04) | (np.abs(((u * 8 + v * 2) % 1.0) - 0.5) < 0.03)
    met[eng] *= 0.6
    _paint(img, rect, met)

    rect = R["crystal"]
    u, v = _uv(rect)
    h, w = u.shape
    facets = np.abs(((u * 6) % 1.0) - 0.5) * 2
    core = np.exp(-((v - 0.5) / 0.35) ** 2)
    cry = C.ramp(np.clip(0.35 + 0.5 * core - 0.25 * facets + 0.1 * N.fbm(rng, h, w, 4, 3), 0, 1),
                 [(0.0, (90, 30, 150)), (0.5, (170, 90, 240)), (0.8, (220, 180, 255)), (1.0, (250, 240, 255))])
    edges = (facets > 0.92).astype(np.float32)
    cry = C.lerp(cry, C.rgb((245, 230, 255)), (0.6 * edges)[..., None])
    _paint(img, rect, cry)

    for name, layer in (("cap_skin", lambda hh, ww: _skin(rng, hh, ww)),
                        ("cap_wood", lambda hh, ww: _leather(rng, hh, ww, (60, 42, 28))),
                        ("cap_metal", lambda hh, ww: _metal(rng, hh, ww, (96, 84, 64))),
                        ("cap_cloth", lambda hh, ww: _cloth(rng, hh, ww, (48, 40, 48)))):
        hh, ww = _uv(R[name])[0].shape
        _paint(img, R[name], layer(hh, ww))

    C.finish_rgb(img, C.out_path("textures", "models", "v_staff.png"), supersample=S)
    return ["textures/models/v_staff.png"]


# ===========================================================================
# Props atlas
# ===========================================================================

def paint_props():
    rng = C.rng_for("modeltex/props")
    size = L.PROPS_SIZE
    img = _canvas(size)
    R = L.PROPS
    _paint(img, R["crate"], _crate_face(rng, 64, 64, S))
    # crate top: plain boards with a frame
    rect = R["crate_top"]
    u, v = _uv(rect)
    h, w = u.shape
    grain = _grain(rng, h, w, along_x=True, stretch=10.0, rings=2 * np.pi / (4.0 * S))
    board = (v * 4).astype(int)
    tone = np.array([0.5, 0.42, 0.55, 0.46])[np.clip(board, 0, 3)]
    pine = [(0.0, (92, 66, 40)), (0.5, (138, 102, 62)), (1.0, (166, 128, 82))]
    top = C.ramp(np.clip(tone + (grain - 0.5) * 0.6, 0, 1), pine)
    gap = np.abs(((v * 4) % 1.0) - 0.5)
    top *= (1.0 - 0.45 * C.smoothstep(0.42, 0.5, gap))[..., None]
    edge = np.minimum(np.minimum(u, 1 - u), np.minimum(v, 1 - v))
    top *= (1.0 - 0.4 * np.exp(-edge / 0.03))[..., None]
    _paint(img, rect, top)

    rect = R["torch_wood"]
    u, v = _uv(rect)
    h, w = u.shape
    g = _grain(rng, h, w, along_x=False, stretch=12.0, rings=2 * np.pi / (3.0 * S))
    _paint(img, rect, C.ramp(np.clip(0.45 + (g - 0.5) * 0.7, 0, 1),
                             [(0.0, (50, 34, 22)), (0.5, (90, 62, 40)), (1.0, (122, 88, 58))]))

    rect = R["torch_iron"]
    u, v = _uv(rect)
    h, w = u.shape
    iron = _metal(rng, h, w, (62, 60, 60))
    rust = C.smoothstep(0.55, 0.8, N.fbm(rng, h, w, 4, 4))
    iron = C.lerp(iron, C.rgb((112, 66, 38)), (0.5 * rust)[..., None])
    _paint(img, rect, iron)

    rect = R["torch_head"]
    u, v = _uv(rect)
    h, w = u.shape
    rag = _cloth(rng, h, w, (44, 34, 28), var=0.25, weave=False)
    wraps = np.sin((u * 3 + v * 5) * 2 * np.pi)
    rag *= (0.8 + 0.2 * wraps)[..., None]
    ember = (N.fbm(rng, h, w, 6, 3) > 0.62) & (v < 0.3)
    rag[ember] = C.rgb((220, 110, 40))
    char = C.smoothstep(0.35, 0.05, v)
    rag = C.lerp(rag, C.rgb((24, 18, 16)), (0.5 * char)[..., None])
    rag[ember] = C.rgb((230, 120, 44))
    _paint(img, rect, rag)

    C.finish_rgb(img, C.out_path("textures", "models", "props.png"), supersample=S)
    return ["textures/models/props.png"]


def paint_barrier():
    """The Arcane Barrier (MVP M8): a violet field of warding glyphs (Arcane school colour) with a
    bright rim; the client draws it fullbright and translucent."""
    rng = C.rng_for("modeltex/barrier")
    size = L.BARRIER_SIZE
    img = _canvas(size)
    R = L.BARRIER
    rect = R["barrier_face"]
    u, v = _uv(rect)
    h, w = u.shape
    field = N.fbm(rng, h, w, 6, 4)
    face = C.lerp(C.rgb((60, 24, 120)), C.rgb((150, 90, 240)), field[..., None])
    grid = (np.abs(((u * 8) % 1.0) - 0.5) < 0.03) | (np.abs(((v * 4) % 1.0) - 0.5) < 0.04)
    face[grid] = C.rgb((200, 160, 255))
    for k in range(8):
        cx, cy = (k + 0.5) / 8, 0.5
        ring = np.abs(np.sqrt(((u - cx) * 8) ** 2 + ((v - cy) * 4) ** 2) - 0.28) < 0.05
        face[ring] = C.rgb((235, 215, 255))
    rim = np.minimum(v, 1 - v) < 0.06
    face[rim] = C.rgb((220, 190, 255))
    _paint(img, rect, face)
    rect = R["barrier_edge"]
    u, v = _uv(rect)
    _paint(img, rect, np.broadcast_to(C.rgb((225, 195, 255)), u.shape + (3,)).copy())
    C.finish_rgb(img, C.out_path("textures", "models", "barrier.png"), supersample=S)
    return ["textures/models/barrier.png"]


def generate() -> list[str]:
    return paint_blockout() + paint_v_staff() + paint_props() + paint_barrier()
