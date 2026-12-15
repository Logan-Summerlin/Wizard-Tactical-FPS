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
| `budget_profile` | no (`""`) | Hardware/memory budget profile ([hardware-lab.md](hardware-lab.md)) | `""` or an identifier; informational today |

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
