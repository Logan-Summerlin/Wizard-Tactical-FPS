#!/usr/bin/env python3
"""Validate .map files through the Phase 1 map bridge (ericw-tools).

This script performs the same steps as ``grimc bridge`` (ADR-0005,
docs/design/architecture.md §7) up to and including the ericw-tools
compile, so maps can be checked before the C++ bridge exists and so both
implementations can be compared. For every map it:

1. copies the .map into a work directory (default build/mapcheck/<map>/),
2. injects ``"_wad" "grim_bridge.wad"`` into worldspawn and translates the
   Grimoire-only entities ericw-tools does not understand (see
   tools/content_gen/mapgen/README.md, "ericw-tools translation table"),
3. writes a names-only WAD2 (one miptex header per texture: name, width,
   height, no pixels) so qbsp -notex keeps texture names and sizes,
4. runs ``qbsp -bsp2 -notex -wadpath <work> <map>``, ``vis <bsp>`` and
   ``light -bspxlit -extra4 -bounce <bsp>``,
5. fails on leaks (a .pts file or leak text), tool errors or warnings it
   does not expect, and
6. parses the BSP2 to print statistics: faces, leafs, PVS culling,
   lighting size, minimum light, BSPX lumps.

Usage::

    python3 tools/content_gen/bridge_check.py                 # all content/maps/*.map
    python3 tools/content_gen/bridge_check.py content/maps/gb_box.map --fast

Exit status 0 only if every map passes.
"""

from __future__ import annotations

import argparse
import math
import os
import re
import shutil
import struct
import subprocess
import sys
import time
from dataclasses import dataclass, field
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(Path(__file__).resolve().parent))

from mapgen import textures as texdb  # noqa: E402
from mapgen.mapfile import (ParsedEntity, face_texture, fmt_num, parse_map, replace_face_texture,  # noqa: E402
                            write_parsed)

WAD_NAME = "grim_bridge.wad"

#: Minimum light floor (PROJECT_PLAN §14.3: about 12% brightness). Lightmap
#: bytes use 128 == 1.0 (engine/formats/gbsp.h kLuxelOne), so 12% == 15.4.
MIN_LIGHT_FLOOR = 0.12 * 128.0

#: Textures whose faces are never drawn and are excluded from light stats.
NODRAW_TEXTURES = {"clip", "skip", "hint", "trigger", "origin", "nodraw"}

#: qbsp warnings that are expected and harmless for our maps.
ALLOWED_WARNINGS = [
    re.compile(r"Multiple info_player_start entities"),
    re.compile(r"No info_player_(coop|deathmatch) entities in level"),
]


# ---------------------------------------------------------------------------
# Entity translation for ericw-tools
# ---------------------------------------------------------------------------

def _floats(text: str | None) -> list[float]:
    if not text:
        return []
    return [float(t) for t in text.split()]


def translate_entities(entities: list[ParsedEntity]) -> list[str]:
    """Rewrite Grimoire-only entities in place for ericw-tools.

    Returns human-readable notes describing each translation. The mapping is
    documented in tools/content_gen/mapgen/README.md and must stay in sync
    with grimc's bridge.
    """
    notes: list[str] = []
    if not entities or entities[0].classname != "worldspawn":
        raise ValueError("the first entity must be worldspawn")
    world = entities[0]
    world.remove("wad")
    world.set("_wad", WAD_NAME)
    notes.append(f'worldspawn: "_wad" "{WAD_NAME}"')

    suns = [e for e in entities if e.classname == "light_environment"]
    if len(suns) > 1:
        raise ValueError("at most one light_environment is supported by the bridge")
    for sun in suns:
        if sun.brushes:
            raise ValueError("light_environment must be a point entity")
        intensity = 200.0
        color: list[float] | None = None
        light = _floats(sun.get("_light"))
        if len(light) == 1:
            intensity = light[0]
        elif len(light) == 4:  # Source style "r g b brightness"
            color, intensity = light[:3], light[3]
        elif light:
            raise ValueError('light_environment "_light" must be "n" or "r g b n"')
        if sun.get("_color"):
            color = _floats(sun.get("_color"))
        if sun.get("mangle"):
            yaw, pitch = _floats(sun.get("mangle"))[:2]
        else:
            yaw = float(sun.get("angle", "0") or 0)
            pitch = float(sun.get("pitch", "-90") or -90)
        world.set("_sunlight", fmt_num(intensity))
        world.set("_sun_mangle", f"{fmt_num(yaw)} {fmt_num(pitch)} 0")
        if color:
            world.set("_sunlight_color", " ".join(fmt_num(c) for c in color))
        if sun.get("_ambient"):
            world.set("_sunlight2", sun.get("_ambient") or "0")
        if sun.get("_ambient_color"):
            world.set("_sunlight2_color", sun.get("_ambient_color") or "255 255 255")
        if sun.get("_penumbra"):
            world.set("_sunlight_penumbra", sun.get("_penumbra") or "0")
        notes.append(f"light_environment -> worldspawn _sunlight {fmt_num(intensity)}, "
                     f"_sun_mangle {fmt_num(yaw)} {fmt_num(pitch)} 0")
    entities[:] = [e for e in entities if e.classname != "light_environment"]

    spots = 0
    for e in entities:
        if e.classname == "light_spot":
            cone = e.get("_cone", "40") or "40"
            e.set("classname", "light")
            e.remove("angle")
            e.remove("_cone")
            e.set("angle", cone)
            if not e.get("mangle"):
                e.set("mangle", "0 -90 0")
            spots += 1
    if spots:
        notes.append(f"light_spot x{spots} -> light (mangle kept, _cone -> angle)")

    dropped = [e.classname for e in entities if e.classname in ("light_style_controller",)]
    entities[:] = [e for e in entities if e.classname not in ("light_style_controller",)]
    if dropped:
        notes.append(f"dropped {len(dropped)} light_style_controller (runtime-only)")
    return notes


# ---------------------------------------------------------------------------
# Names-only WAD2
# ---------------------------------------------------------------------------

def write_names_only_wad(path: Path, sizes: dict[str, tuple[int, int]]) -> None:
    """WAD2 with one miptex lump (type 0x44) per texture: a 40-byte miptex
    header (name[16], width, height, offsets[4] = 0) and no pixel data."""
    lumps = []
    data = bytearray()
    for name in sorted(sizes):
        w, h = sizes[name]
        raw = name.encode("ascii")
        if len(raw) > 15:
            raise ValueError(f"texture name too long for a WAD: {name}")
        header = struct.pack("<16sII4I", raw, w, h, 0, 0, 0, 0)
        lumps.append((12 + len(data), len(header), raw))
        data += header
    table = bytearray()
    for offset, size, raw in lumps:
        table += struct.pack("<iiibbbb16s", offset, size, size, 0x44, 0, 0, 0, raw)
    with open(path, "wb") as fh:
        fh.write(struct.pack("<4sii", b"WAD2", len(lumps), 12 + len(data)))
        fh.write(data)
        fh.write(table)


# ---------------------------------------------------------------------------
# BSP2 reader (statistics only)
# ---------------------------------------------------------------------------

LUMP_NAMES = ["entities", "planes", "textures", "vertexes", "visibility", "nodes", "texinfo", "faces",
              "lighting", "clipnodes", "leafs", "marksurfaces", "edges", "surfedges", "models"]
CONTENTS_SOLID = -2


@dataclass
class BspStats:
    version: str = ""
    lumps: dict[str, tuple[int, int]] = field(default_factory=dict)
    textures: dict[str, tuple[int, int]] = field(default_factory=dict)
    num_faces: int = 0
    world_faces: int = 0
    num_models: int = 0
    num_leafs: int = 0
    vis_leafs: int = 0
    empty_leafs: int = 0
    vis_clusters: int = 0
    vis_portals: int = 0
    vis_avg: float = 0.0
    vis_max: int = 0
    lighting_bytes: int = 0
    bspx: dict[str, int] = field(default_factory=dict)
    light_min: float = 0.0
    light_mean: float = 0.0
    light_max: float = 0.0
    light_below_floor: float = 0.0
    styles_used: list[int] = field(default_factory=list)


def read_bsp(path: Path) -> BspStats:
    data = path.read_bytes()
    st = BspStats()
    ident = data[:4]
    if ident != b"BSP2":
        raise ValueError(f"{path}: expected a BSP2 file, got {ident!r}")
    st.version = "BSP2"
    for i, name in enumerate(LUMP_NAMES):
        ofs, size = struct.unpack_from("<ii", data, 4 + i * 8)
        st.lumps[name] = (ofs, size)

    def lump(name: str) -> bytes:
        ofs, size = st.lumps[name]
        return data[ofs:ofs + size]

    # Textures (miptex headers survive -notex with the names-only WAD).
    tex = lump("textures")
    count = struct.unpack_from("<i", tex, 0)[0]
    miptex_names: list[str] = []
    for i in range(count):
        ofs = struct.unpack_from("<i", tex, 4 + i * 4)[0]
        if ofs < 0:
            miptex_names.append("")
            continue
        raw, w, h = struct.unpack_from("<16sII", tex, ofs)
        name = raw.split(b"\0", 1)[0].decode("ascii", "replace")
        miptex_names.append(name)
        st.textures[name] = (w, h)

    # BSPX lumps follow the standard lumps.
    end = max(o + s for o, s in st.lumps.values())
    pos = (end + 3) & ~3
    bspx_at = data.find(b"BSPX", pos - 4 if pos >= 4 else 0)
    rgb: bytes | None = None
    if bspx_at >= 0:
        n = struct.unpack_from("<i", data, bspx_at + 4)[0]
        for i in range(n):
            raw, ofs, size = struct.unpack_from("<24sii", data, bspx_at + 8 + i * 32)
            name = raw.split(b"\0", 1)[0].decode("ascii", "replace")
            st.bspx[name] = size
            if name == "RGBLIGHTING":
                rgb = data[ofs:ofs + size]

    models = lump("models")
    st.num_models = len(models) // 64
    _, _, _, _, _, _, _, _, _, h0, h1, h2, h3, visleafs, firstface, numfaces = struct.unpack_from(
        "<9f4i3i", models, 0)
    st.vis_leafs = visleafs
    st.world_faces = numfaces

    # Faces, texinfo and vertices for lightmap extents.
    faces = lump("faces")
    st.num_faces = len(faces) // 28
    texinfo = lump("texinfo")
    verts = lump("vertexes")
    edges = lump("edges")
    surfedges = lump("surfedges")
    st.lighting_bytes = st.lumps["lighting"][1]

    styles: set[int] = set()
    luma: list[float] = []      # static (style 0) layer
    nominal: list[float] = []   # all layers at normal brightness
    for fi in range(firstface, firstface + numfaces):
        planenum, side, firstedge, numedges, ti, s0, s1, s2, s3, lightofs = struct.unpack_from(
            "<5i4Bi", faces, fi * 28)
        for s in (s0, s1, s2, s3):
            if s != 255:
                styles.add(s)
        # Lightmap layers are stored in the order of the face's styles, and
        # style 0 is not necessarily first; measure the static (style 0) layer.
        face_styles = [s for s in (s0, s1, s2, s3) if s != 255]
        if lightofs < 0 or 0 not in face_styles or rgb is None:
            continue
        layer = face_styles.index(0)
        vecs = struct.unpack_from("<8f", texinfo, ti * 40)
        miptex, flags = struct.unpack_from("<ii", texinfo, ti * 40 + 32)
        if flags & 1:  # TEX_SPECIAL: sky / liquid
            continue
        if 0 <= miptex < len(miptex_names) and miptex_names[miptex].lower() in NODRAW_TEXTURES:
            continue
        smin = tmin = math.inf
        smax = tmax = -math.inf
        for k in range(numedges):
            se = struct.unpack_from("<i", surfedges, (firstedge + k) * 4)[0]
            v0, v1 = struct.unpack_from("<II", edges, abs(se) * 8)
            vi = v0 if se >= 0 else v1
            x, y, z = struct.unpack_from("<3f", verts, vi * 12)
            s = x * vecs[0] + y * vecs[1] + z * vecs[2] + vecs[3]
            t = x * vecs[4] + y * vecs[5] + z * vecs[6] + vecs[7]
            smin, smax = min(smin, s), max(smax, s)
            tmin, tmax = min(tmin, t), max(tmax, t)
        w = int(math.ceil(smax / 16.0) - math.floor(smin / 16.0)) + 1
        h = int(math.ceil(tmax / 16.0) - math.floor(tmin / 16.0)) + 1
        n = w * h
        layers = [rgb[(lightofs + i * n) * 3:(lightofs + (i + 1) * n) * 3] for i in range(len(face_styles))]
        for p in range(0, n * 3, 3):
            r, g, b = layers[layer][p], layers[layer][p + 1], layers[layer][p + 2]
            luma.append(0.299 * r + 0.587 * g + 0.114 * b)
            # Nominal brightness: every style at its normal level ('m' = 1.0).
            r = min(255, sum(lay[p] for lay in layers))
            g = min(255, sum(lay[p + 1] for lay in layers))
            b = min(255, sum(lay[p + 2] for lay in layers))
            nominal.append(0.299 * r + 0.587 * g + 0.114 * b)
    st.styles_used = sorted(styles)
    if luma:
        st.light_min = min(luma)
        st.light_below_floor = 100.0 * sum(1 for v in luma if v < MIN_LIGHT_FLOOR) / len(luma)
        st.light_max = max(nominal)
        st.light_mean = sum(nominal) / len(nominal)

    # Leafs and PVS.
    leafs = lump("leafs")
    st.num_leafs = len(leafs) // 44
    vis = lump("visibility")
    row_bytes = (visleafs + 7) // 8
    counts: list[int] = []
    for li in range(1, min(visleafs, st.num_leafs - 1) + 1):
        contents, visofs = struct.unpack_from("<ii", leafs, li * 44)
        if contents == CONTENTS_SOLID:
            continue
        st.empty_leafs += 1
        if visofs < 0 or not vis:
            counts.append(visleafs)
            continue
        bits = 0
        out = 0
        p = visofs
        while out < row_bytes and p < len(vis):
            byte = vis[p]
            if byte == 0:
                run = vis[p + 1]
                out += run
                p += 2
            else:
                bits += bin(byte).count("1")
                out += 1
                p += 1
        counts.append(bits)
    if counts:
        st.vis_avg = sum(counts) / len(counts)
        st.vis_max = max(counts)
    return st


# ---------------------------------------------------------------------------
# Compile driver
# ---------------------------------------------------------------------------

@dataclass
class Result:
    name: str
    ok: bool
    problems: list[str]
    stats: BspStats | None
    times: dict[str, float]
    notes: list[str]
    brushes: int
    entities: int


def run_tool(cmd: list[str], cwd: Path, env: dict[str, str], log: Path) -> tuple[int, str]:
    proc = subprocess.run(cmd, cwd=cwd, env=env, capture_output=True, text=True, errors="replace")
    out = proc.stdout + proc.stderr
    with open(log, "a", encoding="utf-8") as fh:
        fh.write(f"$ {' '.join(cmd)}\n{out}\n")
    return proc.returncode, out


def check_map(map_path: Path, args: argparse.Namespace) -> Result:
    name = map_path.stem
    work = Path(args.out).resolve() / name
    if work.exists():
        shutil.rmtree(work)
    work.mkdir(parents=True)
    problems: list[str] = []
    times: dict[str, float] = {}

    entities = parse_map(map_path.read_text(encoding="utf-8"))
    brushes = sum(len(e.brushes) for e in entities)
    source_entities = len(entities)
    notes = translate_entities(entities)

    used: set[str] = set()
    renamed = 0
    for e in entities:
        for b in e.brushes:
            for i, line in enumerate(b):
                tex_name = face_texture(line)
                canonical = texdb.map_name(tex_name)
                if canonical != tex_name:
                    # TrenchBroom shows liquids by file name ('water1'); qbsp
                    # needs the '*' prefix to make a liquid volume.
                    b[i] = replace_face_texture(line, canonical)
                    renamed += 1
                used.add(canonical)
    if renamed:
        notes.append(f"{renamed} liquid faces renamed to their '*' names")
    sizes: dict[str, tuple[int, int]] = {}
    textures_dir = Path(args.textures).resolve()
    # qbsp looks up the tool textures (e.g. 'skip') even when a map does not
    # use them, so they are always part of the WAD.
    for t in sorted(used | set(texdb.TOOL_TEXTURES)):
        try:
            texdb.validate_name(t)
            sizes[t] = texdb.texture_size(t, textures_dir)
        except (KeyError, ValueError) as exc:
            problems.append(str(exc))
    if problems:
        return Result(name, False, problems, None, times, notes, brushes, source_entities)

    write_names_only_wad(work / WAD_NAME, sizes)
    work_map = work / f"{name}.map"
    work_map.write_text(write_parsed(entities), encoding="ascii", newline="\n")
    bsp = work / f"{name}.bsp"
    log = work / f"{name}.compile.txt"

    ericw = Path(args.ericw).resolve()
    env = dict(os.environ)
    env["LD_LIBRARY_PATH"] = str(ericw) + (":" + env["LD_LIBRARY_PATH"] if env.get("LD_LIBRARY_PATH") else "")
    exe = ".exe" if os.name == "nt" else ""

    steps = [
        ("qbsp", [str(ericw / f"qbsp{exe}"), "-bsp2", "-notex", "-wadpath", str(work), str(work_map)]),
        ("vis", [str(ericw / f"vis{exe}")] + (["-fast"] if args.fast else []) + [str(bsp)]),
        ("light", [str(ericw / f"light{exe}"), "-bspxlit"] + ([] if args.fast else ["-extra4"])
         + ["-bounce", str(bsp)]),
    ]
    outputs: dict[str, str] = {}
    for step, cmd in steps:
        t0 = time.time()
        code, out = run_tool(cmd, work, env, log)
        times[step] = time.time() - t0
        outputs[step] = out
        if code != 0:
            problems.append(f"{step} failed with exit code {code} (see {log})")
            break
        if step == "qbsp":
            pts = work / f"{name}.pts"
            if pts.exists() or re.search(r"Reached occupant|Leak file written|LEAK", out):
                problems.append(f"map leaks (pointfile {pts})")
                break
            for wl in re.findall(r"^.*WARNING.*$", out, re.M):
                if not any(p.search(wl) for p in ALLOWED_WARNINGS):
                    problems.append(f"qbsp: {wl.strip()}")
        elif step in ("vis", "light"):
            for wl in re.findall(r"^.*(?:WARNING|ERROR|Error).*$", out, re.M):
                problems.append(f"{step}: {wl.strip()}")
    stats = None
    if bsp.exists() and not any("failed" in p or "leaks" in p for p in problems):
        stats = read_bsp(bsp)
        m = re.search(r"average leafs visible: (\d+)", outputs.get("vis", ""))
        if m:
            notes.append(f"vis reports average leafs visible: {m.group(1)}")
        # qbsp portalizes twice; the last report describes the final tree.
        clusters = re.findall(r"^\s*(\d+) vis clusters", outputs.get("qbsp", ""), re.M)
        portals = re.findall(r"^\s*(\d+) vis portals", outputs.get("qbsp", ""), re.M)
        if clusters and portals:
            stats.vis_clusters, stats.vis_portals = int(clusters[-1]), int(portals[-1])
        # Names and sizes must survive the bridge.
        for t, size in sizes.items():
            if t not in used:
                continue
            got = {k.lower(): v for k, v in stats.textures.items()}.get(t.lower())
            if got is None:
                problems.append(f"texture '{t}' missing from the BSP miptex lump")
            elif tuple(got) != tuple(size):
                problems.append(f"texture '{t}' has size {got} in the BSP, expected {size}")
        if "RGBLIGHTING" not in stats.bspx:
            problems.append("BSPX RGBLIGHTING lump missing")
        if args.min_culling and stats.vis_leafs:
            hidden = 100.0 * (1.0 - stats.vis_avg / stats.vis_leafs)
            if hidden < args.min_culling:
                problems.append(f"PVS culls only {hidden:.1f}% of leafs on average "
                                f"(required {args.min_culling:.1f}%)")
        if args.min_light and stats.light_min < args.min_light:
            problems.append(f"minimum light {stats.light_min:.1f} is below the floor {args.min_light:.1f}")
    if not args.keep:
        # A .pts pointfile is always kept: load it in TrenchBroom to find a leak.
        for ext in (".prt", ".lit"):
            p = work / f"{name}{ext}"
            if p.exists():
                p.unlink()
    return Result(name, not problems, problems, stats, times, notes, brushes, source_entities)


def print_result(r: Result) -> None:
    status = "PASS" if r.ok else "FAIL"
    print(f"== {r.name}: {status}")
    print(f"   source: {r.entities} entities, {r.brushes} brushes")
    for n in r.notes:
        print(f"   bridge: {n}")
    if r.times:
        print("   time:   " + ", ".join(f"{k} {v:.1f}s" for k, v in r.times.items()))
    s = r.stats
    if s:
        pct = 100.0 * s.vis_avg / s.vis_leafs if s.vis_leafs else 0.0
        print(f"   bsp:    {s.num_faces} faces ({s.world_faces} world), {s.num_models} models, "
              f"{len(s.textures)} textures")
        print(f"   leafs:  {s.num_leafs} total, {s.vis_leafs} vis leafs ({s.empty_leafs} non-solid), "
              f"{s.vis_clusters} vis clusters, {s.vis_portals} portals")
        print(f"   pvs:    average {s.vis_avg:.1f} / {s.vis_leafs} leafs visible ({pct:.1f}%), worst {s.vis_max}, "
              f"visdata {s.lumps['visibility'][1]} bytes")
        print(f"   light:  lighting lump {s.lighting_bytes} bytes, styles {s.styles_used}; luma (128 = 1.0): "
              f"static min {s.light_min:.1f} (floor {MIN_LIGHT_FLOOR:.1f}, {s.light_below_floor:.2f}% below), "
              f"nominal mean {s.light_mean:.1f} max {s.light_max:.1f}")
        print("   bspx:   " + (", ".join(f"{k} {v} bytes" for k, v in s.bspx.items()) or "none"))
    for p in r.problems:
        print(f"   problem: {p}")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("maps", nargs="*", help="maps to check (default: content/maps/*.map)")
    ap.add_argument("--out", default=str(ROOT / "build" / "mapcheck"), help="work directory root")
    ap.add_argument("--ericw", default=str(ROOT / "tools" / "bin" / "ericw-tools"), help="ericw-tools directory")
    ap.add_argument("--textures", default=str(ROOT / "content" / "textures"), help="texture directory (PNG sizes)")
    ap.add_argument("--fast", action="store_true", help="vis -fast and no -extra4 (quick iteration)")
    ap.add_argument("--keep", action="store_true", help="keep .prt/.lit intermediates")
    ap.add_argument("--min-culling", type=float, default=0.0,
                    help="fail unless the PVS hides at least this percentage of leafs on average")
    ap.add_argument("--min-light", type=float, default=0.0,
                    help="fail if any world luxel is darker than this (lightmap byte, 128 = 1.0)")
    args = ap.parse_args()

    maps = [Path(m) for m in args.maps] or sorted((ROOT / "content" / "maps").glob("*.map"))
    if not maps:
        print("no maps found")
        return 1
    results = []
    for m in maps:
        try:
            r = check_map(m, args)
        except (OSError, ValueError) as exc:
            r = Result(m.stem, False, [str(exc)], None, {}, [], 0, 0)
        print_result(r)
        results.append(r)
    failed = [r.name for r in results if not r.ok]
    print(f"{len(results) - len(failed)}/{len(results)} maps passed" + (f"; failed: {', '.join(failed)}" if failed else ""))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
