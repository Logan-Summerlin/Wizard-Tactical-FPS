# Utilities: thrown scrolls, runes, flasks, the Grave Bell and the arsenal v2 utilities (MVP M6, M8; pre-alpha)

How the utilities of the MVP work (four in M6, the Grave Bell in M8): the Thrown delivery, the fields
they leave, the flash, how they interact, what clients draw and how it is
tested. The items are in `content/defs/items.gdf` (`slot utility`); the plan
is [MVP_PLAN.md](../MVP_PLAN.md) §4.2 and M6, the design
[PROJECT_PLAN §9.8](../PROJECT_PLAN.md) (scrolls and runes), §9.10
(interactions) and §10.3 (Thrown, AreaField, ApplyStatus `flash`). The cast
step and the other deliveries are [spells.md](spells.md); bots' use of
utilities is [bots.md](bots.md) §6.

| Item | Cost | Throw speed (long) | Goes off | Effect |
|---|---:|---:|---|---|
| Fog Scroll | 300 | 750 u/s | at rest | fog field: radius 144 u, 18 s, blocks sight, puts out fire |
| Sunburst Rune | 200 (2 max) | 800 u/s | 1.6 s after the throw | flash: Blind up to 4.5 s by view angle and distance |
| Dragonfire Flask | 400 | 700 u/s | on the first impact, or 2 s in the air | fire pool: radius 150 u, 7 s, 35 damage/s and Burn 3 s; breaks wood |
| Thunder Rune | 300 | 750 u/s | 1.6 s after the throw | blast: 98 damage at the centre, linear to 0 at 350 u, ward penetration 0.6; parts fog for 3 s |
| Grave Bell (M8) | 500 | 650 u/s | at rest (gravity × 0.55, bounce 0.35) | rings and raises two Skeletons that walk on 1,500 u along the throw and last 20 s ([minions.md](minions.md)) |
| Rime Rune (arsenal v2) | 250 | 750 u/s | on the first impact (sticks) | frost field: radius 180 u, 6 s; Rime (speed × 0.55) and Grounded (no jumping) for everyone inside, both teams, until 0.5 s after they leave; puts out fire |
| Sanctuary Rune (arsenal v2) | 350 | 700 u/s | at rest | holy field: radius 150 u, 8 s; the thrower's team inside regains 10 health per second up to 100 and stops burning; enemies get nothing |
| Snare Glyph (arsenal v2) | 300 | 700 u/s | sticks; arms 1.5 s later; an enemy within 96 u in clear sight sets it off | blast: 35 damage at the centre, linear to 0 at 150 u, ward penetration 0.6; Rime and Grounded for 2.5 s on the enemies it reaches. Lasts 75 s; 3 armed per team (the oldest fizzles); any blast destroys it |
| Stone Bulwark (arsenal v2) | 300 | (not thrown) | rises at once where the crosshair meets the floor, up to 500 u | a low stone wall 192 × 40 × 24, 500 health, 25 s; can be stood on; used up ([spells.md](spells.md) §5.4.1) |

| Part | Code |
|---|---|
| Definitions (`throw`, `fuse`, `bounce`, `stick`, `airburst`, `field`, `on_touch`, `blind`, `explosion`, `parts_fog`, `extinguishes`) | `game/shared/spell_defs.{h,cpp}` (`ThrownDef`, `FieldDef`, `BlindDef`) |
| Throw strengths, the throw on release | `game/shared/spell_cast.cpp` (`step_throw`, `spell_throw_strength`) |
| Flight: bounce, stick, rest; the flight of a planned throw | `game/shared/thrown.{h,cpp}` |
| Thrown entities, fields, the flash, parting, sight blocking | `game/server/sv_thrown.cpp`, `game/server/sv_combat.h` (`FieldState`; `combat_spawn_field` also makes the field of a projectile that carries one, the Flame Carpet: [spells.md](spells.md) 5.4) |
| Fog in the bots' sight and the radar's spotting | `game/server/bot_director.cpp`, `game/server/sv_sunder_objective.cpp` (`sv_vision_blocked`) |
| Effects, the field's look, fog cover and the whiteout | `content/defs/fx.gdf`, `game/client/cl_view.cpp`, `game/client/cl_hud.cpp` |

## 1. Rules

* **One pure flight.** A thrown item's flight is a function of the trace
  world, its definition and its body (`thrown_advance`), so the server
  moves it, the bots plan their throws with it (`thrown_simulate`), and
  every run of a demo moves it the same way. It is simulation code
  (`game/shared`, deterministic math, ADR-0006).
* **Rules by tag, not by name.** What puts out what is a field tag
  (`fog`, `fire`, `frost`) and an `extinguishes` mask; what parts fog is a
  blast's `parts_fog`. No code names an item (PROJECT_PLAN §10.3).
* **Utilities that need later runtime work are not for sale.** A cast that
  uses a gameplay key of a later phase (the Scrying Eye's `reveal`; a field's
  `loud_footsteps`; `kLaterCastKeys`) is parsed but not executed
  (`cast_executable`): the buy menu shows it as "not yet" and the server
  refuses it. The Grave Bell's `summon` is executable since M8: when the
  bell goes off, `sv_minions_summon` raises its minions. The Rime field's
  `slow` and `no_jump` are real since arsenal v2 stage B ([arsenal-v2.md](arsenal-v2.md) §2.8).

## 2. The Thrown delivery

**Throwing.** With a utility in hand, holding the primary, the alt or both
winds up; letting go throws on that tick (`step_throw`). The buttons of the
last command before the release choose the strength
(`spell_throw_strength`): the primary alone throws **long** (× 1.0 of
`throw_speed`), the alt alone **short** (× 0.4), both **medium** (× 0.65)
(`throw { long 1.0  medium 0.65  short 0.4 }`). The item leaves the
inventory when it is thrown. The item flies from the eye along the view at
that speed plus the thrower's velocity, under `gravity` × the world's
gravity (0.55 for the four utilities: a long throw reaches about 1,300 u on
the flat).

**Flight** (`thrown_advance`, one tick at a time). A body follows its
gravity `Trajectory` (replicated as is, so clients draw the arc without
extra data) until the tick's sweep (a 2 u cube, `kThrownRadius`) hits
something, characters included (not the thrower). Then, by the definition:

| Definition | On a hit |
|---|---|
| `stick true` | it stops there (at rest) |
| `fuse impact` | it goes off there (Dragonfire: "shatter") |
| otherwise | it bounces: the speed along the surface normal reversed × `bounce`, the speed along the surface × 0.75 (`kThrownFriction`), relaunched from the hit point at the next tick |

It comes to rest on a floor (normal z ≥ 0.7) once a bounce leaves it slower
than 48 u/s, or after 12 bounces. Sky removes it.

**Fuses.** `fuse <seconds>`: it goes off that long after the throw (in the
tick that ends 1.6 s after the start of the throw's tick), wherever it is,
in the air or rolling. `fuse rest`: when it comes to rest. `fuse impact`:
on the first hit, or after `airburst` seconds in the air. A rest or impact
fuse goes off after 8 s at the latest (`kThrownMaxSeconds`). `fuse
proximity` (the Snare Glyph): it arms `arm_time` after it settles and goes
off when an enemy comes within `trigger_radius` in clear sight; it fizzles
after `lifetime` seconds ([spells.md](spells.md) §5.4.1).

**Going off** (`combat_go_off`), in this order: the field, the flash, the
blast (with fog parting), then the explosion event, the breakables of
`breaks` within the blast or field radius, the sounds, then the `on_blast`
statuses on the enemies the blast reaches. A blast also destroys the
settled glyphs it reaches.

## 3. Fields

A field (`FieldState`, one `AreaField` entity each, at most 32) is a sphere
of `radius` for `duration` seconds. Its entity replicates the centre, the
radius as bounds, the look (`anim_seq` = the `fx` effect's id) and two
effect bits: `kEfFieldFog` (it blocks sight) and `kEfFieldParted`.

* **Fog** (`blocks_vision true`): the cloud's centre is 48 u above the
  point it bloomed at. It blocks a line of sight that runs at least 48 u
  through it (`kFogBlockLength`; a glance through its edge does not).
* **Fire** (`dps`, `on_touch [ status burn 3.0 ]`): the pool lies on the
  floor under the point the flask burst at (a flask that shatters on a wall
  or bursts in the air spills down, at most 1,024 u). Every 16 ticks it
  hurts every living player within its radius (2D) and 72 u above or below
  its floor: `dps` × 0.25 s (area damage, no knockback), and refreshes the
  status. A status is keyed on its seconds (`touch_seconds` > 0), because
  `kStatusBurn` is status 0.
* **Frost** (`slow true`, `no_jump true`; the Rime Rune) and **holy**
  (`heal 10`; the Sanctuary Rune), arsenal v2: the same 16-tick cadence and
  2D test; Rime and Grounded refresh for 0.5 s on both teams, the heal is
  for the thrower's team only and ends Burn ([spells.md](spells.md) §5.4.1).
  A rune's field plays the cast's `loop_sound` while it lasts.

**Interactions** (PROJECT_PLAN §9.10, MVP_PLAN §4.2):

| Interaction | Rule |
|---|---|
| Fog extinguishes fire | A field whose `extinguishes` mask names a tag puts out the fields of that tag under it (2D within its radius) when it blooms; a field of that tag landing under it goes out at once (a Fizzle event) |
| Thunder parts fog for 3 s | A blast with `parts_fog 3` parts every fog field it reaches (centre distance below the two radii): for 3 s it blocks no sight and clients draw it thinned; then it closes again |
| Sunburst inside fog blinds only those inside | A burst inside a fog cloud lights the cloud: only players whose eye is in that cloud can be blinded (§4) |
| Fire destroys wood | Dragonfire's `breaks [ wood ]` breaks `func_breakable` wood within the pool's radius of the burst (no other blast breaks wood) |
| Frost puts out fire | The Rime field `extinguishes [ fire ]` (the fog's rule) |
| Fire melts ice | The Ice Wall's `weak_to fire 2.0` |
| Sanctuary ends Burn | A `heal` field ends the Burn of those it heals |
| Blasts clear glyphs | Any splash destroys the settled Snare Glyphs within its radius in clear sight |

The fog's own `parted_by` and `parted_time` keys are schema only: the
blast's `parts_fog` is the rule, so it is written once.

## 4. The flash

The flash target selector (D-20; `spell_flash_duration`): every living
player with a clear line from the burst (8 u off the surface) to the eye,
not through fog, is blinded for

    max_duration × distance factor × angle factor

| Factor | 1 | falling linearly to 0 at |
|---|---|---|
| distance | within a quarter of `range` (512 u of 2,048) | `range` |
| angle (view direction · direction to the burst) | ≥ 0.5 (within 60° of the view) | `min_dot` (−0.2: a little behind the shoulder) |

Under 0.25 s nothing happens. Some values (Sunburst: 4.5 s, 2,048 u,
−0.2): 4.5 s face-on at 100–512 u, 2.25 s face-on at 1,280 u or at 100 u
with the burst 70° off the view, 1.125 s for both, nothing at 2,000 u or
behind. Inside a fog cloud the selector takes only the players in that
cloud. The status is `Blind` (the max of the expiries, as every status):
a blinded bot sees nothing (bots.md §3); a blinded player's screen is white
until the last second of the Blind, then fades out
(`status_blind_whiteout`, `kBlindFadeSeconds`). The flash's `afterimage`
and `muffle` keys are schema only (after the MVP).

## 5. Presentation

* **In flight:** the cast's `projectile_fx { ... effect <name> }` — a
  flight effect that is not named like the sprite (`scroll_thrown`,
  `rune_thrown`, `flask_thrown`); the client draws it on the projectile
  entity (from the cast event, or from the entity's `anim_seq` when it
  joined mid-flight).
* **Going off:** `impact_fx` (`fog_burst`, `sunburst_flash`,
  `flask_shatter`, `thunder_blast`) with the cast's `dlight`.
* **Fields:** the field's `fx` (`fog_cloud`, `fire_pool`) while it lasts,
  drawn at scale radius / 100 (an effect is authored for a field of radius
  100; `fog_cloud` opts out with `scale_with_spawn false`). The fire, frost
  and holy fields mark their edge with a `shape ring` emitter.
  The fog cloud is short-lived puffs emitted all the time, so it thins out
  within about a second when the client stops it while the cloud is parted;
  it is a gameplay effect (never thinned by `r_particle_density`).
* **Fog cover:** a camera inside an unparted fog cloud sees only fog: the
  HUD draws a fog-coloured cover over the screen, ramping up over the
  outer 32 u of the cloud (`view_fog_cover`). Hiding the HUD
  (`cl_drawhud 0`) does not remove it, nor the whiteout.
* **Buy menu:** the four utilities are for sale (up to four utilities per
  player, each up to its `max_carry`).

## 6. Fog and sight

Fog hides players from everything that looks (MVP_PLAN M6):

* **The renderer:** the cloud's dense puffs, and the cover of a camera
  inside it (§5).
* **Bots:** `bot_can_see` needs `!sv_vision_blocked` from the bot's eye to
  each point it checks; a parted cloud blocks nothing.
* **The radar:** Sunder's spotting (`sunder_run_spotting`) spots no one
  behind fog.
* **The flash:** a burst behind a cloud blinds no one on the other side
  (§4).

## 7. Tests

* `tests/unit/spells/utility_test.cpp`: the definitions (and that later
  utilities are not executable; the Grave Bell's summon is), throw strengths through the cast step,
  bounce with friction, rest, stick, impact, the airburst and the 1.6 s
  fuse, the flash angle and distance table and the whiteout fade, and each
  interaction: fog extinguishes fire (both orders), Thunder parts fog for
  exactly 3 s, a Sunburst inside fog blinds only those inside (and a cloud
  hides a burst outside it), fire breaks wood and not stone, the pool's
  damage and Burn (regression: `kStatusBurn` is 0).
* `tests/unit/spells/sunder_world_test.cpp`: buying and selling a utility;
  fog hides a player from the radar.
* `tests/unit/bots/bot_perception_test.cpp`: fog hides an enemy from a bot
  until Thunder parts it. `tests/unit/bots/bot_utility_test.cpp`: the throw
  solver and the utility kinds.
* Replay golden `utility_throws` (`tests/golden/replay/README.md`): the
  four utilities thrown with the bots' solver, with coverage checks that
  the fire burns a player, fog puts it out, Thunder parts the fog and the
  Sunburst blinds a watcher. Replay golden `minions`: the Grave Bell's
  Skeletons ([minions.md](minions.md)).

## 8. Known limits

* A field is a sphere (fog) or a disc (fire) of fixed size: it does not
  flow around walls or through doors; fog through a thin wall blocks the
  sight lines that cross it on both sides.
* The fog's look is a placeholder particle cloud (M7 replaces the art);
  the server's 48 u rule and the client's cover decide what is hidden.
* `afterimage` and `muffle` (Sunburst), `parted_by`/`parted_time` (fog),
  the Rime field's `loud_footsteps` and the Scrying Eye runtime come later.
* Only players set off a Snare Glyph or take a field's effects (not
  Skeletons or dummies).
