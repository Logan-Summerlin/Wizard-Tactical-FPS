#!/usr/bin/env python3
"""Regenerates the seed inputs of the fuzz corpora (tests/fuzz/corpus/<target>/seed_*).

Seeds are small valid inputs that give the fuzzer a structured starting point:
text files copied from the repository (content/defs, content/cfg, content/models,
tests/data), inputs synthesised here (argv lists, operation streams, network
packets, WAV/TGA/BMP files, glTF + .gqc for a skinned model, a tiny .map), and
binary files compiled with the project's own tools from a build directory:

    pakc    -> gpk seeds          texc   -> gtex / texc_info seeds
    modelc  -> gmdl seeds         grimc  -> gbsp seeds (bridge, needs ericw-tools)
    grimc bridge --keep -> the intermediate BSP2 files for grimc_bsp2

The game protocol targets (netproto, snapshot, usercmd, demo) build their
seeds with the game's real encoders: their own fuzz binary in --build writes
them when run with GRIM_FUZZ_WRITE_SEEDS=<dir> (tests/fuzz/game_fuzz_common.h).

Usage:
    python3 tests/fuzz/make_seeds.py --build build/dev [--only gdf,gpk] [--ericw DIR]
           [--out tests/fuzz/corpus] [--list]

Only files named seed_* are written or replaced; the minimised corpus files
that fuzzing adds (named by content hash) are left alone. Output is
deterministic for a given tool build (no timestamps, fixed ordering). Targets
whose tool is missing from --build are skipped with a message (exit status 1
if anything was skipped, 2 on usage errors). A seed_* file a complete run no
longer writes is deleted; a run that skipped something deletes none.

Python >= 3.10, stdlib only.
"""
from __future__ import annotations

import argparse
import base64
import json
import math
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import wave
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
EXE = ".exe" if os.name == "nt" else ""

TARGETS = [
    "gdf", "cmd", "console", "cmdline", "cvar", "bitstream", "string_util", "project",
    "gpk", "gbsp", "navmesh", "entities", "entity_schema", "gmdl", "net", "gtex", "image", "sound",
    "grimc_map", "grimc_bsp2", "modelc_gqc", "texc_info",
    "netproto", "snapshot", "usercmd", "demo", "itemdefs", "archetypedefs", "sunder_hud",
]
GAME_TARGETS = ("netproto", "snapshot", "usercmd", "demo")


class Seeds:
    def __init__(self, out: Path, build: Path | None, ericw: Path, verbose: bool):
        self.out = out
        self.build = build
        self.ericw = ericw
        self.verbose = verbose
        self.skipped: list[str] = []
        self.written = 0
        self.files: set[Path] = set()
        self.tmp = Path(tempfile.mkdtemp(prefix="grim_seeds_"))

    # -- helpers ---------------------------------------------------------------
    def put(self, target: str, name: str, data: bytes | str) -> None:
        if isinstance(data, str):
            data = data.encode("utf-8")
        d = self.out / target
        d.mkdir(parents=True, exist_ok=True)
        (d / f"seed_{name}").write_bytes(data)
        self.files.add(d / f"seed_{name}")
        self.written += 1
        if self.verbose:
            print(f"  {target}/seed_{name} ({len(data)} bytes)")

    def remove_stale(self, targets: set[str]) -> int:
        """Deletes the seeds of `targets` this run did not write; the number deleted."""
        stale = [f for t in sorted(targets) for f in sorted((self.out / t).glob("seed_*")) if f not in self.files]
        for f in stale:
            f.unlink()
        return len(stale)

    def tool(self, name: str) -> Path | None:
        if self.build is None:
            return None
        for sub in ("bin", "bin/RelWithDebInfo", "bin/Debug", "bin/Release"):
            p = self.build / sub / (name + EXE)
            if p.exists():
                return p
        return None

    def run(self, args: list) -> None:
        subprocess.run([str(a) for a in args], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)

    def skip(self, target: str, why: str) -> None:
        self.skipped.append(f"{target}: {why}")
        print(f"make_seeds: skipped {target}: {why}")


def u8(v: int) -> bytes:
    return struct.pack("<B", v & 0xFF)


def u16(v: int) -> bytes:
    return struct.pack("<H", v & 0xFFFF)


def u32(v: int) -> bytes:
    return struct.pack("<I", v & 0xFFFFFFFF)


def chunk8(b: bytes | str) -> bytes:
    if isinstance(b, str):
        b = b.encode()
    return u8(len(b)) + b[:255]


def chunk16(b: bytes | str) -> bytes:
    if isinstance(b, str):
        b = b.encode()
    return u16(len(b)) + b


# ---------------------------------------------------------------------------
# Text targets
# ---------------------------------------------------------------------------
GDF_SNIPPETS = {
    "inline_blocks": 'resource { type charges   charges 30   reserve 90   recharge_time 2.5 }\n'
                     'dlight { color 0.55 0.65 1.0  radius 180  time 0.06 }\n',
    "allman_lists": 'item stormcaller_staff\n{\n    display_name "Stormcaller \\"Staff\\""\n'
                    '    on_hit [ status shock 0.10   decal scorch_small   fx bolt_impact ]\n'
                    '    falloff 0.98 per 500 /* block\ncomment */ // line comment\n}\n',
    "nested": 'a { b { c { d 1 } } e "x" }\nempty {}\nlist []\n',
    "errors": 'a { b\n} }\n[ x ]\n"quoted" key\n',
}


def gen_gdf(s: Seeds) -> None:
    for f in sorted((ROOT / "content" / "defs").glob("*.gdf")):
        if f.stat().st_size <= 8192:
            s.put("gdf", f.stem + ".gdf", f.read_bytes())
    snd = ROOT / "content" / "sounds" / "sounds.gdf"
    if snd.exists():
        s.put("gdf", "sounds.gdf", snd.read_bytes())
    for name, text in GDF_SNIPPETS.items():
        s.put("gdf", name, text)


# Item definitions with the MVP M2/M3 keys (itemdefs): draws, zoom, economy, objective; thrown
# utilities (M6) and summons and minions (M8).
ITEMDEFS_SNIPPETS = {
    "draw_zoom": """item bow { slot primary side both cost 1700 kill_reward 300 move_speed 230
    resource { type charges charges 1 reserve 20 recharge_time 0.6 }
    primary_cast { delivery projectile interval 1.15 draw_time 0.55 min_draw 0.3 speed 5500
        speed_min_draw 2500 gravity 0.35 damage 88 damage_min_draw 45 headshot_mult 4 ward_pen 0.85
        spread { stand 0.1 crouch 0.1 walk 2 run 6 air 10 } }
    alt_cast { action zoom zoom_levels [ 2.0 ] glint false }
}
""",
    "lance": """item lance { slot primary side both cost 4750 kill_reward 100 move_speed 200 move_speed_zoomed 150
    resource { type charges charges 5 reserve 30 recharge_time 3.6 }
    primary_cast { delivery hitscan interval 1.5 damage 115 headshot_mult 4 ward_pen 0.975 penetration 3
        spread { stand 4 crouch 3.5 walk 6 run 10 air 18 }
        spread_zoomed { stand 0 crouch 0 walk 0.6 run 5 air 15 } }
    alt_cast { action zoom zoom_levels [ 2.5 6.0 9.0 12.0 ] glint true }
}
""",
    "economy": """item ward_hood { slot equipment side both cost 1000 upgrade_cost 350 ward_points 100 }
item sigil { slot equipment side wardens cost 400 seal_time 5.0 }
item scroll { slot utility side both cost 300 max_carry 2 }
item rift_seed { slot objective side covenant cost 0 move_speed 250 droppable true }
item bad { slot nowhere side nobody cost -5 max_carry 0 upgrade_cost 99999999 kill_reward -1 seal_time -3 }
""",
    "thrown": """item fog {
    slot utility
    cost 300
    primary_cast {
        delivery thrown
        throw { long 1.0  medium 0.65  short 0.4 }
        throw_speed 750
        gravity 0.55
        fuse rest
        bounce 0.45
        field { radius 144  duration 18  blocks_vision true  tag fog  fx fog_cloud }
        projectile_fx { sprite glow_soft  scale 0.3  effect scroll_thrown }
        extinguishes [ fire ]
    }
}
item flask {
    slot utility
    primary_cast {
        delivery thrown
        throw_speed 700
        fuse impact
        airburst 2.0
        stick true
        field { radius 150  duration 7  dps 35  tag fire  slow 0.4 }
        on_touch [ status burn 3.0 ]
        blind { max_duration 4.5  range 2048  min_dot -0.2  afterimage 1 }
        explosion { radius 350  damage 98  falloff linear  ward_pen 0.6 }
        parts_fog 3.0
        summon { minion skeleton  count 2  lifetime 20  advance 1500 }
    }
}
item bell { slot utility primary_cast { delivery thrown fuse rest summon { minion skeleton count 99 lifetime -1 advance nan } } }
minion skeleton { health 60 move_speed 230 damage 20 windup 0.4 rise_time 1.0 cap_per_team 4 }
""",
    "arsenal_v2": """item censer { slot primary
    resource { type per_charge charges 80 reserve 160 recharge_time 0.05 recharge_start 1.0 }
    primary_cast { delivery stream channel true interval 0.0625 range 420 cone_angle 9 damage 6 falloff 0.6
        on_hit [ status burn 2.0 ] breaks [ wood ] channel_fx censer_stream }
    alt_cast { delivery projectile speed 900 gravity 0.8 charges_used 24
        field { radius 110 duration 4.5 dps 28 tag fire } on_touch [ status burn 2.0 ] }
}
item tome { slot primary primary_cast { delivery beam channel true tick_rate 16 range 900 damage 5.5
    chain { count 1 radius 220 damage_mult 0.5 } } }
item staff { slot primary
    primary_cast { delivery hitscan chain { count 99 radius -1 damage_mult nan jumps 2 } channel maybe }
    alt_cast { delivery projectile speed 650 pass_through true aura { radius 150 damage 8 interval 0 }
        bounces 40 bounce_mult 1.5 tick_rate 0 } }
item wand { slot secondary primary_cast { delivery melee aura { radius 1 damage 1 } pass_through yes bounces 2 channel true } }
""",
    "arsenal_v2_b": """item frost { slot primary
    resource { type charges charges 10 reserve 40 recharge_time 2.6 }
    alt_cast { delivery barrier charges_used 5 barrier { width 192 height 112 thickness 16 health 250 duration 6
        rise_time 0.5 range 600 weak_to fire 2.0 walkable false model "models/props/ice_wall" } } }
item gale { slot primary alt_cast { delivery leap self_impulse 500 charges_used 2 } }
item rune { slot utility primary_cast { delivery thrown fuse rest
    field { radius 150 duration 8 heal 10 slow true no_jump true tag holy } } }
item glyph { slot utility primary_cast { delivery thrown stick true fuse proximity arm_time 1.5 trigger_radius 96
    lifetime 75 explosion { radius 150 damage 35 } on_blast [ status rime 2.5 status grounded 2.5 ]
    projectile_fx { effect glyph_thrown rest glyph_armed } } }
item bad { slot utility primary_cast { delivery barrier barrier { width -1 height nan weak_to water x walkable 7 depth 3 }
    self_impulse -5 on_blast [ status rime ] arm_time nan trigger_radius 0 } alt_cast { delivery leap fuse proximity
    on_blast [ status a 1 status b 2 status c 3 status d 4 status e 5 ] field { heal -3 slow 0.5 no_jump maybe } } }
""",
    "bad_draw": """item x { slot primary primary_cast { delivery projectile draw_time 0.2 min_draw 0.9 }
    alt_cast { action zoom zoom_levels [ ] } }
item x { slot secondary alt_cast { action fly zoom_levels [ nan 0 -1 ] } }
""",
}


def gen_itemdefs(s: Seeds) -> None:
    s.put("itemdefs", "items.gdf", (ROOT / "content" / "defs" / "items.gdf").read_bytes())
    for name, text in ITEMDEFS_SNIPPETS.items():
        s.put("itemdefs", name + ".gdf", text)


# Archetype definitions (archetypedefs, MVP M8): the shipped file and broken variants.
ARCHETYPEDEFS_SNIPPETS = {
    "minimal": """archetype wizard { display_name "Wizard" school arcane signature wall passive { recharge_time_mult 0.85 } }
signature wall { delivery barrier charges 1 range 900 size 256 128 16 rise_time 0.75 health 600 duration 10 }
""",
    "bolt": """archetype warlock { school death signature mark passive { heal_on_kill 15 heal_max_health 100 } }
signature mark { delivery projectile charges 1 max_charges 2 refund_on_kill true speed 3000 radius 4 lifetime 1
    status marked status_duration 4 damage_taken_mult 1.1 }
""",
    "bad": """archetype a { signature missing passive { recharge_time_mult -1 heal_on_kill nan } }
archetype a { signature s }
signature s { delivery teleport charges 0 max_charges 0 size 1 2 range inf }
signature t { delivery barrier charges 9 max_charges 1 size [ 1 ] health -5 }
archetype_limit 99
""",
}


def gen_archetypedefs(s: Seeds) -> None:
    s.put("archetypedefs", "archetypes.gdf", (ROOT / "content" / "defs" / "archetypes.gdf").read_bytes())
    for name, text in ARCHETYPEDEFS_SNIPPETS.items():
        s.put("archetypedefs", name + ".gdf", text)


def gen_sunder_hud(s: Seeds) -> None:
    # Text form (first byte bit 7 clear): what a server writes, and broken variants.
    texts = {
        "live": "3 0 0 0 7 4 2 0 3 0 1234 1300 0 0 0 0 205 0 0 0 0 640 24 0 0",
        "planted": "4 0 0 1 27 14 12 1 2 0 0 0 9000 66 1 8700 205 3 8800 320 2 640 24 1 0",
        "matchend": "8 3 1 0 24 13 11 0 4 9999 0 0 0 0 0 0 205 0 0 0 0 640 24 0 1",
        "garbage": "9 9 9 99999999999 -1 x",
        "short": "1 2 3",
    }
    for name, text in texts.items():
        s.put("sunder_hud", name, b"\x00" + text.encode())
    # Round-trip form (bit 7 set): bytes picked into a SunderState.
    s.put("sunder_hud", "state", bytes([0x80] + list(range(1, 64))))
    # Buy menu text form (0x40): kCsBuyMenu lines, then kCsItems names 1, 2, ...
    menus = {
        "buy_menu": "primary 4 5\nsecondary 2 3\nequipment 1\n\n\n\ndagger\nhex_wand\nwarden_wand\n"
                    "fireball_staff\nstormcaller_staff",
        "buy_menu_bad": "primary 4 99\nwands x\n\n\n\n\ndagger",
    }
    for name, text in menus.items():
        s.put("sunder_hud", name, b"\x40" + text.encode())
    # Buy menu round-trip form (0xC0): bytes picked into a BuyMenu.
    s.put("sunder_hud", "buy_menu_state", bytes([0xC0] + list(range(1, 48))))


PROJECT_SNIPPETS = {
    "minimal": 'manifest 1\nproject demo {\n    name "Demo"\n    version "1"\n    engine_api 1\n}\n',
    "full": 'manifest 1\nproject arena_fps\n{\n    name "Arena"\n    version "2.0-rc+1"\n    engine_api 1\n'
            '    content_version 7\n    user_dir "Arena Data"\n    start_map dm-box_2\n    tick_rate 64\n'
            '    budget_profile low_end\n}\n',
    "errors": 'manifest 1\nmanifest 2\nproject Bad-Id {\n    nmae "x"\n    tick_rate 64 128\n'
              '    user_dir "../x"\n}\nproject two { }\n',
    "future": 'manifest 9\nproject a { name "A" version "1" engine_api 99 }\n',
}


def gen_project(s: Seeds) -> None:
    s.put("project", "game.gdf", (ROOT / "content" / "game.gdf").read_bytes())
    for name, text in PROJECT_SNIPPETS.items():
        s.put("project", name, text)


ENTITY_SCHEMA_SNIPPETS = {
    "small": 'schema 1\nbase B {\n    field targetname target_source { label "Name" }\n    flag 1 "One"\n}\n'
             'class thing point {\n    base B\n    field n integer { label "N"  default 3  min 0  max 9 }\n'
             '    field c choices {\n        label "C"\n        default 0\n        choice 0 "Zero"\n'
             '        choice "x" "Ex"\n    }\n    field t target_destination { label "T" }\n'
             '    field s sprite { label "S"  required true }\n}\n'
             '\n%%ENTITIES%%\n'
             '{\n"classname" "thing"\n"origin" "1 2 3"\n"targetname" "a"\n"t" "a"\n"n" "12"\n"c" "x"\n'
             '"s" "sprites/x"\n"spawnflags" "3"\n}\n{\n"classname" "B"\n}\n{\n"n" "q"\n}\n',
    "errors": 'schema 1\nsection "A"\nclass x solid {\n    base Missing\n    field n integer { label "N"  default q }\n}\n',
    # Asset kinds and references (defc defs --content).
    "assets": 'schema 1\nasset model {\n    help "M"\n    file "{}.gltf" "{}.gqc"\n}\n'
              'asset sound {\n    defined_in "sounds/sounds.gdf" sound\n}\n'
              'class thing point {\n    field m studio {\n        label "M"\n        refers model\n    }\n'
              '    field l string {\n        label "L"\n        refers sound after sound noise\n'
              '        refers model after mesh\n    }\n}\n',
}


def gen_entity_schema(s: Seeds) -> None:
    schema = (ROOT / "content" / "defs" / "entities.gdf").read_bytes()
    s.put("entity_schema", "entities.gdf", schema)
    demo = (ROOT / "content" / "maps" / "gb_box.map").read_text(encoding="utf-8")
    # The entity text of a .map (brushes dropped) validated against the shipped schema.
    ents, depth, keep = [], 0, []
    for line in demo.splitlines():
        t = line.strip()
        if t.startswith("//"):
            continue
        if t == "{":
            depth += 1
            if depth == 1:
                keep = ["{"]
            continue
        if t == "}":
            if depth == 1:
                ents.append("\n".join(keep + ["}"]))
            depth -= 1
            continue
        if depth == 1:
            keep.append(t)
    s.put("entity_schema", "entities_gb_box", schema + b"\n%%ENTITIES%%\n" + "\n".join(ents).encode() + b"\n")
    s.put("entity_schema", "defschema.gdf", (ROOT / "content" / "defs" / "defschema.gdf").read_bytes())
    for name, text in ENTITY_SCHEMA_SNIPPETS.items():
        s.put("entity_schema", name, text)


def gen_cmd(s: Seeds) -> None:
    # byte 0: mode (low 3 bits: API, bits 3+: source); NUL-separated "path\ncontents" files.
    cfg = ROOT / "content" / "cfg" / "default.cfg"
    if cfg.exists():
        s.put("cmd", "default_cfg", u8(0 | (2 << 3)) + cfg.read_bytes())
    s.put("cmd", "alias_wait", u8(0) + b'alias a "echo one; wait; echo two"; alias b "a; b2"; alias b2 "echo x"; b\n'
          b'set myvar 5; toggle myvar; incrementvar myvar 0 10 2; seta keep "a b"; reset myvar\n'
          b'vstr keep; cvarlist my; cmdlist e; find var; help alias; unalias a; aliaslist\n')
    s.put("cmd", "exec_files", u8(3) + b'exec first; exec second.cfg; exec missing\0first.cfg\necho in first; exec second\0'
          b'second.cfg\nset fromfile 1 // comment\nwait 3; echo after wait\n')
    s.put("cmd", "nested", u8(4) + b'fuzz_nested echo "a;b" ; fuzz_insert echo front; fuzz_add echo back; '
          b'alias loop "loop"; loop\n')
    s.put("cmd", "server_source", u8(2 | (3 << 3)) + b'set developer 1; echo hi; alias x y\n')
    s.put("cmd", "lines", u8(5) + b'set a 1\n"quoted command" arg\n//comment only\n;;;\nwait 1000\necho end\n')


def gen_console(s: Seeds) -> None:
    ops = bytearray([8])
    ops += u8(0) + chunk16("hello\nworld\r\n" + "x" * 300) + u8(2)
    for c in b"echo hel":
        ops += u8(2) + u8(c)
    ops += u8(16) + u8(9) + u8(6) + u8(3) + chunk8("cvar") + u8(16) + u8(15) + u8(13) + u8(13) + u8(14)
    ops += u8(18) + chunk16("set a; ech") + u8(17) + u16(9) + u8(16) + u8(15) + u8(1)
    s.put("console", "edit_complete", bytes(ops))
    ops = bytearray([1])
    for i in range(70):
        ops += u8(3) + chunk8(f"line {i}") + u8(15)
    ops += u8(13) * 5 + u8(14) * 2 + u8(10) + u8(4) + u8(5) + u8(7) + u8(8) + u8(11) + u8(12) + u8(19)
    s.put("console", "history", bytes(ops))


def gen_cmdline(s: Seeds) -> None:
    def argv(*a: str) -> bytes:
        return b"\0".join(x.encode() for x in a)
    s.put("cmdline", "typical", argv("spellstrike", "-dev", "-basedir", "../base", "+map", "gb_box", "+set",
                                     "sv_cheats", "1", "-width", "1280", "+echo", 'say "hi"', "-5", "two words"))
    s.put("cmdline", "edge", argv("a.exe", "+", "-", "+cmd", "", "x;y", "//c", "-.5", "+set", "v", "-flag", "+last"))


def gen_cvar(s: Seeds) -> None:
    ops = bytearray()
    for i in range(9):
        ops += u8(0) + u32(i) + chunk8(["1e30", "-11", " 0.3 ", "abc", "2147483647", "-2147483648", "nan", "true", "x" * 300][i])
    ops += u8(4) + u32(6) + u32(1) + chunk8("changed")
    ops += u8(6) + chunk8("newvar") + u32(2) + chunk8("hello")
    ops += u8(7) + chunk8("user1") + chunk8("v") + u8(1)
    ops += u8(8) + u8(1) + u8(5) + u32(5) + u32(1) + chunk8("0") + u8(8) + u8(0)
    ops += u8(9) + u8(1) + u8(4) + u32(7) + u32(1) + chunk8("5") + u8(10) + u8(11) + u32(3)
    ops += u8(1) + u32(1) + u32(0x7F800000) + u8(2) + u32(4) + u32(0x80000000) + u8(3) + u32(2)
    s.put("cvar", "ops", bytes(ops))


def gen_bitstream(s: Seeds) -> None:
    data = bytes(range(256)) * 2
    ops = bytearray()
    for op in range(16):
        ops += u8(op) + u8(13) + u8(5) + u8(7)
    ops += u8(11) + u8(40) + u8(12) + u8(32) + u8(64)
    ops += bytes(range(10)) * 3  # byte reader ops
    ops += u8(100)  # round-trip buffer size
    for kind in range(10):
        ops += u8(kind) + u8(17) + u32(0xDEADBEEF) + u32(0x3F800000) + u32(0x41200000) + u8(9) + chunk8("abc") + u8(5)
    s.put("bitstream", "all_ops", u16(len(data)) + data + bytes(ops))
    s.put("bitstream", "empty_stream", u16(0) + bytes(range(16)) * 4)


def gen_string_util(s: Seeds) -> None:
    for i, (a, b) in enumerate([("123", "0x7fffffff"), ("-2147483648", "18446744073709551615"),
                                ("1e-45", "3.4028235e38"), ("  trim me \t", "TRIM"),
                                ("textures/./GB_Floor.GTEX", "a\\b//c/"), ("../x", "c:/y"),
                                ('key "quoted \\"str\\"" { x } // c', "/* c */ y"), ("true", "On")]):
        s.put("string_util", f"pair{i}", u8(32 + i * 20) + u8(i * 3) + a.encode() + b"\0" + b.encode())


def gen_entities(s: Seeds, bsp: Path | None) -> None:
    s.put("entities", "basic", '{\n"classname" "worldspawn"\n"message" "fuzz"\n}\n'
          '{\n"classname" "info_player_warden"\n"origin" "128 -64 40"\n"angle" "90"\n}\n'
          '{\n"classname" "func_door"\n"model" "*1"\n"angles" "0 90 0"\n"angle" "-1"\n"origin" "1 2 3"\n'
          '"origin" "4 5 6"\n}\n')
    s.put("entities", "edge", '{ "a" "" "" "b" }\n{\n}\n{ "classname" "light" "light" "300" "_color" "1 0.5 0" }')
    if bsp and bsp.exists():
        data = bsp.read_bytes()
        off, length = struct.unpack_from("<ii", data, 4)
        text = data[off:off + length].rstrip(b"\0")
        s.put("entities", "bsp_lump", text)


def gen_grimc_map(s: Seeds, tiny_map: str) -> None:
    s.put("grimc_map", "tiny_valve.map", tiny_map)
    s.put("grimc_map", "quake_format.map",
          '{\n"classname" "worldspawn"\n{\n( 0 0 0 ) ( 0 64 0 ) ( 64 0 0 ) gb_floor 0 0 0 1 1\n'
          '( 0 0 64 ) ( 64 0 64 ) ( 0 64 64 ) gb_floor 0 0 0 1 1\n( 0 0 0 ) ( 0 0 64 ) ( 0 64 0 ) gb_wall 0 0 0 1 1\n'
          '( 64 0 0 ) ( 64 64 0 ) ( 64 0 64 ) gb_wall 0 0 0 1 1\n( 0 0 0 ) ( 64 0 0 ) ( 0 0 64 ) *water1 0 0 0 1 1\n'
          '( 0 64 0 ) ( 0 64 64 ) ( 64 64 0 ) {grate 0 0 0 1 1\n}\n}\n'
          '{\n"classname" "light_environment"\n"_light" "255 255 255 200"\n"pitch" "-45"\n"angle" "30"\n}\n'
          '{\n"classname" "light_spot"\n"origin" "32 32 32"\n"_cone" "30"\n"angle" "90"\n}\n')


def gen_modelc_gqc(s: Seeds) -> None:
    for f in sorted((ROOT / "content" / "models").rglob("*.gqc")):
        s.put("modelc_gqc", f.name, f.read_bytes())


# ---------------------------------------------------------------------------
# Synthesised binary inputs
# ---------------------------------------------------------------------------
def wav_bytes(channels: int, rate: int, width: int, frames: int) -> bytes:
    import io
    buf = io.BytesIO()
    with wave.open(buf, "wb") as w:
        w.setnchannels(channels)
        w.setsampwidth(width)
        w.setframerate(rate)
        data = bytearray()
        for i in range(frames):
            v = math.sin(i * 0.05)
            for _ in range(channels):
                if width == 1:
                    data += u8(int(128 + 100 * v))
                elif width == 2:
                    data += struct.pack("<h", int(20000 * v))
                elif width == 3:
                    data += struct.pack("<i", int(4000000 * v))[:3]
                else:
                    data += struct.pack("<i", int(1e9 * v))
        w.writeframes(bytes(data))
    return buf.getvalue()


def wav_float(channels: int, rate: int, frames: int) -> bytes:
    data = b"".join(struct.pack("<f", math.sin(i * 0.1)) * channels for i in range(frames))
    fmt = struct.pack("<HHIIHH", 3, channels, rate, rate * channels * 4, channels * 4, 32)
    body = b"WAVE" + b"fmt " + u32(len(fmt)) + fmt + b"data" + u32(len(data)) + data
    return b"RIFF" + u32(len(body)) + body


def gen_sound(s: Seeds) -> None:
    s.put("sound", "u8_mono_11025.wav", wav_bytes(1, 11025, 1, 300))
    s.put("sound", "s16_stereo_44100.wav", wav_bytes(2, 44100, 2, 400))
    s.put("sound", "s24_mono_48000.wav", wav_bytes(1, 48000, 3, 200))
    s.put("sound", "s32_6ch_22050.wav", wav_bytes(6, 22050, 4, 100))
    s.put("sound", "f32_stereo_32000.wav", wav_float(2, 32000, 256))
    click = ROOT / "content" / "sounds" / "ui" / "click.wav"
    if click.exists():
        s.put("sound", "click.wav", click.read_bytes())


def tga_bytes(w: int, h: int, alpha: bool, rle: bool) -> bytes:
    bpp = 32 if alpha else 24
    hdr = struct.pack("<BBBHHBHHHHBB", 0, 0, 10 if rle else 2, 0, 0, 0, 0, 0, w, h, bpp, 8 if alpha else 0)
    px = bytearray()
    for y in range(h):
        if rle:
            px += u8(0x80 | (w - 1)) + bytes([y * 20 % 256, 40, 200] + ([128] if alpha else []))
        else:
            for x in range(w):
                px += bytes([x * 30 % 256, y * 30 % 256, 99] + ([x * 16 % 256] if alpha else []))
    return hdr + bytes(px)


def bmp_bytes(w: int, h: int) -> bytes:
    row = (w * 3 + 3) & ~3
    pixels = b"".join(bytes([x * 20 % 256, y * 20 % 256, 7] * 1)[:3] * 1 for y in range(h) for x in range(w))
    rows = b"".join(pixels[y * w * 3:(y + 1) * w * 3] + b"\0" * (row - w * 3) for y in range(h))
    info = struct.pack("<IiiHHIIiiII", 40, w, h, 1, 24, 0, len(rows), 2835, 2835, 0, 0)
    head = b"BM" + u32(14 + 40 + len(rows)) + u32(0) + u32(54)
    return head + info + rows


def gen_image(s: Seeds) -> None:
    for name in ("skip.png", "gb_floor.png"):
        f = ROOT / "content" / "textures" / name
        if f.exists():
            s.put("image", name, f.read_bytes())
    s.put("image", "rgba_8x4.tga", tga_bytes(8, 4, True, False))
    s.put("image", "rgb_rle_6x3.tga", tga_bytes(6, 3, False, True))
    s.put("image", "rgb_5x3.bmp", bmp_bytes(5, 3))


def gen_net(s: Seeds) -> None:
    magic = 0x4D495247
    # server role (even byte), Hello -> accept -> unreliable traffic with acks.
    ops = bytearray(b"127.0.0.1:27500\n") + u8(0)
    ops += u8(3) + u8(0) + chunk8("player")
    ops += u8(9 | 0x80) + u32(3) + u16(64) + chunk8("server info")
    ops += u8(8) + chunk8("snapshot") + u8(8) + chunk8("snapshot2")
    ops += u8(2) + u8(0x10) + u16(1) + u16(0) + u32(0) + u8(4) + chunk8("usercmd")
    ops += u8(2) + u8(0x10) + u16(3) + u16(1) + u32(1) + u8(4) + chunk8("usercmd")
    ops += u8(0) + chunk8(bytes([5]) + b"reliable payload") + u8(7) + u16(300) + u8(10) + u16(1) + u8(1)
    ops += u8(0) + chunk8(bytes([6]) + u32(256) + chunk8("bye"))
    s.put("net", "server_session", bytes(ops))
    # client role (odd byte), already connected: Welcome then data, then a reject path.
    ops = bytearray(b"loopback:2\n") + u8(3)
    ops += u8(5) + u8(1) + u32(0)
    ops += u8(4) + u8(0) + u32(7) + u16(64) + chunk8("welcome")
    ops += u8(1) + chunk8(bytes([1 | 0x10]) + u16(5) + u16(0) + u32(0) + u8(0) + b"snap")
    ops += u8(7) + u16(6000) + u8(13) + u8(0) + chunk8(bytes([4]) + u32(5) + chunk8("full"))
    s.put("net", "client_session", bytes(ops))
    raw = bytes([2]) + u32(magic) + u32(1) + chunk8("x" * 31) + chunk8("b=dev&p=friend")
    s.put("net", "raw_hello", b"localhost\n" + u8(0) + u8(0) + chunk8(raw) + u8(12) + u8(0) + u8(11) + u32(2) + chunk8("t"))


def gen_game(s: Seeds, target: str) -> None:
    """Seeds of a game protocol target: written by its own fuzz binary (real encoders)."""
    if target == "netproto":
        s.put(target, "rcon", u8(19) + chunk8("admin") + chunk8("status"))
        s.put(target, "print", u8(4) + chunk8("running"))
    exe = s.tool(f"grim_fuzz_{target}")
    if exe is None:
        s.skip(target, f"grim_fuzz_{target} not built in --build")
        return
    out = s.tmp / f"game_{target}"
    out.mkdir()
    env = dict(os.environ, GRIM_FUZZ_WRITE_SEEDS=str(out))
    subprocess.run([str(exe), str(out)], check=True, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
    for f in sorted(out.iterdir()):
        s.put(target, f.name, f.read_bytes())


# ---------------------------------------------------------------------------
# Tool-compiled binary seeds
# ---------------------------------------------------------------------------
TINY_MAP = """// Game: Spellstrike
// Format: Valve
{
"classname" "worldspawn"
"mapversion" "220"
"_minlight" "16"
%(brushes)s}
{
"classname" "info_player_warden"
"origin" "0 0 40"
"angle" "90"
}
{
"classname" "light"
"origin" "0 0 120"
"light" "250"
}
{
"classname" "func_door"
"angle" "-1"
%(door)s}
"""


def box_brush(x0, y0, z0, x1, y1, z1, tex: str, scale: int = 1) -> str:
    def face(p0, p1, p2, u, v):
        pts = " ".join("( %d %d %d )" % p for p in (p2, p1, p0))  # outward normal: cross(p0 - p1, p2 - p1)
        return f"{pts} {tex} [ {u} 0 ] [ {v} 0 ] 0 {scale} {scale}\n"
    out = "{\n"
    out += face((x0, y0, z0), (x0, y1, z0), (x1, y0, z0), "1 0 0", "0 -1 0")  # bottom (-z)
    out += face((x0, y0, z1), (x1, y0, z1), (x0, y1, z1), "1 0 0", "0 -1 0")  # top (+z)
    out += face((x0, y0, z0), (x1, y0, z0), (x0, y0, z1), "1 0 0", "0 0 -1")  # -y
    out += face((x0, y1, z0), (x0, y1, z1), (x1, y1, z0), "1 0 0", "0 0 -1")  # +y
    out += face((x0, y0, z0), (x0, y0, z1), (x0, y1, z0), "0 1 0", "0 0 -1")  # -x
    out += face((x1, y0, z0), (x1, y1, z0), (x1, y0, z1), "0 1 0", "0 0 -1")  # +x
    return out + "}\n"


def tiny_map_text() -> str:
    walls = [
        (-256, -256, -16, 256, 256, 0, "gb_floor"), (-256, -256, 192, 256, 256, 208, "gb_ceil"),
        (-272, -256, 0, -256, 256, 192, "gb_wall"), (256, -256, 0, 272, 256, 192, "gb_wall"),
        (-256, -272, 0, 256, -256, 192, "gb_wall"), (-256, 256, 0, 256, 272, 192, "gb_wall"),
        (64, 64, 0, 128, 128, 32, "crate1"),
    ]
    brushes = "".join(box_brush(*w) for w in walls)
    door = box_brush(-128, 128, 0, -64, 144, 96, "door_wood1")
    return TINY_MAP % {"brushes": brushes, "door": door}


def micro_map_text() -> str:
    """A 256 x 256 room and a door with 8x texture scale (few luxels): a ~7 KB .gbsp,
    so mutated map inputs stay small."""
    walls = [
        (-128, -128, -16, 128, 128, 0, "gb_floor"), (-128, -128, 128, 128, 128, 144, "gb_ceil"),
        (-144, -128, 0, -128, 128, 128, "gb_wall"), (128, -128, 0, 144, 128, 128, "gb_wall"),
        (-128, -144, 0, 128, -128, 128, "gb_wall"), (-128, 128, 0, 128, 144, 128, "gb_wall"),
    ]
    brushes = "".join(box_brush(*w, scale=8) for w in walls)
    door = box_brush(-32, -32, 0, 32, -16, 64, "door_wood1", scale=8)
    return ('// Game: Spellstrike\n// Format: Valve\n{\n"classname" "worldspawn"\n"mapversion" "220"\n' + brushes +
            '}\n{\n"classname" "light"\n"origin" "0 0 64"\n"light" "200"\n}\n'
            '{\n"classname" "func_door"\n' + door + '}\n')


def bridge(s: Seeds, grimc: Path, name: str, text: str, extra: list[str]) -> tuple[Path, Path, Path]:
    """Compiles map text with grimc bridge; returns (.map, .gbsp, BSP2 kept by --keep)."""
    work = s.tmp / f"bridge_{name}"
    work.mkdir()
    map_path = s.tmp / f"{name}.map"
    map_path.write_text(text, encoding="utf-8")
    out = s.tmp / f"{name}.gbsp"
    s.run([grimc, "bridge", map_path, "-o", out, "--textures", ROOT / "content" / "textures",
           "--ericw", s.ericw, "--work", work, "--keep", "--fast", "--allow-warnings", *extra])
    bsps = sorted(work.rglob("*.bsp"))
    if not bsps:
        raise subprocess.CalledProcessError(1, [str(grimc), "bridge --keep left no .bsp"], b"", b"")
    return map_path, out, bsps[0]


GBSP_LUMP_NAVMESH = 16  # engine/formats/gbsp.h kLumpNavMesh


def gbsp_lump(image: bytes, index: int) -> bytes:
    """One lump of a .gbsp v2 image (header: magic, version, flags, lump_count, then (offset, size) pairs)."""
    offset, size = struct.unpack_from("<II", image, 16 + index * 8)
    return image[offset:offset + size]


def gen_compiled(s: Seeds, targets: set[str]) -> Path | None:
    """gbsp, grimc_bsp2 (+ returns the tiny BSP2 path for the entity seed)."""
    grimc = s.tool("grimc")
    want = targets & {"gbsp", "navmesh", "grimc_bsp2", "entities"}
    if not want:
        return None
    if grimc is None or not (s.ericw / ("qbsp" + EXE)).exists():
        for t in sorted(want - {"entities"}):
            s.skip(t, "needs grimc in --build and ericw-tools (" + str(s.ericw) + ")")
        return None
    # The project's nav block bakes a NavMesh lump into every seed map (format v2).
    project = ["--project", ROOT / "content" / "game.gdf", "--schema", ROOT / "content" / "defs" / "entities.gdf"]
    tiny_map, tiny_gbsp, tiny_bsp = bridge(s, grimc, "tiny", tiny_map_text(), project)
    micro_map, micro_gbsp, micro_bsp = bridge(s, grimc, "micro", micro_map_text(), project)
    if "navmesh" in targets:
        for name, gbsp in (("tiny", tiny_gbsp), ("micro", micro_gbsp)):
            lump = gbsp_lump(gbsp.read_bytes(), GBSP_LUMP_NAVMESH)
            if lump:
                s.put("navmesh", name, lump)
    if "gbsp" in targets:
        s.put("gbsp", "tiny.gbsp", tiny_gbsp.read_bytes())
        s.put("gbsp", "micro.gbsp", micro_gbsp.read_bytes())
        _, nogrid, _ = bridge(s, grimc, "micro_nogrid", micro_map_text(), ["--no-light-grid", *project])
        s.put("gbsp", "micro_nogrid.gbsp", nogrid.read_bytes())
    # The bridge feeds ericw-tools a translated copy; the converter pairs with the SOURCE map.
    if "grimc_bsp2" in targets:
        for name, map_path, bsp_path, flags in (("tiny", tiny_map, tiny_bsp, 0), ("micro_grid", micro_map, micro_bsp, 1)):
            text = map_path.read_bytes()
            s.put("grimc_bsp2", name, u8(flags) + u32(len(text)) + text + bsp_path.read_bytes())
    bsp = tiny_bsp
    return bsp


def gen_gpk(s: Seeds) -> None:
    pakc = s.tool("pakc")
    if pakc is None:
        s.skip("gpk", "needs pakc in --build")
        return
    src = s.tmp / "pak_src"
    (src / "textures").mkdir(parents=True)
    (src / "defs").mkdir(parents=True)
    (src / "textures" / "a.txt").write_bytes(b"hello " * 40)
    (src / "defs" / "b.gdf").write_bytes((ROOT / "content" / "defs" / "economy.gdf").read_bytes())
    (src / "raw.bin").write_bytes(bytes(range(64)))
    (src / "empty.cfg").write_bytes(b"")
    out = s.tmp / "seed.gpk"
    s.run([pakc, "build", src, "-o", out, "--store", "bin", "-q"])
    data = out.read_bytes()
    s.put("gpk", "pak_plain", u8(0) + data)
    s.put("gpk", "pak_fixup_verify", u8(0x0F) + data)
    s.put("gpk", "pak_copy", u8(0x04) + data)


def gen_gtex(s: Seeds) -> None:
    texc = s.tool("texc")
    if texc is None:
        s.skip("gtex", "needs texc in --build")
        s.skip("texc_info", "needs texc in --build")
        return
    png = ROOT / "content" / "textures" / "gb_floor.png"
    for fmt in ("rgba8", "bc1", "bc3", "bc4", "r8"):
        out = s.tmp / f"t_{fmt}.gtex"
        s.run([texc, png, "-o", out, "--format", fmt, "--max-size", "16", "-q"])
        s.put("gtex", f"{fmt}.gtex", out.read_bytes())
        s.put("texc_info", f"{fmt}.gtex", out.read_bytes())
    out = s.tmp / "nomips.gtex"
    s.run([texc, png, "-o", out, "--format", "bc1", "--max-size", "8", "--no-mips", "-q"])
    s.put("gtex", "bc1_nomips.gtex", out.read_bytes())
    faces = [ROOT / "content" / "textures" / n for n in ("gb_blue.png",) * 6]
    out = s.tmp / "cube.gtex"
    s.run([texc, "--cubemap", *faces, "-o", out, "--format", "rgba8", "--max-size", "4", "-q"])
    s.put("gtex", "cube.gtex", out.read_bytes())
    s.put("texc_info", "cube.gtex", out.read_bytes())


SKINNED_GQC = """model fuzzbones {
    source "fuzzbones.gltf"
    scale 1
    lod 0 "body"
    anim wave loop
    anim nod
    hitbox { bone root  group chest  mins -2 -2 0  maxs 2 2 4 }
    hitbox { bone arm  group arm  mins -1 -1 0  maxs 1 1 3 }
    attachment { name tip  bone arm  offset 0 0 3  angles 0 90 0 }
    attachment { name base  bone root  offset 0 0 0 }
    event { anim wave  frame 0  name footstep }
    event { anim wave  frame 5  name cast_release }
}
"""


def skinned_gltf() -> str:
    # A two-bone strip (root -> arm), 8 vertices, 2 clips. glTF units/axes as exported by Blender.
    pos, nrm, uv, joints, weights = [], [], [], [], []
    for z in range(4):
        for x in (-0.5, 0.5):
            pos += [x, z * 1.0, 0.0]
            nrm += [0.0, 0.0, 1.0]
            uv += [x + 0.5, z / 3.0]
            joints += [0, 1, 0, 0]
            w = z / 3.0
            weights += [1.0 - w, w, 0.0, 0.0]
    idx = []
    for z in range(3):
        a = z * 2
        idx += [a, a + 1, a + 3, a, a + 3, a + 2]
    ibm = [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1,
           1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, -1.5, 0, 1]
    times = [0.0, 0.5, 1.0]
    rots = [0, 0, 0, 1, 0, 0, 0.3826834, 0.9238795, 0, 0, 0, 1]
    times2 = [0.0, 0.25]
    rots2 = [0, 0, 0, 1, 0.2588190, 0, 0, 0.9659258]

    blobs = []

    def add(fmt: str, values: list) -> tuple[int, int]:
        data = struct.pack("<" + fmt * len(values), *values)
        off = sum(len(b) for b in blobs)
        pad = (-off) % 4
        if pad:
            blobs.append(b"\0" * pad)
            off += pad
        blobs.append(data)
        return off, len(data)

    views = [add("f", pos), add("f", nrm), add("f", uv), add("B", joints), add("f", weights), add("H", idx),
             add("f", ibm), add("f", times), add("f", rots), add("f", times2), add("f", rots2)]
    buffer = b"".join(blobs)
    acc = [
        {"bufferView": 0, "componentType": 5126, "count": 8, "type": "VEC3", "min": [-0.5, 0, 0], "max": [0.5, 3, 0]},
        {"bufferView": 1, "componentType": 5126, "count": 8, "type": "VEC3"},
        {"bufferView": 2, "componentType": 5126, "count": 8, "type": "VEC2"},
        {"bufferView": 3, "componentType": 5121, "count": 8, "type": "VEC4"},
        {"bufferView": 4, "componentType": 5126, "count": 8, "type": "VEC4"},
        {"bufferView": 5, "componentType": 5123, "count": len(idx), "type": "SCALAR"},
        {"bufferView": 6, "componentType": 5126, "count": 2, "type": "MAT4"},
        {"bufferView": 7, "componentType": 5126, "count": 3, "type": "SCALAR", "min": [0.0], "max": [1.0]},
        {"bufferView": 8, "componentType": 5126, "count": 3, "type": "VEC4"},
        {"bufferView": 9, "componentType": 5126, "count": 2, "type": "SCALAR", "min": [0.0], "max": [0.25]},
        {"bufferView": 10, "componentType": 5126, "count": 2, "type": "VEC4"},
    ]
    doc = {
        "asset": {"version": "2.0", "generator": "tests/fuzz/make_seeds.py"},
        "scene": 0,
        "scenes": [{"nodes": [0, 2]}],
        "nodes": [
            {"name": "root", "children": [1]},
            {"name": "arm", "translation": [0, 1.5, 0]},
            {"name": "body", "mesh": 0, "skin": 0},
        ],
        "skins": [{"joints": [0, 1], "inverseBindMatrices": 6, "skeleton": 0}],
        "meshes": [{"name": "body", "primitives": [{
            "attributes": {"POSITION": 0, "NORMAL": 1, "TEXCOORD_0": 2, "JOINTS_0": 3, "WEIGHTS_0": 4},
            "indices": 5, "material": 0}]}],
        "materials": [{"name": "models/props"}],
        "animations": [
            {"name": "wave", "samplers": [{"input": 7, "output": 8, "interpolation": "LINEAR"}],
             "channels": [{"sampler": 0, "target": {"node": 1, "path": "rotation"}}]},
            {"name": "nod", "samplers": [{"input": 9, "output": 10, "interpolation": "STEP"}],
             "channels": [{"sampler": 0, "target": {"node": 0, "path": "rotation"}}]},
        ],
        "buffers": [{"byteLength": len(buffer),
                     "uri": "data:application/octet-stream;base64," + base64.b64encode(buffer).decode()}],
        "bufferViews": [{"buffer": 0, "byteOffset": o, "byteLength": n} for (o, n) in views],
        "accessors": acc,
    }
    return json.dumps(doc, indent=1, sort_keys=True)


def gen_gmdl(s: Seeds) -> None:
    modelc = s.tool("modelc")
    if modelc is None:
        s.skip("gmdl", "needs modelc in --build")
        return
    for gqc in ("props/crate.gqc", "props/torch.gqc"):
        out = s.tmp / (Path(gqc).stem + ".gmdl")
        s.run([modelc, ROOT / "content" / "models" / gqc, "-o", out, "--content", ROOT / "content", "--quiet"])
        s.put("gmdl", Path(gqc).stem, u8(0) + out.read_bytes())
    d = s.tmp / "skinned"
    d.mkdir()
    (d / "fuzzbones.gltf").write_text(skinned_gltf(), encoding="utf-8")
    (d / "fuzzbones.gqc").write_text(SKINNED_GQC, encoding="utf-8")
    out = s.tmp / "fuzzbones.gmdl"
    s.run([modelc, d / "fuzzbones.gqc", "-o", out, "--quiet"])
    data = out.read_bytes()
    s.put("gmdl", "skinned", u8(0) + data)
    s.put("gmdl", "skinned_nogeometry", u8(1) + data)
    s.put("modelc_gqc", "fuzzbones.gqc", SKINNED_GQC)


# ---------------------------------------------------------------------------
def main(argv: list[str]) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0],
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--build", help="build directory with pakc/texc/modelc/grimc (and grim_fuzz_*) in bin/")
    ap.add_argument("--out", default=str(ROOT / "tests" / "fuzz" / "corpus"), help="corpus root")
    ap.add_argument("--only", default="", help="comma-separated targets (default: all)")
    ap.add_argument("--ericw", default=str(ROOT / "tools" / "bin" / "ericw-tools"), help="ericw-tools directory")
    ap.add_argument("--list", action="store_true", help="list targets and exit")
    ap.add_argument("-v", "--verbose", action="store_true")
    args = ap.parse_args(argv)
    if args.list:
        print("\n".join(TARGETS))
        return 0
    targets = set(TARGETS)
    if args.only:
        targets = {t.strip() for t in args.only.split(",") if t.strip()}
        unknown = targets - set(TARGETS)
        if unknown:
            print("make_seeds: unknown target(s): " + ", ".join(sorted(unknown)), file=sys.stderr)
            return 2
    build = Path(args.build).resolve() if args.build else None
    s = Seeds(Path(args.out).resolve(), build, Path(args.ericw).resolve(), args.verbose)
    try:
        simple = {"gdf": gen_gdf, "cmd": gen_cmd, "console": gen_console, "cmdline": gen_cmdline, "cvar": gen_cvar,
                  "bitstream": gen_bitstream, "string_util": gen_string_util, "project": gen_project, "entity_schema": gen_entity_schema, "sound": gen_sound,
                  "image": gen_image, "net": gen_net, "modelc_gqc": gen_modelc_gqc, "gpk": gen_gpk,
                  "gmdl": gen_gmdl, "itemdefs": gen_itemdefs, "archetypedefs": gen_archetypedefs,
                  "sunder_hud": gen_sunder_hud}
        for t, fn in simple.items():
            if t in targets:
                fn(s)
        for t in GAME_TARGETS:
            if t in targets:
                gen_game(s, t)
        if "gtex" in targets or "texc_info" in targets:
            gen_gtex(s)
        if "grimc_map" in targets:
            gen_grimc_map(s, tiny_map_text())
            test_room = ROOT / "tests" / "data" / "maps" / "test_room.map"
            s.put("grimc_map", "test_room.map", test_room.read_bytes())
        bsp = gen_compiled(s, targets)
        if "entities" in targets:
            gen_entities(s, bsp)
    except subprocess.CalledProcessError as e:
        print(f"make_seeds: {e.cmd[0]} failed ({e.returncode}): {e.stderr.decode(errors='replace')[-2000:]}",
              file=sys.stderr)
        return 2
    finally:
        shutil.rmtree(s.tmp, ignore_errors=True)
    # A seed this run did not write is stale only when the run was complete: after a skip (a tool missing
    # from --build) it may be one the skipped step would have written again.
    removed = 0 if s.skipped else s.remove_stale(targets)
    print(f"make_seeds: wrote {s.written} seed file(s) under {s.out}" +
          (f", removed {removed} stale" if removed else "") +
          (f"; skipped {len(s.skipped)}, no stale seed removed" if s.skipped else ""))
    return 1 if s.skipped else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
