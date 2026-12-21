# Projects: the manifest, hosts and identity

| | |
|---|---|
| **Status** | v1, 2026-12-15 |
| **Owners** | Technical director, tools engineer |
| **Decision** | [ADR-0016](../adr/ADR-0016-general-purpose-engine.md) |
| **Code** | `engine/core/project.{h,cpp}`, `engine/fs/fs_project.{h,cpp}`, `engine/platform` (identity), `tools/defc` (`manifest`), `tools/dev.py` (`PROJECTS`, `validate`) |
| **Related** | [entity-schema.md](entity-schema.md), [engine-generalization.md](engine-generalization.md), [examples/sandbox/README.md](../../examples/sandbox/README.md), [fs.md](fs.md) |

A *project* is one game built on Grimoire: SPELLSTRIKE (`content/`, `game/`,
`apps/`) and the sandbox example (`examples/sandbox/`). The engine names no
game; a project describes itself in a **manifest**, and its host executables
take their identity from it.

## 1. The manifest: `game.gdf`

One GDF file at the root of the project's content. `tools/build_content.py`
copies SPELLSTRIKE's `content/game.gdf` to `<build>/base/game.gdf`, where the
hosts find it through the VFS (a later game directory or pack may override
it, like any file).

```text
manifest 1
project spellstrike {
    name            "Spellstrike"
    version         "0.1.0"
    engine_api      1
    content_version 1
    user_dir        "Spellstrike"
    start_map       ""
    tick_rate       64
    budget_profile  min_spec_720p
    nav {
        agent_radius    24
        agent_height    72
        agent_climb     18
        agent_max_slope 45
        cell_size       8
        cell_height     2
    }
}

budget min_spec_720p {
    map_memory_mb       48
    lightmap_pages      8
    entities            512
    max_dark_percent    1
    light_floor_percent 22
}

budget test_maps {
    base                min_spec_720p
    light_floor_percent 12
    maps [ "gb_box" "lab_movement" "ashford_gb" "spike_d" "ashford_keep" "test_room"
           "rt_depth" "rt_hall" "rt_light" "rt_sky" "rt_trans" "rt_vis" ]
}
```

| Key | Required | Meaning | Rule |
|---|---|---|---|
| `manifest` (top level) | yes | Format version of the file | integer ≤ `kProjectManifestVersion` (1); a newer one is `Unsupported` |
| `project <id>` (top level) | yes, once | The project's id | `[a-z][a-z0-9_]*`, ≤ 31 characters |
| `name` | yes | Display name: window title, SDL app name, log lines, config headers | 1–63 printable bytes, no leading/trailing space |
| `version` | yes | The game's own version | starts with a digit; `[0-9A-Za-z.+-]`, ≤ 31 |
| `engine_api` | yes | Engine API generation the project targets | integer ≥ 1; hosts accept `kEngineApiMinSupported..kEngineApiVersion` (1..1) |
| `content_version` | no (1) | Bumped when old content no longer loads | integer ≥ 1 |
| `user_dir` | no (`name`) | Per-user directory name | one portable path segment: no `/ \ : * ? " < > \|`, not `.`/`..`, no trailing dot or space, not a Windows device name (`CON`, `PRN`, `AUX`, `NUL`, `COM1`–`9`, `LPT1`–`9`, any case, any extension) |
| `start_map` | no (`""`) | Map a host may load when the command line names none | `""` or `[A-Za-z0-9_-]+` |
| `tick_rate` | no (64) | Simulation profile (Hz) | 1..1000; a host that runs a fixed rate (the SPELLSTRIKE hosts: 64) refuses any other; a host with `ProjectHost::tick_rate = 0` (`grim_sandbox`, `modelview`) runs the manifest's rate |
| `budget_profile` | no (`""`) | Hardware/memory budget profile ([hardware-lab.md](hardware-lab.md)); `grimc validate --project` checks maps against the `budget` block it names | `""` or an identifier; once the manifest has any `budget` block, it must name one of them |
| `nav { ... }` | no (no navmesh) | The navigation agent grimc bakes every map's navmesh for ([nav.md](nav.md) 1): `agent_radius` (1–512), `agent_height` (1–1024), `agent_climb` (0–256, below the height), `agent_max_slope` (1–89 degrees), `cell_size`, `cell_height` (1–64), one per line | integers |
| `budget <id> { ... }` (top level, at most 8) | no | A map budget profile: `map_memory_mb`, `lightmap_pages`, `entities`, `max_dark_percent`, `light_floor_percent` (default 12) ([grimc.md](grimc.md) 5); without one grimc uses its own defaults (SPELLSTRIKE's MVP values). `base <id>` starts from an earlier profile's values (the block's own keys override them, wherever `base` stands); `maps [ ... ]` lists the maps (file names without directory or extension, at most 16) checked against this profile instead of the `budget_profile` one | integers 0–100 for the percentages; ids unique; `base` names a block above; a map in at most one list |

**Light floor per map.** A profile's `light_floor_percent` is the share of
full brightness below which `grimc validate` counts a luxel as dark. A
project usually holds its shipped maps to a stricter floor than gray boxes
and test fixtures; the manifest says which maps are which, so every tool
and CI job that validates a map with `--project` gets the same answer
without a per-map option. SPELLSTRIKE: 22% for the shipped maps (the
pre-alpha's readability rule, PREALPHA_PLAN §6), 12% for the maps in
`test_maps`. The alternatives were a grimc option chosen by the content
build (the CI loop and a hand-run validate would disagree) and a worldspawn
key in each map (a map could lower its own bar); `project_budget_for_map`
is the one lookup.

Parsing is strict: unknown keys (`nmae`), repeated keys, blocks or lists, and
values out of the rules above are errors of the form
`game.gdf:<line>: <key>: <what>`. The parser and the validators are fuzzed
(target `project`).

## 2. Hosts

A host is an executable that runs a project: `spellstrike` (client and
listen server), `spellstrike_ds` (dedicated server), `grim_sandbox`, and
the engine tool `modelview`. Start-up:

1. `platform_set_app_name(<built-in name>)` (client: message boxes before the
   manifest is read), `platform_init`.
2. `fs_init` with the base directory only (`-basedir`, default
   `<exe>/base`, else `<exe>/../base`), then the extra game directories (`-game`, `-content`),
   so a game directory may override `game.gdf` like any other file.
3. `fs_load_project_manifest_or_fallback(host, <built-in name>)` with
   `ProjectHost{expected_id, tick_rate}`:
   * **valid and compatible** → use it;
   * **missing** → the fallback identity (`project_manifest_fallback`) and a
     warning, so build directories made before manifests keep working;
   * **invalid, another project's id, an engine API outside the window or
     another tick rate** → refuse to start with the message.
   `modelview` passes an empty `expected_id` and tick rate 0: it opens any
   project's data (without a manifest its fallback id is `unnamed` and its
   user directory `Grimoire`).
4. `platform_set_app_name(name)`, `platform_set_user_dir_name(user_dir)`; the
   user directory (`-userdir`, else SDL's pref path for that name; the
   dedicated server uses `$XDG_DATA_HOME/<lower-case name>` or
   `~/.local/share/<lower-case name>`, `%APPDATA%/<name>` on Windows) is
   mounted on top with `fs_mount_user_dir`.
5. The log file is `<id>.log` in the user directory.

For SPELLSTRIKE every visible result is unchanged: `~/.local/share/Spellstrike`
(client), `~/.local/share/spellstrike` (dedicated server), `spellstrike.log`,
the window title.

## 3. Projects in the tools

`tools/dev.py` lists the repository's projects:

```python
PROJECTS = (
    Project("spellstrike", "content/game.gdf", "content/defs/entities.gdf",
            fgd="editor/trenchbroom/spellstrike.fgd", catalogue="docs/design/entity-catalogue.md",
            maps=("content/maps/*.map", "tests/data/maps/*.map", "tests/data/maps/render/*.map")),
    Project("sandbox", "examples/sandbox/content/game.gdf", "examples/sandbox/content/defs/entities.gdf",
            fgd="examples/sandbox/editor/sandbox.fgd", maps=("examples/sandbox/content/maps/*.map",)),
)
```

`python3 tools/dev.py validate` runs, per project: `defc manifest --id`,
`defc check` (schema), `defc fgd --check`, `defc catalogue --check` (when
listed) and `grimc entities --werror` over its maps. `--fix` regenerates
the FGD and catalogue instead of checking them. `verify` includes
`validate`; the CI `content` job runs it.

## 4. Engine API generation

`grim::kEngineApiVersion` names the generation of the documented engine
interfaces a project may rely on. Bump it, and if old projects can no longer
work raise `kEngineApiMinSupported`, when a documented interface changes
incompatibly (a renamed public function, a changed file format, a changed
manifest or schema rule). Record the bump and what changed in the ADR that
makes the change; every `game.gdf` in the repository must then be updated in
the same commit (`dev.py validate` fails otherwise).

## 5. Adding a project

See [examples/sandbox/README.md](../../examples/sandbox/README.md#making-another-project):
a content directory with `game.gdf` and `defs/entities.gdf`, the rules as a
runtime module, a host, an entry in `PROJECTS`, targets in
`examples/CMakeLists.txt` and the `examples/*` component and layering entries
of `tools/ci/arch_rules.json`.
