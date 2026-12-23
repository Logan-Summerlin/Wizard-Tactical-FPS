"""Validate every generated asset by re-opening the files on disk.

Run:  python3 tools/content_gen/assets/validate.py      (or generate_assets.py,
      which validates after generating). Exit status 0 = all checks passed.

Checks
------
textures  exact names/sizes/modes, <= 64 colours, seamless tiling of tiling
          materials, detail texture mean 128, every sky's faces seamless
          under the documented cube convention, GL/D3D upload recipe
          self-test, painted skies 512 RGB, not flat overhead, not banded,
          model atlases (the faction and roster atlases need a team-colour
          mask), gloves on every hand (no bare skin in the glove regions of
          the characters and viewmodels), preview sheet width; theme walls and floors are mid-tone
          and calm (visibility, PREALPHA_PLAN 6)
sprites   RGBA, sheet size = grid x frame size, additive sprites black/
          premultiplied with clear borders, sprites.gdf <-> files
sounds    16-bit PCM mono, sample rate, peak -1 dBFS, seamless loops, silent
          one-shot tails, loudness x volume near target, sounds.gdf <-> files; voices.gdf <-> voice specs <-> files (the roster, the 16 ids, captions,
          0.3-2.0 s, 22050 Hz, the voice set's size); surfaces.gdf names only
          existing sounds and keeps its order (new surfaces appended)
models    glTF 2.0 structure (buffers, views, accessors, bounds, targets,
          alignment), skins (joint indices, weights sum to 1, <= 2 influences),
          triangle budgets, animations (LINEAR, 30 fps, unit quaternions,
          valid targets), .gqc references (meshes, anims, bones, events);
          the faction characters keep the blockout's rig, animations and
          .gqc entries, stay under twice its triangles and above the floor;
          the roster characters (the characters package) keep the blockout's
          joints, clips, hit boxes, attachments and events, pass the team
          value rule (light Wardens, dark Covenant; a module with
          SCHEME_PENDING = True only warns, unless GRIM_STRICT_SCHEMES=1) and
          are the ones game/client/cl_roster.cpp names; the held foci
          (world/w_<class>) are rigid, small and have a tip; every item of the viewmodels
          package has its model with the clips its module lists, and
          items.gdf gives the item that model
budget    total generated content < 64 MB
"""

from __future__ import annotations

import base64
import json
import math
import re
import sys
from pathlib import Path

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
    __package__ = "assets"

import numpy as np                       # noqa: E402
from PIL import Image                    # noqa: E402

from assets import characters as CH      # noqa: E402
from assets import clips as CL           # noqa: E402
from assets import foci as FOCI          # noqa: E402
from assets.characters import kit as CK  # noqa: E402
from assets import common as C           # noqa: E402
from assets import dsp as D              # noqa: E402
from assets import gdf                   # noqa: E402
from assets import layout as L           # noqa: E402
from assets import noise as N            # noqa: E402
from assets import sky as SKY            # noqa: E402
from assets import sounds as SND         # noqa: E402
from assets import sprites as SPR        # noqa: E402
from assets import textures as TEX       # noqa: E402
from assets import theme_textures as THEME  # noqa: E402
from assets import viewmodels as VM      # noqa: E402
from assets.characters.paint import RECTS as CHARACTER_RECTS  # noqa: E402
from assets import voice as VOICE        # noqa: E402


class Report:
    def __init__(self):
        self.errors: list[str] = []
        self.warnings: list[str] = []
        self.checks = 0

    def check(self, cond: bool, msg: str) -> bool:
        self.checks += 1
        if not cond:
            self.errors.append(msg)
        return cond

    def warn(self, msg: str):
        self.warnings.append(msg)


# ===========================================================================
# Textures
# ===========================================================================

FACTION_CHARACTERS = ("covenant", "warden")
CHARACTERS = ("blockout",) + FACTION_CHARACTERS      # each has an albedo atlas and a multipurpose map

TILING = {"gb_floor", "gb_wall", "gb_ceil", "gb_orange", "gb_blue", "stone_brick1", "stone_floor1",
          "stone_block1", "wood_plank1", "wood_beam1", "metal_plate1", "{grate1", "rock1", "dirt1", "grass1",
          "plaster1", "roof_tile1", "water1", "ladder1", "detail_grain"}


def _colours(im: Image.Image) -> int:
    arr = np.asarray(im.convert("RGB")).reshape(-1, 3)
    return len(np.unique(arr.view(np.dtype((np.void, 3)))))


def _seam_ratio(arr: np.ndarray, axes: tuple[int, ...] = (0, 1)) -> float:
    """Tiling check that is robust to features placed on the border (grid
    lines, mortar joints): the wrap-around column/row step must look like the
    interior steps, i.e. not exceed the strongest interior step."""
    a = arr.astype(np.float64)
    if a.ndim == 2:
        a = a[..., None]
    worst = 0.0
    for axis in axes:
        b = np.moveaxis(a, axis, 0)                      # steps along this axis
        steps = np.abs(np.diff(b, axis=0)).mean(axis=(1, 2))
        wrap = np.abs(b[0] - b[-1]).mean()
        worst = max(worst, wrap / max(steps.max(), 1e-6))
    return worst


#: Theme texture roles that tile (theme_textures.ROLES); props, signage and accents may not.
THEME_TILING_ROLES = {"wall", "floor", "trim", "liquid"}
#: Wall bands (base courses, friezes) tile sideways and are placed once vertically.
THEME_BAND_ROLE = "band"


def check_theme_textures(r: Report):
    """Visibility rule of the pre-alpha theme sets (PREALPHA_PLAN §6, principles P34):
    walls and floors are mid-tone (mean HSV value in VALUE_RANGE) and calm (luma
    contrast and high-frequency detail under the caps), so light Wardens and dark
    Covenant both read against them."""
    root = C.content_dir() / "textures"
    lo, hi = THEME.VALUE_RANGE
    for name, role in THEME.ROLES.items():
        p = root / (name.lstrip("*") + ".png")
        if role not in ("wall", "floor") or not p.exists():
            continue
        value, contrast, busy = THEME.visibility_metrics(np.asarray(Image.open(p).convert("RGB")))
        r.check(lo <= value <= hi, f"{p.name}: {role} mean value {value:.2f} outside {lo:.2f}-{hi:.2f}")
        r.check(contrast <= THEME.MAX_CONTRAST, f"{p.name}: {role} contrast {contrast:.3f} > {THEME.MAX_CONTRAST}")
        r.check(busy <= THEME.MAX_BUSY, f"{p.name}: {role} high-frequency detail {busy:.3f} > {THEME.MAX_BUSY}")


#: The skin of the hands before the gloves: the blockout's, the faction mages' and the viewmodels'.
BARE_HANDS = (178, 134, 106)
MAX_BARE_SHARE = 0.25                 # of a glove region's texels; bare hands had 0.35 to 0.95, gloves have under 0.12


def bare_share(region: np.ndarray, skins) -> float:
    """The largest share of an RGB region's texels that lie within 12 of one of the skin tones."""
    texels = region.astype(int)
    return max(float((np.abs(texels - np.array(skin)).max(axis=-1) <= 12).mean()) for skin in skins)


def check_gloves(r: Report, root: Path):
    """Nobody shows bare hands (characters/glove.py, viewmodels/glove.py): the glove regions of
    every character and viewmodel atlas are not painted in skin tones."""
    skins = {name: (CH.load(name).SKIN, CH.load(name).SKIN_SHADE) for name in CH.ROSTER}
    regions = [(name, CHARACTER_RECTS["hand"], skins[name]) for name in CH.ROSTER]
    regions += [(name, (L.BLOCKOUT if name == "blockout" else L.MAGE)["hand"], (BARE_HANDS,)) for name in CHARACTERS]
    tones = [tone for pair in skins.values() for tone in pair] + [BARE_HANDS]
    gloves = [L.VSTAFF[name] for name in ("glove_back", "glove_open", "glove_finger", "glove_thumb", "gauntlet")]
    regions += [(f"v_{item}", rect, tones) for item in ("staff",) + VM.ITEMS for rect in gloves]
    for name, (x, y, w, h), tones in regions:
        p = root / f"{name}.png"
        if p.exists():
            share = bare_share(np.asarray(Image.open(p).convert("RGB"))[y:y + h, x:x + w], tones)
            r.check(share <= MAX_BARE_SHARE, f"{p.name}: {share:.0%} of the glove at {x},{y} is painted in a skin tone")


def check_textures(r: Report):
    root = C.content_dir() / "textures"
    for spec in TEX.world_textures():
        p = root / (spec.file + ".png")
        if not r.check(p.exists(), f"texture missing: {p}"):
            continue
        im = Image.open(p)
        r.check(im.size == (spec.width, spec.height), f"{p.name}: size {im.size} != {(spec.width, spec.height)}")
        r.check(im.mode == spec.mode, f"{p.name}: mode {im.mode} != {spec.mode}")
        r.check(_colours(im) <= C.TEXTURE_COLOURS, f"{p.name}: {_colours(im)} colours > {C.TEXTURE_COLOURS}")
        if spec.mode == "RGBA":
            a = np.asarray(im)[..., 3]
            r.check(set(np.unique(a)) <= {0, 255}, f"{p.name}: alpha must be binary for alpha-tested textures")
            r.check((a == 0).any() and (a == 255).any(), f"{p.name}: cut-out needs both holes and solid texels")
        if spec.name in TILING or THEME.ROLES.get(spec.name) in THEME_TILING_ROLES:
            ratio = _seam_ratio(np.asarray(im.convert("RGB")))
            r.check(ratio <= 1.05, f"{p.name}: tiling seam ratio {ratio:.2f} (> 1.05)")
        elif THEME.ROLES.get(spec.name) == THEME_BAND_ROLE:
            ratio = _seam_ratio(np.asarray(im.convert("RGB")), axes=(1,))
            r.check(ratio <= 1.05, f"{p.name}: sideways seam ratio {ratio:.2f} (> 1.05)")
    check_theme_textures(r)
    p = root / "detail_grain.png"
    if r.check(p.exists(), "detail_grain.png missing"):
        im = Image.open(p)
        r.check(im.mode == "L" and im.size == (128, 128), f"detail_grain: {im.mode} {im.size}")
        mean = float(np.asarray(im, np.float64).mean())
        r.check(abs(mean - 128.0) <= 0.5, f"detail_grain mean {mean:.3f} not ~128")
        r.check(_seam_ratio(np.asarray(im)) <= 1.05, "detail_grain does not tile")
    # model textures
    atlases = [("models/v_staff.png", L.VSTAFF_SIZE, "RGB"), ("models/props.png", 128, "RGB")]
    for name in CHARACTERS + (FOCI.ATLAS,):
        atlases += [(f"models/{name}.png", 256, "RGB"), (f"models/{name}_mp.png", 256, "RGBA")]
    for name in CH.ROSTER:
        atlases += [(f"models/{name}.png", 512, "RGB"), (f"models/{name}_mp.png", 512, "RGBA")]
    for item in VM.ITEMS:
        atlases += [(f"models/v_{item}.png", L.VSTAFF_SIZE, "RGB"), (f"models/v_{item}_mp.png", L.VSTAFF_SIZE, "RGBA")]
    for rel, size, mode in atlases:
        p = root / rel
        if r.check(p.exists(), f"model texture missing: {rel}"):
            im = Image.open(p)
            r.check(im.size == (size, size) and im.mode == mode, f"{rel}: {im.mode} {im.size}")
            if mode == "RGB" and not p.name.startswith("v_"):    # the viewmodels fill the screen: full colour
                r.check(_colours(im) <= C.TEXTURE_COLOURS, f"{rel}: too many colours")
    check_gloves(r, root / "models")
    for name in CHARACTERS + CH.ROSTER + (FOCI.ATLAS,):     # the foci's crystals: school colour and glow
        mp = root / f"models/{name}_mp.png"
        if not mp.exists():
            continue
        a = np.asarray(Image.open(mp))
        r.check(a[..., 2].max() == 255, f"{name}_mp: no team-colour (B) region")
        if name in CH.ROSTER:        # how much of her surface it covers is checked by characters/kit.py
            continue
        r.check(a[..., 1].max() > 200, f"{name}_mp: no self-illumination (G) region")
        if name in FACTION_CHARACTERS:
            # players tell the teams apart by the colour of the robes
            team = float((a[..., 2] > 127).mean())
            r.check(team >= 0.15, f"{name}_mp: team-colour mask covers {team:.0%} of the atlas (< 15%)")
    p = root / "_preview_sheet.png"
    if r.check(p.exists(), "_preview_sheet.png missing"):
        r.check(Image.open(p).size[0] <= 1024, "_preview_sheet wider than 1024")
    check_sky(r)


#: Painted skies (sky.SKIES): band edges allowed (fraction of texels where a
#: luminance step >= 2 sits between flat runs), and the least mid-scale
#: luminance variation (std, 0..255) of the up face and of the top third of
#: each side face: walled yards and windows mostly show the upper sky.
SKY_MAX_BANDING = 0.0005
SKY_MIN_OVERHEAD_DETAIL = 3.0


def check_sky(r: Report):
    """Every sky: faces present, size and mode, seams under the documented
    convention and the GL/D3D upload recipe. sky_dusk (legacy, the render
    goldens) is 256x256 with <= 64 colours; the painted skies are
    PAINTED_FACE_SIZE full-colour RGB, not flat overhead and not banded."""
    root = C.content_dir() / "textures" / "sky"
    on_disk = {p.name[:-len("_ft.png")] for p in root.glob("*_ft.png")}
    r.check(on_disk == {"sky_dusk", *SKY.SKIES}, f"sky cube maps on disk {sorted(on_disk)} != sky.py")
    for name in ["sky_dusk", *SKY.SKIES]:
        faces = _load_sky(r, root, name)
        if faces is None:
            continue
        _check_sky_seams(r, name, faces)
        _check_sky_gl_recipe(r, name, root)
        if name in SKY.SKIES:
            _check_sky_painted(r, name, faces)


def _load_sky(r: Report, root: Path, name: str):
    legacy = name == "sky_dusk"
    n = SKY.FACE_SIZE if legacy else SKY.PAINTED_FACE_SIZE
    faces = {}
    for f in SKY.FACES:
        p = root / f"{name}_{f}.png"
        if not r.check(p.exists(), f"sky face missing: {p.name}"):
            return None
        im = Image.open(p)
        if not r.check(im.size == (n, n) and im.mode == "RGB", f"{p.name}: {im.mode} {im.size}, want RGB {n}"):
            return None
        if legacy:
            r.check(_colours(im) <= C.TEXTURE_COLOURS, f"{p.name}: too many colours")
        faces[f] = np.asarray(im, np.float64)
    return faces


def _sky_texel(faces, face, u, v):
    n = faces[face].shape[0]
    i = min(n - 1, max(0, int(v * n)))
    j = min(n - 1, max(0, int(u * n)))
    return faces[face][i, j]


def _check_sky_seams(r: Report, name: str, faces):
    """Compare each edge texel with the neighbouring face's texel just across."""
    n = faces["ft"].shape[0]
    step = max(3, n // 85)
    for f in SKY.FACES:
        F, R, T = (np.array(x, np.float64) for x in SKY.FACE_BASIS[f])
        diffs, inner = [], []
        for k in range(4, n - 4, step):
            c = (k + 0.5) / n * 2 - 1
            for a, b in ((1.0 + 1.0 / n, c), (-1.0 - 1.0 / n, c), (c, 1.0 + 1.0 / n), (c, -1.0 - 1.0 / n)):
                d_out = F + a * R + b * T
                fo, uo, vo = SKY.sample_direction(d_out / np.linalg.norm(d_out))
                ae, be = np.clip(a, -1 + 1.0 / n, 1 - 1.0 / n), np.clip(b, -1 + 1.0 / n, 1 - 1.0 / n)
                d_in = F + ae * R + be * T
                fi, ui, vi = SKY.sample_direction(d_in / np.linalg.norm(d_in))
                diffs.append(np.abs(_sky_texel(faces, fo, uo, vo) - _sky_texel(faces, fi, ui, vi)).mean())
                d_in2 = F + (ae - np.sign(a) * 2.0 / n if abs(a) > 1 else ae) * R + \
                    (be - np.sign(b) * 2.0 / n if abs(b) > 1 else be) * T
                f2, u2, v2 = SKY.sample_direction(d_in2 / np.linalg.norm(d_in2))
                inner.append(np.abs(_sky_texel(faces, fi, ui, vi) - _sky_texel(faces, f2, u2, v2)).mean())
        ratio = np.mean(diffs) / max(np.mean(inner), 1e-6)
        r.check(np.mean(diffs) < 6.0 or ratio < 2.0,
                f"{name}_{f}: seam mismatch (mean edge diff {np.mean(diffs):.1f}, ratio {ratio:.2f})")


def _check_sky_gl_recipe(r: Report, name: str, root: Path):
    """GL/D3D upload recipe self-test (OpenGL 4.6 table 8.19)."""
    images = {f: Image.open(root / f"{name}_{f}.png") for f in SKY.FACES}
    faces = {f: np.asarray(im, np.float64) for f, im in images.items()}
    gl = [np.asarray(im, np.float64) for im in SKY.gl_face_images(images)]
    n = gl[0].shape[0]
    rng = np.random.default_rng(7)
    ok = total = 0
    for _ in range(400):
        d = rng.standard_normal(3)
        d /= np.linalg.norm(d)
        face, u, v = SKY.sample_direction(d)
        if min(u, v, 1 - u, 1 - v) < 0.02:
            continue
        gx, gy, gz = d[0], d[2], d[1]
        ax = np.abs([gx, gy, gz])
        m = int(np.argmax(ax))
        if m == 0:
            idx, sc, tc, ma = (0 if gx > 0 else 1), (-gz if gx > 0 else gz), -gy, ax[0]
        elif m == 1:
            idx, sc, tc, ma = (2 if gy > 0 else 3), gx, (gz if gy > 0 else -gz), ax[1]
        else:
            idx, sc, tc, ma = (4 if gz > 0 else 5), (gx if gz > 0 else -gx), -gy, ax[2]
        s, t = 0.5 * (sc / ma + 1), 0.5 * (tc / ma + 1)
        a = gl[idx][min(n - 1, int(t * n)), min(n - 1, int(s * n))]
        b = _sky_texel(faces, face, u, v)
        total += 1
        ok += int(np.abs(a - b).max() < 1e-6)
    r.check(total > 0 and ok / total > 0.97, f"{name}: GL upload recipe mismatch ({ok}/{total} texels agree)")


def _sky_blur(lum: np.ndarray, sigma: float) -> np.ndarray:
    pad = max(1, int(3 * sigma))
    return N.blur_wrap(np.pad(lum, pad, mode="reflect"), sigma)[pad:-pad, pad:-pad]


def sky_overhead_detail(lum: np.ndarray) -> float:
    """Std of band-passed luminance (shapes from a few texels to ~1/20 of a
    face): ignores the smooth gradient and texel-level dither or noise."""
    s = lum.shape[1] / 512.0
    return float(np.std(_sky_blur(lum, 1.5 * s) - _sky_blur(lum, 24.0 * s)))


def sky_banding(lum: np.ndarray, run: int = 6, step: float = 2.0) -> float:
    """Fraction of texels on a band edge: a luminance step >= `step` with a
    flat run (< 0.75 apart) of `run` texels on both sides, along rows or columns."""
    edges = 0
    for m in (lum, lum.T):
        d = np.diff(m, axis=0)
        flat = np.lib.stride_tricks.sliding_window_view(np.abs(d) < 0.75, run, axis=0).all(axis=-1)
        i = np.arange(run, d.shape[0] - run)
        edges += int(((np.abs(d[i]) >= step) & flat[i - run] & flat[i + 1]).sum())
    return edges / lum.size


def _check_sky_painted(r: Report, name: str, faces):
    weights = np.array([0.299, 0.587, 0.114])
    for f in SKY.FACES:
        lum = faces[f] @ weights
        band = sky_banding(lum)
        r.check(band <= SKY_MAX_BANDING, f"{name}_{f}: banding {band:.4%} > {SKY_MAX_BANDING:.2%}")
        if f == "dn":
            continue
        part = lum if f == "up" else lum[: lum.shape[0] // 3]
        detail = sky_overhead_detail(part)
        r.check(detail >= SKY_MIN_OVERHEAD_DETAIL,
                f"{name}_{f}: flat {'overhead' if f == 'up' else 'upper third'} "
                f"(detail {detail:.2f} < {SKY_MIN_OVERHEAD_DETAIL})")


# ===========================================================================
# Sprites
# ===========================================================================

def check_sprites(r: Report):
    root = C.content_dir() / "sprites"
    specs = {s.name: s for s in SPR.SPRITES}
    for s in SPR.SPRITES:
        p = root / (s.name + ".png")
        if not r.check(p.exists(), f"sprite missing: {p.name}"):
            continue
        im = Image.open(p)
        r.check(im.mode == "RGBA", f"{p.name}: mode {im.mode} (want RGBA)")
        r.check(im.size == (s.width, s.height), f"{p.name}: size {im.size} != {(s.width, s.height)}")
        r.check(s.frames <= s.columns * s.rows, f"{s.name}: more frames than grid cells")
        a = np.asarray(im, np.float64) / 255.0
        if s.render in ("additive", "glow") and s.name != "pixel":
            # premultiplied-friendly: colour never exceeds alpha, borders are clear
            r.check(float((a[..., :3].max(axis=2) - a[..., 3]).max()) <= 0.02,
                    f"{s.name}: RGB exceeds alpha (not premultiplied-friendly)")
            if s.usage != "beam":
                for fi in range(s.frames):
                    row, col = divmod(fi, s.columns)
                    fr = a[row * s.frame_h:(row + 1) * s.frame_h, col * s.frame_w:(col + 1) * s.frame_w]
                    border = np.concatenate([fr[0], fr[-1], fr[:, 0], fr[:, -1]])
                    r.check(border[:, 3].max() < 0.02, f"{s.name} frame {fi}: non-zero alpha on the frame border")
            else:
                r.check(a[0, :, 3].max() < 0.02 and a[-1, :, 3].max() < 0.02, f"{s.name}: beam edges not clear")
                r.check(_seam_ratio(np.asarray(im)[:, :, :3]) <= 1.05, f"{s.name}: beam does not tile along u")
    gp = root / "sprites.gdf"
    if not r.check(gp.exists(), "sprites.gdf missing"):
        return
    try:
        blocks = gdf.parse(gp.read_text(encoding="utf-8"))
    except gdf.ParseError as e:
        r.check(False, f"sprites.gdf parse error: {e}")
        return
    seen = set()
    for b in blocks:
        r.check(b.type == "sprite", f"sprites.gdf: unexpected block type {b.type}")
        s = specs.get(b.name)
        if not r.check(s is not None, f"sprites.gdf: unknown sprite {b.name}"):
            continue
        seen.add(b.name)
        tex = b.get("texture", [None])[0]
        r.check(tex == f"sprites/{b.name}" and (C.content_dir() / (tex + ".png")).exists(),
                f"sprites.gdf {b.name}: bad texture {tex}")
        r.check(b.get("frames") == [s.frames], f"sprites.gdf {b.name}: frames")
        r.check(b.get("columns") == [s.columns] and b.get("rows") == [s.rows], f"sprites.gdf {b.name}: grid")
        r.check(b.get("frame_size") == [s.frame_w, s.frame_h], f"sprites.gdf {b.name}: frame_size")
        r.check(b.get("render", [None])[0] in ("additive", "alpha", "alphatest", "glow"), f"sprites.gdf {b.name}: render")
        r.check(b.get("orientation", [None])[0] in ("facing", "axial"), f"sprites.gdf {b.name}: orientation")
        r.check(b.get("loop", [None])[0] in ("true", "false"), f"sprites.gdf {b.name}: loop")
        r.check(isinstance(b.get("fps", [None])[0], (int, float)), f"sprites.gdf {b.name}: fps")
    pngs = {p.stem for p in root.glob("*.png")}
    r.check(pngs == seen, f"sprites.gdf / png mismatch: {sorted(pngs ^ seen)}")


# ===========================================================================
# Sounds
# ===========================================================================

def check_sounds(r: Report):
    root = C.content_dir() / "sounds"
    specs = {s.path: s for s in SND.SOUNDS}
    gp = root / "sounds.gdf"
    vols = {}
    if r.check(gp.exists(), "sounds.gdf missing"):
        try:
            blocks = gdf.parse(gp.read_text(encoding="utf-8"))
        except gdf.ParseError as e:
            r.check(False, f"sounds.gdf parse error: {e}")
            blocks = []
        names = set()
        for b in blocks:
            r.check(b.type == "sound", f"sounds.gdf: unexpected block type {b.type}")
            s = specs.get(b.name)
            if not r.check(s is not None, f"sounds.gdf: unknown sound {b.name}"):
                continue
            names.add(b.name)
            f = b.get("file", [None])[0]
            r.check(f == f"sounds/{b.name}.wav" and (C.content_dir() / f).exists(), f"sounds.gdf {b.name}: bad file {f}")
            vol = b.get("volume", [None])[0]
            r.check(isinstance(vol, (int, float)) and 0 < vol <= 1.0, f"sounds.gdf {b.name}: volume {vol}")
            vols[b.name] = float(vol or 0)
            r.check(b.get("loop", [None])[0] == ("true" if s.loop else "false"), f"sounds.gdf {b.name}: loop flag")
            r.check(b.get("audible", [None])[0] == s.audible, f"sounds.gdf {b.name}: audible")
            r.check(b.get("class", [None])[0] in ("footstep", "spell", "world", "ui", "voice"), f"sounds.gdf {b.name}: class")
            r.check(b.get("class", [None])[0] == s.klass, f"sounds.gdf {b.name}: class != {s.klass}")
            pr = b.get("priority", [None])[0]
            r.check(isinstance(pr, int) and 0 <= pr <= 10 and pr == s.priority, f"sounds.gdf {b.name}: priority")
        wavs = {p.relative_to(root).with_suffix("").as_posix() for p in root.rglob("*.wav")}
        r.check(wavs == names == set(specs), f"sounds.gdf / wav mismatch: {sorted((wavs | names) - (wavs & names))}")
    for s in SND.SOUNDS:
        p = root / (s.path + ".wav")
        if not r.check(p.exists(), f"sound missing: {s.path}"):
            continue
        x, sr, ch, sw = D.read_wav(p)
        r.check(ch == 1 and sw == 2, f"{s.path}: channels={ch} sampwidth={sw} (want mono 16-bit)")
        r.check(sr == s.sr, f"{s.path}: rate {sr} != {s.sr}")
        r.check(np.isfinite(x).all() and len(x) > 0, f"{s.path}: empty or non-finite")
        peak_db = 20 * math.log10(max(np.abs(x).max(), 1e-9))
        r.check(abs(peak_db - D.PEAK_DBFS) < 0.1, f"{s.path}: peak {peak_db:.2f} dBFS (want -1)")
        if s.loop:
            seam = abs(x[0] - x[-1])
            typical = np.percentile(np.abs(np.diff(x)), 99.5)
            r.check(seam <= typical + 1e-4, f"{s.path}: loop seam jump {seam:.4f} > {typical:.4f}")
        else:
            r.check(abs(x[-1]) < 0.01 and abs(x[0]) < 0.05, f"{s.path}: one-shot does not start/end near silence")
        if s.path in vols and vols[s.path] > 0:
            eff = D.loudness(x, sr, s.loop) + 20 * math.log10(vols[s.path])
            if vols[s.path] >= 0.999 and eff < s.target - 1.5:
                r.warn(f"{s.path}: {eff:.1f} LUFS at full volume, below target {s.target}")
            else:
                r.check(abs(eff - s.target) <= 1.5, f"{s.path}: effective loudness {eff:.1f} vs target {s.target}")
    check_voices(r)
    check_surfaces(r)


# The voice set on disk (160 lines at 22050 Hz, 16-bit: about 0.95 s each on average).
VOICE_BUDGET_BYTES = 7_500_000


def check_voices(r: Report):
    """voices.gdf <-> the voice specs <-> the files: the ten roster characters
    with their sides, the sixteen ids in order, sound names, caption lengths,
    WAV rate and duration, the size of the set."""
    try:
        voices = VOICE.load_script()
    except VOICE.ScriptError as e:
        r.check(False, f"voices.gdf: {e}")
        return
    r.check([v.character for v in voices] == list(CH.ROSTER),
            f"voices.gdf: characters {[v.character for v in voices]} != roster {list(CH.ROSTER)}")
    r.check(set(VOICE.TIMBRES) == set(CH.ROSTER), "voice.py: TIMBRES do not cover the roster")
    specs = {s.path: s for s in SND.SOUNDS}
    root = C.content_dir() / "sounds"
    lo_words, hi_words = VOICE.CAPTION_WORDS
    for v in voices:
        side = "covenant" if v.character in CH.COVENANT else "wardens"
        r.check(v.side == side, f"voices.gdf {v.character}: side {v.side!r} (want {side})")
        r.check(bool(v.display_name) and bool(v.direction), f"voices.gdf {v.character}: display_name/direction missing")
        r.check([ln.id for ln in v.lines] == list(VOICE.IDS),
                f"voices.gdf {v.character}: line ids {[ln.id for ln in v.lines]} != {list(VOICE.IDS)}")
        for ln in v.lines:
            where = f"voices.gdf {v.character}/{ln.id}"
            r.check(ln.sound == f"voice/{v.character}/{ln.id}", f"{where}: sound {ln.sound!r}")
            words = len(ln.text.split())
            if ln.id in VOICE.NONVERBAL:
                r.check(ln.text == "", f"{where}: a non-verbal line has no caption")
            else:
                r.check(lo_words <= words <= hi_words, f"{where}: caption has {words} words ({lo_words}-{hi_words})")
            s = specs.get(ln.sound)
            if not r.check(s is not None and s.klass == "voice" and s.sr == VOICE.VOICE_SR,
                           f"{where}: no 22050 Hz voice spec for {ln.sound}"):
                continue
            p = root / (ln.sound + ".wav")
            if p.exists():
                x, sr, _, _ = D.read_wav(p)
                secs = len(x) / sr
                r.check(VOICE.MIN_SECONDS <= secs <= VOICE.MAX_SECONDS, f"{ln.sound}: {secs:.2f} s outside "
                        f"{VOICE.MIN_SECONDS}-{VOICE.MAX_SECONDS} s")
    vroot = root / "voice"
    size = sum(p.stat().st_size for p in vroot.rglob("*.wav")) if vroot.exists() else 0
    r.check(size <= VOICE_BUDGET_BYTES, f"voice set is {size / 1e6:.2f} MB (budget {VOICE_BUDGET_BYTES / 1e6:.1f} MB)")


# surfaces.gdf: ids are file order (game/shared/surfaces.h); new surfaces are appended only.
SURFACE_ORDER = ("stone", "wood", "metal", "dirt", "grass", "plaster", "glass", "water", "sky", "none",
                 "snow", "ice", "carpet", "mud")


def check_surfaces(r: Report):
    """Every sound surfaces.gdf names exists in sounds.gdf; the surface order
    and the keys of the appended surfaces."""
    p = C.CONTENT_DIR / "defs" / "surfaces.gdf"
    try:
        blocks = gdf.parse(p.read_text(encoding="utf-8"))
    except (OSError, gdf.ParseError) as e:
        r.check(False, f"surfaces.gdf: {e}")
        return
    names = [b.name for b in blocks]
    r.check(tuple(names[:len(SURFACE_ORDER)]) == SURFACE_ORDER,
            f"surfaces.gdf: order {names} must start with {list(SURFACE_ORDER)} (ids are file order)")
    sounds = {s.path for s in SND.SOUNDS}
    keys = {k for k, _ in blocks[0].entries} if blocks else set()
    for b in blocks:
        refs = list(b.get("footsteps", [])) + [b.get(k, [""])[0] for k in ("land_sound", "impact_sound")]
        for ref in refs:
            r.check(ref == "" or ref in sounds, f"surfaces.gdf {b.name}: unknown sound {ref!r}")
        if b.name in SURFACE_ORDER[10:]:
            r.check({k for k, _ in b.entries} == keys, f"surfaces.gdf {b.name}: keys differ from stone's")
            r.check(len(b.get("footsteps", [])) > 0, f"surfaces.gdf {b.name}: no footsteps")


# ===========================================================================
# glTF
# ===========================================================================

COMP = {5120: ("<i1", 1), 5121: ("<u1", 1), 5122: ("<i2", 2), 5123: ("<u2", 2), 5125: ("<u4", 4), 5126: ("<f4", 4)}
NCOMP = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT2": 4, "MAT3": 9, "MAT4": 16}


class Gltf:
    def __init__(self, path: Path):
        self.path = path
        self.doc = json.loads(path.read_text(encoding="utf-8"))
        self.buffers = []
        for b in self.doc.get("buffers", []):
            uri = b.get("uri", "")
            if uri.startswith("data:"):
                self.buffers.append(base64.b64decode(uri.split(",", 1)[1]))
            else:
                self.buffers.append((path.parent / uri).read_bytes())

    def accessor(self, i: int) -> np.ndarray:
        acc = self.doc["accessors"][i]
        view = self.doc["bufferViews"][acc["bufferView"]]
        dt, size = COMP[acc["componentType"]]
        n = NCOMP[acc["type"]]
        start = view.get("byteOffset", 0) + acc.get("byteOffset", 0)
        stride = view.get("byteStride", size * n)
        buf = self.buffers[view["buffer"]]
        if stride == size * n:
            raw = np.frombuffer(buf, dt, count=acc["count"] * n, offset=start)
            return raw.reshape(acc["count"], n) if n > 1 else raw
        rows = [np.frombuffer(buf, dt, count=n, offset=start + k * stride) for k in range(acc["count"])]
        return np.array(rows)


def check_gltf_structure(r: Report, g: Gltf):
    d = g.doc
    name = g.path.name
    r.check(d.get("asset", {}).get("version") == "2.0", f"{name}: asset.version must be 2.0")
    r.check(len(d.get("buffers", [])) == 1 and d["buffers"][0].get("uri", "").startswith("data:"),
            f"{name}: expected one embedded base64 buffer")
    for bi, b in enumerate(d.get("buffers", [])):
        r.check(len(g.buffers[bi]) == b["byteLength"], f"{name}: buffer {bi} byteLength mismatch")
    vertex_views, index_views, other_views = set(), set(), set()
    for m in d.get("meshes", []):
        for p in m["primitives"]:
            for a in p["attributes"].values():
                vertex_views.add(d["accessors"][a]["bufferView"])
            if "indices" in p:
                index_views.add(d["accessors"][p["indices"]]["bufferView"])
    for s in d.get("skins", []):
        other_views.add(d["accessors"][s["inverseBindMatrices"]]["bufferView"])
    for an in d.get("animations", []):
        for smp in an["samplers"]:
            other_views.add(d["accessors"][smp["input"]]["bufferView"])
            other_views.add(d["accessors"][smp["output"]]["bufferView"])
    for vi, v in enumerate(d["bufferViews"]):
        end = v.get("byteOffset", 0) + v["byteLength"]
        r.check(end <= len(g.buffers[v["buffer"]]), f"{name}: bufferView {vi} out of range")
        if vi in vertex_views:
            r.check(v.get("target") == 34962, f"{name}: vertex bufferView {vi} needs target ARRAY_BUFFER")
            r.check(v.get("byteOffset", 0) % 4 == 0, f"{name}: vertex bufferView {vi} not 4-byte aligned")
            if "byteStride" in v:
                r.check(4 <= v["byteStride"] <= 252 and v["byteStride"] % 4 == 0, f"{name}: bad byteStride")
        elif vi in index_views:
            r.check(v.get("target") == 34963, f"{name}: index bufferView {vi} needs ELEMENT_ARRAY_BUFFER")
            r.check("byteStride" not in v, f"{name}: index bufferView {vi} must not have byteStride")
        elif vi in other_views:
            r.check("target" not in v, f"{name}: animation/skin bufferView {vi} must not have a target")
    for ai, acc in enumerate(d["accessors"]):
        v = d["bufferViews"][acc["bufferView"]]
        dt, size = COMP.get(acc["componentType"], (None, 0))
        r.check(dt is not None and acc["type"] in NCOMP, f"{name}: accessor {ai} bad type")
        if dt is None:
            continue
        elem = size * NCOMP[acc["type"]]
        stride = v.get("byteStride", elem)
        need = acc.get("byteOffset", 0) + stride * (acc["count"] - 1) + elem
        r.check(need <= v["byteLength"], f"{name}: accessor {ai} overruns its bufferView")
        r.check((v.get("byteOffset", 0) + acc.get("byteOffset", 0)) % size == 0, f"{name}: accessor {ai} misaligned")
        data = g.accessor(ai).astype(np.float64)
        if acc["componentType"] == 5126:
            r.check(np.isfinite(data).all(), f"{name}: accessor {ai} has non-finite values")
        if "min" in acc or "max" in acc:
            flat = data.reshape(acc["count"], -1)
            r.check(np.allclose(flat.min(axis=0), acc["min"], atol=1e-6) and
                    np.allclose(flat.max(axis=0), acc["max"], atol=1e-6), f"{name}: accessor {ai} min/max mismatch")
    for mi, m in enumerate(d.get("meshes", [])):
        for p in m["primitives"]:
            at = p["attributes"]
            r.check("POSITION" in at, f"{name}: mesh {m.get('name')} has no POSITION")
            pacc = d["accessors"][at["POSITION"]]
            r.check("min" in pacc and "max" in pacc, f"{name}: POSITION accessor needs min/max")
            r.check(pacc["type"] == "VEC3" and pacc["componentType"] == 5126, f"{name}: POSITION must be FLOAT VEC3")
            nv = pacc["count"]
            for key, acc_i in at.items():
                r.check(d["accessors"][acc_i]["count"] == nv, f"{name}: {key} count != POSITION count")
            if "NORMAL" in at:
                nrm = g.accessor(at["NORMAL"]).astype(np.float64)
                r.check(np.allclose(np.linalg.norm(nrm, axis=1), 1.0, atol=1e-3), f"{name}: normals not unit length")
            if "TEXCOORD_0" in at:
                uv = g.accessor(at["TEXCOORD_0"])
                r.check(uv.min() >= 0.0 and uv.max() <= 1.0, f"{name}: UVs outside [0,1] atlas")
            idx = g.accessor(p["indices"])
            iacc = d["accessors"][p["indices"]]
            r.check(iacc["componentType"] in (5121, 5123, 5125) and iacc["type"] == "SCALAR", f"{name}: bad index accessor")
            r.check(len(idx) % 3 == 0 and idx.max() < nv, f"{name}: bad indices in {m.get('name')}")
            r.check(p.get("mode", 4) == 4, f"{name}: primitives must be triangles")
            if "material" in p:
                r.check(p["material"] < len(d.get("materials", [])), f"{name}: bad material index")
    # node hierarchy: every node has at most one parent, no cycles
    parent = {}
    for ni, n in enumerate(d["nodes"]):
        for c in n.get("children", []):
            r.check(c not in parent, f"{name}: node {c} has two parents")
            parent[c] = ni
        r.check("mesh" not in n or n["mesh"] < len(d["meshes"]), f"{name}: node {ni} bad mesh ref")
        if "skin" in n:
            r.check(n["skin"] < len(d.get("skins", [])) and "mesh" in n, f"{name}: node {ni} bad skin ref")
    for ni in range(len(d["nodes"])):
        seen, cur = set(), ni
        while cur in parent:
            r.check(cur not in seen, f"{name}: node cycle")
            if cur in seen:
                break
            seen.add(cur)
            cur = parent[cur]


def check_skin(r: Report, g: Gltf, mesh_names=None):
    d = g.doc
    name = g.path.name
    skins = d.get("skins", [])
    if not r.check(len(skins) == 1, f"{name}: expected exactly one skin"):
        return
    skin = skins[0]
    joints = skin["joints"]
    r.check(len(set(joints)) == len(joints) and all(0 <= j < len(d["nodes"]) for j in joints), f"{name}: bad skin joints")
    r.check(skin.get("skeleton") in joints, f"{name}: skin.skeleton must be a joint")
    ibm = g.accessor(skin["inverseBindMatrices"])
    iacc = d["accessors"][skin["inverseBindMatrices"]]
    r.check(iacc["type"] == "MAT4" and iacc["componentType"] == 5126 and iacc["count"] == len(joints),
            f"{name}: inverseBindMatrices must be FLOAT MAT4 x joints")
    # IBM must invert the bind world transform of each joint
    world = _node_world(d)
    for k, j in enumerate(joints):
        m = ibm[k].reshape(4, 4).T
        r.check(np.allclose(m @ world[j], np.eye(4), atol=1e-4), f"{name}: IBM of joint {d['nodes'][j].get('name')} wrong")
    for n in d["nodes"]:
        if "skin" not in n:
            continue
        mesh = d["meshes"][n["mesh"]]
        for p in mesh["primitives"]:
            at = p["attributes"]
            if not r.check("JOINTS_0" in at and "WEIGHTS_0" in at, f"{name}: skinned mesh lacks JOINTS_0/WEIGHTS_0"):
                continue
            jacc, wacc = d["accessors"][at["JOINTS_0"]], d["accessors"][at["WEIGHTS_0"]]
            r.check(jacc["type"] == "VEC4" and jacc["componentType"] in (5121, 5123), f"{name}: JOINTS_0 type")
            r.check(wacc["type"] == "VEC4" and wacc["componentType"] == 5126, f"{name}: WEIGHTS_0 type")
            jv, wv = g.accessor(at["JOINTS_0"]), g.accessor(at["WEIGHTS_0"]).astype(np.float64)
            r.check(jv.max() < len(joints), f"{name}: joint index >= joint count in {mesh['name']}")
            r.check(np.allclose(wv.sum(axis=1), 1.0, atol=2e-3), f"{name}: weights do not sum to 1 in {mesh['name']}")
            r.check(((wv > 0).sum(axis=1) <= 2).all(), f"{name}: more than 2 influences per vertex in {mesh['name']}")
            r.check((wv >= 0).all(), f"{name}: negative weights")
            # unused influence slots must point at joint 0 with weight 0
            r.check(np.all(jv[wv == 0] == 0), f"{name}: zero-weight slots should use joint 0")


def _node_world(d):
    n = len(d["nodes"])
    parent = {}
    for i, node in enumerate(d["nodes"]):
        for c in node.get("children", []):
            parent[c] = i

    def local(i):
        node = d["nodes"][i]
        if "matrix" in node:
            return np.array(node["matrix"], np.float64).reshape(4, 4).T
        t = np.array(node.get("translation", [0, 0, 0]), np.float64)
        q = np.array(node.get("rotation", [0, 0, 0, 1]), np.float64)
        s = np.array(node.get("scale", [1, 1, 1]), np.float64)
        x, y, z, w = q
        rm = np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                       [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                       [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])
        m = np.eye(4)
        m[:3, :3] = rm * s[None, :]
        m[:3, 3] = t
        return m
    cache = {}

    def world(i):
        if i not in cache:
            cache[i] = (world(parent[i]) @ local(i)) if i in parent else local(i)
        return cache[i]
    return [world(i) for i in range(n)]


def check_animations(r: Report, g: Gltf, expected: dict):
    d = g.doc
    name = g.path.name
    anims = {a["name"]: a for a in d.get("animations", [])}
    r.check(set(anims) == set(expected), f"{name}: animations {sorted(anims)} != {sorted(expected)}")
    for an, a in anims.items():
        for smp in a["samplers"]:
            r.check(smp.get("interpolation", "LINEAR") == "LINEAR", f"{name}/{an}: interpolation must be LINEAR")
            tin = d["accessors"][smp["input"]]
            r.check("min" in tin and "max" in tin, f"{name}/{an}: sampler input needs min/max")
            t = g.accessor(smp["input"]).astype(np.float64)
            out = g.accessor(smp["output"]).astype(np.float64)
            r.check(len(out) == len(t), f"{name}/{an}: sampler output count != input count")
            r.check(np.all(np.diff(t) > 0), f"{name}/{an}: times not increasing")
            # 30 fps keys; the final step may be shorter when the duration is not a whole frame
            r.check(np.allclose(np.diff(t)[:-1], 1.0 / 30.0, atol=1e-5) and np.diff(t)[-1] <= 1.0 / 30.0 + 1e-5,
                    f"{name}/{an}: not sampled at 30 fps")
            if an in expected:
                r.check(abs(t[-1] - expected[an]) < 1e-4 and abs(t[0]) < 1e-9,
                        f"{name}/{an}: duration {t[-1]:.3f} != {expected[an]}")
        for ch in a["channels"]:
            tgt = ch["target"]
            r.check(0 <= tgt.get("node", -1) < len(d["nodes"]), f"{name}/{an}: bad channel node")
            r.check(tgt.get("path") in ("translation", "rotation", "scale"), f"{name}/{an}: bad channel path")
            smp = a["samplers"][ch["sampler"]]
            out_acc = d["accessors"][smp["output"]]
            want = "VEC4" if tgt.get("path") == "rotation" else "VEC3"
            r.check(out_acc["type"] == want, f"{name}/{an}: {tgt.get('path')} output must be {want}")
            if tgt.get("path") == "rotation":
                q = g.accessor(smp["output"]).astype(np.float64)
                r.check(np.allclose(np.linalg.norm(q, axis=1), 1.0, atol=1e-3), f"{name}/{an}: non-unit quaternions")
        targets = [(c["target"]["node"], c["target"]["path"]) for c in a["channels"]]
        r.check(len(set(targets)) == len(targets), f"{name}/{an}: duplicate channel targets")


def triangle_counts(g: Gltf) -> dict:
    out = {}
    for m in g.doc.get("meshes", []):
        out[m["name"]] = sum(g.doc["accessors"][p["indices"]]["count"] // 3 for p in m["primitives"])
    return out


def check_gqc(r: Report, gqc: Path, g: Gltf):
    try:
        blocks = gdf.parse(gqc.read_text(encoding="utf-8"))
    except gdf.ParseError as e:
        r.check(False, f"{gqc.name}: parse error {e}")
        return
    if not r.check(len(blocks) == 1 and blocks[0].type == "model", f"{gqc.name}: expected one model block"):
        return
    b = blocks[0]
    d = g.doc
    src = b.get("source", [None])[0]
    r.check(src is not None and (C.content_dir() / src).resolve() == g.path.resolve(), f"{gqc.name}: source {src}")
    r.check(b.get("scale") == [39.3701], f"{gqc.name}: scale must be 39.3701")
    mesh_names = {m["name"] for m in d["meshes"]}
    node_names = {n.get("name") for n in d["nodes"]}
    anim_frames = {}
    for a in d.get("animations", []):
        t = g.accessor(a["samplers"][0]["input"])
        anim_frames[a["name"]] = len(t)
    lods = b.get_all("lod")
    r.check(len(lods) >= 1, f"{gqc.name}: no lod entries")
    for i, lod in enumerate(lods):
        r.check(lod[0] == i and lod[1] in mesh_names, f"{gqc.name}: lod {lod} does not name a glTF mesh")
        if i > 0:
            r.check(len(lod) == 3 and 0 < lod[2] < 1, f"{gqc.name}: lod {i} needs a min screen height fraction")
    for an in b.get_all("anim"):
        r.check(an[0] in anim_frames, f"{gqc.name}: anim {an[0]} not in glTF")
        r.check(len(an) == 1 or an[1:] == ["loop"], f"{gqc.name}: anim flags {an[1:]}")
    joint_names = set(node_names)
    if d.get("skins"):
        joint_names = {d["nodes"][j]["name"] for j in d["skins"][0]["joints"]}
    for hb in b.get_all("hitbox"):
        bone = hb.get("bone", [None])[0]
        r.check(bone in joint_names, f"{gqc.name}: hitbox bone {bone} not a joint")
        r.check(hb.get("group", [None])[0] in ("generic", "head", "chest", "stomach", "arm", "leg"),
                f"{gqc.name}: bad hitbox group")
        mins, maxs = hb.get("mins"), hb.get("maxs")
        r.check(mins and maxs and len(mins) == 3 and len(maxs) == 3 and all(a < c for a, c in zip(mins, maxs)),
                f"{gqc.name}: hitbox {bone} mins/maxs invalid")
    for at in b.get_all("attachment"):
        bone = at.get("bone", [None])[0]
        r.check(bone in joint_names, f"{gqc.name}: attachment bone {bone} not found")
        r.check(at.get("name") and len(at.get("offset", [])) == 3, f"{gqc.name}: attachment fields")
    for ev in b.get_all("event"):
        an = ev.get("anim", [None])[0]
        fr = ev.get("frame", [None])[0]
        r.check(an in anim_frames and isinstance(fr, int) and 0 <= fr < anim_frames.get(an, 0),
                f"{gqc.name}: event {ev.entries} invalid")


EXPECTED_BLOCKOUT_JOINTS = [
    "root", "pelvis", "spine", "chest", "neck", "head",
    "clavicle_l", "upper_arm_l", "forearm_l", "hand_l", "clavicle_r", "upper_arm_r", "forearm_r", "hand_r",
    "thigh_l", "shin_l", "foot_l", "thigh_r", "shin_r", "foot_r",
]


CHARACTER_ANIMS = {name: seconds for name, seconds, _loop, _fn in CL.ANIMS}     # assets/clips.py: every character's


def _rig(g: Gltf) -> dict:
    """A character's bind pose and animation keys by joint name: what two
    models on the same rig have in common."""
    d = g.doc
    names = [n.get("name") for n in d["nodes"]]
    rig = {("bind", names[j]): np.array(d["nodes"][j].get("translation", [0, 0, 0])) for j in d["skins"][0]["joints"]}
    for a in d.get("animations", []):
        for ch in a["channels"]:
            tgt = ch["target"]
            rig[(a["name"], names[tgt["node"]], tgt["path"])] = g.accessor(a["samplers"][ch["sampler"]]["output"])
    return rig


def _lowest_point(g: Gltf, anim: dict) -> float:
    """Height in metres of the lowest LOD0 vertex over the keys of an
    animation, skinned the way the engine does it."""
    d = g.doc
    skin = d["skins"][0]
    ibm = g.accessor(skin["inverseBindMatrices"]).astype(np.float64).reshape(-1, 4, 4).transpose(0, 2, 1)
    at = next(m for m in d["meshes"] if m["name"] == "Body_LOD0")["primitives"][0]["attributes"]
    pos = g.accessor(at["POSITION"]).astype(np.float64)
    pos = np.c_[pos, np.ones(len(pos))]
    jv, wv = g.accessor(at["JOINTS_0"]), g.accessor(at["WEIGHTS_0"]).astype(np.float64)
    keys = [(ch["target"]["node"], ch["target"]["path"], g.accessor(anim["samplers"][ch["sampler"]]["output"]))
            for ch in anim["channels"]]
    lowest = math.inf
    for frame in range(len(keys[0][2])):
        nodes = [dict(n) for n in d["nodes"]]
        for node, path, out in keys:
            nodes[node][path] = out[frame]
        world = _node_world({"nodes": nodes})
        mats = np.array([world[j] @ ibm[k] for k, j in enumerate(skin["joints"])])
        y = sum(wv[:, c] * np.einsum("nj,nj->n", mats[jv[:, c], 1, :], pos) for c in range(4))
        lowest = min(lowest, float(y.min()))
    return lowest


def _gqc_body(gqc: Path) -> list | None:
    """What a .gqc says besides naming its source file; None if it cannot be read."""
    try:
        return [e for e in gdf.parse(gqc.read_text(encoding="utf-8"))[0].entries if e[0] != "source"]
    except (OSError, IndexError, gdf.ParseError):
        return None


def _check_faction_character(r: Report, name: str, blockout: Gltf):
    """A faction model is the blockout's rig (skeleton, animations, hit boxes,
    attachments, events) under its own robed mesh and atlas."""
    p = blockout.path.with_name(f"{name}.gltf")
    if not r.check(p.exists(), f"{name}.gltf missing"):
        return
    g = Gltf(p)
    check_gltf_structure(r, g)
    check_skin(r, g)
    joints = [g.doc["nodes"][j]["name"] for j in g.doc["skins"][0]["joints"]]
    rig, base = _rig(g), _rig(blockout)
    same_rig = joints == EXPECTED_BLOCKOUT_JOINTS and rig.keys() == base.keys()
    r.check(same_rig and all(np.array_equal(rig[k], base[k]) for k in rig),
            f"{name}: skeleton or animations differ from the blockout's")
    tri, base_tri = triangle_counts(g), triangle_counts(blockout)
    r.check(tri.keys() == base_tri.keys(), f"{name}: meshes {sorted(tri)}")
    for lod, count in tri.items():
        r.check(count <= 2 * base_tri.get(lod, 0), f"{name} {lod}: {count} tris, over twice the blockout's")
    skinned = [n for n in g.doc["nodes"] if "mesh" in n]
    r.check(len(skinned) == 3 and all(n.get("skin") == 0 for n in skinned), f"{name}: every LOD must use the skin")
    mats = [m["name"] for m in g.doc.get("materials", [])]
    r.check(mats == [f"models/{name}"], f"{name} materials {mats}")
    check_animations(r, g, CHARACTER_ANIMS)
    for a in g.doc.get("animations", []):
        if a["name"] in CL.DEATHS:               # the corpse lies on its cloak
            continue
        low = _lowest_point(g, a)                # kneeling, the robe lies on the floor
        limit = (CK.MAX_KNEEL_SINK + 0.05) / 39.3701 if a["name"] in CL.KNEELING else 0.005
        r.check(low > -limit, f"{name}/{a['name']}: cloth or feet {-low:.3f} m below the floor")
    gq = p.with_suffix(".gqc")
    if r.check(gq.exists(), f"{name}.gqc missing"):
        check_gqc(r, gq, g)
        body = _gqc_body(gq)
        r.check(body is not None and body == _gqc_body(blockout.path.with_suffix(".gqc")),
                f"{name}.gqc: lods, anims, hit boxes, attachments or events differ from blockout.gqc")


ROSTER_MAX_TRIANGLES = {"Body_LOD0": 2 * CK.MAX_TRIANGLES[0], "Body_LOD1": CK.MAX_TRIANGLES[1],
                        "Body_LOD2": CK.MAX_TRIANGLES[2]}                         # LOD0 with its outline shell
MAX_BONES = 48                                                                    # gmdl::kMaxBones
ROSTER_MAX_SINK = (CK.MAX_SINK + CK.OUTLINE + 0.05) / 39.3701                     # metres
ROSTER_MAX_KNEEL_SINK = (CK.MAX_KNEEL_SINK + CK.OUTLINE + 0.05) / 39.3701         # metres, clips.KNEELING
STRICT_SCHEMES = "GRIM_STRICT_SCHEMES"   # = 1: a roster module still marked SCHEME_PENDING fails


def _gqc_entries(gqc: Path, keys: tuple) -> list | None:
    """The entries of a .gqc under `keys`, in order; None if it cannot be read."""
    body = _gqc_body(gqc)
    return None if body is None else [e for e in body if e[0] in keys]


def _check_roster_character(r: Report, name: str, blockout: Gltf):
    """A roster character (assets/characters): the blockout's joints first, then her own swinging
    ones; the blockout's clips, hit boxes, attachments and events (the server traces one hit box
    table for every character); three LODs under the kit's triangle limits; nothing below the floor."""
    p = blockout.path.with_name(f"{name}.gltf")
    if not r.check(p.exists(), f"{name}.gltf missing"):
        return
    g = Gltf(p)
    check_gltf_structure(r, g)
    check_skin(r, g)
    joints = [g.doc["nodes"][j]["name"] for j in g.doc["skins"][0]["joints"]]
    base = len(EXPECTED_BLOCKOUT_JOINTS)
    r.check(joints[:base] == EXPECTED_BLOCKOUT_JOINTS, f"{name}: the first joints are not the blockout's")
    r.check(len(joints) <= MAX_BONES and len(set(joints)) == len(joints), f"{name}: {len(joints)} joints")
    rig, base_rig = _rig(g), _rig(blockout)
    r.check(all(np.allclose(rig[("bind", j)], base_rig[("bind", j)], atol=1e-6) for j in EXPECTED_BLOCKOUT_JOINTS
                if ("bind", j) in rig), f"{name}: a blockout joint has moved (the hit boxes would not fit)")
    tri = triangle_counts(g)
    r.check(set(tri) == set(ROSTER_MAX_TRIANGLES), f"{name}: meshes {sorted(tri)}")
    for lod, limit in ROSTER_MAX_TRIANGLES.items():
        r.check(0 < tri.get(lod, 0) <= limit, f"{name} {lod}: {tri.get(lod, 0)} tris (limit {limit})")
    skinned = [n for n in g.doc["nodes"] if "mesh" in n]
    r.check(len(skinned) == 3 and all(n.get("skin") == 0 for n in skinned), f"{name}: every LOD must use the skin")
    mats = [m["name"] for m in g.doc.get("materials", [])]
    r.check(mats == [f"models/{name}"], f"{name} materials {mats}")
    check_animations(r, g, CHARACTER_ANIMS)
    for a in g.doc.get("animations", []):
        if a["name"] in CL.DEATHS:               # the corpse lies on its clothes
            continue
        low = _lowest_point(g, a)                # the kit's limit, plus the outline shell around the body
        limit = ROSTER_MAX_KNEEL_SINK if a["name"] in CL.KNEELING else ROSTER_MAX_SINK
        r.check(low > -limit, f"{name}/{a['name']}: cloth, hair or feet {-low:.3f} m below the floor")
    _check_scheme(r, name)
    gq = p.with_suffix(".gqc")
    if r.check(gq.exists(), f"{name}.gqc missing"):
        check_gqc(r, gq, g)
        shared = ("anim", "hitbox", "attachment", "event")
        own = _gqc_entries(gq, shared)
        r.check(own is not None and own == _gqc_entries(blockout.path.with_suffix(".gqc"), shared),
                f"{name}.gqc: anims, hit boxes, attachments or events differ from blockout.gqc")


def _check_scheme(r: Report, name: str):
    """The value rule of the team schemes (characters/kit.py): light Wardens, dark Covenant. A
    module marked SCHEME_PENDING (not yet converted) only warns, unless GRIM_STRICT_SCHEMES=1."""
    import os
    mod = CH.load(name)
    problem = CK._value_problem(mod)
    pending = getattr(mod, "SCHEME_PENDING", False)
    if pending:
        r.check(os.environ.get(STRICT_SCHEMES) != "1", f"{name}: SCHEME_PENDING is still set ({STRICT_SCHEMES}=1)")
        if problem:
            r.warn(f"{name} (scheme pending): {problem}")
        return
    r.check(problem is None, f"{name}: {problem}")


def _check_focus(r: Report, name: str, root: Path):
    """A held focus (foci.py): rigid, 120-400 triangles, the shared atlas, a tip attachment."""
    p = root / "world" / f"w_{name}.gltf"
    if not r.check(p.exists(), f"w_{name}.gltf missing"):
        return
    g = Gltf(p)
    check_gltf_structure(r, g)
    r.check(not g.doc.get("skins"), f"w_{name}: a held focus must not be skinned")
    total = sum(triangle_counts(g).values())
    r.check(120 <= total <= FOCI.MAX_TRIANGLES, f"w_{name}: {total} tris outside 120-{FOCI.MAX_TRIANGLES}")
    mats = [m["name"] for m in g.doc.get("materials", [])]
    r.check(mats == [f"models/{FOCI.ATLAS}"], f"w_{name} materials {mats}")
    gq = p.with_suffix(".gqc")
    if r.check(gq.exists(), f"w_{name}.gqc missing"):
        check_gqc(r, gq, g)
        r.check("attachment { name tip " in gq.read_text(encoding="utf-8"), f"w_{name}.gqc: no 'tip' attachment")


def check_roster_table(r: Report):
    """game/client/cl_roster.cpp draws the models the characters package generates, in its order."""
    src = C.REPO_ROOT / "game" / "client" / "cl_roster.cpp"
    if not r.check(src.exists(), f"{src.name} missing"):
        return
    text = src.read_text(encoding="utf-8")
    for table, names in (("kCovenant", CH.COVENANT), ("kWardens", CH.WARDENS)):
        m = re.search(rf"{table}\[kRosterPerTeam\] = \{{(.*?)\}};", text, re.S)
        found = re.findall(r'"characters/(\w+)"', m.group(1)) if m else []
        r.check(tuple(found) == tuple(names), f"cl_roster.cpp {table} {found} != characters package {list(names)}")


def _check_item_viewmodel(r: Report, item: str, root: Path):
    """An item's first-person model (assets/viewmodels): the shared arm rig first, a model and atlas
    of its own, and exactly the clips its module lists, at their lengths."""
    name = f"v_{item}"
    p = root / "viewmodels" / f"{name}.gltf"
    if not r.check(p.exists(), f"{name}.gltf missing"):
        return
    g = Gltf(p)
    check_gltf_structure(r, g)
    check_skin(r, g)
    joints = [g.doc["nodes"][j]["name"] for j in g.doc["skins"][0]["joints"]]
    r.check(joints[:4] == ["root", "arm_r", "hand_r", "staff"] and len(joints) <= MAX_BONES, f"{name} joints {joints}")
    total = sum(triangle_counts(g).values())
    r.check(800 <= total <= 4000, f"{name} {total} tris outside 800-4000")
    mats = [m["name"] for m in g.doc.get("materials", [])]
    r.check(mats == [f"models/{name}"], f"{name} materials {mats}")
    mod = VM.load(item)
    r.check(mod.NAME == name, f"{item}.py: NAME {mod.NAME!r} is not {name!r}")
    check_animations(r, g, {clip: seconds for clip, seconds, _loop, _fn in mod.ANIMS})
    gq = p.with_suffix(".gqc")
    if r.check(gq.exists(), f"{name}.gqc missing"):
        check_gqc(r, gq, g)


def check_item_table(r: Report):
    """Every item with a module in the viewmodels package is an item of items.gdf that names the
    module's model, and items.gdf names no viewmodel that is not generated."""
    path = C.CONTENT_DIR / "defs" / "items.gdf"  # written by hand: the repository's, wherever the art goes
    if not r.check(path.exists(), "defs/items.gdf missing"):
        return
    used = {b.name: b.get("viewmodel", [""])[0] for b in gdf.parse(path.read_text(encoding="utf-8")) if b.type == "item"}
    for item in VM.ITEMS:
        r.check(used.get(item) == f"models/viewmodels/v_{item}",
                f"items.gdf: item {item} has viewmodel {used.get(item)!r}, not models/viewmodels/v_{item}")
    generated = {f"models/viewmodels/v_{item}" for item in VM.ITEMS} | {"models/viewmodels/v_staff", ""}
    for item, model in used.items():
        r.check(model in generated, f"items.gdf: item {item} names {model}, which is not generated")


def check_models(r: Report):
    root = C.content_dir() / "models"
    # --- blockout
    p = root / "characters" / "blockout.gltf"
    if r.check(p.exists(), "blockout.gltf missing"):
        g = Gltf(p)
        check_gltf_structure(r, g)
        check_skin(r, g)
        joints = [g.doc["nodes"][j]["name"] for j in g.doc["skins"][0]["joints"]]
        r.check(15 <= len(joints) <= 20 and joints == EXPECTED_BLOCKOUT_JOINTS, f"blockout: joints {joints}")
        tri = triangle_counts(g)
        r.check(set(tri) == {"Body_LOD0", "Body_LOD1", "Body_LOD2"}, f"blockout: meshes {sorted(tri)}")
        l0 = tri.get("Body_LOD0", 0)
        r.check(1500 <= l0 <= 2200, f"blockout LOD0 {l0} tris outside 1500-2200")
        r.check(0.4 <= tri.get("Body_LOD1", 0) / max(l0, 1) <= 0.65, f"blockout LOD1 ratio {tri.get('Body_LOD1', 0) / max(l0, 1):.2f}")
        r.check(0.15 <= tri.get("Body_LOD2", 0) / max(l0, 1) <= 0.35, f"blockout LOD2 ratio {tri.get('Body_LOD2', 0) / max(l0, 1):.2f}")
        skinned = [n for n in g.doc["nodes"] if "mesh" in n]
        r.check(len(skinned) == 3 and all(n.get("skin") == 0 for n in skinned), "blockout: every LOD must use the skin")
        pos = g.accessor(g.doc["meshes"][0]["primitives"][0]["attributes"]["POSITION"])
        height = float(pos[:, 1].max() - min(0.0, pos[:, 1].min()))
        r.check(abs(height - 72 / 39.3701) < 0.03, f"blockout height {height:.3f} m (want ~1.83)")
        r.check(pos[:, 1].min() > -0.005, "blockout: geometry below the ground plane at bind pose")
        mats = [m["name"] for m in g.doc.get("materials", [])]
        r.check(mats == ["models/blockout"], f"blockout materials {mats}")
        check_animations(r, g, CHARACTER_ANIMS)
        gq = p.with_suffix(".gqc")
        if r.check(gq.exists(), "blockout.gqc missing"):
            check_gqc(r, gq, g)
        for name in FACTION_CHARACTERS:
            _check_faction_character(r, name, g)
        for name in CH.ROSTER:
            _check_roster_character(r, name, g)
    check_roster_table(r)
    # --- viewmodel
    p = root / "viewmodels" / "v_staff.gltf"
    if r.check(p.exists(), "v_staff.gltf missing"):
        g = Gltf(p)
        check_gltf_structure(r, g)
        check_skin(r, g)
        joints = [g.doc["nodes"][j]["name"] for j in g.doc["skins"][0]["joints"]]
        r.check(joints == ["root", "arm_r", "hand_r", "staff"], f"v_staff joints {joints}")
        total = sum(triangle_counts(g).values())
        r.check(2500 <= total <= 4000, f"v_staff {total} tris outside 2500-4000")
        mats = [m["name"] for m in g.doc.get("materials", [])]
        r.check(mats == ["models/v_staff"], f"v_staff materials {mats}")
        check_animations(r, g, {"idle": 2.0, "cast": 0.35, "draw": 0.5, "inspect": 2.0})
        gq = p.with_suffix(".gqc")
        if r.check(gq.exists(), "v_staff.gqc missing"):
            check_gqc(r, gq, g)
    # --- held foci
    for name in FOCI.FOCI:
        _check_focus(r, name, root)
    # --- item viewmodels
    for item in VM.ITEMS:
        _check_item_viewmodel(r, item, root)
    check_item_table(r)
    # --- props
    for prop, lo, hi in (("crate", 12, 50), ("torch", 12, 1500)):
        p = root / "props" / f"{prop}.gltf"
        if not r.check(p.exists(), f"{prop}.gltf missing"):
            continue
        g = Gltf(p)
        check_gltf_structure(r, g)
        r.check(not g.doc.get("skins"), f"{prop}: rigid prop must not be skinned")
        total = sum(triangle_counts(g).values())
        r.check(lo <= total <= hi, f"{prop}: {total} tris outside {lo}-{hi}")
        mats = [m["name"] for m in g.doc.get("materials", [])]
        r.check(mats == ["models/props"], f"{prop} materials {mats}")
        if prop == "crate":
            pos = g.accessor(g.doc["meshes"][0]["primitives"][0]["attributes"]["POSITION"])
            ext = (pos.max(axis=0) - pos.min(axis=0)) * 39.3701
            r.check(np.allclose(ext, 32.0, atol=0.01), f"crate extents {ext} (want 32 in)")
        gq = p.with_suffix(".gqc")
        if r.check(gq.exists(), f"{prop}.gqc missing"):
            check_gqc(r, gq, g)


# ===========================================================================
# Budget
# ===========================================================================

# Most of it is the models: a roster character is about 2 MB of glTF (three LODs, an outline shell
# and 30 clips for up to 48 joints, stored as text), an item viewmodel about 0.4 MB.
BUDGET_BYTES = 64 * 1024 * 1024         # raised from 32 MB for the pre-alpha's 30 clips and larger characters


def check_budget(r: Report):
    total = 0
    root = C.content_dir()
    for sub in ("textures", "sprites", "sounds", "models"):
        for p in (root / sub).rglob("*"):
            if p.is_file():
                total += p.stat().st_size
    r.check(total < BUDGET_BYTES, f"generated content is {total / 1e6:.1f} MB (budget {BUDGET_BYTES >> 20} MB)")
    return total


def run(verbose: bool = True) -> bool:
    r = Report()
    check_textures(r)
    check_sprites(r)
    check_sounds(r)
    check_models(r)
    total = check_budget(r)
    if verbose:
        for w in r.warnings:
            print(f"  warning: {w}")
        for e in r.errors:
            print(f"  FAIL: {e}")
        status = "PASSED" if not r.errors else "FAILED"
        print(f"validate: {status} -- {r.checks} checks, {len(r.errors)} failures, "
              f"{len(r.warnings)} warnings, content {total / 1e6:.2f} MB")
    return not r.errors


if __name__ == "__main__":
    sys.exit(0 if run() else 1)
