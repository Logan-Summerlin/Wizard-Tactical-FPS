# Arsenal v2: spell kits (pre-alpha)

| | |
|---|---|
| **Status** | Specification, v1 (2026-12-20). Decision D-39 of [PREALPHA_PLAN.md](../PREALPHA_PLAN.md) §9. Stage A (§2.1–2.7, 2.12) and stage B (§2.8–2.11, §3.3, §5) built 2026-12-21 ([spells.md](spells.md) §5.4, §5.4.1); the bots (§6) follow |
| **Owners** | Game designer (numbers); gameplay engineers (primitives); bots, effects and sound follow |
| **Inputs** | The lead's brief (no reskin of another shooter's weapons; fireballs, ice, lightning, a real flame stream; healing, walls, traps, denial of movement; skill-based movement; the MVP's balanced stop-then-cast aiming carried over, the hop cap at 1.20), the playtest decisions D-34, D-35, D-37 ([open-decisions.md](open-decisions.md)), [spells.md](spells.md), [utilities.md](utilities.md), [archetypes.md](archetypes.md) |
| **Replaces** | The item table of [MVP_PLAN.md](../MVP_PLAN.md) §4.1 and §4.2; [spell-list-v1.md](spell-list-v1.md) stays as the record of the first arsenal |

All numbers are starting values. The source of truth once implemented is
`content/defs/items.gdf` with `tools/design/arsenal.csv`; the generated
[ttk-tables.md](ttk-tables.md) and [economy.md](economy.md) follow them, and
bot matches tune them ([bots.md](bots.md) §8).

## 1. Rules of the design

1. **A focus is a spell kit.** An item has a primary spell and, for most
   foci, an alternate spell with a different mechanic on the alt button. A
   focus with a zoom keeps the zoom as its alternate.
2. **Press to cast** (D-35): one cast per press, flat damage, nothing is
   charged or drawn. **Channelled spells are the one exception:** a stream
   or an arc lasts while the button is held and spends fuel.
3. **Stop, then cast.** The aiming system is the MVP's, which the lead
   balanced in the playtests (D-35, D-37): spread by movement state, the
   first-cast rule, Arcane Drift and view kick. It is not changed. A cast
   that exists in the MVP keeps its accuracy values; a new cast takes the
   values of the closest MVP item (2.13). There is no accuracy on the
   move: this is a tactical shooter, not an arena shooter.
4. **Every spell has an answer:** a projectile is dodged, a stream is
   outranged, a wall is broken, melted or walked round, a field is put out
   or waited out, a trap is seen and blasted.
5. **Rules by tag, not by name** ([utilities.md](utilities.md) §1): no code
   names an item.
6. **No new resource type.** Fuel is the `per_charge` resource with many
   small charges. The `heat` resource stays parsed and unused.

## 2. New primitives

Where they live: definitions in `game/shared/spell_defs.{h,cpp}`, the cast
step in `game/shared/spell_cast.cpp`, execution in
`game/server/sv_combat.cpp` and `sv_thrown.cpp`, barriers in
`game/server/sv_archetypes.cpp` (to be shared), statuses in
`game/shared/status.{h,cpp}`, the schema in `content/defs/defschema.gdf`.
Each primitive gets unit tests in `tests/unit/spells/` and a replay
scenario where it changes the simulation.

### 2.1 Channel (`channel true`)

A channelled cast is an `automatic` cast with a short `interval` (1/16 s)
that spends `charges_used` fuel per tick, flagged `channel true`:

* While the caster cast a channel tick within the last two intervals, the
  server sets the effect bit `kEfSpellChanneling` on the player. Clients
  draw the cast's `channel_fx` from the focus along the view and play its
  `loop_sound` while the bit is set.
* The server sends one `ChannelStart` spell event at the first tick and one
  `ChannelStop` when the channel ends (button released, fuel empty, item
  switched, death); it sends no Cast event per tick. Hits still send their
  Impact events.
* The first tick of a channel needs a new press; fuel that runs out ends
  the channel until the button is pressed again with fuel in the item.
* The per-charge refill (`recharge_start`, `recharge_time`) is the fuel
  coming back; casting interrupts it, as for every `per_charge` item.

### 2.2 Stream delivery (`delivery stream`)

A flame jet. Each tick, every living character other than the caster whose
hit boxes lie within `range` of the eye and inside `cone_angle` of the aim,
with a clear line from the eye to one of three points of it (head, chest,
feet), takes `damage` once (area damage: no hit group). Damage falls
linearly from `damage` at the eye to `damage × falloff` at `range`.
`on_hit` statuses apply. A stream breaks the `breaks` materials within its
range (wood). Lag compensation rewinds as for a hitscan cast.

### 2.3 Beam delivery (`delivery beam`)

A hitscan ray of length `range` with no spread and no penetration, cast as
a channel. Hit groups apply (`headshot_mult`). With `chain` it arcs on
(2.4).

### 2.4 Chain (`chain { count 1  radius 220  damage_mult 0.5 }`)

On a hitscan or beam hit on a character, the bolt jumps up to `count` times
to the nearest other living character that is not the caster or a target
already hit, is not on the caster's team, lies within `radius` of the last
target's chest and has a clear line to it. Each jump deals the previous
damage × `damage_mult` with no hit group, applies the `on_hit` statuses and
sends a Tracer event from the last target to the next one.

### 2.5 Aura (`aura { radius 150  damage 8  interval 0.25 }`)

A projectile with an aura hurts while it flies: every `interval` seconds
each enemy character within `radius` of it with a clear line takes `damage`
(area damage, the cast's `ward_pen`) and the `on_hit` statuses, and a
Tracer event draws the arc. With `pass_through true` a character does not
stop the projectile; the world does. The aura never hurts the caster's
team (friendly fire off for auras, so Ball Lightning can lead a push).

### 2.6 Ricochet (`bounces 2  bounce_mult 0.8`)

A projectile with bounces reflects off the world (velocity mirrored about
the surface normal, relaunched from the hit point on the next tick) up to
`bounces` times; each bounce multiplies its damage by `bounce_mult` and
sends a small impact effect. It stops at the first character.

### 2.7 Field on impact

A projectile cast may carry a `field { ... }` block (as a thrown item
does): where it hits, the field appears. Used by the Flame Carpet.

### 2.8 Field effects

`FieldDef` gains:

| Key | Effect |
|---|---|
| `heal <hp per second>` | Every 16 ticks, each living member of the owner's team inside (the owner too) regains `heal × 0.25` health, up to 100. Enemies get nothing. A healed character's Burn ends |
| `slow true` | Characters inside (both teams) have the Rime status (speed × 0.55) refreshed for 0.5 s every field tick |
| `no_jump true` | Characters inside have the new **Grounded** status refreshed the same way: the jump button does nothing (`PmoveInput::no_jump`; predicted from the replicated status) |

New field tags: `holy` (the Sanctuary). The Rime field's tag is `frost`
and it `extinguishes [ fire ]`, as written in `items.gdf` since the MVP.

### 2.9 Proximity fuse (`fuse proximity`)

A thrown item with `fuse proximity` (the Snare Glyph) comes to rest or
sticks, arms `arm_time` seconds later, and goes off when a living enemy of
the thrower's team comes within `trigger_radius` of it with a clear line.
It lasts `lifetime` seconds, or until the round ends. While armed it shows
its `rest_fx` (a faint glyph: seen by anyone who looks). Any blast or
splash that reaches it destroys it (a Fizzle event). A team has at most 3
armed glyphs; the oldest fizzles.

`on_blast [ status rime 2.5  status grounded 2.5 ]`: statuses a thrown
item's blast applies to every character it damages.

### 2.10 Barrier delivery (`delivery barrier`)

The Wizard's Arcane Barrier code becomes a shared primitive that an item
cast can use: `barrier { width 192  height 112  thickness 16  health 250
duration 6  rise_time 0.5  range 600  walkable false  weak_to fire 2.0 }`.
Placement and refusal rules are the Barrier's ([archetypes.md](archetypes.md)
§2): the floor point under the crosshair up to `range`, long axis across
the caster's view, refused (charges kept) on a slope, without headroom, or
inside a character or the Rift. `weak_to <school> <multiplier>` scales the
damage a school deals to it. A `walkable true` barrier (the Bulwark) can be
stood on. A player has at most one barrier of an item at a time; a new one
dissolves the old.

### 2.11 Leap delivery (`delivery leap`)

`self_impulse <u/s>`: the cast adds that speed to the caster, opposite to
the aim direction, and takes the caster off the ground. Aim at the floor to
rise, behind you to dash forward. No damage. Fall damage applies as for a
fireball jump (D-26).

### 2.12 Chill deepens

A Chill applied to a character that is already Chilled also applies Rime
for 1 s (`kChillDeepenSeconds`). One shard slows by 20%; shards in a row
slow by 45%.

### 2.13 Accuracy of the new casts

The spread table by movement state and the first-cast rule apply to every
delivery that aims (hitscan, projectile, beam), from the same seeded
stream. The new casts take their values from the closest MVP item:

| Cast | Values | Taken from |
|---|---|---|
| Prism Bolt | `spread { stand 0.45 crouch 0.35 walk 1.40 run 3.50 air 10.0 }`, `first_cast { idle_time 0.2 spread 0.20 }` | Hex Wand |
| Arcane Orb | `spread { stand 0.28 crouch 0.18 walk 1.00 run 5.5 air 13.0 }`, `first_cast { idle_time 0.2 spread 0.0 }` | Arcane Lancet |
| Arc Lightning | `spread { stand 0.30 crouch 0.20 walk 1.10 run 5.0 air 12.0 }` per tick, `first_cast { idle_time 0.2 spread 0.0 }`: a moving caster's arc sprays | Stormcaller Staff, without its drift |
| Hellfire Stream, Flame Carpet, Cinder Bomb, Ball Lightning | no table | Hellfire Censer (a cone) and Fireball Staff, which have none in the MVP |

The spread golden (`tests/golden/spells/spread_drift.golden`) changes only
for new items.

## 3. Items

Health 100, ward 100 ([ttk-tables.md](ttk-tables.md) §1). C = Covenant only,
W = Wardens only. Speeds in u/s, ranges and radii in units, times in
seconds. "As is" = the item's values in `items.gdf` at the MVP.

### 3.1 Sidearms

| Item | Side | Cost | Primary | Alternate |
|---|---|---:|---|---|
| Dagger | both | 0 | slash, as is | stab, as is |
| Hex Wand | C | 0 | Hex Bolt: ray, as is | none |
| Warden Wand | W | 0 | Radiant Dart: ray, as is | none |
| Prism Wand (new; viewmodel `v_prism_wand`, the baton the Arcane Darts had) | both | 400 | Prism Bolt: projectile 3,600, radius 3, damage 34, head × 2.5, `bounces 2`, `bounce_mult 0.8`, lifetime 2.5, interval 0.5, ward_pen 0.6; 6 charges, reserve 24, recharge 2.4 | none |
| Thunder Rod | both | 700 | Thunderclap: ray, as is, plus `chain { count 1  radius 220  damage_mult 0.5 }` | none |

### 3.2 Foci

| Item | Side | Cost | Primary | Alternate |
|---|---|---:|---|---|
| Frostshard Staff | both | 1,250 | Ice Shards: as is (damage, speed, interval, spread, first cast and drift), with Chill 1.5 s that deepens (2.12) | **Ice Wall:** `barrier { width 192 height 112 thickness 16 health 250 duration 6 rise_time 0.5 range 600 weak_to fire 2.0 }`, 5 charges, interval 1.0 |
| Hellfire Censer | C | 1,300 | **Hellfire Stream:** channel, `delivery stream`, 16 ticks/s, range 420, cone 9°, damage 6 per tick falling to 60% at full range, ward_pen 0.5, Burn 2 s, breaks wood; fuel 80, 1 per tick, refill 20/s after 1.0 s, reserve 160; move speed 230 | **Flame Carpet:** projectile 900 with gravity 0.8, 24 fuel, interval 1.2; where it lands `field { radius 110 duration 4.5 dps 28 tag fire fx fire_pool }` with Burn 2 s |
| Gale Staff | W | 1,300 | Gale Blast: cone, as is, knockback 320 | **Wind Leap:** `delivery leap`, `self_impulse 500`, 2 charges, interval 1.2 |
| Hunter's Longbow | both | 1,700 | arrow, as is | zoom, as is |
| Fireball Staff | both | 2,100 | Fireball, as is | **Cinder Bomb:** projectile 1,000 with gravity 0.7, radius 6, direct 25, splash radius 140 damage 30 knockback 240 (self: damage × 0.45, knockback 300), Burn 2 s, 1 charge, interval 0.9 |
| Chain Lightning Tome | both | 2,400 | **Arc Lightning:** channel, `delivery beam`, 16 ticks/s, range 900, damage 5.5 per tick, head × 1.5, ward_pen 0.8, `chain { count 1 radius 220 damage_mult 0.5 }`; fuel 64, 1 per tick, refill 25/s after 0.8 s, reserve 128; move speed 210 | none |
| Stormcaller Staff | C | 2,700 | Lightning Bolt: ray, as is, plus `chain { count 1 radius 200 damage_mult 0.4 }` | **Ball Lightning:** projectile 650, radius 10, lifetime 3.5, `pass_through true`, `aura { radius 150 damage 8 interval 0.25 }`, ward_pen 0.7; at a wall it bursts (splash radius 120, damage 20); 3 charges, interval 1.5 |
| Arcane Lancet | W | 2,900 | Arcane Lance: ray, as is | **Arcane Orb:** projectile 2,200, radius 4, damage 60, no hit groups, `bounces 3`, `bounce_mult 0.85`, lifetime 3, ward_pen 0.7, 2 charges, interval 0.9 |
| Void Lance | both | 4,750 | as is | zoom, as is |

Side-exclusive pairs (the buy menu and the Spellbook's `side_swap`): Hex
Wand and Warden Wand; Hellfire Censer and Gale Staff; Stormcaller Staff and
Arcane Lancet.

### 3.3 Utilities

| Item | Cost | Carry | What it does |
|---|---:|---:|---|
| Fog Scroll, Sunburst Rune, Dragonfire Flask, Thunder Rune, Grave Bell | as is | as is | as is ([utilities.md](utilities.md)) |
| Rime Rune | 250 | 1 | thrown, sticks, goes off on impact: `field { radius 180 duration 6 slow true no_jump true tag frost fx rime_field }`, extinguishes fire |
| Sanctuary Rune (new) | 350 | 1 | thrown, goes off at rest: `field { radius 150 duration 8 heal 10 tag holy fx sanctuary_field }` |
| Snare Glyph (new) | 300 | 1 | thrown, sticks, `fuse proximity`, `arm_time 1.5`, `trigger_radius 96`, `lifetime 75`; `explosion { radius 150 damage 35 ward_pen 0.6 }`, `on_blast [ status rime 2.5  status grounded 2.5 ]` |
| Stone Bulwark (new) | 300 | 1 | `delivery barrier`: `barrier { width 192 height 40 thickness 24 health 500 duration 25 rise_time 0.4 range 500 walkable true }`; consumed when it rises |

The four-utility carry limit stays. The Scrying Eye stays "not yet".

### 3.4 Statuses

| Status | Effect | New |
|---|---|---|
| Burn, Shock, Blind, Marked, Revealed | as is | |
| Chill | speed × 0.80; deepens to Rime (2.12) | deepening |
| Rime | speed × 0.55 | from fields and glyphs |
| Grounded | cannot jump | yes (the reserved status slot 7) |

## 4. Elemental interactions

| Interaction | Rule (tags and schools) |
|---|---|
| Fog puts out fire; thunder and wind part fog; a Sunburst in fog blinds only those inside; fire breaks wood; storm electrifies water | as is |
| Frost puts out fire | the Rime field `extinguishes [ fire ]` |
| Fire melts ice | a barrier's `weak_to fire 2.0` |
| Sanctuary ends Burn | a `heal` field ends the Burn of those it heals |
| Blasts clear glyphs | a blast or splash that reaches an armed glyph destroys it |

## 5. Movement (D-6 revised)

* `sv_bhop_cap` 1.20 (was 1.15): the lead's number.
* The landing penalty (D-12) is unchanged: every landing slows. Hopping is
  a skill for travelling a route, not a way to fight, and a caster must
  stop to cast accurately (rule 3).
* Wind Leap (2.11) and fireball jumps are the vertical tools; maps place
  optional routes for them ([map-design-principles.md](map-design-principles.md)).

## 6. Bots

Bots buy and use the new arsenal ([bots.md](bots.md)): hold a channel while
the target is in range and close to it for a stream; lead projectiles (as
today); use an alternate cast by simple rules (Ice Wall across the doorway
they retreat through, Flame Carpet and Ball Lightning into a choke where
they saw enemies, Cinder Bomb at a target behind low cover; no Wind Leap);
throw the Rime Rune where they would throw fire, the Sanctuary Rune when
two team-mates near them are hurt and no enemy is in sight, the Snare Glyph
at a site entrance they hold or at the planted Rift, and raise the Bulwark
before planting in the open.

**As built (stage C, 2026-12-21;** [bots.md §10](bots.md#10-the-arsenal-v2-and-the-larger-maps-pre-alpha)**).**
The rules read each cast's definition, never an item's name
(`game/server/bot_arsenal.{h,cpp}`, `bot_utility.{h,cpp}`):

* Buying: the side lists of `defs/bots.gdf` carry every new focus and
  utility; the primary is drawn in turn per slot and round.
* Channels: held while the target is in range, released beyond it; a bot
  closes in to 85% of the range.
* Alternates: the Ice Wall when fighting under fire, hurt or outnumbered,
  between the bot and the enemy (200–360 u from the bot, where the server
  would place it); the Flame Carpet and Ball Lightning where the team saw an
  enemy in the last 3 s, out of sight, 450–1,200 u away; the Cinder Bomb at
  a target whose head is in sight and body behind cover; never Wind Leap.
* The Rime Rune where Dragonfire would go, in turns with it, never onto the
  same spot; the Sanctuary Rune between two teammates below 70 health with
  no enemy in sight or known near for 3 s; the Snare Glyph on a held site's
  entrance (Wardens) or on the planted Rift (Covenant); the Bulwark between
  the plant spot and the Wardens' entry as the carrier comes within 420 u of
  it (Covenant only).
* What lies there: bots move their goal out of their own Rime field, keep
  out of and detour around an armed enemy glyph they see, throw Thunder at
  it, and never jump to get unstuck while Grounded. A wall across their way
  is broken when the held item breaks it within 60% of its time left, else
  walked round when the way round is short, else waited out (never pushed
  against).

Different from the text above: the Ice Wall goes on the line to the enemy
rather than into a doorway (the navmesh names no doorways); the Wardens do
not use the Bulwark (they plant nothing).

## 7. What is not built

Deflecting projectiles with the Gale Blast, piercing rays, Blink, the
Scrying Eye's reveal, heat. Each needs its own primitive and waits for a
playtest that asks for it.

Built differently from the text above (stage B): a player standing on a wall
that is not `walkable` slides off it on the server only (the client predicts
standing and is corrected); only players set off a glyph or take a field's
effects; the walls use two new generated models
(`tools/content_gen/assets/item_barriers.py`: pale ice drawn translucent,
grey stone drawn opaque).
