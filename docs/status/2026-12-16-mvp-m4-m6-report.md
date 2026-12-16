# Status report — MVP milestones M4, M5 and M6

Branch `claude/dreamy-mayer-pnhjf6`. Goal: implement and complete M4
(menus, settings, match flow), M5 (navigation and bots v1) and M6
(utilities) of [MVP_PLAN.md](../MVP_PLAN.md) §6.

## Summary

| Milestone | Commits | State | Exit criterion |
|---|---|---|---|
| M4 Menus, settings, match flow | `e4606fc`, merged in `c7f0c52` | Done | Main menu, Play Offline, pause menu, settings with every option of the render test contract, match-end screen ([client.md](../design/client.md) 8) |
| M5 Navigation and bots v1 | `413102e`, `e431817`, `d90047d` | Done (headless part) | 20 Normal + 6 Hard-vs-Easy headless matches with no failure; balance in range. The playtester's judgement is still to come |
| M6 Utilities | the commit that adds this report | Done | Bots throw each utility ≥ 1 per Normal match on average (8.65 fog, 9.4 Sunburst, 3.95 Dragonfire, 6.4 Thunder from seed 1000; 9.4, 9.25, 4.2, 7.65 from seed 5000); every interaction has a unit test |

## M6 — what was done

Design: [utilities.md](../design/utilities.md) (new), [bots.md](../design/bots.md) §6.

* **Thrown delivery** (`game/shared/thrown.{h,cpp}`, `step_throw`): hold
  the primary, the alt or both and release; long, short or medium; a
  gravity trajectory (replicated), bounce with friction, rest, stick,
  impact ("shatter"), airburst; timer, rest and impact fuses. The same pure
  flight serves the server and the bots' lineups (`thrown_simulate`).
* **The four utilities** (`game/server/sv_thrown.cpp`): fog and fire
  fields (`FieldState`, `AreaField` entities), the D-20 flash selector
  (`spell_flash_duration`) with the Blind status, the Thunder blast.
  Interactions by field tag: fog extinguishes fire (both orders), Thunder
  parts fog for 3 s, a Sunburst inside fog blinds only those inside, fire
  breaks wood. Utilities that need later runtime (Rime, Grave Bell, Scrying
  Eye) are parsed but not for sale (`cast_executable`).
* **Fog blocks sight** for bots (`bot_can_see`), the radar's spotting and
  the flash (`sv_vision_blocked`), and in the client: the cloud (a gameplay
  effect), a fog cover for a camera inside it, the Blind whiteout (both
  drawn even with `cl_drawhud 0`). Flight, burst and field effects in
  `fx.gdf` (placeholders until M7).
* **Bots** (`game/server/bot_utility.{h,cpp}`): buy utilities their level
  throws; rules for when to throw what (fog on the Wardens' entry during an
  execute and on the Rift during a retake, Sunburst over cover onto a known
  enemy, Dragonfire on plant spots and on a Seal, Thunder on stacked enemies,
  site holders and enemy fog); a throw solver (both arcs, three strengths,
  secant corrections against the server's own flight); team claims so two
  bots do not throw at one spot. `bot_matches.py` counts throws per level
  and `--check-balance` fails a run under one per utility per Normal match.
* **Tests:** `utility_test.cpp` (definitions, strengths, flight, fuses, the
  flash table, every interaction), fog in `bot_perception_test` and in
  `sunder_world_test` (radar), `bot_utility_test` (solver, kinds), the
  replay golden `utility_throws` (all four with coverage checks), tool
  tests for the throw counts.

A bug found on the way, with its regression test: a burn applied by a
field was dropped, because `kStatusBurn` is 0 and the field keyed its
status on `touch_status != 0` (now on `touch_seconds > 0`). The client now
takes a projectile's flight effect from the entity (`anim_seq`) when it
first sees it mid-flight, instead of always drawing a fireball; `cl_view`
has no unit-test harness, so this is checked only by running the client.

## Verified

* GCC 13 and Clang 18 builds with 0 warnings; every ctest passes on both
  after the golden update (Clang replays `utility_throws` and `arsenal`
  with 0 hash mismatches).
* `dev.py test-sanitize` (ASan + UBSan) OK; `dev.py validate` 12/12;
  `dev.py test-replay` 15/15 scenarios and 2/2 content demos (golden set
  1.50 MiB of its 1.5 MiB budget: the next scenario needs room made first);
  `dev.py test-render --xvfb` 49/49 render cases and smoke 8/8;
  `dev.py lint --touched` (format, clang-tidy 18 on every changed and new
  translation unit, arch, suppressions, doc references, goldens, 329 tool
  tests, MinGW syntax: fixed on the way, it could not find the Detour
  headers since M5).
* By hand in the client under Xvfb (`gb_box`, `give`, `+attack`): a thrown
  Fog Scroll rests and blooms into a cloud that hides the wall behind it, a
  camera inside it sees only fog, and a Sunburst in view turns the screen
  white.
* Headless matches: 20 Normal + 10 Hard-vs-Easy from seed 1000 and from
  seed 5000, `--check-balance`, two demos each re-simulated identically.

## Not verified / open

* Windows (MSVC) builds and the CI jobs: CI does not run on this branch.
* No render reference image shows fog or the whiteout (checked by hand,
  above); the fog's look is a placeholder for M7. Inside a cloud the
  software renderer (llvmpipe) drops to about 17 fps from the overdraw of
  the puffs; the hardware lab has not measured it.
* The playtester's judgement of the bots (M5 exit) and of utility feel.
* Known limits of the utilities: [utilities.md](../design/utilities.md) 8.
