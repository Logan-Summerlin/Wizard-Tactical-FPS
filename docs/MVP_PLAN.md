# SPELLSTRIKE — Offline MVP Plan: "Sunder vs Bots"

> **Status:** v2, **accepted** 2026-12-15 by
> [ADR-0019](adr/ADR-0019-offline-mvp.md). It changes the order of the roadmap in
> [PROJECT_PLAN §19](PROJECT_PLAN.md#19-production-roadmap): the offline MVP comes
> before the rest of Phases 2 and 3. v2 adds the art decision (§4.6) and
> accepts the open-decision outcomes in §10.
>
> **Inputs:** PROJECT_PLAN §9 (gameplay), §11 (bots), §13 (UI), §14 (maps),
> §19.1 (Phases 2 and 3); [sunder-rules.md](design/sunder-rules.md),
> [economy.md](design/economy.md), [modes.md](design/modes.md),
> [archetypes.md](design/archetypes.md), [spell-list-v1.md](design/spell-list-v1.md),
> [open-decisions.md](design/open-decisions.md), the newest report in
> [docs/status/](status/).

---

## 1. Goal

**One sentence:** a player downloads one archive, extracts it, double-clicks
the game, and plays a complete 5v5 **Sunder** match on a finished
**Ashford Keep** (final layout, temporary art) against nine bots (four teammates, five opponents), offline,
from the main menu to the match-end screen.

The MVP takes the offline, single-map parts of Phase 2 ("First Blood") and
Phase 3 ("Sunder"), pulls forward the bot work that Phase 4 had (because
offline play needs opponents), and leaves everything online for later.

### 1.1 What "done" means for the player

1. Download `SPELLSTRIKE-mvp-<version>-windows-x64.zip` (or the Linux
   `.tar.gz`) from the repository's GitHub Releases page.
2. Extract it anywhere. No installer, no administrator rights, no other
   downloads (no Visual C++ redistributable, no runtime, no content step).
3. Double-click `SPELLSTRIKE.exe` (Windows) or run `./spellstrike` (Linux).
4. The main menu opens. **Play Offline** → choose a side (Covenant, Wardens or
   auto), bot difficulty and match length → **Start**.
5. A full Sunder match runs: buy phase, rounds, plant and Seal, halftime side
   swap, overtime if tied, match-end screen with stats, back to the menu.
6. Settings (video, audio, mouse, key bindings, crosshair) persist between
   runs.

### 1.2 What the MVP is not

* Not an online game: no internet play, no server browser, no connect screen,
  no accounts. (The loopback listen server and the existing `connect` console
  command stay; nothing is removed from the engine, §9.)
* Not a content-complete game: one map, 12 items, 4 utilities, 2 archetypes.
* Not final art: the map, characters, effects and sounds may be temporary
  (§4.6). Final-quality art stays a Phase 3 deliverable.
* Not the Phase 3 gate: the external fun test and hardware-lab measurements
  still belong to the Phase 3 gate. The MVP is a playtest build that gets
  the game there sooner.

---

## 2. Where we start (December 2026)

From [PROJECT_PLAN §19.1](PROJECT_PLAN.md#191-phases) and the code:

| Area | Exists today | Gap for the MVP |
|---|---|---|
| Process model | Client with a loopback listen server (`game/client/cl_main.cpp`), dedicated server, prediction, lag compensation | Nothing new; offline play uses this path (modes.md §0) |
| Movement | pmove v1 with golden tests, landing penalty (D-12) | Feel decisions D-6, D-26 |
| Items | Definitions for the whole arsenal in `content/defs/items.gdf`; **five** items in the runtime table (`game/shared/items.cpp`): Dagger, Hex Wand, Warden Wand, Fireball Staff, Stormcaller. Executable deliveries: hitscan, projectile, melee, cone | Draw (Longbow), zoom, thrown (utilities), spread/drift for every item, penetration, buying, drop and pick-up |
| Rules | `GameRules` with one mode, `Sandbox` (respawns, default loadout) | Sunder rules module, economy, Rift Seed, halftime, overtime |
| Bots | `game/server/bot.cpp`: Idle, Wander and Route (bunny-hop route following); they never shoot | Everything a Sunder bot does: buy, navigate, fight, plant, Seal, use utility |
| Navigation | None (`info_nav_hint` exists in the schema, unused) | `engine/nav` and a navmesh lump (planned for Phase 3) |
| Map | `ashford_gb` (gray box): 5+5 spawns, 2 buy zones, 2 `func_nexus`, placeholder textures, a route file | Ashford Keep with final layout (§4.4) and temporary art (§4.6) |
| Characters | `content/models/characters/blockout` | One model per faction, team colours, animations |
| HUD and UI | HUD v0 (health, ward, items, kill feed, hit marker, net_graph), console, binds, `config.cfg` | HUD v1, buy menu, scoreboard, radar, spectating, main menu, settings, match flow screens |
| Audio | Footsteps, two spell casts, UI feedback, world loops | Every MVP item and utility, objective sounds, minimal music |
| Builds | CI: Linux GCC/Clang, Windows MSVC (D3D11), content artifact `base-content` | A downloadable, double-clickable package for Windows and Linux |

---

## 3. Scope

### 3.1 Taken from Phase 2 ("First Blood")

| Phase 2 item | MVP form |
|---|---|
| 6 items (Hex Wand, Warden Wand, Stormcaller, Fireball, Longbow, Dagger) with health and wards | All six, finished: spread, Arcane Drift, recharge, damage tables, sounds, effects, viewmodels |
| Lag compensation and prediction for fast and slow projectiles | Already built; kept working because the offline game still runs client and server over loopback |
| Scoreboard | Yes, Sunder version (§13.2) |
| Main menu, settings screens | Yes. The **connect** screen is deferred |
| Reload of definition files for tuning | Yes (daily tuning of 12 items against bots) |
| `defc` typed checks for item, effect and material definitions | Yes (engine/tool table in §19.1, same pull) |
| `grimc validate` takes its limits and spawn classes from the project | Yes: the MVP touches `grimc` for the navmesh, and §19.0 rule 3 says the next phase that touches the tool moves this game's numbers out |
| **Deferred:** Skirmish over the internet, GameNetworkingSockets transport, internet playtests, the 80 ms hit-registration, ≤ 40 KB/s and 64 Hz-online gate criteria | After the MVP, as "Phase 2 online" |

### 3.2 Taken from Phase 3 ("Sunder")

| Phase 3 item | MVP form |
|---|---|
| Sunder rules, economy, buy menu, Rift Seed plant and Seal | Yes, complete as in [sunder-rules.md](design/sunder-rules.md) and [economy.md](design/economy.md) |
| Ashford Keep at final quality | **Final layout, temporary art** (§4.6). **The only shipped map.** Final-quality art and the extra gray-box map are deferred; the existing test maps stay for tests |
| 12 items and 4 utilities (Fog, Sunburst, Dragonfire, Thunder) | Yes (§4) |
| Grave Bell minions | Yes, in M8 (§6) |
| 2 archetypes (Wizard, Warlock) | Yes, in M8; `mp_archetypes 0` (Classic) also works |
| One character model per faction | Yes, as temporary models with the team colour mask (§4.6). Five per faction since 2026-12-18 (the roster, [client.md](design/client.md) 4.1) |
| HUD v1, radar with spotting, kill feed, spectating | Yes |
| The game's map rule checks (§14.7) | Yes, run on Ashford Keep in CI |
| `engine/nav` with a Recast/Detour navmesh lump | Yes, pulled **first by bots** (then by Grave Bell skeletons) |
| Renderer features that the final Ashford Keep needs | **Deferred**: the MVP map has temporary art, so nothing pulls them yet (ADR-0018 rule 4) |
| **Deferred:** line-of-sight relevancy on top of the PVS | It is an anti-wallhack measure for online clients; offline it protects nothing. Bots get their own fair perception (§5.3) |
| **Deferred:** weekly internal 5v5 nights, external fun test | Replaced for now by offline playtests against bots (§8.3) |

### 3.3 Pulled forward from Phase 4

| Item | Why it is needed now |
|---|---|
| Bots that play Sunder (buy, navigate, fight, plant, Seal, use utility), with difficulty levels | Offline 5v5 has no other opponents. Built to §11.2: bots submit `UserCmd`s like players and never read hidden information |
| Tactical annotations from `info_nav_hint` (plant spots, holds, chokes, sniper spots, retake paths) | Bots need to know where sites, holds and lineups are. Game-side code that reads the compiled map; `grimc` learns nothing about sites (§11.2) |
| Headless bot-versus-bot matches in CI (§11.3, offline form) | The cheapest way to find crashes, stuck bots and economy anomalies across hundreds of rounds |

### 3.4 Not in the MVP

Online play of any kind; other modes (Skirmish, Spellbook, Arena, Retakes,
Practice); other maps; Mage, Necromancer, Knight and Archer; Arcane Darts,
Hand Crossbow, Chain Lightning Tome, Rime Rune, Scrying Eye; radio chatter and
bot voice lines; voice chat; anti-cheat; telemetry and crash upload; gamepad;
localization; code signing; an installer; auto-update.

---

## 4. Content list

### 4.1 Items (12)

Every side-exclusive item has its counterpart on the other side, so a buy
looks the same from either side.

| Slot | Item | Side | Cost | New runtime work |
|---|---|---|---:|---|
| Melee | Dagger | Both | free | Backstab, stab/slash (exists; finish feel and sounds) |
| Wand | Hex Wand | Covenant | 0 | — (the alt-fire 3-bolt burst was removed, D-35) |
| Wand | Warden Wand | Wardens | 0 | — |
| Wand | Thunder Rod | Both | 700 | Heavy hitscan, view kick |
| Primary | Frostshard Staff | Both | 1,250 | *Chill* status |
| Primary | Hellfire Censer | Covenant | 1,100 | Per-charge recharge, *Burn* |
| Primary | Gale Staff | Wardens | 1,200 | Per-charge recharge, knockback |
| Primary | Hunter's Longbow | Both | 1,700 | 2× zoom, drop (D-18); the **draw** was removed (D-35: flat damage) |
| Primary | Fireball Staff | Both | 2,100 | Self-knockback (D-26); the Greater Fireball (draw) was removed (D-35) |
| Primary | Stormcaller Staff | Covenant | 2,700 | Penetration 2; drift pattern (D-17) |
| Primary | Arcane Lancet | Wardens | 3,000 | Penetration 2; drift pattern |
| Primary | Void Lance | Both | 4,750 | 2.5×/6× zoom, charge glint, violet trail, penetration 3 |

Since the playtest of 2026-12-17 (D-35) every item casts once per press
with a flat damage: nothing fires while the trigger is held, nothing is
charged or drawn. The Void Lance casts every 1.5 s and the Longbow every
1.2 s; the others at 2 to 5 times the Void Lance's rate (0.75 s to 0.30 s
between casts, `content/defs/items.gdf`, [ttk-tables.md](design/ttk-tables.md)).

### 4.2 Utilities (4) and equipment (3)

| Item | Cost | New runtime work |
|---|---:|---|
| Fog Scroll | 300 | **Thrown** delivery; a fog volume that blocks sight (players and bots) and extinguishes fire |
| Sunburst Rune | 200 | Fuse; flash by view angle and distance (D-20 flash selector); *Blind* |
| Dragonfire Flask | 400 | Shatter on impact; fire pool; *Burn* |
| Thunder Rune | 300 | Fuse; blast with falloff; parts fog |
| Ward / Ward + Hood | 650 / 1,000 (350 upgrade) | Buying and the hood upgrade (D-21 top-up price) |
| Sealing Sigil | 400 | Seal 10 s → 5 s |

Elemental interactions inside this set (§9.10): fog extinguishes fire, Thunder
parts fog for 3 s, Sunburst inside fog blinds only those inside, fire destroys
`func_breakable` wood. Storm-meets-water and frost interactions come with the
items that need them, after the MVP.

### 4.3 Archetypes and minions (M8)

* **Wizard:** Arcane Barrier (opaque wall that blocks movement, spells and
  sight, 600 HP, 10 s); passive Studious (−15% recharge time).
* **Warlock:** Hex Mark (curse bolt; Marked through walls, +10% damage,
  refund on kill); passive Soul Siphon (+15 HP on kill).
* **Grave Bell** (500 gold, both sides): two Skeletons that advance along the
  throw direction on the navmesh, then guard (§9.11, §11.1).
* `mp_archetype_limit 2` applies. With archetypes on, the menu asks for one
  before the match; bots pick theirs by role.

### 4.4 Map: Ashford Keep (`ashford_keep`)

The gray box `ashford_gb` becomes `ashford_keep`, with its **layout final**
for the MVP and its art temporary (§4.6). The layout follows §14.4: great-hall throne room at Nexus A (warm light), courtyard chapel at
Nexus B (cool light), gatehouse mid with a timed portcullis, long A ramparts,
catacombs to B. It must pass:

* the §14.1 metrics (spawn-to-site 18–24 s Covenant, 7–12 s Wardens, rotation
  12–18 s, sightlines ≤ 4,000 u, doorways and ledges),
* the §14.3 lighting rules (light floor, site colour identity),
* `grimc validate` with the project's budget profile, and the game's own map
  rule checks (§14.7) computed from navmesh path lengths,
* navmesh coverage: every lane connected, no stuck spots, every plant spot
  and hold reachable,
* `info_nav_hint` coverage for bots: plant spots, holds per site per side,
  chokes, sniper spots, retake paths, and the utility lineups bots use.

### 4.5 Art and audio

The list below is what the game needs. In the MVP every item may be
temporary (§4.6); the final versions are Phase 3 work.

* **Characters:** one model per faction (Ashen Covenant, Lantern Wardens) with
  the team colour mask; animations for idle, run, walk, crouch, jump, cast
  (per item class), plant/Seal channel and death. Hitboxes from the `.gqc`.
* **Viewmodels:** one per item class (staff, wand, bow, censer, dagger,
  thrown) with cast, recharge and draw animations.
* **World:** the Ashford Keep texture set (≤ 15-character names), props
  (torches, banners, braziers, crates), sky, light styles.
* **Effects:** per-school colours (§9.14) for every MVP item, fog, fire pool,
  flash, blast, Rift Seed glow and planted-Rift light.
* **Audio:** near and far cast layers for every item, impacts, utility
  sounds, plant chant, Rift pulse that speeds up, Seal chant, round-start
  sting, last-10-seconds bed, menu theme. Objective sounds are never culled.

Every asset is original or licensed for redistribution; licences are
recorded beside the asset, as the fonts' OFL files are today (§22).

### 4.6 Decision: final layout, temporary art

Decided in [ADR-0019](adr/ADR-0019-offline-mvp.md) (decision 4).

**Final layout:** everything that decides play is final for the MVP and is
not changed for art reasons later:

* geometry and collision, lanes, sites, spawns, buy zones, sightlines, cover
  and ledge heights, doors and the portcullis;
* the §14.1 metrics and the §14.3 lighting rules (light floor; warm Nexus A,
  cool Nexus B) as lighting *levels and colours*, even where the light sources
  are placeholders;
* the navmesh and every `info_nav_hint`;
* `grimc validate` and the game's map rule checks pass.

**Temporary art:** textures, props, character models, viewmodels, animations,
effects and sounds may be placeholders: the existing placeholder sets,
assets made by `tools/content_gen`, or simple original work. Temporary art
must still be **readable**:

* characters read team first: mages on the blockout skeleton with the team
  colour mask (ember orange for the Covenant, azure blue for the Wardens)
  over at least 16% of the surface. Since 2026-12-18 each side has five
  characters of its own (the roster, [client.md](design/client.md) 4.1), so a
  faction no longer has one silhouette: the team colour and the faction's
  palette carry the team read. The next playtest checks that it is enough;
* every spell uses its school colour (§9.14); casts and impacts have sounds;
* plant chant, Rift pulse and Seal chant are audible map-wide;
* surfaces say what they are where it matters to play (wood that breaks,
  water, ledges and ladders);
* texture names have at most 15 characters, and anything not made in the
  project has its licence recorded.

**What it changes:**

* M7 shrinks from XL to L: it builds the final layout and a readable
  temporary art pass, not final art.
* The renderer gains nothing for the map in the MVP; features for the final
  art wait for the final art (Phase 3).
* When final art lands, the layout stays, but the map's materials and faces
  change: its simulation hash, demos, replay goldens and render references are
  regenerated then, each with a `Golden-Update` reason.
* The playtester judges play (layout, rules, bots, items), not the look.

---

## 5. Bots

Bots are the largest new system. They are game code in `game/server`, built
on the existing `BotBrain` (deterministic, seeded, `UserCmd` output).

### 5.1 Layers

1. **Team strategy** (once per round, per team, at freeze time):
   * *Economy decision:* full buy, force, eco or save, from team gold and the
     loss ladder ([economy.md](design/economy.md)).
   * *Covenant plan:* target site (weighted random, A or B), style (default:
     spread for map control then regroup and execute; or rush), seed carrier,
     who throws which utility.
   * *Warden setup:* a hold assignment per bot from the site holds
     (for example 2–1–2), and rotation rules.
2. **Individual goals** (utility scoring at 10 Hz): buy, move to a position,
   hold an angle, take a fight, throw utility, plant, Seal, retake, defuse
   under cover, pick up the dropped seed, save (avoid fights on a lost round),
   hunt the last enemy.
3. **Behaviours** (every tick): follow a navmesh path (Detour), check
   corners at hint points, strafe and peek, aim and cast, recharge in cover,
   throw a lineup, channel (plant or Seal) while watching for damage.

### 5.2 Aim and skill

Difficulty changes reaction and aim, never information:

| Setting | Easy | Normal | Hard |
|---|---|---|---|
| Reaction time (first sight → first cast) | 450 ms | 300 ms | 200 ms |
| Aim error at first cast (cone) | 6° | 3.5° | 2° |
| Tracking lag / overshoot | high | medium | low |
| Prefers head | no | sometimes | usually |
| Counter-strafes before casting | no | sometimes | yes |
| Uses utility | Fog only | all four, from lineups | all four, timed with the team |

These are starting values, tuned in playtests; they live in a definition file
(`content/defs/bots.gdf`), reloadable like the items.

### 5.3 Fair perception

* **Sight:** line-of-sight traces against the enemy's hitboxes at 10 Hz
  within a 120° field of view; blocked by world, fog volumes and the Arcane
  Barrier; reduced by Sunburst (a blinded bot cannot see for the blind time).
* **Hearing:** running footsteps, landings and casts within the §12.2 ranges
  give a last-known position with an error that grows with distance.
* **Team knowledge:** a bot shares what it sees and hears with its teammates
  (humans do this on voice). Bots never read an enemy's position that their
  team has not seen or heard.
* **Objective knowledge:** as for players: attackers always know where the
  seed is; defenders know a planted Rift's site from the HUD, a dropped seed
  only if spotted.

### 5.4 Human on a bot team

The human fills one of the five slots on the chosen side. Bot teammates follow
the team plan; the human's position counts as a hold. Radio commands ("follow
me", "hold here") are not in the MVP.

### 5.5 Bot tests

* Unit tests per layer (economy decision, site choice, perception with fog and
  walls, path following on the test maps).
* Replay scenarios: a scripted plant, a Seal, a retake, a save round
  (`dev.py test-replay`; deterministic seeds).
* **Headless matches:** `spellstrike_ds` with ten bots plays full MR12 matches
  on Ashford Keep; a nightly job runs at least 20 matches and fails on a
  crash, a desync, a round where no bot moved for 30 s, a match that does not
  end, a bot stuck for more than 10 s, or an economy anomaly (gold outside 0
  to 16,000, an unaffordable buy).
* **Win-rate sanity:** Covenant and Wardens each win between 35% and 65% of
  rounds over 20 bot-only matches at Normal; at Easy, a Hard-bot team wins at
  least 80% of rounds (difficulty actually differs).

---

## 6. Milestones

Each milestone ends with a **downloadable build** (§7), a status report in
`docs/status/`, and the Definition of Done in
[quality.md](design/quality.md) for every change. Sizes are relative
(S < M < L < XL); there are no calendar dates because the team size is not
known.

```mermaid
flowchart LR
    M0[M0 Scope ADR] --> M1[M1 Download and play]
    M1 --> M2[M2 Combat: 12 items]
    M1 --> M3[M3 Sunder loop and HUD]
    M2 --> M3
    M3 --> M4[M4 Menus and settings]
    M3 --> M5[M5 Navmesh and bots v1]
    M2 --> M6[M6 Utilities]
    M5 --> M6
    M1 --> M7[M7 Ashford Keep final layout, temporary art]
    M6 --> M8[M8 Archetypes and Grave Bell]
    M4 --> M9[M9 Release candidate]
    M7 --> M9
    M8 --> M9
```

M7 (layout and temporary art) runs in parallel from M1 on; it needs the
layout frozen early (M5 depends on the layout for nav hints).

### M0 — Scope record (S)

* ✅ [ADR-0019](adr/ADR-0019-offline-mvp.md) records this plan's scope against
  ADR-0018 (accepted 2026-12-15).
* ✅ PROJECT_PLAN §19.1 points here, and its engine/tool table has the MVP
  pulls (§9).
* ✅ The open decisions the MVP needs are decided (§10) and recorded in
  [open-decisions.md](design/open-decisions.md).
* Freeze the Ashford Keep layout (gray box) for M5 and M7.

**Exit:** ADR accepted and decisions recorded (done); layout frozen.

### M1 — Download and play (M)

The packaging pipeline comes first so that every later milestone is a
playable download.

* ✅ `tools/package.py`: builds the release layout from a build directory and a
  content directory, writes the archive and a SHA-256 file (§7.2;
  [packaging.md](design/packaging.md)).
* ✅ The client finds `base/` next to the executable (§7.2) and starts with no
  arguments; `-version` prints the build id and exits.
* ✅ Windows: the release build uses the Windows GUI subsystem (no console
  window), has an icon and version info, and needs no redistributable (§7.3;
  static runtime, [ADR-0020](adr/ADR-0020-static-runtime-release-packages.md),
  preset `windows-release`). Written but not built here: the MSVC build runs
  only in CI.
* ✅ CI: a `release` workflow (§7.4) builds both packages, runs the packaged
  smoke test (`tools/ci/package_smoke.py`), and publishes a GitHub Release on
  a `mvp-*` tag. Not run yet: it runs on the first tag or manual dispatch.
* ✅ `PLAYTEST.md` in the archive: how to start, controls, known issues, where
  the logs are, how to report a bug (`tools/package/PLAYTEST.md`).
* ✅ Until M4 the build starts straight into `ashford_gb` with nine wandering
  bots (a shipped `base/playtest.cfg`, run only when the command line has no
  `+commands` or `-benchmap`, so build trees and tests are unaffected), so the
  pipeline has something to ship. M4 replaced it with the main menu.

Verified on the Linux development container: a `linux-release` package built,
extracted and run with no arguments (map, nine bots, exit 0, 0 graphics
validation errors, no missing asset), `-benchmap ashford_gb`, `-version` and a
60 s dedicated-server run with the shipped bots. Still open for the exit
check below: the Windows build and both packaged smoke tests on CI, and the
manual double-click tests on clean Windows 10/11 and Ubuntu 22.04/24.04
machines.

**Exit:** a tagged build downloads, extracts and runs by double-click on a
clean Windows 10 and Windows 11 machine and on Ubuntu 22.04 and 24.04;
the packaged smoke test passes in CI.

### M2 — Combat: 12 items (L)

* ✅ Runtime item table and definition files for all 12 items, Ward, Ward + Hood,
  Sealing Sigil (§4.1; `content/defs/items.gdf`, `game/shared/items.h`,
  `spell_defs.h`).
* ✅ New primitives: draw resource, zoom action, per-charge recharge, penetration
  through materials (§9.9), the statuses Chill, Burn, Shock (aim punch),
  knockback ([spells.md](design/spells.md) 3–5).
* ✅ Spread per movement state and Arcane Drift patterns for every item
  (D-14 with its +0.5 u/s tolerance, D-19); view punch.
* ✅ `drop` and pick-up of primaries and wands (and the Rift Seed;
  [game.md](design/game.md) 8).
* ✅ `defc` typed checks for item, effect and material files (`defc defs`,
  `content/defs/defschema.gdf`, run by `dev.py validate`;
  [entity-schema.md](design/entity-schema.md) 7); definition reload in a
  running game (`reload_defs`, with `sv_cheats 1`).
* ✅ Viewmodels, effects and sounds per item (temporary art that meets §4.6;
  final art is Phase 3): every item has its own viewmodel (the staff's arm
  and clips holding the item; since 2026-12-18 a model, an atlas and clips of
  its own per item, with a recharge clip, [client.md](design/client.md) 4.2),
  cast effects and cast sounds (far layers for the Lancet, the Void Lance
  and the Stormcaller), the zoom glint.
* ✅ Tests: damage and TTK against [ttk-tables.md](design/ttk-tables.md)
  (`ttk_test.cpp`: every row of §3–5, three ward states), spread and drift
  goldens (`spread_drift_test.cpp`, `tests/golden/spells/spread_drift.golden`),
  penetration cases (`trace_test.cpp`, `defs_test.cpp`), the `arsenal` replay
  scenario (every item given, cast, zoomed and drawn), fuzz targets and corpus
  for the new definition keys (`itemdefs_fuzz`).

**Exit:** every item can be equipped in the sandbox (a cheat-protected
`give <item>` command is added for this and for the render and replay tests)
and matches its TTK table; replay goldens pass. **Met** on the Linux
container (GCC; the Clang, sanitizer and MSVC runs are in the status report).

### M3 — The Sunder loop and HUD v1 (L)

* ✅ `GameMode::Sunder` rules module in `game/server`, data from `modes.gdf` and
  `economy.gdf`: warmup, freeze and buy time, live, plant, Rift timer, Seal
  with the 50% checkpoint, round end, halftime swap with economy reset,
  overtime MR3, match end. The tick order of
  [sunder-rules.md](design/sunder-rules.md). Implementation:
  [sunder.md](design/sunder.md).
* ✅ Economy: start gold, win and loss ladder, kill rewards per item, plant and
  Seal rewards, Covenant-planted-and-lost bonus, cap.
* ✅ Rift Seed: random carrier, drop on death, pick-up, glow, plant light and
  pulse.
* ✅ Buy menu (B, number keys in the 1.6 tradition and the mouse), `buy <item>`
  binds, buy zones and buy time. Utilities are listed but not for sale until
  M6 (they need the Thrown delivery); on sale since M6.
* ✅ Dead players spectate living teammates in first person.
* ✅ HUD v1 (§13.1): score, round timer and Rift status, gold, health/ward/hood,
  charges, utility slots, plant and Seal progress bars, directional damage,
  kill feed with icons; radar with teammates, spotted enemies, the seed and
  Nexus outlines; scoreboard (Tab); round-end and halftime banners.
* ✅ Match length from `mp_maxrounds` (appendix A; `modes.gdf` gives the
  default): the full MR12 and a short format for playtests (D-22: MR8, first
  to 9).
* ✅ Tests: unit tests for every rule in sunder-rules.md including the
  same-tick edge cases (`sunder_rules_test.cpp`, `sunder_world_test.cpp`);
  replay goldens for plant, eruption, Seal, Seal checkpoint, halftime and
  overtime (`sunder_plant_eruption`, `sunder_seal`,
  `sunder_halftime_overtime`); economy unit tests from economy.md's tables.
* ✅ The playtest package starts a Sunder match (`playtest.cfg`; since M4 the
  main menu's Play Offline).

**Exit:** a full MR12 match runs to the end with `bot_add` placeholders
(bots that wander), and a human can buy, plant and Seal. **Met** on the
Linux container: ten wander bots play 24 rounds to a 12–12 draw on
`ashford_gb` (`mp_overtime_enable 0`; with overtime on, wander bots that
never plant tie every overtime, as the rules say). A human player's inputs
buy, plant and Seal in the world tests and the replay scenarios; the buy
menu, HUD v1, radar, scoreboard and spectating were checked in the running
client (Xvfb screenshots). A manual plant and Seal by a person at the
keyboard is left to the first playtest. Not covered: timeouts,
pauses, abandons and reconnects (sunder-rules.md 9) and `mp_overtime_limit`
([sunder.md](design/sunder.md) 9).

### M4 — Menus, settings and match flow (M)

Built on the HUD's anchor layout (D-31; no new UI library). Implementation:
[client.md](design/client.md) 8 (`game/client/cl_menu*.cpp`).

* ✅ **Main menu:** Play Offline, Settings, Controls help, Credits, Quit; version
  and build id in a corner. It opens when the command line has no `+commands`
  and no `-benchmap` (the playtest package's double-click start; scripted
  starts, render and smoke tests are unchanged); the title scene stays the
  backdrop.
* ✅ **Play Offline:** side (Covenant, Wardens, auto), bot difficulty, match
  length (short or full), archetypes on/off (after M8); Start loads
  `ashford_keep` with nine bots (`ashford_gb` until M7): one
  value, `ui_offline_map` in `default.cfg`, which the packager and the
  package smoke test read too. Start runs console commands (`mp_mode sunder`,
  `mp_maxrounds 16|24`, `mp_humanteam`, `bot_difficulty`, `mp_bots 1`,
  `map`); archetypes are shown, disabled.
* ✅ **Pause menu (Esc):** resume, settings, leave match. Offline, the listen
  server pauses while the menu is open (no `sv_frame` ticks, no user commands,
  as under `r_fixed_time`); connected to a remote server it does not. Also
  Controls. Esc itself is not rebindable.
* ✅ **Settings:** video (preset from §6.10, resolution, window mode, FOV,
  brightness), audio (master, effects, music), mouse (sensitivity, invert,
  raw input), full key rebinding, crosshair (style, size, gap, thickness,
  colour, outline), HUD scale. Saved in `config.cfg` in the user directory
  (on leaving the settings and on exit; checked across a restart). New:
  `cl_crosshair_*` (both HUDs), `cl_hud_scale`, `m_rawinput` now works
  (SDL's relative system scale), the preset the cvars match
  (`preset_matching`), the display's mode sizes, `writeconfig`, and
  config.cfg now keeps values that `default.cfg` overrides
  (`cvar_set_archive_baseline`).
* ✅ **Match-end screen:** winner, score, per-player kills, deaths, assists,
  MVPs, then back to the menu. Offline the server waits while it is shown, so
  no new match starts underneath.
* ✅ First-run defaults: borderless window at desktop resolution, sensible
  sensitivity, the `medium` preset (`firstrun.cfg`, run only without a
  `config.cfg` and without a scripted command line).
* ✅ The package opens the main menu with no arguments (`playtest.cfg` is
  gone); the package smoke test checks the menu start and plays an offline
  match through the same console commands as Start.

**Exit:** a new player reaches a match and back without the console. **Met**
on the Linux container under Xvfb with real key events (XTest): main menu →
Play Offline → Start (nine bots) → Esc (paused: the round clock stood still)
→ Settings → Mouse (sensitivity changed) → back → Leave match → main menu →
Quit, then the change was still there after a restart; the match-end screen
after a short match (`mp_maxrounds 2`). Screenshots of every screen were
checked. Not verified: Windows (D3D11) and a real monitor's display modes.

### M5 — Navigation and bots v1 (XL)

Implementation: [nav.md](design/nav.md) (engine/nav, the bake) and
[bots.md](design/bots.md) (`game/server/bot_*`).

* ✅ `engine/nav` (general form: walkable surfaces, agent sizes; nothing about
  bots or sites), Recast and Detour from vcpkg with a `tp_*` target and
  `arch_rules.json` entry; `grimc` bakes a navmesh lump with agent size and
  slope from the project manifest. Fuzz target for the lump loader. The agent
  radius is 24 (the hull's half diagonal), so paths keep a hull clear of
  corners.
* ✅ `grimc validate` reads its budgets and spawn classes from the project
  (Phase 2 rule-3 item): `budget <id>` blocks in `game.gdf`, schema roles
  `spawn_point` and `nav_blocker`.
* ✅ Game-side annotation step: reads `info_nav_hint` entities and the navmesh,
  builds the bot tables (holds, plant spots, chokes, stage and entry points;
  `bot_annotations hints` prints the derived points as hint entities).
  Utility lineups came with M6 (computed by the bots' throw solver).
* ✅ Bots v1: everything in §5 except utility use; Easy, Normal and Hard
  (`content/defs/bots.gdf`). A human Warden counts as a holder (§5.4).
* ✅ `bot_fill`/`mp_bots` style commands so the server fills both teams to five;
  bots take the human's place when the human leaves a slot.
* ✅ Headless bot matches in nightly CI (§5.5): `tools/ci/bot_matches.py`,
  `dev.py test-bots`, the `nightly-bots` job. Unit tests per layer
  (`tests/unit/bots`) and four replay scenarios with bots (plant, Seal,
  retake, save).

**Exit:** ten bots finish 20 headless MR12 matches without a failure in §5.5;
a human at Normal difficulty has fun but does not win every round (judged
by the playtester). **Met** for the headless part on this container (GCC 13):
20 Normal matches and 6 Hard-vs-Easy matches from seed 1000 with no failure
(no crash, no stuck bot, no still round, no economy anomaly, every match
ended, two recorded demos re-simulated identically), the Covenant winning
41.7% of the rounds and Hard bots 83.9% against Easy; a second run from seed
5000 (20 + 10 matches) passed with 39.5% and 88.4%. The playtester's judgement is still to come.

### M6 — Utilities (M)

Implementation: [utilities.md](design/utilities.md) (the delivery, fields,
the flash, interactions) and [bots.md](design/bots.md) §6 (bot use).

* ✅ Thrown delivery with fuse, bounce, stick and shatter (an impact fuse);
  trajectory and throw strengths (primary long, alt short, both medium).
* ✅ Fog Scroll, Sunburst Rune, Dragonfire Flask, Thunder Rune and their
  interactions (§4.2, rules by field tag); fog blocks sight in the renderer
  (the cloud and a fog cover inside it), for bot perception and for the
  radar's spotting. Utilities whose effects come later (Rime, Grave Bell,
  Scrying Eye) are not for sale.
* ✅ Bot utility: lineups computed by the throw solver from where the bot
  stands, toward annotation points and nav hints (fog on the Wardens' entry
  during executes and on the Rift during retakes, Sunburst over cover
  before walking into a known enemy, Dragonfire on plant spots and on a
  Seal, Thunder on stacked enemies and site holders, and on enemy fog).
* ✅ Tests: deterministic throws (replay golden `utility_throws`),
  interaction unit tests (`tests/unit/spells/utility_test.cpp`, fog in bot
  sight and the radar), flash angle and distance table.

**Exit:** bots use each utility at least once per match on average at Normal
in headless runs; every interaction has a test. **Met** on this container
(GCC 13): 20 Normal and 10 Hard-vs-Easy matches from seed 1000 passed every
check with 8.65 fog, 9.4 Sunburst, 3.95 Dragonfire and 6.4 Thunder throws
per Normal match (Covenant 43.6% of the rounds, Hard 89.7% against Easy,
two demos deterministic); from seed 5000: 9.4, 9.25, 4.2 and 7.65 (41.0%,
89.0%). The four interactions of §4.2 each have a unit test, and the replay
golden covers them together. `bot_matches.py --check-balance` now fails
when a utility falls under once per match.

### M7 — Ashford Keep final layout, temporary art (L, parallel track)

Implementation: [map-rules.md](design/map-rules.md) (the rule checks and the
layout decisions), [content/maps/README.md](../content/maps/README.md)
(the map), [client.md](design/client.md) 4 (faction models, music).

* ✅ Ashford Keep with its final layout (§4.4) under the name `ashford_keep`
  (generated by `mapgen/layouts/ashford_keep.py` from the frozen gray box);
  the gray box `ashford_gb` stays as a test map. The gatehouse portcullis is
  a timed `func_portcullis` that the Sunder rules close at every round start
  and open 8 s after the freeze time (unit test in `sunder_world_test.cpp`).
  34 `info_nav_hint` cover plant spots, holds per site per side, post-plant
  spots, retake paths, chokes and sniper spots. `ashford_keep` is the Play
  Offline map, the `server.cfg` map and the bot-match map.
* ✅ A temporary art pass (§4.6), all from `tools/content_gen`: the Ashford
  Keep texture set, team banners and site plaques, braziers; the faction
  looks (hood for the Covenant, helm for the Wardens, on the blockout
  skeleton with the team colour; robes, cloaks and a pointed hat for the
  Wardens since the playtest of 2026-12-17); school-coloured casts for the items that
  lacked them; far cast layers, dagger and throw sounds, the four utility
  impacts, plant and Seal chants (2D, map-wide), the Rift pulse audible
  map-wide, the menu theme and the last-ten-seconds bed. Viewmodels and the
  round-start sting were already there.
* ✅ No renderer work for the map (§4.6).
* ✅ The game's map rule checks (§14.7): `game/server/map_rules.{h,cpp}`,
  unit tests in `tests/unit/bots/map_rules_test.cpp`, run on the compiled
  `ashford_keep` by `dev.py validate` and in CI's content job.
* ✅ Performance: `timedemo bhop_ashford_keep` (a 16 s bunny-hop demo, a
  content replay golden) and `-benchmap ashford_keep` are the `dev.py
  profile` runs. Measured on this container (llvmpipe, software GL, `low`
  preset, 1280x720; informational): timedemo 82.2 fps (median 11.5 ms,
  p99 17.3 ms); `-benchmap` 20 s 93.4 fps (median 9.4 ms, p99 28.3 ms);
  an offline 5v5 match with nine bots for 1800 frames, 11.4 ms average
  (p99 15.9 ms); dedicated-server ticks with ten bots p50 0.10 ms, p99
  0.29 ms. **Not done:** a Tracy profile against the §3.4 budgets on the
  hardware lab.
* ✅ Render references `ship_keep_spawn`, `ship_keep_hall`,
  `ship_keep_court`, `ship_keep_gate` and `mv_factions` with a
  `Golden-Update` reason.

**Exit:** the map passes every check in §4.4 and the readability rules of
§4.6; the playtester rates the map's readability (who is where, which site,
which team) as clear. **Met** for the checks (GCC 13, this container): the
map rules pass (Covenant to A 22.3 s and to B 18.8 s, Wardens to A 7.2 s
and to B 7.3 s, rotation 12.5 s, the Wardens 2.3 s earlier at the mid choke,
longest sightline 3,804 u, every hint on the mesh and reachable), and
`grimc validate` passes (2 of 8 lightmap pages, no luxel under the floor, PVS
hides 76% from the spawns). Bot matches on `ashford_keep` first finished
without a failure but with weaker balance than on `ashford_gb` (Covenant
34.9%, Hard beats Easy in 61.9%); with more matches they also showed bots
stuck at a doorway's edge and jammed at the timed gate. Since fixed in the
bots (M8 branch; [bots.md](design/bots.md) §5, §8): bots walk along a wall
in their way, wait at a timed gate without counting as stuck, guard a
planted Rift from the map's post-plant hints and execute no earlier than
the team can have staged behind the gate. 20 Normal matches on
`ashford_keep` (archetypes on) now pass every check with the Covenant at
39.8%; Hard bots beat Easy bots there in 64.8% of the rounds, short of the
80% bar, so the skill check runs on `ashford_gb` (83.9%) until the attack is
tuned (**open**). The playtester's judgement is still to come.

### M8 — Archetypes and Grave Bell (L)

Implementation: [archetypes.md](design/archetypes.md) §9,
[minions.md](design/minions.md), [bots.md](design/bots.md) §9 and
[client.md](design/client.md) §9.

* ✅ Archetype selection (the recorded `archetype` action in the pick
  windows: warmup, countdown, halftime, overtime intro, the freeze time of a
  half's first round; a random pick within the limit at spawn),
  `mp_archetypes` (0 in code: scripted runs are Classic; 1 in `server.cfg`
  and the Play Offline menu), `mp_archetype_limit`; one signature charge per
  round, restored at every spawn; the passives (Studious, Soul Siphon).
  Not done: a picker panel with counts (the menu row, `cl_archetype`, the
  console command and the HUD slot are the interface).
* ✅ Wizard (Arcane Barrier) and Warlock (Hex Mark), per §4.3: the Barrier
  rises, blocks movement, spells and sight, breaks at 600 and ends after
  10 s, with a ghost while held (its axis snaps to the world axes:
  archetypes.md §9); the Hex Mark Marks 4 s, +10% damage, seen through
  walls by the team, refunds on the kill; HUD slot, Marked warning and
  tether, `Q` bound to the signature.
* ✅ Grave Bell and Skeletons: the minion state machine of §11.1 (rise,
  advance on `engine/nav`, or straight without a navmesh, engage, guard,
  collapse) at 10 Hz, the caps of §9.11 (4 per team, 10 in all), any
  headshot kills, rewards in Sunder; the budget measured
  (`server/world_tick_8_minions`: about 0.044 ms per tick for 8 Skeletons on
  this container against the 0.3 ms budget; informational).
* ✅ Bots pick archetypes by role, raise Barriers on choke hints (Wardens)
  and between a planter and the Wardens' entry (Covenant), throw the Hex
  Mark at a newly engaged enemy, and throw the Grave Bell onto the site as
  the execute starts (and onto the Rift for a retake); a Mark reports the
  enemy to the marker's team.
* ✅ Tests: replay goldens `signatures` and `minions` (the golden budget
  grows to 2 MB with a reason), unit tests (`archetype_test`, `minion_test`,
  `bot_signature_test`), the minion budget in `grim_bench`; `bot_matches.py`
  counts the signatures and checks them with `--check-balance`.

**Exit:** a match with archetypes on runs headless and with a human without
failures; the Classic rule set still passes every M3 test. **Met** on this
container (GCC 13): 20 Normal matches on `ashford_keep` with archetypes on
passed every failure and balance check (Covenant 39.8%; per match 63.7
Barriers, 100.1 Hex Marks, 6.1 Grave Bells; two demos re-simulated
identically), and on `ashford_gb` 20 + 10 matches passed every check
including the skill check (40.8%, Hard 83.9%); a listen-server client
(Xvfb, llvmpipe, strict graphics validation) played 3,000 frames of a match
with archetypes on, the local player and nine bots, with exit 0, no error
line and 0 validation errors. With `mp_archetypes 0` every M3 test passes
unchanged (the Sunder replay goldens keep their simulation and final hashes).
The human playtest of archetypes is still to come.

### M9 — Release candidate (M)

* Bug fixing from the playtest log (§8.3); balance pass on bot matches and
  human playtests; known-issues list in `PLAYTEST.md`.
* ✅ `PLAYTEST.md` brought up to the M8 build (Ashford Keep, bots that play,
  utilities, archetypes, Q/X keys, known issues); the testers' guide
  [PLAYTESTING.md](../PLAYTESTING.md) (what to play, what feedback helps, a
  report template) leads the release notes; the release tag `mvp-1.0` is a
  valid milestone (`1.0`).
* Every acceptance check in §8 passes.
* Tag `mvp-1.0`; the release notes list what is in the build and what was
  cut.

---

## 7. The downloadable playtest build

### 7.1 What you download

| File | For | Contents |
|---|---|---|
| `SPELLSTRIKE-mvp-<version>-windows-x64.zip` | Windows 10 and 11, x64 | `SPELLSTRIKE.exe`, `base/` (pack and configs), `PLAYTEST.md`, `LICENSES/` |
| `SPELLSTRIKE-mvp-<version>-linux-x64.tar.gz` | Ubuntu 22.04+ and similar (x86-64, glibc ≥ 2.35) | `spellstrike`, `base/`, `PLAYTEST.md`, `LICENSES/` |
| `*.sha256` | Both | Checksums |

`<version>` is `<milestone>-<date>-<short commit>`, for example
`m3-20270210-ab12cd3`; the same string appears in the main menu, the log and
the window title, so a bug report names its build.

**How you get it:**

1. Open the repository on GitHub → **Releases** → the newest `mvp-*` release
   (the repository is private, so you must be signed in).
2. Download the archive for your system, extract it, run the game.

Or from a terminal with the GitHub CLI:

```bash
gh release download --repo Logan-Summerlin/Wizard-Tactical-FPS --pattern "*windows-x64.zip"
```

Any CI run of the `release` workflow also keeps the archives as workflow
artifacts for 30 days, so an untagged build can be tested too.

### 7.2 Layout and start-up

```text
SPELLSTRIKE/
  SPELLSTRIKE.exe        (spellstrike on Linux)
  base/
    pak0.gpk             all compiled content in one pack
    default.cfg          the configs (also in the pack)
    firstrun.cfg         the settings of the first start (M4)
  spellstrike_ds         the dedicated server (smoke test, LAN)
  PLAYTEST.md
  LICENSES/              third-party and asset licences
```

* The client looks for `base/` next to the executable first, then at the
  current default (`<exe_dir>/../base`), so both the package and the build
  tree work.
* Settings, logs, demos and benchmark reports go to the user directory the
  client already uses (SDL's per-user preference path, under `%APPDATA%` on
  Windows and `~/.local/share` on Linux), never into the extracted folder, so
  a new build can replace the old one without losing settings.
* With no arguments the game opens the main menu. All existing command-line
  options keep working (render test contract).
* If the game data is missing, the error box says which folder it looked in.

### 7.3 Windows specifics

* Built by MSVC with the D3D11 backend (`windows-msvc`), `Release`
  configuration.
* **No redistributable:** the MSVC runtime DLLs are placed next to the
  executable (Microsoft's app-local deployment), or the release preset links
  the runtime statically; M1 picks one and records why. Either way a clean
  machine needs nothing else.
* GUI subsystem: no console window; the console stays available in game (`~`).
* The executable is not code-signed in the MVP, so Windows SmartScreen shows
  "Windows protected your PC" on first run: **More info → Run anyway**.
  `PLAYTEST.md` says so. Signing comes with store distribution (Phase 5).
* Minimum OS: Windows 10 (D-16).

### 7.4 CI release workflow

A new workflow, `.github/workflows/release.yml`, on `mvp-*` tags and on
manual dispatch:

1. **content** (Linux): build tools, fetch the pinned ericw-tools and
   sokol-shdc, build all content with `--pack` (content is the same on every
   platform).
2. **windows** (`windows-2022`): build `windows-msvc` Release; package with
   the content from step 1.
3. **linux** (`ubuntu-22.04`, for the older glibc): build `linux-release`;
   package.
4. **smoke-test the packages**, not the build trees:
   * Linux: extract to a temporary folder, run under Xvfb with
     `-benchmap ashford_keep -benchseconds 10` and a scripted short offline
     match with bots for 60 s; fail on a non-zero exit code, a graphics
     validation error or a missing asset.
   * Windows: extract, run the same commands on the runner's software D3D11
     adapter; if the runner cannot create a device, run the dedicated server
     from the package for a 60 s bot match and check that the client finds
     its data and exits cleanly with `-version`.
5. **publish:** on a tag, create the GitHub Release with both archives and
   checksums and the notes from `docs/status/`.

`tools/package.py` is what the workflow calls, so anyone can build the same
archive locally:

```bash
python3 tools/package.py --build build/linux-release --content build/linux-release/base --out dist
```

### 7.5 Reporting from a playtest

* `PLAYTEST.md` lists controls, how to start, the console commands that help
  (`net_graph 1`, `cl_showfps 1`, `record <name>`), and known issues.
* The log file and the last demo (the client records each offline match to
  the user directory by default in playtest builds) are what a bug report
  attaches. A demo of a bot match replays exactly, so a reported bug can be
  reproduced.

---

## 8. MVP acceptance

### 8.1 The player experience

- [ ] A clean Windows 10 or 11 machine: download, extract, double-click, main
      menu, no other installs (§7.3).
- [ ] A clean Ubuntu 22.04 machine: same, with `./spellstrike`.
- [ ] Main menu → Play Offline → full MR12 Sunder match on Ashford Keep with
      nine bots → match-end screen → main menu, with no console use.
- [ ] The short format (first to 9) works the same way.
- [ ] Every Sunder rule in sunder-rules.md is observable in play: buy time,
      plant, eruption, Seal with checkpoint, elimination, time expiry,
      halftime swap and economy reset, overtime.
- [ ] All 12 items, 4 utilities and 3 equipment items can be bought and used;
      Wizard, Warlock and Grave Bell work; Classic rules work.
- [ ] Bots at each difficulty buy, navigate, fight, plant, Seal, retake and use
      utility; no bot stays stuck for more than 10 s in 20 headless matches.
- [ ] Settings persist; key rebinding works; the crosshair can be changed.
- [ ] Ashford Keep has its final layout, and its temporary art meets the
      readability rules of §4.6.
- [ ] Playtester verdict after at least five full matches: the game is fun
      against Normal bots and "I want one more game" (the Phase 2 criterion,
      applied offline).

### 8.2 Engineering

- [ ] Definition of Done for every change (quality.md): 0 warnings on GCC 13,
      Clang 18 and MSVC; all ctests; ASan and UBSan clean; lint clean.
- [ ] Replay goldens for every Sunder rule, item, utility, signature and a bot
      round.
- [ ] Fuzz targets for the navmesh lump and every new definition key.
- [ ] `dev.py test-tsan` clean with ten bots.
- [ ] `dev.py test-render --xvfb` with Ashford Keep references.
- [ ] `dev.py validate`: schema, FGD and catalogue in step; Ashford Keep
      passes `grimc validate` and the game's map rule checks.
- [ ] Nightly: 20 headless bot matches pass §5.5.
- [ ] Performance (informational until the hardware lab exists): a 5v5 bot
      match on Ashford Keep at the `low` preset; memory under the 480 MB
      typical budget; frame time and server tick time reported in the
      release status report. The Phase 3 numbers (60 FPS, 1% lows ≥ 45 on
      minimum spec) are measured on the lab when it exists.
- [ ] `check_arch.py` clean: nav is in `engine/` and knows no game; bots,
      rules, annotations and menus are in `game/` and `apps/`.

### 8.3 Playtest loop

From M1 on, every milestone build is played by the project owner (and anyone
else available) at least twice a week, offline against bots. Findings go to
a playtest log in `docs/status/` with the build id; each fixed bug gets a
regression test (quality.md).

---

## 9. Scope rules and the ADR

This plan changes the roadmap, so it is recorded as
[ADR-0019](adr/ADR-0019-offline-mvp.md) under
[ADR-0018](adr/ADR-0018-roadmap-scope.md)'s rules:

1. **A phase builds the game.** The MVP's deliverables are all things a
   player uses: a mode, items, a map, bots, menus and a download.
2. **Engine and tool items, each with its pull:**

   | Engine or tool item (general form) | Pulled by |
   |---|---|
   | `engine/nav` and a navmesh lump baked by `grimc` (Recast, Detour) | Bots must walk Ashford Keep (M5); then Grave Bell skeletons (M8) |
   | `grimc validate` budgets and spawn classes from the project | Rule 3: M5 touches `grimc` for the navmesh |
   | Typed checks in `defc` for item, effect and material files | Twelve items are tuned daily against bots (M2) |
   | The client finds `base/` next to the executable | The double-click playtest build (M1). General: any game on the engine wants it |
   | `tools/package.py` and the release workflow | The downloadable playtest build is an MVP deliverable (M1) |

   The Phase 3 item "renderer features the final-quality Ashford Keep uses"
   is not pulled: the MVP map has temporary art (§4.6).

3. **The engine is not narrowed.** The network code, the dedicated server and
   `connect` stay and keep their tests; the MVP only does not expose them in
   menus.
4. **Nothing before its first use.** GameNetworkingSockets, line-of-sight
   relevancy, the Clay library, gamepad input, string tables, crash upload and
   renderer features for final map art stay out until the work that uses
   them.
5. The milestone reports list code size, new modules and libraries with their
   first users (§18.5).

---

## 10. Decisions taken for the MVP

All proposals were **accepted on 2026-12-15** (ADR-0019, decision 7) and are
recorded in [open-decisions.md](design/open-decisions.md). Where a value is
marked *provisional*, it is the MVP's default and is re-checked in the MVP
playtests (§8.3); a change is a one-line definition or cvar edit plus its
tests.

| Decision | Applies from | Outcome for the MVP |
|---|---|---|
| D-6, D-12 bunny-hop cap and landing penalty | M2 | *Provisional:* `sv_bhop_cap 1.15` with the landing penalty (`sv_landing_time 0.5`, `sv_landing_slow 0.80`), the current defaults |
| D-7 friendly fire | M3 | *Provisional:* 33% direct, 50% area; bots avoid team damage |
| D-14 accurate-speed comparison | M2 | +0.5 u/s tolerance, so crouch-walking is accurate |
| D-15 damage cancels plant and Seal | M3 | *Provisional:* on (`mp_channel_interrupt_on_damage 1`), with the 50% Seal checkpoint |
| D-4, D-16 platforms and minimum OS | M1 | MVP builds for Windows 10 and later, and Linux; Windows 10 stays the minimum. The launch-platform part of D-4 stays open until Phase 3 |
| D-17 Stormcaller range falloff | M2 | *Provisional:* keep 0.98 per 500 u (Stormcaller and Lancet) as long-range softening |
| D-18 Longbow stomach one-shot | M2 | *Provisional:* keep 88 damage; the unwarded stomach one-shot is accepted |
| D-19 missing damage numbers | M2 | *Provisional:* the values in `content/defs/items.gdf` and the ttk-tables §11 assumptions are the starting numbers, tuned in playtests |
| D-20 effect primitives (draw, flash) | M2, M6 | As in the plan text: draw resource in M2, flash target selector in M6 |
| D-21 economy details | M3 | Ward top-up at full price; `mp_starting_loss_level 0` |
| D-22 short formats | M3 | MR8 (first to 9) as the menu's "short match", next to the full MR12 |
| D-26 fall damage after a fireball jump | M2 | *Provisional:* normal fall damage (today's behaviour) |
| D-31 menu layout | M4 | Anchor layout as in the HUD; no Clay |
| D-10 final names | — | Placeholder names are kept in MVP builds; the decision itself stays open until the end of Phase 3 |

---

## 11. Risks

| Risk | Effect | Mitigation |
|---|---|---|
| Bots are the largest unknown (XL) | Offline play is only as good as its bots | Start nav and bots early (M5 right after M3); headless matches from the first bot build; tune difficulty from data in `bots.gdf` |
| Temporary art hides or creates readability problems | Playtest findings about visibility are wrong, or players cannot tell teams apart | The readability rules of §4.6 are acceptance criteria; final art and the external fun test stay Phase 3 gate items |
| A layout change is needed after the freeze | Nav hints, map rule checks and bot tuning are redone | Freeze the layout in M0, before M5; any later change is recorded in the milestone report with its reason (ADR-0019 revisit trigger) |
| A clean Windows machine misses something (runtime, D3D feature level, GPU driver) | The download does not start | Packaged smoke test on CI, plus a manual check on a clean Windows 10 VM and a real laptop with integrated graphics before each tag |
| Unsigned executable warnings | A tester thinks the build is unsafe | `PLAYTEST.md` explains SmartScreen; checksums published |
| Scope creep from Phase 4 (more items, modes, radio) | The MVP never finishes | §3.4 is the cut list; additions need an entry in this plan with a reason |
| Determinism breaks with bots and new rules | Replays and bug reports stop being reproducible | Bots use seeded streams and `det_*` math; replay goldens per rule; demos recorded by default in playtest builds |
| Linux binary does not run on an older distribution | Linux testers cannot play | Build on Ubuntu 22.04 (glibc 2.35); state the minimum in `PLAYTEST.md` |

---

## 12. After the MVP

The [online plan](ONLINE_PLAN.md) implements the dedicated-server milestone in ADR-0021.

In order: the online half of Phase 2 (GameNetworkingSockets, connect and
server screens, internet Skirmish, the bandwidth and hit-registration gates,
line-of-sight relevancy); the Phase 3 gate items (final-quality art for
Ashford Keep and the characters with the renderer features it needs, second
gray-box map, weekly 5v5 nights, external fun test, lab measurements); then Phase 4 as
planned, with its bot work already done.
