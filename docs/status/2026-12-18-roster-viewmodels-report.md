# Ten characters and sixteen item viewmodels — 2026-12-18

Work on `claude/kind-knuth-h434lc`. The request: animations for every wand,
ten anime-style mage characters, both in the game and playable in the MVP.

## What was built

| Part | What | Where |
|---|---|---|
| Item viewmodels | Each of the 16 held items of `items.gdf` (dagger, sword, both wands, the darts, the crossbow, the rod, six staves, the censer, the bow, the lancet, the tome, the lance) has a first-person model of its own: the object, an atlas, moving parts on joints of their own, and the clips `idle`, `draw`, `cast`, `inspect`, plus `cast_alt` (the two blades) and `recharge` (the 14 items with charges). 1,718–2,574 triangles, 4–14 joints. The eight older models (the staff's arm holding another object, with the staff's clips) are deleted | `tools/content_gen/assets/viewmodels/`, [tools/content_gen/README.md](../../tools/content_gen/README.md) |
| Viewmodel clips in the client | A clip state machine: the cast event picks `cast` or `cast_alt`; `recharge` is played at the speed that makes it end with the real recharge and repeats per charge (censer, Gale Staff); `inspect` on a key (`F`); a clip that interrupts another starts from the pose on the screen (0.12 s); the `draw` clip plays again after a death | `game/client/cl_viewmodel_anim.{h,cpp}`, `cl_view.cpp`, [client.md §4.2](../design/client.md#42-viewmodel-clips) |
| Character roster | Ten characters, five per side, on the blockout's skeleton with joints of their own for hair, hats, sleeves and charms (25–34 joints), three levels of detail, an outline shell, a 512² atlas each. Covenant: Cinder Witch, Grave Warlock, Blood Hexer, Storm Oni, Thorn Shaman. Wardens: Star Scholar, Frost Oracle, Lantern Knight, Gale Dancer, Moon Priestess | `tools/content_gen/assets/characters/`, [tools/content_gen/README.md](../../tools/content_gen/README.md) |
| Roster in the client | A player shows character `slot % 5` of the player's team; nothing is sent. Hit boxes, clips and the server are unchanged. The two faction mages remain as fallbacks | `game/client/cl_roster.{h,cpp}`, `cl_view.cpp`, [client.md §4.1](../design/client.md#41-the-character-roster) |
| Tools | `tools/content_gen/preview.py` renders one character or viewmodel module in the engine (contact sheets), without touching `content/`. The validator checks every roster model against the blockout and against `cl_roster.cpp`, and every viewmodel against its module and `items.gdf` | [tools/content_gen/README.md](../../tools/content_gen/README.md) |

How it was made: a shared kit, an authoring guide and the preview tool for
each of the two packages first; then one module per item and per character,
each written by its own subagent (26 in parallel) that judged its work on the
preview sheets; then one review of all sheets, the integration, and the
fixes the review and the validator asked for (grey faces under the top light:
the face normals are now tilted toward the light in the kit; a skinning
edge case in the mesh builder).

## Verified

* GCC 13 and Clang 18 builds with 0 warnings; 54/54 ctests on both
  (`grim_client_tests_game`: 41 test cases, 16 of them new: the clip state
  machine and the roster); ASan + UBSan 54/54 (`dev.py test-sanitize`).
* `dev.py lint` 11/11 (format, tidy, arch, suppressions, doc references,
  goldens, tool tests, arsenal, design docs, shaders, MinGW syntax);
  `dev.py validate` 15/15.
* `dev.py test-replay`: 17/17 scenarios, 2/2 content demos; no golden
  changed (the simulation does not read an item's `viewmodel`).
* `dev.py test-render --xvfb`: 54/54 cases before the two new ones, smoke
  9/9. Two new cases with references: `mv_roster` (Cinder Witch and Star
  Scholar in their team colours) and `mv_viewmodel_item` (the Fireball Staff
  in its recharge clip); both bit-identical over two runs. No existing
  reference changed.
* The asset generator's validator: 78,227 checks, 0 failures. A second run
  into an empty directory is byte-identical to the committed files, and the
  art that existed before (blockout, faction mages, `v_staff`, props,
  textures) did not change. A full run now takes about 80 s (5 s before).
* By hand, in the client under Xvfb (an offline bot match on `ashford_gb`):
  the Hex Wand and the Fireball Staff in first person with the HUD; with the
  free camera all five Covenant characters and Wardens with outlines, team
  colours and glow; no error in the log.
* Every one of the 26 modules was looked at on its preview sheets (idle and
  cast for all viewmodels, turnaround and face for the characters).
* CI on the push of `ce8ef12`: lint, content, fuzz (20 s per target),
  linux-gcc, linux-clang, linux-asan, linux-server, mingw-syntax and
  windows-msvc all passed.

## Not verified / open

* **Not played by a person.** The clips were judged on still frames and
  contact sheets, not in motion at 60 FPS.
* **Performance is not measured.** A roster character has 4,152–4,586
  triangles at LOD 0 and twice that with its outline, above the
  1,500–2,200 of PROJECT_PLAN §15.2: open decision
  [D-36](../design/open-decisions.md). Numbers from this VM would be
  informational only; the gate is the hardware lab.
* **Team read.** A faction no longer has one silhouette; the team colour
  (at least 16% of each character) and the faction palettes carry it. The
  next playtest should say whether friend and foe are told apart fast enough.
* Source content grew from 11 MB to 26 MB (generated glTF with embedded
  buffers); the generator's budget is now 32 MB.
* Windows: only what CI's `windows-msvc` job builds and tests. `dev.py
  test-bots` and TSan were not run: no simulation, bot or threading code
  changed.
* The `release` workflow was run on the branch (build
  `m1-20261218-ce8ef12`): both packages are built. Windows package: the
  required smoke steps pass, and of the informational client steps the
  benchmark and the offline match with bots pass. Two failures are the
  same as on every run on `main` since 2026-12-16 and were not
  investigated here: the Linux package's client exits with code 127 at
  start on the bare test runner (its server runs), so the workflow ends
  red; and the informational Windows step "no-argument start opens the
  main menu" fails.

## Known limits

* A player cannot choose a character; it follows from the slot. Two
  team-mates can show the same character when their slots are five apart.
* The utilities (scrolls, runes, flasks, the bell, the eye) have no
  viewmodel of their own and show the plain staff.
* Other players' hands are empty and a dropped item is its viewmodel, arm
  included: items have no world models.
* Art: no cloth simulation, so long hems and hair ends lie in the floor in
  the crouch (at most 0.75 in) and death clips; some LOD 2 models lose small
  parts; in a few `recharge` clips the left sleeve is large in the frame.
* A player with saved keys from an earlier build has no key for `+inspect`
  until it is bound in Settings.
