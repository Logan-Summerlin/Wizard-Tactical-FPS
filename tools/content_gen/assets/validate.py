"""Re-opens the generated assets on disk and checks what an authoring mistake breaks: sizes and palettes, tiling, the
brightness limits, glTF data and clip loops, sound levels, and the tables written by hand that name generated files.
The kits check a character or viewmodel while they write it; modelc and texc check the formats."""

import json
import math
import re
import struct
from pathlib import Path

import numpy as np
from PIL import Image

from . import (characters as CH, clips as CL, common as C, dsp as D, foci as FOCI, gdf, layout as L, noise as N, sky
               as SKY, sounds as SND, sprites as SPR, textures as TEX, theme_textures as THEME, viewmodels as VM,
               voice as VOICE)
from .characters import kit as CK


class Report:
    def __init__(self):
        self.errors: list[str] = []
        self.checks = 0

    def check(self, cond, msg: str) -> bool:
        self.checks += 1
        if not cond:
            self.errors.append(msg)
        return bool(cond)

    def image(self, path: Path, size: tuple[int, int], mode: str) -> np.ndarray | None:
        """The pixels of an image that must exist with this size and mode."""
        if not self.check(path.exists(), f"missing: {path}"):
            return None
        im = Image.open(path)
        ok = self.check(im.size == size and im.mode == mode, f"{path.name}: {im.mode} {im.size}, want {mode} {size}")
        return np.asarray(im) if ok else None


# ---- Textures ----

TILING = {"gb_floor", "gb_wall", "gb_ceil", "gb_orange", "gb_blue", "stone_brick1", "stone_floor1", "stone_block1",
          "wood_plank1", "wood_beam1", "metal_plate1", "{grate1", "rock1", "dirt1", "grass1", "plaster1", "roof_tile1",
          "water1", "ladder1", "detail_grain"}
TILING_ROLES = {"wall", "floor", "trim", "liquid"}    # theme_textures.THEMES; a "band" tiles sideways only


def _colours(img: np.ndarray) -> int:
    return len(np.unique(img[..., :3].reshape(-1, 3), axis=0))


def _seam_ratio(img: np.ndarray, axes=(0, 1)) -> float:
    """The step across the wrap-around edge relative to the strongest step inside (a mortar joint on the border is
    fine): above 1 the texture does not tile."""
    a = img.astype(np.float64).reshape(*img.shape[:2], -1)
    worst = 0.0
    for axis in axes:
        b = np.moveaxis(a, axis, 0)
        steps = np.abs(np.diff(b, axis=0)).mean(axis=(1, 2))
        worst = max(worst, np.abs(b[0] - b[-1]).mean() / max(steps.max(), 1e-6))
    return worst


def check_textures(r: Report):
    root = C.content_dir() / "textures"
    lo, hi = THEME.VALUE_RANGE
    for spec, density in [(s, 1) for s in TEX.WORLD_TEXTURES] + [(s, THEME.HD_DENSITY) for s in THEME.HD]:
        path = root / ("hd" if density > 1 else "") / f"{spec.file}.png"
        img = r.image(path, (spec.width * density, spec.height * density), spec.mode)
        if img is None:
            continue
        name, role = spec.name + (" (hd)" if density > 1 else ""), spec.role
        r.check(_colours(img) <= C.TEXTURE_COLOURS, f"{name}: more than {C.TEXTURE_COLOURS} colours")
        if spec.mode == "RGBA":
            r.check(set(np.unique(img[..., 3])) == {0, 255}, f"{name}: a cut-out has holes and solid texels only")
        if spec.name in TILING or role in TILING_ROLES or role == "band":
            ratio = _seam_ratio(img[..., :3], (1,) if role == "band" else (0, 1))
            r.check(ratio <= 1.05, f"{name}: does not tile (seam ratio {ratio:.2f})")
        if role in ("wall", "floor", "cover"):    # mid-tone and calm, so light Wardens and dark Covenant both read against it
            value, contrast, busy = THEME.visibility_metrics(img[..., :3])
            r.check(lo <= value <= hi, f"{name}: mean value {value:.2f} outside {lo:.2f}-{hi:.2f}")
            r.check(contrast <= THEME.MAX_CONTRAST, f"{name}: contrast {contrast:.3f} > {THEME.MAX_CONTRAST}")
            r.check(busy <= THEME.MAX_BUSY, f"{name}: high-frequency detail {busy:.3f} > {THEME.MAX_BUSY}")
    grain = r.image(root / "detail_grain.png", (128, 128), "L")
    if grain is not None:
        r.check(abs(grain.mean() - 128.0) <= 0.5 and _seam_ratio(grain) <= 1.05, "detail_grain: not neutral or tiling")
    atlases = [("v_staff", L.VSTAFF_SIZE, False), ("props", 128, False)]
    atlases += [(name, 256, True) for name in ("blockout", "covenant", "warden", FOCI.ATLAS)]
    atlases += [(name, 512, True) for name in CH.ROSTER] + [(f"v_{item}", L.VSTAFF_SIZE, True) for item in VM.ITEMS]
    for name, size, multipurpose in atlases:
        img = r.image(root / "models" / f"{name}.png", (size, size), "RGB")
        if img is not None and not name.startswith("v_"):    # the viewmodels fill the screen: full colour
            r.check(_colours(img) <= C.TEXTURE_COLOURS, f"{name}: more than {C.TEXTURE_COLOURS} colours")
        mp = r.image(root / "models" / f"{name}_mp.png", (size, size), "RGBA") if multipurpose else None
        if mp is not None and not name.startswith("v_"):
            r.check(mp[..., 2].max() == 255, f"{name}_mp: no team-colour (B) region")
    for name in ("covenant", "warden"):
        team = float((np.asarray(Image.open(root / "models" / f"{name}_mp.png"))[..., 2] > 127).mean())
        r.check(team >= 0.15, f"{name}_mp: the team colour covers only {team:.0%} of the atlas")


# ---- Skies ----

SKY_MAX_BANDING = 0.0005         # fraction of texels on a band edge
SKY_MIN_OVERHEAD_DETAIL = 3.0    # mid-scale luminance variation (std, 0..255) of the parts yards and windows show


def _sky_texel(faces, direction):
    face, u, v = SKY.sample_direction(direction / np.linalg.norm(direction))
    n = faces[face].shape[0]
    return faces[face][min(n - 1, max(0, int(v * n))), min(n - 1, max(0, int(u * n)))]


def _sky_seams(faces, face: str) -> tuple[float, float]:
    """The mean step across a face's edges into its neighbours, and the same over the step just inside."""
    n = faces[face].shape[0]
    F, R, T = (np.array(x, np.float64) for x in SKY.FACE_BASIS[face])
    across, inside = [], []
    for k in range(4, n - 4, max(3, n // 85)):
        c = (k + 0.5) / n * 2 - 1
        for sign in (1.0, -1.0):
            for along, edge in ((T, R), (R, T)):
                out, last, before = (_sky_texel(faces, F + sign * at * edge + c * along)
                                     for at in (1 + 1 / n, 1 - 1 / n, 1 - 3 / n))
                across.append(np.abs(out - last).mean())
                inside.append(np.abs(last - before).mean())
    return float(np.mean(across)), float(np.mean(across) / max(np.mean(inside), 1e-6))


def _sky_detail(lum: np.ndarray) -> float:
    """Std of band-passed luminance: ignores the smooth gradient and texel-level dither."""
    def blur(sigma):
        pad = max(1, int(3 * sigma))
        return N.blur_wrap(np.pad(lum, pad, mode="reflect"), sigma)[pad:-pad, pad:-pad]
    s = lum.shape[1] / 512.0
    return float(np.std(blur(1.5 * s) - blur(24.0 * s)))


def _sky_banding(lum: np.ndarray, run: int = 6, step: float = 2.0) -> float:
    """Fraction of texels where a luminance step sits between flat runs of `run` texels."""
    edges = 0
    for m in (lum, lum.T):
        d = np.diff(m, axis=0)
        flat = np.lib.stride_tricks.sliding_window_view(np.abs(d) < 0.75, run, axis=0).all(axis=-1)
        i = np.arange(run, d.shape[0] - run)
        edges += int(((np.abs(d[i]) >= step) & flat[i - run] & flat[i + 1]).sum())
    return edges / lum.size


def check_skies(r: Report):
    root = C.content_dir() / "textures" / "sky"
    for name in ["sky_dusk", *SKY.SKIES]:
        n = SKY.PAINTED_FACE_SIZE if name in SKY.SKIES else SKY.FACE_SIZE
        faces = {f: r.image(root / f"{name}_{f}.png", (n, n), "RGB") for f in SKY.FACES}
        if any(img is None for img in faces.values()):
            continue
        faces = {f: img.astype(np.float64) for f, img in faces.items()}
        for f, img in faces.items():
            step, ratio = _sky_seams(faces, f)
            r.check(step < 6.0 or ratio < 2.0, f"{name}_{f}: seam mismatch (step {step:.1f}, ratio {ratio:.2f})")
            if name == "sky_dusk":
                continue
            lum = img @ np.array([0.299, 0.587, 0.114])
            r.check(_sky_banding(lum) <= SKY_MAX_BANDING, f"{name}_{f}: banding {_sky_banding(lum):.4%}")
            if f != "dn":
                detail = _sky_detail(lum if f == "up" else lum[:n // 3])
                r.check(detail >= SKY_MIN_OVERHEAD_DETAIL, f"{name}_{f}: flat overhead (detail {detail:.2f})")


# ---- Sprites ----

def check_sprites(r: Report):
    for s in SPR.SPRITES:
        img = r.image(C.content_dir() / "sprites" / f"{s.name}.png", (s.width, s.height), "RGBA")
        r.check(s.frames <= s.columns * s.rows, f"{s.name}: more frames than grid cells")
        if img is None or s.render not in ("additive", "glow") or s.name == "pixel":
            continue
        a = img / 255.0
        r.check((a[..., :3].max(axis=2) - a[..., 3]).max() <= 0.02, f"{s.name}: RGB exceeds alpha (not premultiplied)")
        if s.usage == "beam":
            r.check(a[[0, -1], :, 3].max() < 0.02, f"{s.name}: beam edges not clear")
            r.check(_seam_ratio(img[..., :3]) <= 1.05, f"{s.name}: beam does not tile along u")
            continue
        for k in range(s.frames):
            row, col = divmod(k, s.columns)
            f = a[row * s.frame_h:(row + 1) * s.frame_h, col * s.frame_w:(col + 1) * s.frame_w, 3]
            border = max(f[0].max(), f[-1].max(), f[:, 0].max(), f[:, -1].max())
            r.check(border < 0.02, f"{s.name} frame {k}: not clear on the frame border")


# ---- Sounds ----

VOICE_BUDGET_BYTES = 7_500_000


def check_sounds(r: Report):
    root = C.content_dir() / "sounds"
    gdf_path = root / "sounds.gdf"
    if not r.check(gdf_path.exists(), "sounds.gdf missing"):
        return
    volumes = {b.name: float(b.get("volume")[0]) for b in gdf.parse(gdf_path.read_text(encoding="utf-8"))}
    wavs = {p.relative_to(root).with_suffix("").as_posix() for p in root.rglob("*.wav")}
    names = {s.path for s in SND.SOUNDS}
    r.check(wavs == names == set(volumes), f"sounds.gdf, .wav files and sounds.py differ: "
            f"{sorted((wavs | names | set(volumes)) - (wavs & names & set(volumes)))}")
    for s in SND.SOUNDS:
        if s.path not in wavs or s.path not in volumes:
            continue
        x, sr, channels, width = D.read_wav(root / f"{s.path}.wav")
        r.check((sr, channels, width) == (s.sr, 1, 2), f"{s.path}: want 16-bit mono at {s.sr} Hz")
        peak = 20 * math.log10(max(np.abs(x).max(), 1e-9))
        r.check(abs(peak - D.PEAK_DBFS) < 0.1, f"{s.path}: peak {peak:.2f} dBFS")
        if s.loop:
            typical = np.percentile(np.abs(np.diff(x)), 99.5)
            r.check(abs(x[0] - x[-1]) <= typical + 1e-4, f"{s.path}: jump at the loop seam")
        else:
            r.check(abs(x[-1]) < 0.01 and abs(x[0]) < 0.05, f"{s.path}: does not start and end near silence")
        volume = volumes[s.path]
        loudness = D.loudness(x, sr, s.loop) + 20 * math.log10(volume)
        quiet = volume >= 0.999 and loudness < s.target    # at full volume it can be no louder
        r.check(quiet or abs(loudness - s.target) <= 1.5, f"{s.path}: loudness {loudness:.1f}, target {s.target}")


def check_voices(r: Report):
    """voices.gdf (written by hand): the ten characters with their sides, the ids in order, caption lengths."""
    voices = VOICE.load_script()
    r.check([v.character for v in voices] == list(CH.ROSTER), "voices.gdf: characters are not the roster in order")
    lo, hi = VOICE.CAPTION_WORDS
    for v in voices:
        side = "covenant" if v.character in CH.COVENANT else "wardens"
        r.check(v.side == side and v.display_name and v.direction, f"voices.gdf {v.character}: side, name or direction")
        r.check([ln.id for ln in v.lines] == list(VOICE.IDS), f"voices.gdf {v.character}: ids are not {VOICE.IDS}")
        for ln in v.lines:
            words = len(ln.text.split())
            r.check(words == 0 if ln.id in VOICE.NONVERBAL else lo <= words <= hi,
                    f"voices.gdf {v.character}/{ln.id}: {words} words")
            r.check(ln.sound == f"voice/{v.character}/{ln.id}", f"voices.gdf {v.character}/{ln.id}: sound {ln.sound}")
    size = sum(p.stat().st_size for p in (C.content_dir() / "sounds" / "voice").rglob("*.wav"))
    r.check(size <= VOICE_BUDGET_BYTES, f"the voice set is {size / 1e6:.2f} MB")


# ---- Models ----

DTYPES = {5121: "<u1", 5123: "<u2", 5125: "<u4", 5126: "<f4"}
COMPONENTS = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


class Glb:
    def __init__(self, path: Path):
        data = path.read_bytes()
        end = 20 + struct.unpack_from("<I", data, 12)[0]
        self.name, self.doc, self.bin = path.name, json.loads(data[20:end]), data[end + 8:]

    def accessor(self, i: int) -> np.ndarray:
        acc = self.doc["accessors"][i]
        view = self.doc["bufferViews"][acc["bufferView"]]
        n = COMPONENTS[acc["type"]]
        start = view.get("byteOffset", 0) + acc.get("byteOffset", 0)
        return np.frombuffer(self.bin, DTYPES[acc["componentType"]], acc["count"] * n, start).reshape(acc["count"], n)

    def triangles(self) -> dict[str, int]:
        return {m["name"]: sum(self.doc["accessors"][p["indices"]]["count"] // 3 for p in m["primitives"])
                for m in self.doc["meshes"]}

    def joints(self) -> list[str]:
        return [self.doc["nodes"][j]["name"] for s in self.doc.get("skins", []) for j in s["joints"]]


def check_model(r: Report, rel: str, material: str, triangles: dict[str, tuple[int, int]], joints=(), clips=None):
    """One .glb: its material, the triangle range of each mesh ("" = all of them), the joints it starts with, sane
    vertex data and, against {clip: (seconds, loops)}, clips that last as long and loop as they should."""
    path = C.content_dir() / "models" / f"{rel}.glb"
    if not r.check(path.exists() and path.with_suffix(".gqc").exists(), f"{rel}.glb or .gqc missing"):
        return
    g = Glb(path)
    counts = g.triangles()
    counts[""] = sum(counts.values())
    for mesh, (lo, hi) in triangles.items():
        r.check(lo <= counts.get(mesh, 0) <= hi, f"{rel} {mesh}: {counts.get(mesh, 0)} triangles outside {lo}-{hi}")
    r.check([m["name"] for m in g.doc["materials"]] == [material], f"{rel}: material is not {material}")
    r.check(g.joints()[:len(joints)] == list(joints) and len(g.joints()) <= MAX_BONES, f"{rel}: joints {g.joints()}")
    for m in g.doc["meshes"]:
        for p in m["primitives"]:
            at = {k: g.accessor(i) for k, i in p["attributes"].items()}
            where, index = f"{rel} {m['name']}", g.accessor(p["indices"])
            r.check(np.isfinite(at["POSITION"]).all() and index.max() < len(at["POSITION"]), f"{where}: bad vertices")
            r.check(np.allclose(np.linalg.norm(at["NORMAL"], axis=1), 1.0, atol=1e-3), f"{where}: normals not unit")
            r.check(at["TEXCOORD_0"].min() >= 0.0 and at["TEXCOORD_0"].max() <= 1.0, f"{where}: UVs outside the atlas")
            if joints:
                w = at["WEIGHTS_0"].astype(np.float64)
                ok = (w >= 0).all() and np.allclose(w.sum(axis=1), 1.0, atol=2e-3) and ((w > 0).sum(axis=1) <= 2).all()
                r.check(ok and at["JOINTS_0"].max() < len(g.joints()), f"{where}: bad skin weights")
    animations = {a["name"]: a for a in g.doc.get("animations", [])}
    r.check(set(animations) == set(clips or {}), f"{rel}: clips {sorted(animations)}")
    for name, (seconds, loops) in (clips or {}).items():
        samplers = animations[name]["samplers"] if name in animations else []
        ends = max((float(g.accessor(s["input"])[-1, 0]) for s in samplers), default=seconds)
        r.check(abs(ends - seconds) < 1e-4, f"{rel} {name}: lasts {ends:.3f} s, not {seconds}")
        for s in samplers if loops else ():
            keys = g.accessor(s["output"]).astype(np.float64)
            gap = min(np.abs(keys[0] - keys[-1]).max(), np.abs(keys[0] + keys[-1]).max() if keys.shape[1] == 4 else 9.0)
            r.check(gap < 0.01, f"{rel} {name}: the loop does not close ({gap:.3f})")


MAX_BONES = 48    # gmdl::kMaxBones
BLOCKOUT_JOINTS = [
    "root", "pelvis", "spine", "chest", "neck", "head", "clavicle_l", "upper_arm_l", "forearm_l", "hand_l",
    "clavicle_r", "upper_arm_r", "forearm_r", "hand_r", "thigh_l", "shin_l", "foot_l", "thigh_r", "shin_r", "foot_r"]


def check_models(r: Report):
    clips = {name: (seconds, loops) for name, seconds, loops, _ in CL.ANIMS}
    robed, outlined = (4400, 2860, 1540), (2 * CK.MAX_TRIANGLES[0], *CK.MAX_TRIANGLES[1:])    # LOD 0 with its outline
    for name, limits in {"blockout": (2200, 1430, 770), "covenant": robed, "warden": robed,
                         **dict.fromkeys(CH.ROSTER, outlined)}.items():
        lods = {f"Body_LOD{i}": (100, limit) for i, limit in enumerate(limits)}
        check_model(r, f"characters/{name}", f"models/{name}", lods, BLOCKOUT_JOINTS, clips)
    arm = ["root", "arm_r", "hand_r", "staff"]
    check_model(r, "viewmodels/v_staff", "models/v_staff", {"": (2500, 4000)}, arm,
                {"idle": (2.0, True), "cast": (0.35, False), "draw": (0.5, False), "inspect": (2.0, False)})
    for item in VM.ITEMS:
        anims = {name: (seconds, loops) for name, seconds, loops, _ in VM.load(item).ANIMS}
        check_model(r, f"viewmodels/v_{item}", f"models/v_{item}", {"": (800, 4000)}, arm, anims)
    for name in FOCI.FOCI:
        check_model(r, f"world/w_{name}", f"models/{FOCI.ATLAS}", {"": (120, FOCI.MAX_TRIANGLES)})
    check_model(r, "props/crate", "models/props", {"": (12, 50)})
    check_model(r, "props/torch", "models/props", {"": (12, 1500)})


# ---- Hand-written tables that name generated files ----

def check_references(r: Report):
    """surfaces.gdf, items.gdf and the client's roster table (always the repository's, wherever the art goes)."""
    defs = C.CONTENT_DIR / "defs"
    sounds = {s.path for s in SND.SOUNDS} | {""}
    for b in gdf.parse((defs / "surfaces.gdf").read_text(encoding="utf-8")):
        refs = list(b.get("footsteps", [])) + [b.get(k, [""])[0] for k in ("land_sound", "impact_sound")]
        r.check(set(refs) <= sounds, f"surfaces.gdf {b.name}: unknown sounds {sorted(set(refs) - sounds)}")
    items = [b for b in gdf.parse((defs / "items.gdf").read_text(encoding="utf-8")) if b.type == "item"]
    used = {b.name: b.get("viewmodel", [""])[0] for b in items}
    for item in VM.ITEMS:
        r.check(used.get(item) == f"models/viewmodels/v_{item}", f"items.gdf {item}: viewmodel {used.get(item)!r}")
    generated = {f"models/viewmodels/v_{item}" for item in ("staff", *VM.ITEMS)} | {""}
    r.check(set(used.values()) <= generated, f"items.gdf: not generated: {sorted(set(used.values()) - generated)}")
    roster = (C.REPO_ROOT / "game" / "client" / "cl_roster.cpp").read_text(encoding="utf-8")
    for table, names in (("kCovenant", CH.COVENANT), ("kWardens", CH.WARDENS)):
        m = re.search(rf"{table}\[kRosterPerTeam\] = \{{(.*?)\}};", roster, re.S)
        found = tuple(re.findall(r'"characters/(\w+)"', m.group(1))) if m else ()
        r.check(found == names, f"cl_roster.cpp {table}: {found}, characters package {names}")


BUDGET_BYTES = 64 * 1024 * 1024


def run() -> bool:
    r = Report()
    for check in (check_textures, check_skies, check_sprites, check_sounds, check_voices, check_models,
                  check_references):
        check(r)
    total = sum(p.stat().st_size for sub in ("textures", "sprites", "sounds", "models")
                for p in (C.content_dir() / sub).rglob("*") if p.is_file())
    r.check(total < BUDGET_BYTES, f"generated content is {total / 1e6:.1f} MB (budget {BUDGET_BYTES >> 20} MB)")
    for e in r.errors:
        print(f"  FAIL: {e}")
    print(f"validate: {'FAILED' if r.errors else 'PASSED'} -- {r.checks} checks, {len(r.errors)} failures, "
          f"content {total / 1e6:.2f} MB")
    return not r.errors
