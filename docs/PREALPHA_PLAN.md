# SPELLSTRIKE — Pre-alpha Plan: "Spellcraft"

> **Status:** v1, 2026-12-20. Follows the offline MVP ([MVP_PLAN.md](MVP_PLAN.md))
> and the private online build ([ONLINE_PLAN.md](ONLINE_PLAN.md)). The lead's
> brief for this plan: turn the MVP into a full pre-alpha whose combat is
> fantasy spellcasting, not a reskin of another shooter's guns.
>
> **Inputs:** the lead's brief (§1), [PROJECT_PLAN §3](PROJECT_PLAN.md#3-target-hardware-and-performance-budgets)
> (budgets), §7 (movement), §9 (gameplay), §14 (maps), §15 (art);
> [map-design-principles.md](design/map-design-principles.md);
> [arsenal-v2.md](design/arsenal-v2.md); the playtest decisions D-34, D-35 and
> D-37 in [open-decisions.md](design/open-decisions.md).

---

## 1. The three principles

1. **It runs on 2 GB of RAM.** Every map, character, sound and effect added
   here stays inside the PROJECT_PLAN §3.3 budgets (640 MB ceiling, 480 MB
   typical), and a check measures it on every shipped map (§7).
2. **Excellent movement and spellplay.** Movement is GoldSrc's (air
   strafing, crouch-jumps, a capped bunny-hop) and maps reward it with
   optional routes; casting is tactical, as in the MVP: **you stop before
   you cast.** The MVP's aiming system, which the lead balanced in the
   playtests (spread by movement state, the first cast, Arcane Drift), is
   carried over unchanged to every overhauled and new spell. This is not an
   arena shooter. The arsenal is spells with their own mechanics (streams,
   arcs that chain, orbs that ricochet, walls, traps, healing ground), not
   pistols, rifles and grenades with fantasy names (§3).
3. **The characters look excellent.** Ten anime-style mages with better
   models, a full animation set, held foci, placeholder voices, and two team
   schemes that can be told apart at a glance: the defenders light, the
   attackers dark (§5).

Two rules serve all three: **visibility** (an enemy can always be seen and
recognised: §6) and **balance** (bot matches hold both sides between 35% and
65% of the rounds on every map: §4.5).

## 2. What the pre-alpha is

A player starts the game, picks one of **five fantasy maps**, a side, a
difficulty and a match length, and plays a full 5v5 Sunder match against
bots (or a friend's server) with the new arsenal, the ten characters in
their team schemes, voices with captions, and a sky worth looking at.

| Area | MVP (2026-12-19) | Pre-alpha |
|---|---|---|
| Arsenal | 12 items that map one-to-one onto another shooter's weapon classes; 5 utilities | 13 items with a primary and (most) an alternate spell; 9 utilities; new deliveries (stream, beam, aura, ricochet, barrier, leap, proximity trap) and field effects (heal, slow, no jump) |
| Accuracy | Every item loses accuracy while running or airborne (the system balanced in the MVP playtests) | The same system, unchanged, on every spell: existing casts keep their values, new casts take the values of the closest MVP item |
| Movement | `sv_bhop_cap 1.15`, every landing slows | `sv_bhop_cap 1.20`, every landing still slows; Wind Leap, fireball jumps, skill routes on every map |
| Maps | 1 (`ashford_keep`, temporary art, dark, too small, the Wardens see the Covenant from their spawn) | 5, each at least 30% larger with spawns out of each other's sight (§4.2): `ashford_keep`, `mirewood_abbey` (both with large outdoor parts), `velthar_spire`, `emberforge`, `frostmere_harbor` (indoors); themed textures, prefab detail, lit for visibility |
| Characters | 10 models, 7 clips, empty hands, ember against azure | 10 reworked models, about 30 clips with an upper-body layer and aim pitch, held foci, Wardens in white/gold/light blue, Covenant in black/dark red/dark blue |
| Voices | none | 16 voice lines per character as synthesised placeholders with captions; the script is in `content/defs/voices.gdf` |
| Sky | one flat dusk cubemap | one painted sky per map, with detail overhead where walled yards show it |
| Visibility | 12% light floor; outdoor areas near it | light floor 22%, a brightness band, character light floor and team rim light |
| Memory | budgets on paper; RSS in the benchmark JSON | a check per shipped map against the §3.3 ceiling in `dev.py` and CI |

Not in the pre-alpha: new game modes, new archetypes (Wizard and Warlock
stay), ranked play, final art or recorded voices, the hardware-lab gates
(PROJECT_PLAN §18.2).

## 3. Arsenal v2

The specification is [arsenal-v2.md](design/arsenal-v2.md). In short:

* **A focus is a spell kit.** Most foci have a primary and an alternate
  spell with different mechanics (Frostshard: shards that chill, and an Ice
  Wall; Hellfire Censer: a flame stream, and a Flame Carpet on the floor;
  Gale Staff: a blast that throws people back, and a Wind Leap that throws
  the caster; Stormcaller: a bolt that chains, and Ball Lightning).
* **Press to cast, no charging** stays (D-35). The two channelled spells
  (the Censer's stream, the Tome's arc) are held: they are a stream, not a
  wand on automatic fire.
* **Accuracy is the MVP's:** stop, then cast. Every cast that exists in
  the MVP keeps its spread table, first-cast rule and drift; every new cast
  (the Prism Bolt, the Arcane Orb, the Tome's arc) takes the values of the
  closest MVP item. Cones and slow area spells have no table, as the MVP's
  Censer and Fireball have none.
* **Utility is tactics:** fog, flash, fire and blast stay; added are the
  Rime Rune (a field that slows and stops jumping), the Sanctuary Rune
  (healing ground for the team), the Snare Glyph (a proximity trap) and the
  Stone Bulwark (cover you bring with you). The Ice Wall and the Wizard's
  Arcane Barrier close doorways.
* **Elements interact:** fire melts ice walls twice as fast, frost and fog
  put out fire, wind and thunder part fog, storm electrifies water.

## 4. Maps

### 4.1 Principles

[map-design-principles.md](design/map-design-principles.md) derives 46
checkable rules from community-made maps (league defuse maps, fight yards,
conc and climb maps, flag pushes, duel arenas). No layout is copied. Every
map below names the motifs it uses and passes the checklist of that
document's §5 as far as the tools measure it.

### 4.2 Size and spawns

Two playtests set these numbers. The MVP map was too small and showed the
Covenant to the Wardens from their spawn; the first pre-alpha maps, built 30%
and more larger, were then **far too big: too long before anything happened,
and massive empty rooms** (the lead, 2026-12-23, D-42). The maps are compact
now. Two principles decide every layout:

* **Fast contact.** Two teams that run towards each other fight within 7 to
  10 seconds in at least two places, and in 3 to 5 different places within
  the first 15 seconds.
* **Close sites.** The Covenant runs to either site in 12 to 18 seconds.

The game's map rules measure them ([map-rules.md](design/map-rules.md)); these
bands replace the timing rows of PROJECT_PLAN §14.1:

| Metric | First pre-alpha maps (until 2026-12-22) | Compact maps |
|---|---|---|
| Playable envelope | long side 5,300-6,400 u, short side 4,400-5,600 u | long side 2,800-4,200 u, short side 2,200-3,500 u |
| Covenant spawn to a Nexus (240 u/s) | 24-31 s | **12-18 s** |
| Warden spawn to a Nexus | 10-15 s | 5-10 s |
| Warden rotation between the sites | 16-23 s | 7-14 s |
| First contact of two rushes | about 11 s | **7-10 s, in at least 2 areas** |
| Areas where the rushes collide in 15 s | 2 | **3-5** |
| Route overlap | not checked | the Covenant's way to a site through mid costs at most 4 s more than its fastest |
| Wardens' lead at the contested mid choke | 2.5-5 s | 0-2.5 s, never behind when both sides bunny-hop (288 u/s) |
| Longest sightline | 4,000 u; at most two lanes over 3,000 u | 2,800 u; at most two lanes over 2,200 u |
| Rooms | not checked | a room at most 1,152 u long and 1,000k u², a yard 1,408 u and 1,500k u² (principle P47) |
| Spawn sight | no line of sight between the two buy zones, and none from a team's spawn points to any place the other team can reach in the first 8 s | the same, for the first 7 s. Gratings and windows count as open |
| Round time | 125 s | 100 s (`info_map_params`) |

### 4.3 The five maps

| Map | Setting and sky | Outdoors | Layout idea |
|---|---|---|---|
| `ashford_keep` | A castle at golden hour (`sky_gold`) | bailey, ramparts, chapel court | Rebuilt at the new size: three lanes with a timed portcullis in mid, a long rampart lane with a covered counter-route, a catacomb underpass; the gatehouse and the keep block every sight line between the spawns. The MVP layout stays in the tree as the test map `ashford_mvp` (the regression tests found on it) |
| `mirewood_abbey` | A ruined monastery in a marsh under a bright overcast (`sky_mire`) | the cloister garth, the roofless nave, the boardwalk | Mid is a cloister: an open garden inside a covered arcade ring. Nexus A in the roofless nave, Nexus B in the scriptorium. A flooded undercroft (water that storm spells electrify) and wooden walkways that fire breaks |
| `velthar_spire` | A mage academy tower at night (`sky_stars` through its windows) | none | Vertical: a library atrium with stacked galleries. Nexus A on the observatory floor, Nexus B in the alchemy labs below. A one-way teleporter for the Wardens' rotation and updraft pads as skill routes |
| `emberforge` | A dwarven forge under a mountain (`sky_ember` through the smoke shafts) | none | A foundry hall in mid with a crane walk above it; lava channels with bridges; Nexus A at the great anvil (warm), Nexus B at the quench pools (cool); tight mine connectors for streams and splash |
| `frostmere_harbor` | A frozen port at dawn under an aurora (`sky_aurora`) | one short quay | Warehouses, a boathouse with an ice-bound ship (Nexus B on its deck), a market hall (Nexus A); the quay is the one long lane, with a covered way beside it |

### 4.4 Map kit

Maps are generated (`tools/content_gen/mapgen`). The kit grows before the
maps are written: prefabs (arches, pillars, stairs, windows, doors, light
fixtures with their lights, crates, shelves, trees, rocks, railings, jump
pads, teleporter pairs, lava and water pools), one texture set per map
theme (mid-tone and calm at player height: principles P33 to P36), a
lighting recipe (§6), and `tools/ci/map_report.py`, which compiles one map
and prints the engine's validation, the game's map rules, plan-view and
eye-level pictures.

### 4.5 Acceptance per map

1. `grimc validate` passes with the project's budget profile (§6: the new
   light floor).
2. The game's map rules pass with the bands of §4.2 ([map-rules.md](design/map-rules.md)).
3. Twenty Normal bot matches: each side wins 35–65% of the rounds, no bot
   stuck, every utility used.
4. The principles checklist is filled in in the map's section of
   `content/maps/README.md`, with the skill routes and the motifs named.
5. Looked at: plan view, both sites, mid and each spawn at eye level.

## 5. Characters

* **Team schemes.** Wardens (defenders): white cloth, gold trim, light blue
  team panels. Covenant (attackers): black cloth, dark blue secondary, dark
  red team panels. The team colours of the HUD, radar, banners and
  gray-box textures follow: crimson and sky blue replace ember and azure.
* **Models.** A pass on the shared kit (hands with fingers, rounder limbs,
  shaped torso, anime proportions), then a pass on each character by an
  author who judges her on the preview sheets. Limits: 6,500 triangles at
  LOD 0 without the outline shell, 2,500 at LOD 1, 950 at LOD 2, 48 joints,
  a 512² atlas (the decision on D-36).
* **Outline and rim.** The outline shell contrasts with the body: dark blue
  round the light Wardens, bright crimson round the dark Covenant. A rim
  light in the same colour and a floor under the light a character receives
  keep both readable in any corner (§6).
* **Animation.** About 30 clips on the shared skeleton: directional
  locomotion (forward, back, both strafes; walk, run, crouch), fall and
  land, upper-body casts per focus class (wand, staff, stream, tome, bow,
  throw, melee), recharge, flinch, plant and seal, four deaths, victory and
  defeat, two idles. The client plays legs and upper body as two layers and
  bends the spine with the view pitch.
* **Held foci.** Third-person characters hold a model of their item's class
  (wand, staff, censer, tome, bow, lance, dagger) in the school's colour.
* **Voices.** Sixteen lines per character (round start, kills, pain, death,
  planting, sealing, utility, healing, victory, defeat and more). The text
  is in `content/defs/voices.gdf`; the sounds are synthesised placeholders
  with one timbre per character, replaced by recordings later. The client
  plays them on game events and shows the line as a caption.

## 6. Visibility

| Rule | Value | Where it is checked |
|---|---|---|
| Light floor | no more than 1% of the luxels of playable floors under 22% brightness (was 12%) | `grimc validate`, the budget profile in `content/game.gdf` |
| Brightness band | the mean luxel of a map between 85 and 150 (128 = full) | `map_report.py` |
| Backgrounds | wall textures of a theme: mean value 35–65%, low contrast at player height | the asset validator |
| Characters | a character is lit by at least 45% ambient, plus a rim light in its team's outline colour | `shaders/model.glsl`, render tests |
| Teams | light against dark, crimson against sky blue; never one hue apart only | the roster's render test |
| Effects | no effect hides a player longer than its gameplay says (fog does; a flame stream is drawn thin enough to see through) | fx review on the preview sheets |

## 7. Performance on 2 GB

* **Memory check.** `tools/ci/mem_check.py` runs the client's benchmark on
  every shipped map with ten players and fails above the §3.3 ceiling
  (peak resident memory 640 MB; the software renderer of CI counts its own
  frame buffers, so the lab's number is lower). It runs in `dev.py
  benchmark` and CI.
* **Budgets per asset** are checked where the asset is generated or
  compiled: character triangles and atlas sizes (asset validator), map data
  and lightmap pages (`grimc validate`), sound length and rate (asset
  validator), the total size of the content.
* **Cost of the characters (D-36).** Measured with ten characters on
  screen; the outline shell stays on LOD 0 only, the LOD switch distances
  are set from the measurement, and the Low preset drops the shell.
* Numbers from CI or this VM are informational; the gate is the hardware
  lab ([hardware-lab.md](design/hardware-lab.md)).

## 8. Order of work

1. This plan, the arsenal specification, the map principles.
2. In parallel: the spell primitives and items (C++); the map kit, the
   skies, the character kit and the voice placeholders (generators); the
   renderer's visibility and memory work (C++, a separate work tree).
3. In parallel: the five maps; the ten characters; bots for the new
   arsenal; the client's animation layers, held foci, voices, captions,
   team colours and map picker; effects and sounds of the new spells.
4. Integration: bot balance on five maps, goldens with their reasons, the
   render references, every check of the Definition of Done
   ([quality.md](design/quality.md)), the status report.

## 9. Decisions taken here

| # | Decision |
|---|---|
| D-6 (revised, the lead's number) | `sv_bhop_cap 1.20`. The landing penalty (D-12) is unchanged: every landing slows, so hopping is a skill for a route, not a way to fight |
| D-35 (kept, one exception) | Press to cast, no charging, no automatic bolts. Channelled streams (Hellfire Censer, Chain Lightning Tome) are held |
| D-36 (decided) | Roster characters keep their detail: 6,500 / 2,500 / 950 triangles per LOD, shell on LOD 0 only and off on the Low preset (Classic and Low never draw LOD 0: `r_model_lod_bias 1`); planar shadows use the next coarser LOD. Measured with ten characters (informational, llvmpipe): 85,000 / 19,300 / 7,500 triangles per LOD; the generator's LOD thresholds move to 0.20 and 0.07 of the screen height ([render-models-fx.md](design/render-models-fx.md) §14) |
| D-39 | Arsenal v2: spell kits with alternate casts. The MVP's aiming system (spread by movement state, first cast, drift) is kept unchanged and applied to every new cast: no accuracy on the move (the lead, 2026-12-20) |
| D-40 (decided) | Team schemes: Wardens light (white, gold, light blue), Covenant dark (black, dark red, dark blue); team colours crimson (0.60, 0.08, 0.10) and sky blue (0.55, 0.78, 0.98) on models and UI, one definition in `game/client/cl_team_colors.h`; characters get a 45% light floor and a rim light in their team's outline colour |
| D-41 | Five maps for the pre-alpha, named as in PROJECT_PLAN §14.4; light floor 22%; the size, timing and spawn-sight bands of §4.2 replace the timing rows of PROJECT_PLAN §14.1 |
| D-42 | Compact maps (the lead's playtest, 2026-12-23): §4.2's bands are replaced by the ones there now; rooms are capped in size, mid ties into both lanes, no timed gate holds a rush up, round time 100 s; every map draws at least 28 textures |
