# Playtest 2026-12-17: five comments — 2026-12-18

Work on `claude/intelligent-bardeen-8nm07s`. CI runs again: every job of
the push of `050475d` passed, `windows-msvc` included.

| Comment | Commit | What changed | Where |
|---|---|---|---|
| 1. Wands fire too fast; no full auto | `123ef6f` | Every item casts once per press. The Void Lance (1.5 s between casts) and the Hunter's Longbow (1.2 s) are treated as the snipers and keep their pace. The others cast 2 to 5 times as fast as the Void Lance: Frostshard Staff 0.30 s, Hex Wand 0.375, Warden Wand 0.43, Arcane Lancet 0.46, Stormcaller Staff 0.50, Thunder Rod 0.60, Hellfire Censer, Gale Staff and Fireball Staff 0.75. Damage per cast was raised and charges cut so that a body kill takes about as long as before; a headshot with most wands kills an unwarded target again | [open-decisions.md](../design/open-decisions.md) D-35, [ttk-tables.md](../design/ttk-tables.md), [MVP_PLAN.md](../MVP_PLAN.md) §4.1 |
| 2. No charging | `123ef6f` | Removed from the shipped items: the Longbow's draw, the Greater Fireball (hold 1.2 s) and the Hex Wand's 3-bolt burst. The `automatic`, burst, `charge_time` and `draw` code stays, tested on definitions of its own (`tests/unit/spells/cast_primitives_gdf.h`); no item uses it | D-35, [spells.md](../design/spells.md) |
| 3. The attackers always stack and take one of two paths | `123ef6f` | The Covenant bots follow a play drawn each round: a formation (stack 30%, split 30%, lurk 20%, fake 20%), a tempo (rush, default, late) and a route per group. Routes are derived from the navmesh at map load (up to three per Nexus). `ashford_keep` has 126 possible plays; 117 came up in 600 draws. The five walk as one group in about three rounds of ten; otherwise as 3 + 2 or 4 + 1, and a play is never the previous round's | [bots.md](../design/bots.md) §2, §4, §5 |
| 4. Mage outfits | `7b3eb33` | Covenant: hooded robe and long cloak. Wardens: pointed hat, mantle and cape. New models and textures from the asset generator; hit boxes are unchanged | [content-tools.md](../design/content-tools.md) §2.7, [client.md](../design/client.md) |
| 5. Wand lights and gleam through walls | `c101615` | Two causes. Twelve effects in `fx.gdf` switched the glow's occlusion test off (`occlusion false`): removed. A dynamic light lit every face in its sphere that the PVS allowed, so a cast flash lit the floor on the other side of a wall: a light now lights a face or a model only with a clear line to it, and a cast flash stays on the caster's side of a wall | [render-world.md](../design/render-world.md) §5, [render-models-fx.md](../design/render-models-fx.md) |

Found on the way and fixed: a bot whose path corner lay in a gap filled by
two friendly Skeletons stood still for good (seed 1007 of the headless
matches). A bot blocked by a character now walks round it
(`bot_find_detour`, [bots.md](../design/bots.md) §5; regression test in
`bot_sunder_test.cpp`).

## Verified

* GCC 13 and Clang 18 builds with 0 warnings; 54/54 ctests on both;
  ASan + UBSan 54/54 (`dev.py test-sanitize`). The tree at `7b3eb33`
  (without the light changes) was built and tested on GCC as well.
* `dev.py lint` 11/11 (format, tidy, arch, suppressions, doc references,
  goldens, tool tests, arsenal, design docs, shaders, MinGW syntax);
  `dev.py validate` 15/15.
* `dev.py test-replay`: 17/17 scenarios, 2/2 content demos. Every scenario
  was re-recorded: the inventories differ from tick 0 (charges).
* `dev.py test-render --xvfb`: 54/54 render cases, smoke 9/9. One
  reference changed (`mv_factions`: the new outfits).
* `dev.py test-bots`: 20 Normal matches on `ashford_keep`, 441 rounds, the
  Covenant at 59.6% of the rounds (50.6% before; the gate is 35–65%), no
  bot stuck for 10 s, 2/2 demos deterministic; on `ashford_gb` Hard beat
  Easy in 97.0% of the rounds (93.5% before).
* The asset generator's validator: 14,785 checks, 0 failures; its output is
  byte-identical on a second run.
* By hand, in the client under Xvfb: the two faction models in the model
  viewer; a test light 10 units behind a crate on `ashford_keep` leaves
  the floor on the near side of the crate dark and lights its own side.
* The new regression tests (the detour round a blocking character, a light
  behind a wall) were checked to fail without their fix.
* CI on the push of `050475d`: lint, content, fuzz (20 s per target),
  linux-gcc, linux-clang, linux-asan, linux-server, mingw-syntax and
  windows-msvc all passed.

## Not verified / open

* Windows: the CI job builds and runs the tests with MSVC; nobody played
  the Windows build. TSan was not run: no threading code changed.
* Not played by a person: every check is a test, a headless match or a
  screenshot. The rates, the one-shot headshots and the plays need the next
  playtest (D-35).
* The Covenant bots win more often than before (59.6% against 50.6%; the
  gate is 35–65%): the Wardens do not yet read a split or a fake
  ([bots.md](../design/bots.md) §8).
* The light test is per face, not per pixel: a face the light reaches in
  part is lit as a whole. Brush entities (doors) are lit by their bounds as
  before, without the line test. The line runs through the collision world
  (the map and its solid brush entities): a character or an Arcane Barrier
  neither hides a glow nor stops a light, as before.
* The cloaks and robes are rigid cloth weighted to the skeleton: they do not
  flow, and in the death clip cloth can pass through the floor. The
  silhouette is a little larger than the hit boxes (the tip of the Warden's
  hat stands 4 units above the head box).
* PROJECT_PLAN §9.7, §9.8 and §9.15, `spell-list-v1.md` and `spike-d.md`
  still describe the arsenal before D-34 and D-35
  ([open-decisions.md](../design/open-decisions.md), "Not applied").
* A human Covenant player is not told the bots' play.
