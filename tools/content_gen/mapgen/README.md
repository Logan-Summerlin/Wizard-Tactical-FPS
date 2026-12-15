# mapgen: Valve 220 map generation and the Phase 1 bridge rules

`mapgen` is a small Python library that writes TrenchBroom-compatible
**Valve 220** `.map` files, plus the layouts of the committed gray-box maps.
`tools/content_gen/bridge_check.py` uses it to validate maps through
ericw-tools exactly the way `grimc bridge` does (ADR-0005,
`docs/design/architecture.md` §7). This README is also the reference for the
**ericw-tools translation table** that the C++ bridge must implement.

```text
tools/content_gen/
  build_maps.py          generate content/maps/*.map (deterministic; --check, --preview DIR)
  bridge_check.py        compile maps with ericw-tools via the bridge steps; print stats
  mapgen/
    geometry.py          vectors, Face, Brush, plane winding, Valve 220 texture axes
    brushes.py           box, extrude, wedge, ramp, ridge, slope_strip, stairs, prism, hollow_room
    negspace.py          NegativeSpace: air boxes -> sealed structural solid
    mapfile.py           MapFile/Entity writer, minimal .map reader
    textures.py          texture table (names, sizes, prefixes, liquid file names)
    fgd.py               FGD parser; maps are validated against spellstrike.fgd
    gdf_check.py         syntax and cross-reference checks for content/defs/*.gdf
    preview.py           plan-view PNG previews for layout review
    layouts/             gb_box.py, lab_movement.py, ashford_gb.py
```

## Library

```python
from mapgen import MapFile, box, ramp, stairs, hollow_room, Opening, point_entity, brush_entity

m = MapFile("My map")
m.worldspawn.set("_minlight", 32)
m.world(hollow_room((-512, -512, 0), (512, 512, 256), 32,
                    floor="gb_floor", walls="gb_wall", ceiling="gb_ceil",
                    openings=[Opening("+x", center=0, width=128, height=128)]))
brush, run = ramp((0, 0, 0), "+x", width=128, height=64, angle_deg=30,
                  texture={"slope": "gb_blue", "all": "gb_trim"})
m.world(brush)
m.add(point_entity("info_player_start", (0, 0, 40), angle=0))
m.write(Path("content/maps/my_map.map"))
```

* **Output format**: header lines `// Game: Spellstrike` and `// Format: Valve`,
  `"mapversion" "220"` on worldspawn, one face per line:
  `( p0 ) ( p1 ) ( p2 ) texture [ ux uy uz uoff ] [ vx vy vz voff ] rot su sv`.
  Numbers are integers where possible, otherwise at most 6 decimals.
* **Plane winding**: the outward normal is `normalize(cross(p0 - p1, p2 - p1))`
  (the brush lies behind every face plane). Plane points are always real
  vertices of the face (chosen as the largest triangle), so they stay on the
  integer grid whenever the geometry does. Every brush is validated: convex,
  closed, outward faces, no duplicate planes, names at most 15 characters.
* **Texture axes**: world-aligned ("paraxial") Valve 220 axes, scale 1
  (1 texel per unit): floors and ceilings project on XY (`[1 0 0] [0 -1 0]`),
  walls facing X on YZ (`[0 1 0] [0 0 -1]`), walls facing Y on XZ
  (`[1 0 0] [0 0 -1]`); sloped faces use their dominant axis, ties going to
  the floor projection (a 45 degree ramp is textured like a floor).
* **Texture specs**: a name, or a mapping with selectors `+x -x +y -y +z -z`,
  `slope` (non-axial faces), `top` / `bottom` / `sides`, `all`.
* **Shapes**: `box`, `extrude` (any convex profile along an axis), `wedge`
  (slope inside a box), `ramp` (exact angle; returns the run), `ridge`
  (double-sided surf ramp), `slope_strip` (sideways slope for surf corridors),
  `stairs` (step height, depth, count, optional landing), `prism` (n-gon
  pillar), `hollow_room` (sealed room whose interior is exactly the given box,
  with doorway/window `Opening`s made by splitting walls; no CSG).
* **NegativeSpace**: describe a level as axis-aligned *air boxes* inside an
  envelope; everything else becomes greedily merged structural boxes, each
  face textured from the air it touches (floor / wall / ceiling or sky). A
  merged brush never mixes sky with other textures, because qbsp makes a whole
  brush sky if any face is sky. `check_connections()` asserts the openings
  between air boxes match the plan. Keep sky-topped boxes at one height.
* **Spawns** are placed `SPAWN_Z = 40` above the floor (hull half-height 36
  plus 4).

## The Phase 1 bridge steps (what grimc bridge and bridge_check.py do)

1. Copy the `.map` to a work directory (`build/mapcheck/<map>/` for the
   checker).
2. Translate entities for ericw-tools (table below) and inject
   `"_wad" "grim_bridge.wad"` into worldspawn (removing any `wad` key).
3. Canonicalise texture names: bare liquid file names become their `*` map
   names (`water1` -> `*water1`, see "Texture names").
4. Write a **names-only WAD2** `grim_bridge.wad`: header `"WAD2"`, lump count,
   directory offset; one lump per texture of type `0x44` (miptex),
   compression 0, containing only the 40-byte miptex header
   (`char name[16]; u32 width, height; u32 offsets[4] = 0`). Include every
   texture the map uses **plus all tool textures** (`clip skip hint trigger
   origin nodraw`): qbsp looks up `skip` even when it is unused. Sizes come
   from `content/textures/<file>.png`, falling back to the texture table.
5. Run, with `LD_LIBRARY_PATH=<ericw-tools dir>` on Linux:

   ```text
   qbsp  -bsp2 -notex -wadpath <work> <work>/<map>.map
   vis   <work>/<map>.bsp                         (bridge_check --fast: vis -fast)
   light -bspxlit -extra4 -bounce <work>/<map>.bsp (bridge_check --fast: no -extra4)
   ```

6. Fail on a leak: a `<map>.pts` file, or qbsp output containing
   `Reached occupant`, `Leak file written` or `LEAK`; fail on a non-zero exit
   code of any tool and on `WARNING` lines (the checker allows only
   `Multiple info_player_start entities` and `No info_player_coop/deathmatch
   entities in level`).
7. Read the BSP2: textures keep their names and sizes in the miptex lump
   (with `-notex` the miptex headers are written without pixels), lighting is
   in the BSPX `RGBLIGHTING` lump (3 bytes per luxel; a face's layer `i` is at
   `(lightofs + i * w * h) * 3`). ericw-tools v0.18.1 writes an **empty**
   `BRUSHLIST` even with `-wrbrushes`, so collision brushes must come from the
   `.map` source, paired with BSP sub-models by brush-entity order (qbsp
   numbers sub-models `*1..*N` in entity order, skipping `func_detail` and
   `func_group`, which it merges into the world).

Facts verified with ericw-tools v0.18.1:

* `-bounce` takes no argument when followed by the bsp path.
* The light lumps are stored with a 0.5 range scale: a luxel byte is about
  `light value / 2`, and `_minlight 32` produces byte 16. With the engine's
  `kLuxelOne = 128` (128 == 1.0), **`_minlight 32` is the 12.5% light floor**
  of PROJECT_PLAN §14.3. Our maps set it on worldspawn.
* Without texture pixels ericw bounces light as if every surface were
  white, which roughly doubles indoor light; our maps set
  `"_bouncescale" "0.5"` to compensate. Both keys are ordinary ericw
  worldspawn keys and pass through the bridge unchanged.
* Lightmap layers are stored in the face's style order, and style 0 is not
  always first (a face lit by a style-2 lantern can store style 2 first).
* `light` treats any entity whose classname starts with `light` as a light
  source, which is why the Grimoire-only `light_*` entities must be
  translated or removed.

### ericw-tools translation table

| Source entity / key (Grimoire, spellstrike.fgd) | Written for ericw-tools | Notes |
|---|---|---|
| worldspawn (all) | + `"_wad" "grim_bridge.wad"`, `wad` removed | |
| worldspawn `_minlight`, `_minlight_color`, `_bouncescale`, `_dirt` | unchanged | ericw keys |
| `light_environment` (at most one) | removed; worldspawn gets: | point entity |
|   `_light` `n` (or Source style `r g b n`) | `_sunlight` `n` (and `_sunlight_color r g b`) | default 200 |
|   `_color` `r g b` | `_sunlight_color` `r g b` | 0-255 |
|   `angle` (yaw), `pitch` (default -90), or `mangle` `yaw pitch roll` | `_sun_mangle` `yaw pitch 0` | pitch -90 = straight down (ericw/Source light convention) |
|   `_ambient` `n` | `_sunlight2` `n` | sky dome |
|   `_ambient_color` `r g b` | `_sunlight2_color` `r g b` | |
|   `_penumbra` `deg` | `_sunlight_penumbra` `deg` | |
| `light_spot` | classname `light` | |
|   `mangle` `yaw pitch roll` | `mangle` unchanged (default `0 -90 0`) | ericw spotlight direction |
|   `_cone` (full outer angle, default 40) | `angle` | ericw's spot cone key is `angle`; any `angle` key on the spot is dropped first |
|   `_softangle` | `_softangle` unchanged | inner cone |
|   `light`, `_color`, `style`, `wait`, `delay`, `_falloff`, `_deviance`, `_samples`, `targetname` | unchanged | |
| `light` | unchanged | ericw semantics: `light`, `_color`, `style`, `wait` (fade scale), `delay` (formula), `_falloff`, `targetname` (gets a switchable style 32-63) |
| `light_style_controller` | removed | runtime only; would otherwise become a light |
| `env_*`, `ambient_sound`, `info_*`, `prop_static`, `trigger_*`, other point entities | unchanged | copied to the BSP entity lump, ignored by the tools |
| `func_detail` | unchanged | merged into the world by qbsp, does not seal or split vis |
| other brush entities (`func_door`, `func_plat`, `func_wall`, `func_ladder`, `func_ivy`, `func_buyzone`, `func_nexus`, `trigger_*`, ...) | unchanged | become sub-models `*N` |
| face texture = bare liquid file name (`water1`) | `*water1` | qbsp needs the `*` prefix for liquid contents |

The `.gbsp` entity lump should be built from the **source** `.map` entities
(not the ericw copy) so the Grimoire-only entities and keys survive; the BSP
entity lump only supplies the `"model" "*N"` numbering, which follows the
brush-entity order above.

## Texture names

Map texture names (bridge rule, architecture §6): at most **15 characters**,
lower case, one flat namespace. Prefixes: `sky*` sky, `*` liquid, `{`
alpha-tested, `+0`..`+9` animated; tool textures `clip skip hint trigger
origin nodraw`. The file for a name is `content/textures/<name>.png`, except
that liquids drop the `*` (not a legal Windows file name character):
`*water1` -> `textures/water1.png` (`mapgen.textures.texture_file`), and the
bare name is accepted as an alias (`mapgen.textures.map_name`).

## Map conventions used by the generated maps

* Sealed: the shell (or `NegativeSpace` envelope) encloses everything; point
  entities are never placed inside solids.
* Lights: `_minlight 32`, `_bouncescale 0.5`; most point lights use
  `wait` 0.25-0.6 so they reach the floor from ceiling height. Styles follow
  `content/defs/lightstyles.gdf` (1 torch flicker, 2 slow pulse, 4 candle).
* Sky: `sky_dusk` ceilings, sun from a `light_environment`.
* Every entity class and key must exist in `editor/trenchbroom/spellstrike.fgd`
  (`build_maps.py` fails otherwise).
