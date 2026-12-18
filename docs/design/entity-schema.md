# Entity schema: one source of truth for map entities

| | |
|---|---|
| **Status** | v1, 2026-12-15 |
| **Owners** | Tools engineer, gameplay engineers |
| **Decision** | [ADR-0016](../adr/ADR-0016-general-purpose-engine.md) |
| **Code** | `engine/core/entity_schema.{h,cpp}`, `engine/bsp/entity_list_source.h`, `tools/defc`, `tools/grimc/entity_check.{h,cpp}`, `game/server/gw_spawn.cpp` (spawn table) |
| **Data** | `content/defs/entities.gdf` (SPELLSTRIKE), `examples/sandbox/content/defs/entities.gdf` |
| **Generated** | `editor/trenchbroom/spellstrike.fgd`, [entity-catalogue.md](entity-catalogue.md), `examples/sandbox/editor/sandbox.fgd` |
| **Related** | [projects.md](projects.md), [grimc.md](grimc.md), [game.md](game.md) §5.3, `editor/trenchbroom/README.md` |

Every map entity class a project knows — its keys, their types, defaults,
ranges and choices, its spawnflags and its editor presentation — is declared
once, in the project's entity schema. Everything else is derived from or
checked against it:

```text
content/defs/entities.gdf ──defc fgd────────► editor/trenchbroom/spellstrike.fgd   (TrenchBroom)
        │               └──defc catalogue──► docs/design/entity-catalogue.md     (docs)
        ├── grimc entities / validate --schema ◄── content/maps/*.map, maps/*.gbsp
        ├── build_content.py (before ericw-tools)
        └── unit_game: classes == gw_spawn.cpp's spawn table; spawner fallbacks == defaults
```

## 1. Format

GDF (engine/core/gdf.h), parsed strictly: unknown statements, repeated
singular keys, wrong value counts, bad values and references to undefined
bases are errors naming the line.

| Statement | Where | Meaning |
|---|---|---|
| `schema 1` | top, first | Format version (`kEntitySchemaVersion`) |
| `note "<text>"` | top | A line of the generated FGD header (`""` = empty line) |
| `section "<title>"` | top | Heading printed before the next class (FGD comment block, catalogue `##`) |
| `base <Name> { ... }` | top | A mixin (FGD `@BaseClass`); never placed in a map |
| `class <name> point\|solid { ... }` | top | An entity class (`@PointClass` / `@SolidClass`) |
| `base A B ...` | class | Bases, defined **earlier** in the file (so there are no cycles) |
| `help "<text>"` | class | Description |
| `size x y z x y z` | class | Editor box (mins, maxs) |
| `color r g b` | class | Editor colour, 0–255 |
| `editor_model "<expr>"` | class | FGD `model(...)` expression, verbatim |
| `hidden true` | class | Valid in maps, not offered by the editor (aliases such as `info_player_deathmatch`, compiler entities such as `func_group`) |
| `role spawn_point` / `role nav_blocker` | class | What the engine tools treat the class as (not inherited): `grimc validate` checks that every `spawn_point` stands in open space; the navmesh bake treats the brushes of a `nav_blocker` solid class (`func_wall`, `func_plat`, `func_breakable`) as walls, and ignores other brush entities (doors stay passable) ([nav.md](nav.md) 1) |
| `field <key> <type> { ... }` | class | A key (below) |
| `flag <bit> "<label>" [on\|off]` | class | A `spawnflags` bit (a power of two) and its editor default |

Field body: `label` (required), `help`, `default`, `min`/`max` (integer and
float fields; **validation only** — the game still clamps), `hidden true`,
`required true`, and for `choices` fields one `choice <value> "<label>"` per
value. Defaults are checked against the type, the choices and the range.

Types (FGD spelling): `string`, `integer`, `float`, `choices`, `color255`,
`target_source`, `target_destination`, `sprite`, `sound`, `studio`.

Implicit keys (never declared): `classname`; `origin` (point classes);
`model` (solid classes: `*N` after compilation); `spawnflags` (any class;
bits it does not declare are a warning); TrenchBroom's `_tb_*` bookkeeping
keys. An empty `default ""` is allowed only for string, target and resource
fields.

Lookup: `find_field(cls, key)` searches the class's own fields, then its
ancestors — every base reachable from it, depth-first in declaration order,
each once (flattened at parse time, so diamond-shaped base graphs cost linear
time) — and the first definition wins, so a class may override a base field
(`angle` on movers). `flag_mask` is the union of the class's and its
ancestors' bits.

## 2. Validation rules

`entity_schema_validate(schema, source, fn, user)` checks every entity of an
`EntitySource` (a `.map` through grimc's `MapEntitySource`, a `.gbsp` entity
lump through `EntityListSource`, or any other adapter) and reports each
finding through `fn`, in entity order, deterministically.

| Finding | Severity |
|---|---|
| no `classname`; unknown class; a base class placed in a map | error |
| value not of the field's type (`integer` = a whole number in i32 range, `90` or `90.0` as the game reads it; `float`; `color255` = three numbers 0–255) | error |
| value not one of a `choices` field's values (numeric values compare as numbers) | error |
| `target_destination` naming no `target_source` value in the map | error |
| `sprite`/`sound`/`studio` path with `\`, `:`, `..` or a leading `/` | error |
| `origin` of a point class not three numbers; negative `spawnflags` | error |
| a `required` key missing | error |
| a key the class does not declare (the game ignores it) | warning |
| a key repeated in one entity (the last value wins) | warning |
| a numeric value outside `min`/`max` (the game clamps it) | warning |
| `spawnflags` bits the class does not declare | warning |

The tools fail on errors, and on warnings with `--werror` (which
`build_content.py`, `dev.py validate` and CI use: the repository's maps have
none).

## 3. Tools

| Command | What it does |
|---|---|
| `defc check <entities.gdf>` | Parse and check the schema; print class counts |
| `defc fgd <entities.gdf> -o <out.fgd> [--check]` | Write the TrenchBroom FGD, or fail with `stale:` if the file differs |
| `defc catalogue <entities.gdf> -o <out.md> [--check]` | The Markdown catalogue (classes, inherited keys with their base, ranges, choices, flags) |
| `grimc entities --schema <s> <map.map\|map.gbsp>... [--werror]` | Validate sources or compiled maps: `path:line: error: class: key: message` |
| `grimc validate <map.gbsp> --schema <s>` | The structural/budget validation plus the entity check (errors are failures) |
| `python3 tools/dev.py validate [--fix]` | All of the above for every project in `PROJECTS` |

The FGD's layout (header from `note`s, section comment blocks, field slots,
`spawnflags(flags)` last, `[]` for classes without own keys) reproduces the
previously hand-written file exactly; tests pin it (`unit_defc`).

## 4. The game side

`game/server/gw_spawn.cpp` spawns through a table of registered classes
(`kSpawnClasses`: classname → spawn function; `func_detail_*` variants are
accepted by prefix). `spawn_class_count()` / `spawn_class_name()` expose it,
and `tests/unit/game/spawn_schema_test.cpp` checks that

* the schema declares exactly the spawned classes (plus `func_detail_*`), and
* where the spawner has a fallback for a missing key, it equals the schema
  default (doors, plats, portcullises, breakables, triggers, dummies, light
  style controllers: 17 values).

The sandbox does the same with its own table (`tests/unit/sandbox`).

## 5. Changing an entity

1. Edit the project's `entities.gdf` (and the spawner, when behaviour
   changes).
2. `python3 tools/dev.py validate --fix` regenerates the FGD and catalogue
   and checks every map.
3. `ctest` (`unit_game`, `unit_defc`, `unit_grimc`) and, for spawner changes,
   `dev.py test-replay` (simulation change).

## 6. Not yet

* The spawner still has its own fallbacks and clamps (checked against the
  schema by tests, not read from it). Reading them from the schema at map
  load is the next step once a second game shares spawn code.
* Other definition files keep their own tolerant runtime loaders; their
  authoring check is `defc defs` (section 7), which also checks that the
  sounds, effects, models and textures they name exist. Map entities'
  resource keys (`noise`, `model`) are not checked against the content yet.
* No event/IO schema yet (`target`/`targetname` only): typed outputs and
  inputs are roadmap §5.

## 7. Definition files: `defc defs`

The same format types a project's **definition files** (MVP M2; PROJECT_PLAN
10.6). `content/defs/defschema.gdf` describes the statements of `items.gdf`,
`fx.gdf` and `materials.gdf`; `tools/dev.py` lists the schema and the files
per project (`Project.def_schema`, `Project.defs`) and `dev.py validate` runs

```bash
defc defs content/defs/defschema.gdf content/defs/items.gdf content/defs/fx.gdf content/defs/materials.gdf --werror --content content
```

The mapping (`tools/defc/defs_check.{h,cpp}`; the tool knows no game):

* a top-level statement `<type> <name> { ... }` is checked against the
  schema class `<type>` (`item`, `effect`, `material`, ...);
* a block `<key> { ... }` inside class C against class `C__<key>`, else
  `B__<key>` for each base B of C in `find_field` order, so a block shared
  by several parents is declared once on a base (`primary_cast` and
  `alt_cast` share the `Cast` base);
* each value of `<key> v ...` or `<key> [ ... ]` against field `key` with
  `entity_schema_check_value` (type, choices, range); `bool` fields are
  choices of `true` and `false`;
* required fields must be present in every block of their class.

Unknown statements, blocks and keys, a statement without a value, and type or
choice errors are errors; a value out of range is a warning (an error with
`--werror`). Ranges are sanity limits against typing mistakes, not tuning
targets: the game's rules about its numbers are tests
(`tests/unit/spells/ttk_test.cpp`). Diagnostics read
`<file>:<line>: error: <type> <name>: <block>: <key>: <message>`. Tests:
`tests/unit/defc/defc_test.cpp`; the runtime loaders' robustness is fuzzed
separately (`itemdefs_fuzz`).

### 7.1 Asset references

`--content <dir>` (`Project.content`) also checks that every asset a
definition names exists. The schema says what an asset is and where it lives
(engine/core/entity_schema.h); the tool knows no game:

```text
asset model {
    file    "{}.gltf"                      // {} = the value; with several patterns every file must exist
}
asset sound {
    defined_in "sounds/sounds.gdf" sound   // a top-level `sound "<value>"` statement of that file
}
field viewmodel studio {
    label   "Viewmodel"
    refers  model                          // every value names a model
}
field on_hit string {
    label   "On-hit effects"
    refers  effect after fx decal          // only the value after `fx` or `decal`:
    refers  sound after sound              // [ status burn 3.0  decal scorch  fx bolt_impact ]
}
```

`defschema.gdf` declares `model`, `texture`, `skybox` (six faces), `sound`,
`sprite`, `effect`, `drift` and `minion`, and marks every field that names one:
item viewmodels and world models, cast effects, decals, beams and trails,
sounds and distant layers, drift patterns, minions, the `fx` / `decal` /
`sound` entries of `on_hit` and `on_touch`, effect sprites and sounds,
material textures and the sky box. A missing asset is an error naming the
file that should exist:
`items.gdf:40: error: item dagger: worldmodel: no model 'models/props/w_dagger' (content/models/props/w_dagger.gltf)`.
The check found six `worldmodel` entries naming world models that were never
made (dropped items are drawn with their viewmodel); they were removed.

At run time, an item whose viewmodel is missing is drawn with
`viewmodels/v_staff`, and the client logs it once per model
(`viewmodel: models/viewmodels/v_hunters_longbow.gmdl is missing or not loadable; drawing viewmodels/v_staff in its place`).
