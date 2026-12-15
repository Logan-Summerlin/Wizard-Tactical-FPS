# TrenchBroom integration

Spellstrike maps are authored in [TrenchBroom](https://trenchbroom.github.io/)
2024.1 or later, in the **Valve 220** map format (PROJECT_PLAN §14.5, §16).
TrenchBroom is used only as a separate program (§22).

| File | Purpose |
|---|---|
| `GameConfig.cfg` | Game definition (config version 9): Valve format, loose PNG textures, FGD, tags, compile tools |
| `spellstrike.fgd` | Entity definitions: the full §14.6 set (Valve FGD syntax). **Generated** from the entity schema `content/defs/entities.gdf` by `defc fgd`; edit the schema and run `python3 tools/dev.py validate --fix` ([entity-schema.md](../../docs/design/entity-schema.md)) |
| `CompilationProfiles.cfg` | Default compile profiles (grimc bridge, fast bridge, Python validation) |
| `GameEngineProfiles.cfg` | "Launch engine" profile (`+map <name>`) |
| `initial_valve.map` | Starting map for *File > New* |
| `Icon.png` | Game icon in the game list |

## Installation

1. Copy or symlink this directory into TrenchBroom's user games folder under
   the name `Spellstrike`:
   * Linux: `~/.TrenchBroom/games/Spellstrike`
   * Windows: `%APPDATA%\TrenchBroom\games\Spellstrike`
   * macOS: `~/Library/Application Support/TrenchBroom/games/Spellstrike`

   ```sh
   ln -s "$PWD/editor/trenchbroom" ~/.TrenchBroom/games/Spellstrike
   ```
2. Start TrenchBroom, open *Preferences > Spellstrike* and set:
   * **Game path**: the repository root (the directory that contains
     `content/`). TrenchBroom then reads textures from
     `content/textures/*.png` (`filesystem.searchpath` is `content`).
   * **grimc**: `<repo>/build/dev/bin/grimc` (or another preset's build).
   * **python3**: your Python 3 interpreter (for the validation profile).
3. Open a map from `content/maps/` or create a new one (*Valve* format).

## Textures

* Loose PNG files, 1 texel = 1 world unit at scale 1. World-aligned
  texturing is the default; keep scale 1 everywhere.
* Names are at most **15 characters** (the Quake BSP miptex limit used by the
  Phase 1 bridge) and form one flat namespace.
* Prefixes carry meaning: `sky*` sky, `{` alpha-tested, `*` liquid, `+0`..`+9`
  animated frames. Tool textures: `clip`, `skip`, `hint`, `trigger`,
  `origin`, `nodraw` (tagged and drawn translucent in the editor).
* **Liquids**: a file name cannot contain `*` on Windows, so the liquid
  texture `*water1` is stored as `content/textures/water1.png`. TrenchBroom
  therefore lists it as `water1`; the bridge restores the `*` for every
  texture flagged `liquid` in `content/defs/materials.gdf`, so faces
  textured `water1` in the editor become water volumes. Generated maps write
  `*water1` directly (TrenchBroom shows those faces with the missing-texture
  pattern; retexturing them with `water1` is equivalent).
* `textures/sky/*` (cube faces), `textures/models/*` and `detail_*` are
  excluded from the texture browser.

## Compiling

`CompilationProfiles.cfg` uses TrenchBroom's own variables:

| Variable | Meaning |
|---|---|
| `${MAP_DIR_PATH}` | Directory of the saved .map |
| `${MAP_FULL_NAME}` | File name with extension (`ashford_gb.map`) |
| `${MAP_BASE_NAME}` | File name without extension (`ashford_gb`) |
| `${GAME_DIR_PATH}` | The configured game path (the repository root) |
| `${grimc}`, `${python3}` | Tool paths from *Preferences > Spellstrike* |

The main profile runs:

```text
${grimc} bridge "${MAP_DIR_PATH}/${MAP_FULL_NAME}"
         -o "${GAME_DIR_PATH}/build/dev/base/maps/${MAP_BASE_NAME}.gbsp"
         --textures "${GAME_DIR_PATH}/content/textures"
         --ericw "${GAME_DIR_PATH}/tools/bin/ericw-tools"
```

i.e. `grimc bridge <map file> -o <game dir>/base/maps/<map name>.gbsp`,
where the runtime *game dir* (the directory holding `bin/` and `base/`) is
`${GAME_DIR_PATH}/build/dev` in a developer checkout. For another preset, or
an installed game whose root is the game path, edit the `-o` path in the
compile dialog (for an install: `${GAME_DIR_PATH}/base/maps/${MAP_BASE_NAME}.gbsp`).
Save the map before compiling; the profiles compile the saved file.

The *Validate* profile runs `tools/content_gen/bridge_check.py` on the map,
which performs the same ericw-tools steps as the bridge and prints leak,
visibility and lighting statistics (see `content/maps/README.md`).

## Entity conventions (spellstrike.fgd)

Every class, key and default is listed in the generated
[entity catalogue](../../docs/design/entity-catalogue.md); `grimc entities`
checks a map against the same schema before it is compiled.

* Player-sized entities (spawns, teleport destinations, training dummies) use
  a 32 x 32 x 72 box centred on the origin; the game drops them to the floor.
* `angle` is a yaw in degrees (0 = +X). Movers (`func_door`, `trigger_push`)
  also accept -1 (up) and -2 (down).
* Light directions (`light_spot` `mangle`, `light_environment` `pitch`) use
  the ericw-tools/Source light convention: pitch -90 points straight down.
  This differs from view angles, where positive pitch looks down.
* Light `style` numbers refer to `content/defs/lightstyles.gdf`; lights with a
  `targetname` get a switchable style 32-63 assigned by the light compiler.
* `func_detail` does not seal or split visibility; seal the map with world
  brushes. Grates (`{grate1`) belong on `func_wall` or `func_detail`.
* `func_plat` is drawn in its raised position and starts lowered.
* `light_environment`, `light_spot` and `light_style_controller` are
  Grimoire entities; the bridge translates them for ericw-tools (table in
  `tools/content_gen/mapgen/README.md`).
