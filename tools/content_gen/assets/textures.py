"""World textures (content/textures/*.png): the registry of all of them, the gray-box and tool textures, the detail
texture, a contact sheet, and the entries of the texture sets (texsets/) in materials.gdf."""

import concurrent.futures
import fnmatch

import numpy as np
from PIL import Image

from . import common as C, font, noise as N, sky as SKY, texsets as SETS
from .paint import grid, speckle, texture as T


# ---- Gray-box (developer) textures ----

def _graybox(rng, w, h, *, base, label=True, line16=0.86, line64=0.64):
    img = np.empty((h, w, 3), np.float32)
    img[:] = C.rgb(base)
    yy, xx = np.mgrid[0:h, 0:w]
    l16 = (xx % 16 == 0) | (yy % 16 == 0)
    l64 = (xx % 64 == 0) | (yy % 64 == 0)
    img[l16] *= line16
    img[l64] = C.rgb(base) * line64
    if label:
        font.draw_text(img, f"{w}x{h}", 3, h - 10, (0.0, 0.0, 0.0), alpha=0.22)
    return img


def gb_trim(rng, w, h):
    img = _graybox(rng, w, h, base=(150, 150, 150), label=False, line16=0.92, line64=0.70)
    yy = np.arange(h)[:, None]
    # two recessed bands give an obvious "trim" read in the editor
    band = ((yy >= 20) & (yy < 24)) | ((yy >= 40) & (yy < 44))
    img[np.broadcast_to(band, (h, w))] *= 0.72
    font.draw_text(img, f"{w}x{h}", 3, 27, (0, 0, 0), alpha=0.22)
    return img


def _nexus(rng, w, h, *, base, accent, letter):
    img = _graybox(rng, w, h, base=base)
    yy, xx = grid(h * 4, w * 4)
    cx, cy = w * 2, h * 2
    r = np.sqrt((xx - cx) ** 2 + (yy - cy) ** 2) / 4.0
    ring = (np.abs(r - 50.0) < 3.5).astype(np.float32)
    ring = C.downsample(ring, 4)
    acc = C.rgb(accent)
    img = img * (1 - ring[..., None]) + acc * ring[..., None]
    # inner disc slightly tinted so the marker reads from a distance
    disc = C.downsample((r < 46.5).astype(np.float32), 4)
    img = img * (1 - 0.18 * disc[..., None]) + acc * 0.18 * disc[..., None]
    font.draw_text_centered(img, letter, w // 2 + 1, h // 2 + 1, (0.0, 0.0, 0.0), scale=8, alpha=0.5)
    font.draw_text_centered(img, letter, w // 2, h // 2, acc, scale=8)
    return img


# ---- Tool textures ----

def _tool(rng, w, h, *, c1, c2, label, pattern="diag", text=(1, 1, 1)):
    yy, xx = np.mgrid[0:h, 0:w]
    if pattern == "diag":
        m = ((xx + yy) // 8) % 2 == 0
    elif pattern == "check":
        m = ((xx // 8) + (yy // 8)) % 2 == 0
    elif pattern == "hatch":
        m = (((xx + yy) % 12) < 3) | (((xx - yy) % 12) < 3)
    else:
        m = np.zeros((h, w), bool)
    img = np.where(m[..., None], C.rgb(c1), C.rgb(c2)).astype(np.float32)
    # border
    border = (xx == 0) | (yy == 0) | (xx == w - 1) | (yy == h - 1)
    img[border] = C.rgb(c2) * 0.5
    # label plate
    tw, th = font.text_size(label)
    x0 = (w - tw) // 2 - 2
    y0 = (h - th) // 2 - 2
    img[y0:y0 + th + 4, x0:x0 + tw + 4] = np.array([0.05, 0.05, 0.06], np.float32)
    font.draw_text(img, label, x0 + 2, y0 + 2, text)
    return img


def tool_origin(rng, w, h):
    img = _tool(rng, w, h, c1=(48, 96, 208), c2=(32, 64, 150), label="ORIGIN", pattern="none")
    yy, xx = grid(h, w)
    r = np.sqrt((xx - w / 2) ** 2 + (yy - h / 2) ** 2)
    ring = np.abs(r - 26) < 1.0
    cross = ((np.abs(xx - w / 2) < 1.0) | (np.abs(yy - h / 2) < 1.0)) & (r > 8)
    img[ring | cross] = np.array([0.9, 0.95, 1.0], np.float32)
    tw, th = font.text_size("ORIGIN")
    x0 = (w - tw) // 2
    y0 = (h - th) // 2
    img[y0 - 2:y0 + th + 2, x0 - 2:x0 + tw + 2] = np.array([0.05, 0.05, 0.06], np.float32)
    font.draw_text(img, "ORIGIN", x0, y0, (1, 1, 1))
    return img


def detail_grain(rng, W, H):
    """Grayscale detail texture centred on 128 (multiply x2 is neutral)."""
    hi = N.spectral(rng, H, W, beta=0.6, fmin=0.15)
    mid = N.spectral(rng, H, W, beta=1.4, fmin=0.04)
    specks = speckle(rng, H, W, 0.02, -1.5, 1.5)
    f = hi * 0.6 + mid * 0.45 + specks
    f = (f - f.mean()) / f.std()
    vals = 128.0 + f * 15.0
    q = np.clip(np.round(vals), 0, 255)
    # nudge so the 8-bit mean is exactly 128 (within rounding)
    for _ in range(8):
        err = q.mean() - 128.0
        if abs(err) < 0.05:
            break
        q = np.clip(np.round(vals - err), 0, 255)
        vals = vals - err
    return q.astype(np.float32) / 255.0


# ---- Registry ----

WORLD_TEXTURES = [
    T("gb_floor", 128, 128, "gray", _graybox, base=(92, 92, 92)),
    T("gb_wall", 128, 128, "gray", _graybox, base=(128, 128, 128)),
    T("gb_ceil", 128, 128, "gray", _graybox, base=(112, 112, 116)),
    T("gb_trim", 64, 64, "gray", gb_trim),
    T("gb_orange", 128, 128, "gray", _graybox, base=(176, 104, 52)),
    T("gb_blue", 128, 128, "gray", _graybox, base=(60, 112, 176)),
    T("gb_nexus_a", 128, 128, "tool", _nexus, base=(96, 86, 76), accent=(232, 150, 56), letter="A"),
    T("gb_nexus_b", 128, 128, "tool", _nexus, base=(76, 86, 98), accent=(72, 158, 232), letter="B"),
    T("sky_dusk", 128, 128, "tool", SKY.sky_dusk_flat),
    *(T(n, 128, 128, "tool", SKY.flat_standin, sky=n) for n in SKY.SKIES),
    T("clip", 64, 64, "tool", _tool, c1=(184, 64, 168), c2=(124, 40, 112), label="CLIP"),
    T("skip", 64, 64, "tool", _tool, c1=(52, 104, 104), c2=(36, 72, 72), label="SKIP", pattern="check"),
    T("hint", 64, 64, "tool", _tool, c1=(214, 60, 72), c2=(150, 34, 44), label="HINT", pattern="hatch"),
    T("trigger", 64, 64, "tool", _tool, c1=(228, 146, 40), c2=(172, 100, 22), label="TRIGGER"),
    T("origin", 64, 64, "tool", tool_origin),
    T("nodraw", 64, 64, "tool", _tool, c1=(208, 196, 64), c2=(160, 150, 40), label="NODRAW", pattern="check",
      text=(1, 1, 0.85)),
    *SETS.TEXTURES,
]


def _write(index: int) -> list[str]:
    """Paints WORLD_TEXTURES[index]. A texture of a set has a twin with SETS.DENSITY texels per unit in textures/hd,
    which the game draws; editors and map tools take a texture's size from the plain one, the twin scaled down."""
    spec = WORLD_TEXTURES[index]
    drawn = index >= len(WORLD_TEXTURES) - len(SETS.TEXTURES)
    options = {"S": 2 * SETS.DENSITY} if drawn else {}
    res = spec.func(C.rng_for("tex/" + spec.name), spec.width, spec.height, **options)
    img, S, *alpha = res if isinstance(res, tuple) else (res, 1)
    out = []
    for folder, density in (("hd", SETS.DENSITY), ("", 1)) if drawn else (("", 1),):
        path = C.out_path("textures", folder, spec.file + ".png")
        if alpha:
            C.finish_rgba_cutout(img, alpha[0], path, supersample=S // density)
        else:
            C.finish_rgb(img, path, supersample=S // density)
        out.append(C.rel_content(path))
    return out


MATERIALS_FROM = "// ---- Written by tools/content_gen from assets/texsets: do not edit below this line ----\n"


def write_materials() -> str:
    """Rewrites the part of content/defs/materials.gdf that lists the texture sets."""
    path = C.out_path("defs", "materials.gdf")
    head, mark, _ = path.read_text(encoding="utf-8").partition(MATERIALS_FROM)
    if not mark:
        raise ValueError(f"{path} has lost the line that separates its generated part")
    path.write_text(head + mark + "".join(map(SETS.material, SETS.TEXTURES)), encoding="utf-8", newline="\n")
    return C.rel_content(path)


def generate(match: str | None = None) -> list[str]:
    """Every texture, or those whose name fits the pattern ``match``."""
    wanted = [i for i, spec in enumerate(WORLD_TEXTURES) if match is None or fnmatch.fnmatch(spec.file, match)]
    wanted.sort(key=lambda i: -WORLD_TEXTURES[i].width * WORLD_TEXTURES[i].height)     # the slow ones first
    with concurrent.futures.ProcessPoolExecutor() as pool:
        written = [f for files in pool.map(_write, wanted) for f in files]
    rng = C.rng_for("tex/detail_grain")
    path = C.out_path("textures", "detail_grain.png")
    C.save_gray(detail_grain(rng, 128, 128), path)
    return written + [C.rel_content(path), write_materials()]


# ---- Preview contact sheet ----

def make_preview_sheet() -> str:
    entries = [(s.name, C.content_dir() / "textures" / (s.file + ".png")) for s in WORLD_TEXTURES]
    entries.append(("detail_grain", C.content_dir() / "textures" / "detail_grain.png"))
    for face in SKY.FACES:
        entries.append((f"sky_{face}", C.content_dir() / "textures" / "sky" / f"sky_dusk_{face}.png"))
    cols, cell, thumb = 10, 100, 84
    rows = (len(entries) + cols - 1) // cols
    sheet = np.zeros((rows * (cell + 12) + 18, cols * cell, 3), np.float32)
    sheet[:] = C.rgb((22, 22, 26))
    font.draw_text(sheet, "SPELLSTRIKE PLACEHOLDER WORLD TEXTURES (GENERATED)", 6, 5, (0.85, 0.8, 0.7))
    for i, (label, path) in enumerate(entries):
        im = Image.open(path)
        if im.mode == "RGBA":
            bg = Image.new("RGBA", im.size, (40, 40, 48, 255))
            checker = np.indices(im.size[::-1]).sum(axis=0) // 4 % 2
            bgarr = np.asarray(bg).copy()
            bgarr[checker == 1, :3] = (70, 70, 80)
            im = Image.alpha_composite(Image.fromarray(bgarr, "RGBA"), im)
        im = im.convert("RGB")
        sw, sh = im.size
        scale = thumb / max(sw, sh)
        tw, th = max(1, int(round(sw * scale))), max(1, int(round(sh * scale)))
        resample = Image.NEAREST if scale >= 1 else Image.BOX
        t = np.asarray(im.resize((tw, th), resample), np.float32) / 255.0
        r, c = divmod(i, cols)
        x0 = c * cell + (cell - tw) // 2
        y0 = 18 + r * (cell + 12) + (thumb - th) // 2 + 4
        sheet[y0:y0 + th, x0:x0 + tw] = t
        txt = label.upper()
        txt = txt if len(txt) <= 16 else txt[:15] + "."
        tw_, _ = font.text_size(txt)
        font.draw_text(sheet, txt, c * cell + (cell - tw_) // 2, 18 + r * (cell + 12) + thumb + 8, (0.78, 0.78, 0.74))
    path = C.out_path("textures", "_preview_sheet.png")
    C.save_png(Image.fromarray(C.to_u8(sheet), "RGB"), path)
    return C.rel_content(path)
