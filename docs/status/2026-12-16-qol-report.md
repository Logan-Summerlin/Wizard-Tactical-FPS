# Developer quality-of-life: implementation report — 2026-12-16

Phases 1–7 of the [proposals](2026-12-16-qol-proposals.md) are implemented
on `claude/upbeat-brahmagupta-6urayy`. Phase 0 (restore CI billing) was out
of scope: CI still does not run, so the `windows-msvc` job and the
`release` workflow remain unchecked.

| Phase | Commit | What exists now |
|---|---|---|
| 1. Referenced assets | `1de734a` | `asset` / `refers` declarations in `content/defs/defschema.gdf`; `defc defs --content content` (run by `dev.py validate`) reports every model, texture, skybox, sound, sprite, effect, drift and minion name with no file or definition. Six `worldmodel` lines naming missing models were removed from `items.gdf`. The client logs a missing viewmodel once ([entity-schema.md](../design/entity-schema.md) 7.1) |
| 2. Drive player and bots | `0732f11` | Cheats `setpos`, `setang` (recorded in demos: GDEM op `SetPose`), `bot_goto <bot> <A\|B\|rift\|x y z>`, `bot_use <bot> [1\|0]`; `content/cfg/dev_sunder.cfg` (short timers, two bots). Fixed on the way: a route set mid-match skipped its first waypoint ([sunder.md](../design/sunder.md) 8) |
| 3. Golden maintenance | `9755258` | `--update-goldens` leaves unchanged files alone and lists only changed ones; checkpoint format v2 writes `<key> =` for a record equal to the previous checkpoint's (replay set 1.41 MB → 1.04 MB with one more scenario); scripted scenarios in `tests/data/replay/*.replay.gdf` (first: `sunder_drop_pickup`) ([tests/golden/replay/README.md](../../tests/golden/replay/README.md)) |
| 4. Faster lint | `097dee5` | `dev.py lint --touched`: format and tidy on uncommitted files only |
| 5. Environment setup | `780a872` | `tools/setup_env.py` (apt packages with MinGW, pinned tools, warm vcpkg cache); `tools/vcpkg_git_assets.py` and `GRIM_VCPKG_GIT_ASSETS` build GitHub archives from git where archive downloads are refused (byte-identical, SHA-512 checked) |
| 6. New item scaffold | `3f84a5d` | [spells.md](../design/spells.md) 8 checklist; `tools/new_item.py <name> --like <item>` clones the item, arsenal rows and buy menu entry and prints the remaining steps |
| 7. Smaller fixes | `99ffebe`, `6a2be39`, `07414d6` | `game_log()`: server game log lines start with `[tick N m:ss.cc]` (and ` rR` in a Sunder round); `tools/ci/check_doc_refs.py` in `dev.py lint` and CI checks that documents, sections and ADRs cited in comments exist (three stale citations fixed); the buy menu travels in the `kCsBuyMenu` config strings, so a remote client shows the server's menu |

## Verified

* GCC 13 and Clang 18 builds with 0 warnings; 51/51 ctests on both;
  ASan + UBSan 51/51 (`dev.py test-sanitize`).
* `dev.py lint` (format, tidy, arch, suppressions, doc references, goldens,
  tool tests, design docs, shaders, MinGW syntax), `dev.py validate` 12/12.
* `dev.py test-replay`: 10/10 scenarios, 2/2 content demos.
  `dev.py test-render --xvfb`: 49/49 render cases, smoke 8/8.
* 60 s libFuzzer runs of `sunder_hud` (with the new buy menu forms), `demo`
  (SetPose op) and `entity_schema` (assets, refs): no findings.
* By hand: a dedicated server with `dev_sunder.cfg` plants at Nexus A and
  Seals; a client connected to a server whose `modes.gdf` lists two
  categories shows those two, not its own four.

## Not verified / open

* Windows (MSVC) builds: only the MinGW syntax check ran (phase 0).
* TSan was not run: no threading code changed.
* `buy` is not checked against the buy menu: the server sells any item for
  sale on the player's side ([sunder.md](../design/sunder.md) 9). An unused
  `sv_buy_menu_has` suggests this was intended; enforcing it changes the
  simulation and is left for a decision.
* `bot_goto` runs in a straight line (no path finding before M5).
