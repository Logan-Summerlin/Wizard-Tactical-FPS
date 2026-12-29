# Content

Everything the game loads comes from `content/` and is compiled into `<build>/base`. Never commit compiled output. Maps
have [their own guide](maps.md).

```bash
python3 tools/build_content.py --bin build/linux-gcc/bin --out build/linux-gcc/base -j 4
```

The build is incremental: it keeps a record of the command and the contents of the inputs behind every output
(`content_work/built.json` beside the output), rebuilds what differs, and deletes outputs whose source is gone.
`--only textures,sprites,models,maps,copy` limits it, `--pack` also writes `pak0.gpk`, `--force` rebuilds all, and
`--watch` keeps running and builds what changes; a client started with `-dev` then shows most changes at once
([client.md](client.md#5-live-reload)).

| Source in `content/` | Compiled to | By |
|---|---|---|
| `textures/**/*.png`, `sprites/*.png` | `.gtex` | `texc` |
| `models/**/*.glb` with a `.gqc` beside it | `.gmdl` | `modelc` |
| `maps/*.map` (generated, see below) | `.gbsp` | `grimc` with ericw-tools |
| `sounds/`, `music/`, `defs/*.gdf`, `fonts/`, `cfg/`, `game.gdf` | copied | |

## 1. What is generated

Nearly all art, sound and maps come from Python scripts in `tools/content_gen`
([how to run them](../tools/content_gen/README.md)).

| Files | Committed? | To change them |
|---|---|---|
| `content/maps/*.map` | no; written during the content build | edit the layout script. **Edits in TrenchBroom are not tracked and are overwritten** when the generator or a layout changes |
| textures, sprites, sounds, voices, models | yes | edit the generator and run it, or replace the file by hand. Running the generator again overwrites a replaced file, so remove its entry too |
| `editor/trenchbroom/spellstrike.fgd` | yes | edit `content/defs/entities.gdf`, then `python3 tools/dev.py validate --fix` |

Run `python3 tools/content_gen/generate_assets.py --validate-only` after adding or replacing files: it checks names,
sizes, formats, references between definitions and the 128 MB budget for `content/`.

## 2. Definition files (`content/defs/*.gdf`)

| File | Defines |
|---|---|
| `items.gdf` | weapons, spells, armour, utilities: price, delivery, damage, times, recoil, sounds, effects |
| `archetypes.gdf` | archetypes, passives, signatures |
| `modes.gdf`, `economy.gdf` | round rules, money |
| `bots.gdf` | bot skill and buy lists |
| `entities.gdf` | map entities, shared by the editor, the tools and the game |
| `materials.gdf`, `surfaces.gdf`, `lightstyles.gdf` | texture properties, physics and footsteps, animated lights |
| `fx.gdf`, `held.gdf` | effects; how a character holds and casts each item |
| `voices.gdf`, `maps.gdf` | voice lines; the maps offered in the menu |

The header comment of each file explains its keys.

**Checks.** `defschema.gdf` types every file but `entities.gdf`, which types the maps. `python3 tools/dev.py validate`
reports unknown keys, wrong types, values out of range, and names of items, sounds, effects, models and textures that do
not exist. The game itself warns about an unknown key with file and line, and uses the default. A new key goes into the
code that reads it and into `defschema.gdf`; unit tests compare the two for the match rules and the casts.

**Loading.** Every `map` and `map_restart` reads items, modes, economy, archetypes, minions and bots again.
`reload_defs` (needs `sv_cheats 1`) loads them into the running game, or changes nothing when one file has an error; it
refuses a changed list of items, archetypes or minions, which needs `map` or `map_restart`. Effects, sounds, materials
and held items reload by themselves with `-dev`. For the other files start the program again.

**Built-in copies.** Programs and tests without content use the texts of `items.gdf`, `archetypes.gdf`, `bots.gdf` and
`surfaces.gdf`, which the build puts into the program (`cmake/EmbedDefs.cmake`). There is no second copy to edit.

GDF is a list of `key value` statements, blocks `{ }` and lists `[ ]`, with `//` comments. One trap: when a block is
written **on one line**, every unquoted word after the first value starts a new key. Quote strings, and write longer
blocks over several lines.

## 3. Textures

* Names have **at most 15 characters**, lower case, letters, digits and `_`, unique without their folder. They are
  stored in the map format.
* One texel is one unit: a 128 × 128 texture covers a wall of 128 × 128 u.
* The texture sets are drawn at **four texels per unit**: `textures/hd/<name>.png` is a twin of four times the size that
  the material names as its `albedo`. Editor, layouts and compiler read the size from `textures/<name>.png`, so a dense
  texture still covers the same wall. The generator writes both files from one painter.
* They are painted like the backgrounds of a hand-drawn film: flat tones laid in brush patches, a hard light and a hard
  dark edge on everything carved, thin pen lines, no photographic noise. The strokes are in `assets/brushwork.py`,
  surfaces in `surfaces.py` and `patterns.py`, carved work in `ornament.py`, hangings, plants and windows in
  `hangings.py`, landscapes, shields, dials and rugs in `pictures.py`.
* Every map has a set of its own (`assets/texsets/<theme>.py`) of about a hundred textures, on top of what all share
  (`texsets/shared.py`). A set names the picture, its size, its role and its surface in one line per texture; the
  generator writes the entries of `materials.gdf` below the marker line from it.
* `<theme>_cover_hi` and `<theme>_cover_lo` are one 64 wide side of standing (96) and crouch cover (40); `P.cover`
  stretches whole pictures over a block.
* A prefix sets the behaviour:

  | Prefix | Meaning |
  |---|---|
  | `sky…` | sky surface; the cube map has six files `textures/sky/<name>_ft bk lf rt up dn.png` |
  | `*…` | liquid. The file name leaves out the `*`, because Windows forbids it |
  | `{…` | alpha-tested, for gratings; players and views pass or not by entity, not by texture |
  | `+0…` to `+9…` | frames of an animation |
  | `_…` | documentation, never compiled |

* Tool textures: `clip` blocks players, `skip`, `hint`, `trigger`, `origin`, `nodraw`.
* `materials.gdf` gives a texture its surface, detail texture, scrolling, warp, fog colour or transparency. A texture
  without an entry works; an entry with a wrong surface makes wrong footsteps.
* `texc` compresses to BC1 (opaque), BC4 (single channel) or BC3 (alpha) and builds mips in linear light.
* **Visibility:** the mean value of a wall, floor or cover texture lies between 0.35 and 0.65 with little contrast.
  Bright, saturated or emissive textures (role *accent*) go above head height or on floors. The validator checks this by
  role.

## 4. Models

A model is a binary `.glb` (glTF: metres, +Y up, +Z forward) and a `.gqc` text file that tells `modelc` what to do:

```text
model cinder_witch {
    source "models/characters/cinder_witch.glb"
    scale 39.3701
    lod 0 "Body_LOD0"
    lod 1 "Body_LOD1" 0.12
    anim run loop
    anim cast
    hitbox { bone head  group head  mins -4.2 -4 -4.5  maxs 4.5 4 8.2 }
    attachment { name hand_r  bone hand_r  offset 0 -3.2 -0.6 }
    event { anim walk  frame 0  name footstep }
}
```

* At most 48 joints, 2 weights per vertex, animation at 30 FPS; bind rotations are identity.
* Hit boxes and attachments are in engine units and axes (+X forward, +Y left, +Z up), measured from the joint's bind
  position.
* The vertex attribute `_OUTLINE` marks the ink shell: a copy of the surface, turned inside out, that the shader widens
  to a line. Its value (0 to 1) is the thickness of the line there. A model that has one is drawn cel-shaded
  ([rendering.md](rendering.md)).
* An item is `viewmodels/v_<item>` in the player's own hands and `world/w_<item>` in a character's hand (attachment
  `focus`) or on the ground.
* `modelview +mv_model <name>` shows the compiled result.

**Characters** (`tools/content_gen/assets/characters/<name>.py`, one module each) look like characters of a hand-drawn
anime: pointed locks of hair, large painted eyes, clear silhouettes, flat colours with one hard shadow, ink lines. They
share one skeleton, one set of 30 clips and one hit box table, so any character can replace any other; the kit adds the
joints of the hem, a module the joints of its hair, ribbons and capes, which swing by themselves in every clip. Rules
the generator checks: 26,500 / 5,000 / 1,500 triangles for LOD 0 / 1 / 2 without the ink, team colour on at least 16% of
the surface, clothing value at least 0.58 for Wardens and at most 0.26 for the Covenant, nothing below the floor. Do not
move the head or the limbs away from the hit boxes: what players see must be what they can hit. Designs are original and
modest. `bone_servant` (the raised skeleton) and `straw_dummy` (the practice range) are built the same way and belong to
no side.

**Clips** (`assets/clips.py`, with the tools in `posing.py`) are staged like drawn animation: a pose with a clear line,
a wind-up, the hips leading and the hand trailing, a held accent, a settle. The gaits are cycles of planted steps; their
true speeds are in the table of `cl_character_anim.cpp`. The server takes the hit boxes from the first frame of `idle`,
`run` and `crouch_idle`: after changing one of these, renew `game/shared/hitbox_builtin.h` ([testing.md](testing.md)).

**Viewmodels** (`tools/content_gen/assets/viewmodels/<item>.py`) need the clips `idle` (the only loop), `draw` (exactly
0.5 s), `cast` (no longer than the cast interval), `inspect`, and `cast_alt` and `recharge` where the item has them.
Every clip ends on the first frame of `idle`, and the middle of the screen stays clear. While a spell channels, the
client swings round the pose at 35% of `cast`. The same module makes the model in other characters' hands: `WORLD_AXES`,
`WORLD_REACH` and `WORLD_SCALE` turn, lengthen and enlarge it to be known across a room. At most 34,000 triangles with
the ink.

Look at either while you write it (rendered by `modelview`, `content/` stays untouched):
`python3 tools/content_gen/preview.py character cinder_witch --out /tmp/p`.

## 5. Sounds, music, voices

WAV, 16 bit, mono, 44,100 or 22,050 Hz, peak at −1 dBFS, declared in `content/sounds/sounds.gdf`. Loudness is set there
by `volume`, not in the file. Loops must repeat without a click. `audible` is the radius in units, and gameplay depends
on it: bots hear by the same number.

Music the game does not use yet is in [music/demos](../music/demos/README.md), with its MIDI files and source.

Voice files are `content/sounds/voice/<character>/<line>.wav`, 0.3–2.0 s, 22,050 Hz mono. The committed ones are
synthesised placeholders. To use a recording, replace the file under the same name and remove that line from the
generator run (`--only` without `sounds`).

## 6. Recipes

**A new item.** `python3 tools/new_item.py ember_wand --like prism_wand` copies the most similar item in `items.gdf` and
puts it on the buy menu (`modes.gdf`); the copy is playable at once with `give ember_wand`. Then tune the numbers (the
header of `items.gdf` lists every primitive), give it its own viewmodel, icon, sounds and effects, a class in `held.gdf`
and an entry in the bots' buy lists in `bots.gdf`. Run `dev.py validate` and record the goldens that cover every item,
as the tool prints. A new *kind* of behaviour is a C++ primitive in `game/shared` first ([gameplay.md](gameplay.md)).

**A new texture.** Add a line to the map's set in `tools/content_gen/assets/texsets/`, run `generate_assets.py --only
textures --match <name>` and use its name in a layout. (Or drop a PNG into `content/textures` and write its entry in the
hand-written part of `materials.gdf`.)

**A new sky.** Add a `SkyDef` to `tools/content_gen/assets/sky.py`, the name to `mapgen/textures.py` and
`materials.gdf`.

**A new map entity.** See [architecture.md](architecture.md): the class goes into `entities.gdf` and the spawner table
together.

**A new map.** See [maps.md](maps.md).

## 7. Compiled formats

The layouts are defined once, in `engine/formats/*.h` (`.gbsp`, `.gmdl`, `.gtex`, `.gpk`), little-endian with a magic
number and a version. A reader accepts exactly its own version, checks every offset and count, and has a fuzz target.
Change a format by raising its version and rebuilding the content; there is no migration.
