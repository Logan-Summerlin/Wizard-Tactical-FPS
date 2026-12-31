"""What the weapon and the character page show: read from the definitions, the model sources and their generators, so a
new item, character or clip appears by itself. Returns the data.json of web/models.js and draws nothing."""
from __future__ import annotations

import ast
import json
import re
import struct
from pathlib import Path
from typing import Any

from assets import gdf, viewmodels

from common import CONTENT, ROOT, InfraError

GENERATORS = ROOT / "tools" / "content_gen" / "assets"
SLOTS = (("Wands", "secondary"), ("Foci", "primary"), ("Melee", "melee"), ("Scrolls and runes", "utility"))
CLIP_NAMES = {"cast_alt": "Second cast", "idle_alt": "Idle, fidget", "cast": "Cast", "cast_wand": "Cast, wand",
              "cast_stream": "Cast, stream", "cast_tome": "Cast, tome", "cast_bow": "Cast, bow", "cast_throw": "Throw",
              "crouch_idle": "Crouch", "death": "Death, back", "death_front": "Death, front",
              "death_left": "Death, left", "death_right": "Death, right"}
CLIP_GROUPS = (
    ("Standing", ("idle", "idle_alt", "crouch_idle")),
    ("Moving", ("walk", "walk_back", "run", "run_back", "strafe_left", "strafe_right", "crouch_walk", "jump", "fall",
                "land")),
    ("Fighting", ("cast", "cast_wand", "cast_stream", "cast_tome", "cast_bow", "cast_throw", "melee", "recharge",
                  "flinch")),
    ("Objective", ("plant", "seal")),
    ("Dying", ("death", "death_front", "death_left", "death_right")),
    ("Round end", ("victory", "defeat")),
)
# The clip others see for each focus class: the table in the header of content/defs/held.gdf.
CAST_CLIPS = {"wand": "cast_wand", "staff": "cast", "bow": "cast_bow", "lance": "cast", "dagger": "melee",
              "tome": "cast_tome", "censer": "cast_stream", "thrown": "cast_throw", "none": "cast"}
WIELDERS = {"covenant": "cinder_witch", "wardens": "star_scholar"}
EVENTS = {"cast_release": "spell leaves", "footstep": "step", "body_drop": "body lands"}
BODY = {"angle": 25, "distance": 190, "height": 52, "target": 37}
IN_HAND = {"angle": -40, "distance": 130, "height": 56, "target": 44}


def definitions(name: str, kind: str) -> dict[str, gdf.Block]:
    blocks = gdf.parse((CONTENT / "defs" / name).read_text(encoding="utf-8"))
    return {b.name: b for b in blocks if b.type == kind}


def value(block: gdf.Block | None, key: str, default: Any = None) -> Any:
    """The first value of a statement."""
    found = block.get(key) if block else None
    return found[0] if isinstance(found, list) and found else default if found is None else found


def clips_of(model: str) -> list[dict[str, Any]]:
    """The clips of content/models/<model>: the script says which loop and what happens in them, the .glb how long they
    are."""
    path = CONTENT / "models" / model
    data = path.with_suffix(".glb").read_bytes()
    doc = json.loads(data[20:20 + struct.unpack_from("<I", data, 12)[0]])
    seconds = {a["name"]: max(doc["accessors"][s["input"]]["max"][0] for s in a["samplers"])
               for a in doc.get("animations", [])}
    script = path.with_suffix(".gqc").read_text(encoding="utf-8")
    events = re.findall(r"event \{ anim (\w+)\s+frame (\d+)\s+name (\w+) \}", script)
    return [{"name": name, "label": CLIP_NAMES.get(name, name.replace("_", " ").capitalize()),
             "seconds": round(seconds[name], 4), "loops": bool(loops),
             "events": [[int(f), EVENTS.get(e, e)] for clip, f, e in events if clip == name]}
            for name, loops in re.findall(r"^\s*anim (\w+)( loop)?", script, re.M)]


def about(module: str) -> tuple[str, str]:
    """(docstring as one paragraph, path) of a generator module."""
    path = GENERATORS / module
    text = ast.get_docstring(ast.parse(path.read_text(encoding="utf-8"))) or ""
    return " ".join(text.split("\n\n")[0].replace("`", "").split()), path.relative_to(ROOT).as_posix()


def glb(model: str) -> str:
    """The page's file of content/models/<model>.glb (pack_model); the names are unique without their folder."""
    return f"models/{Path(model).name}.glb"


def team_colours() -> dict[str, dict[str, list[float]]]:
    """The mask and the rim colour of both teams, from the client's source."""
    code = "".join((ROOT / f"game/client/cl_team_colors.{end}").read_text(encoding="utf-8") for end in ("h", "cpp"))

    def colour(name: str) -> list[float]:
        found = re.search(rf"\b{name} = grim::Vec3\((.*?)\);", code)
        if not found:
            raise InfraError(f"cl_team_colors has no {name}")
        return [float(v.strip(" f")) for v in found[1].split(",")]

    return {"covenant": {"mask": colour("kCrimson"), "rim": colour("kCovenantRim")},
            "wardens": {"mask": colour("kSkyBlue"), "rim": colour("kWardensRim")}}


def item_facts(item: gdf.Block, source: str) -> list[list[str]]:
    side = str(value(item, "side", "both"))
    facts = [["Item", item.name], ["School", str(value(item, "school", "")).capitalize()],
             ["Side", "Both" if side == "both" else side.capitalize()], ["Price", str(value(item, "cost", 0))]]
    for name, key in (("Cast", "primary_cast"), ("Second cast", "alt_cast")):
        cast = item.get(key)
        if not cast:
            continue
        if value(cast, "action"):
            facts.append([name, str(value(cast, "action")).capitalize()])
            continue
        parts = [str(value(cast, "delivery"))]
        damage = value(cast, "direct_damage", value(cast, "damage"))
        splash = value(cast.get("splash"), "damage") if isinstance(cast.get("splash"), gdf.Block) else None
        if damage or splash:
            parts.append(" + ".join(f"{d:g}" for d in (damage, splash) if d) + " damage")
        if value(cast, "interval"):
            parts.append(f"every {value(cast, 'interval'):g} s")
        facts.append([name, ", ".join(parts)])
    resource = item.get("resource")
    if resource:
        facts.append(["Charges", f"{value(resource, 'charges')}, {value(resource, 'reserve')} in reserve"])
        facts.append(["Recharge", f"{value(resource, 'recharge_time'):g} s"])
    facts.append(["Numbers", "content/defs/items.gdf"])
    return [*facts, ["Model source", source]] if source else facts


def recordings(item: gdf.Block) -> list[dict[str, Any]]:
    """What to record of an item: name, label, seconds, presses (from, to, button), target_y and pitch for
    capture.recording."""
    primary, alt = item.get("primary_cast"), item.get("alt_cast")
    if value(item, "slot") == "utility":
        placed = value(primary, "delivery") == "barrier"
        return [{"name": "cast", "label": "Use", "seconds": 3.0 if placed else 5.0, "presses": [(0.3, 0.4, "attack")],
                 "pitch": 6 if placed else 14}]
    near = {"target_y": -246} if value(primary, "delivery") == "melee" else {}

    def pressed(cast: gdf.Block, button: str) -> tuple[float, list[tuple[float, float, str]]]:
        if value(cast, "channel") == "true":
            return 2.6, [(0.3, 1.9, button)]
        interval = float(value(cast, "interval", 0.5)) + 0.06
        times = [0.3 + i * interval for i in range(3) if i == 0 or 0.3 + i * interval < 1.8]
        return max(2.4, times[-1] + 1.2), [(t, t + 0.06, button) for t in times]

    seconds, presses = pressed(primary, "attack")
    out = [{"name": "cast", "label": "Cast", "seconds": seconds, "presses": presses, **near}]
    if alt and value(alt, "action") == "zoom":
        out.append({"name": "zoom", "label": "Zoom and cast", "seconds": 3.0,
                    "presses": [(0.3, 0.36, "attack2"), (1.2, 1.26, "attack")]})
    elif alt:
        seconds, presses = pressed(alt, "attack2")
        slow = value(alt, "delivery") in ("projectile", "barrier", "leap")
        out.append({"name": "cast_alt", "label": "Second cast", "seconds": 4.0 if slow else seconds,
                    "presses": presses[:1] if slow else presses, **near})
    return out


def weapons() -> dict[str, Any]:
    held = definitions("held.gdf", "held")
    groups: dict[str, list[dict[str, Any]]] = {slot: [] for _, slot in SLOTS}
    for name, item in definitions("items.gdf", "item").items():
        slot, side = value(item, "slot"), value(item, "side", "both")
        if slot not in groups:
            continue                    # wards, sigil and seed: nothing in the hand
        focus = value(held.get(name), "focus", "none")
        modelled = name in viewmodels.ITEMS
        wielder = WIELDERS.get(side, WIELDERS["covenant"])
        team = side if side in WIELDERS else "covenant"
        shown = ("idle", CAST_CLIPS[focus], "recharge", "run")
        clips = {c["name"]: c for c in clips_of(f"characters/{wielder}")}
        others = {"id": "held", "name": "In hand", "kind": "held", "team": team, "model": glb(f"characters/{wielder}"),
                  "camera": IN_HAND, "clips": [clips[c] for c in shown]}
        game = {"id": "game", "name": "In the game", "kind": "video", "clips": [
            {"name": r["name"], "label": r["label"], "seconds": r["seconds"], "video": f"clips/{name}_{r['name']}.mp4"}
            for r in recordings(item)]}
        if modelled:
            text, source = about(f"viewmodels/{name}.py")
            world = glb(f"world/w_{name}")
            others["held"] = {"model": world}
            views = [{"id": "first", "name": "First person", "kind": "first", "model": glb(f"viewmodels/v_{name}"),
                      "clips": clips_of(f"viewmodels/v_{name}")}, game, others,
                     {"id": "model", "name": "Model", "kind": "model", "model": world, "clips": []}]
        else:
            text = ("It has no model of its own: in first person the game shows the Hex Wand in its place, and others "
                    "see an empty hand.")
            source = ""
            views = [game, others]
        groups[slot].append({"id": name, "name": value(item, "display_name", name), "about": text,
                             "facts": item_facts(item, source), "views": views})
    return {"page": "weapons", "hand": hand(), "teams": team_colours(),
            "groups": [{"name": n, "entries": groups[s]} for n, s in SLOTS if groups[s]]}


def idle(weapons_page: dict[str, Any]) -> dict[str, Any]:
    """The weapons that have a model, for the page of idle pictures."""
    groups = [{"name": g["name"], "entries": [
        {"id": e["id"], "name": e["name"], "about": e["about"], "picture": f"pictures/{e['id']}.webp",
         "source": f"tools/content_gen/assets/viewmodels/{e['id']}.py"}
        for e in g["entries"] if e["views"][0]["kind"] == "first"]} for g in weapons_page["groups"]]
    return {"page": "idle", "groups": [g for g in groups if g["entries"]]}


def hand() -> dict[str, Any]:
    """The attachment `focus` that holds an item: the bone and the offset (forward, left, up)."""
    script = (CONTENT / "models/characters/cinder_witch.gqc").read_text(encoding="utf-8")
    found = re.search(r"attachment \{ name focus\s+bone (\w+)\s+offset (\S+) (\S+) (\S+) \}", script)
    if not found:
        raise InfraError("cinder_witch.gqc has no attachment 'focus'")
    return {"bone": found[1], "offset": [float(v) for v in found.groups()[1:]]}


def characters() -> dict[str, Any]:
    voices, items = definitions("voices.gdf", "voice"), definitions("items.gdf", "item")
    roster = re.findall(r'"characters/(\w+)"', (ROOT / "game/client/cl_roster.cpp").read_text(encoding="utf-8"))
    others = sorted(p.stem for p in (CONTENT / "models" / "characters").glob("*.glb")
                    if p.stem not in roster and (GENERATORS / "characters" / f"{p.stem}.py").is_file())
    groups = [("Ashen Covenant", "covenant", []), ("Lantern Wardens", "wardens", []), ("Others", None, [])]
    in_group = {clip: (i, group) for group, clips in CLIP_GROUPS for i, clip in enumerate(clips)}
    for name in [*roster, *others]:
        text, source = about(f"characters/{name}.py")
        voice = voices.get(name)
        team = value(voice, "side")
        holds = re.search(r'^HOLDS = "(\w+)"', (ROOT / source).read_text(encoding="utf-8"), re.M)
        clips = [{**c, "group": in_group.get(c["name"], (0, "Other"))[1]} for c in clips_of(f"characters/{name}")]
        order = [g for g, _ in CLIP_GROUPS] + ["Other"]
        clips.sort(key=lambda c: (order.index(c["group"]), in_group.get(c["name"], (0, ""))[0]))
        facts = [["Model", f"characters/{name}"], ["Source", source],
                 ["Clips", "tools/content_gen/assets/clips.py"]]
        if voice:
            facts.insert(0, ["Voice", str(value(voice, "direction"))])
        groups[next(i for i, g in enumerate(groups) if g[1] == team)][2].append({
            "id": name, "name": value(voice, "display_name", name.replace("_", " ").capitalize()),
            "about": text, "holds": holds[1] if holds else None, "facts": facts,
            "views": [{"id": "character", "name": "Character", "kind": "character", "team": team, "camera": BODY,
                       "camera_keep": True, "model": glb(f"characters/{name}"), "clips": clips}]})
    return {"page": "characters", "hand": hand(), "teams": team_colours(),
            "held": [{"id": i, "name": value(items[i], "display_name", i), "model": glb(f"world/w_{i}")}
                     for i in viewmodels.ITEMS],
            "groups": [{"name": n, "entries": entries} for n, _, entries in groups if entries]}


def models_of(data: dict[str, Any]) -> list[Path]:
    """The .glb files of content/ behind the models a page loads."""
    views = [v for g in data["groups"] for e in g["entries"] for v in e["views"]]
    models = [*views, *(v["held"] for v in views if "held" in v), *data.get("held", ())]
    names = {m["model"] for m in models if "model" in m}
    source = {p.name: p for p in (CONTENT / "models").glob("*/*.glb")}
    return [source[Path(n).name] for n in sorted(names)]


def pack_model(path: Path) -> bytes:
    """A .glb with its textures inside: the albedo as the base colour, the multipurpose map in the place of the
    emissive texture, for want of a better one."""
    data = path.read_bytes()
    length = struct.unpack_from("<I", data, 12)[0]
    doc, binary = json.loads(data[20:20 + length]), bytearray(data[28 + length:])
    if len(doc["materials"]) != 1:
        raise InfraError(f"{path} has {len(doc['materials'])} materials, expected one")
    material = doc["materials"][0]
    doc["images"], doc["textures"] = [], []
    for i, end in enumerate(("", "_mp")):
        png = (CONTENT / "textures" / f"{material['name']}{end}.png").read_bytes()
        doc["bufferViews"].append({"buffer": 0, "byteOffset": len(binary), "byteLength": len(png)})
        doc["images"].append({"bufferView": len(doc["bufferViews"]) - 1, "mimeType": "image/png"})
        doc["textures"].append({"source": i, "sampler": 0})
        binary += png + b"\0" * (-len(png) % 4)
    material["pbrMetallicRoughness"]["baseColorTexture"] = {"index": 0}
    material["emissiveTexture"] = {"index": 1}
    doc["buffers"] = [{"byteLength": len(binary)}]
    text = json.dumps(doc, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    return b"".join((struct.pack("<4sII", b"glTF", 2, 28 + len(text) + len(binary)),
                     struct.pack("<I4s", len(text), b"JSON"), text, struct.pack("<I4s", len(binary), b"BIN\0"), binary))
