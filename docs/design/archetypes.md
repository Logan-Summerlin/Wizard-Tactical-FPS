# Archetypes

| | |
|---|---|
| **Status** | Phase 0 paper design, v1 (2026-12-14). Wizard and Warlock implemented in MVP M8 (§9); the rest in Phase 4 |
| **Owners** | Game designer (systems and balance); gameplay engineers implement; VFX and sound give each signature its kit |
| **Inputs** | [PROJECT_PLAN §9.5](../PROJECT_PLAN.md#95-archetypes), §9.6–9.11, §10.3 (primitives), §23 #2 |
| **Decision** | Hybrid archetypes with the `mp_archetypes 0` Classic rule set: **decided** ([open-decisions.md](open-decisions.md) D-2) |
| **Related** | [spell-list-v1.md](spell-list-v1.md), [ttk-tables.md](ttk-tables.md), [sunder-rules.md](sunder-rules.md), [modes.md](modes.md) |

An archetype is a light layer on top of the shared arsenal: **one passive and
one free signature spell with one charge per round**. Everything else a player
uses is bought from the same shop. Archetypes add identity and a little
utility; they must never decide a duel on their own.

## 1. Common rules

* **Selection:** chosen during warmup, locked at match start, changeable at
  halftime and at the start of each overtime. A player who has not chosen gets a
  random archetype that respects the team limit.
* **Limit:** at most `mp_archetype_limit` (2) players per team share an
  archetype. Picks are first come, first served; the picker shows counts.
* **Both factions** can play every archetype. The faction model carries the
  archetype's accessories; silhouettes read **team first, archetype second**
  (§9.4).
* **Signature charge:** one per round, restored at every FreezeTime; unused
  charges do not stack. It cannot be bought, dropped or picked up. It is
  usable during Live and RiftPlanted only, never during FreezeTime or RoundEnd.
  Default bind: `+signature` on `Q`.
* **Kill reward** for signature and minion kills: 300 (§9.12).
* **School and readability:** each signature uses its school's fixed colour
  (§9.14) and a unique cast sound with near and far layers.
* **Classic rule set** (`mp_archetypes 0`): no passives, no signatures, everyone
  carries the Dagger, every price and carry limit is the default one, and the
  archetype picker is hidden. Each archetype's section below lists exactly
  what changes.

### Summary

| Archetype | School | Signature (free, 1 per round) | Passive | Role |
|---|---|---|---|---|
| Wizard | Arcane (violet) | Arcane Barrier: 256 × 128 × 16 wall, 600 HP, 10 s | Studious: recharge −15% | Area denial, site control |
| Warlock | Death (green) curse | Hex Mark: Marked 4 s, +10% damage, refund on kill | Soul Siphon: +15 HP on kill | Aggression, picks |
| Mage | Storm / elemental (blue-white flash) | Blink: 320 u in 0.2 s | Attunement: 5 utility slots | Entry, mobility |
| Necromancer | Death (green) | Raise Thrall (corpse) or a Skeleton | Grave Pact: minions +50% lifetime, Grave Bell 350 | Pressure, information |
| Knight | Martial (the spectral shield is Arcane violet) | Bulwark: 6 s frontal shield, Shield Bash | Plate Training: Wards −40%, Arming Sword | Anchor, entry cover |
| Archer | Martial (the Hawk is a physical familiar, natural colours) | Hawk Familiar: 5 s recon flight | Light Step: walk 0.60×, quieter landings, bows draw 15% faster | Recon, flanks |

## 2. Wizard

**Fantasy.** A scholar of arcane and divination magic. Wins rounds by shaping
the battlefield rather than by aim alone.

**Signature: Arcane Barrier**

| Property | Value |
|---|---|
| Placement | Hold to show a ghost preview; release to cast. The wall is centred on the floor point under the crosshair, up to **900 u** away (trace from the eye), its long axis perpendicular to the caster's view yaw. |
| Size | 256 wide × 128 tall × 16 thick |
| Rise time | 0.75 s from the floor, shimmering; it blocks from the first tick at its current height |
| Health | 600; all damage applies at face value (no ward, no hit groups); bolts never penetrate it |
| Duration | 10 s, then it dissolves over 0.5 s |
| Blocks | Movement, spells (hitscan, projectiles, beams, cones) and vision; counts as an occluder for network relevancy (§8.8) |
| Refused when | The floor is not walkable (normal z < 0.7), there is not 128 u of headroom, or the wall would intersect a player, a minion, the Rift Seed or the planted Rift's use cylinder ([sunder-rules.md §4.6](sunder-rules.md#46-the-planted-rift)). A refused cast keeps the charge. |
| Top surface | Not walkable: players cannot stand on top of a Barrier, so it never creates boost spots |

**Passive: Studious.** Recharge (reload) time −15%: Stormcaller 2.5 → 2.125 s,
wands 2.2 → 1.87 s, Arcane Darts 2.4 → 2.04 s; per-charge refills (Censer,
Gale) are 15% faster. Heat (Chain Lightning) and draw times are not affected.

**Counterplay.** The 0.75 s rise and its sound announce it; it is only 256 u
wide, so most sites have a way around; 600 HP falls to a focused team in under
2 s (17 Stormcaller bolts, 6 Void Lance shots, or a Thunder Rune plus a few
bolts); waiting 10 s is always an option for the side with time.

**Tuning levers.** Width, height, health, duration, rise time, maximum range,
whether allied spells pass through it.

**Risks.** A full block of a 128–256 u corridor is a 10 s lockout: watch
post-plant stalling in playtests (the Rift use-cylinder rule prevents the worst
case). Studious makes the Wizard the best Void Lance and Stormcaller holder;
acceptable at −15%, do not raise it.

**Classic rule set.** No Barrier; normal recharge times.

**Primitives.** `Barrier` (box, health, rise time, duration) plus cosmetic
`fx`, `sound`, `dlight`.

## 3. Warlock

**Fantasy.** A pact caster of hexes and hellfire who hunts one target at a time.

**Signature: Hex Mark**

| Property | Value |
|---|---|
| Delivery | Curse bolt projectile, **3,000 u/s**, radius 4 u, no gravity, 1 s lifetime (3,000 u); deals no damage |
| Effect | The first enemy player hit is **Marked for 4 s**: visible to the Warlock's whole team through walls (the server sends the target to that team regardless of PVS) and takes **+10% damage** from every source |
| Victim feedback | A "Marked" HUD indicator and a faint tether that points toward where the bolt was fired from, for the Mark's duration |
| Refund | If a Marked enemy dies while Marked (killed by anyone on the Warlock's team), the Warlock regains one charge. At most 2 charges can be held. |
| Blocked by | World, Arcane Barrier, Bulwark (frontal), minions (the bolt is absorbed). Fog does not stop the bolt |

**Passive: Soul Siphon.** +15 health on every kill credited to the Warlock,
never above 100.

**Counterplay.** The bolt is a visible projectile: 0.5 s to cross 1,500 u, so
moving targets at range can dodge it. A Marked player knows it and knows roughly
where the Warlock is. Breaking contact for 4 s ends the threat. Minions and
Barriers absorb Marks.

**Tuning levers.** Bolt speed and lifetime, Mark duration, damage bonus,
refund rule and charge cap, Soul Siphon amount.

**Risks.** +10% damage moves real breakpoints ([ttk-tables.md §7](ttk-tables.md#7-marked-targets-10-damage-taken)):
a Marked target dies to **3 Lancet body bolts instead of 4** (0.18 s instead of
0.27 s), to one Lancet headshot **through a Hood**, and to 7 instead of 8 Hex
Wand bolts through a Ward. A refund chain (Mark, kill, Mark again) plus Soul
Siphon can snowball a clutch. Levers in order: Mark duration (4 → 3 s), then
the damage bonus (at 8% the Lancet no longer one-shots a hooded head; its
3-bolt body kill exists for any bonus above 1%), then the refund.

**Classic rule set.** No Hex Mark, no healing on kills (there is then no
healing at all in the game).

**Primitives.** `Projectile` → `ApplyStatus(marked, 4 s)` → `Reveal` (team,
through walls, for the status duration); the refund is an `on_kill_of_marked`
hook on the status.

## 4. Mage

**Fantasy.** Raw elemental power and speed: the entry caster.

**Signature: Blink**

| Property | Value |
|---|---|
| Cast | 0.2 s (13 ticks) from the key press to the teleport. During it the Mage cannot cast, and a flash and crack play at the origin. |
| Destination | Computed at the teleport tick: the player hull is swept along the view direction with pitch clamped to ±30°, up to **320 u**, stopping 1 u short of the first obstruction (world, Barrier, closed door, player or minion). Then the hull drops to the floor below if it is within 64 u, otherwise the Mage keeps falling normally. |
| Refused when | The sweep reaches less than 32 u, or the destination is inside a hazard (`trigger_hurt`, lava, slime) or a `trigger_seed_reset` volume. A refused Blink keeps the charge. |
| Momentum | Horizontal velocity × 0.5 is kept; vertical velocity is reset to 0 |
| Signals | A loud crack (audible 2,500 u) and a flash with a dynamic light at **both** ends; the teleport bit disables interpolation for that update (§8.6) |
| Arrival | For 0.3 s after arriving, the Mage uses the "run" spread and the first-cast accuracy timer restarts, so Blink-peeks are not instant perfect shots |

**Passive: Attunement.** Carries 5 utility items instead of 4 (per-item
maximums still apply).

**Counterplay.** The crack and flash at both ends reveal the destination
0.2 s in advance to anyone who hears or sees the start; the arrival spread
penalty gives the defender the first accurate shot; Barriers and doors stop it.

**Tuning levers.** Distance, cast time, momentum kept, pitch clamp, arrival
penalty, sound radius.

**Risks.** Blinking 320 u is about 1.3 s of running: fast site entries and
fast plants. Vertical exploits onto roofs are prevented by the pitch clamp and
the ≥ 64 u ledge rule; maps must still be tested with Blink
(`trigger_seed_reset` does not stop a Mage, so roofs need player clip).
Attunement plus five utility makes Mages the best executors; watch utility
spend per round.

**Classic rule set.** No Blink; 4 utility slots.

**Primitives.** `Blink` (distance, safe-destination traces, momentum kept).

## 5. Necromancer

**Fantasy.** Death magic and minions: pressure and information, not a damage
engine (§9.11).

**Signature: Raise Thrall**

| Property | Value |
|---|---|
| Targeting | Aim at a corpse (any player corpse of either team) within **600 u** with line of sight; a 10° aim cone helps. Hold-to-preview highlights the corpse. |
| Rise | 0.8 s rising animation with a loud groan, then the Thrall acts |
| Thrall | 150 HP, 260 u/s, 35 damage per swing (0.4 s wind-up), hunts the **nearest visible enemy** for 15 s (22.5 s with Grave Pact). Undead tint over the corpse's model. |
| No corpse in range | Raises **one Skeleton** at the Necromancer's feet (60 HP, 230 u/s, 20 damage per swing) that advances along the view direction for up to 1,500 u, then guards (Grave Bell behaviour), lasting 20 s (30 s with Grave Pact) |
| Corpse | Consumed; a corpse can be raised once |
| Caps | 1 Thrall and 4 Skeletons per team; the oldest collapses when a cap is exceeded; 10 minions alive at most across both teams (§11.1) |
| Rules | Minions die to any headshot, never plant, Seal or pick up items, and **do** cancel plant and Seal channels by dealing damage ([sunder-rules.md §4.5](sunder-rules.md#45-planting)). They collapse when the round ends. |

**Passive: Grave Pact.** The Necromancer's minions last 50% longer; Grave Bell
costs 350 instead of 500.

**Counterplay.** Any headshot kills a minion; minions are loud and slow to
swing (0.4 s wind-up, so backpedalling works); Fog blinds them and Barriers
stop them; raising needs line of sight to a corpse, which exposes the
Necromancer. Killing a minion pays 50 gold.

**Tuning levers.** Thrall health, speed, damage and lifetime; raise range and
time; Grave Pact percentage and Grave Bell discount; caps.

**Risks.** Minions cancelling Seals is very strong post-plant: a Thrall sent at
a sealer resets them to the checkpoint. Watch it in Phase 3–4 playtests
together with `mp_channel_interrupt_on_damage`. With Grave Pact the Thrall
outlives a 10 s Seal. Undead tint must stay distinct from both team colours and
from the colourblind palettes. Minion AI costs server time (≤ 0.3 ms per tick at
the cap, §11.1).

**Classic rule set.** No Raise Thrall; Grave Bell costs 500; minions last their
default time.

**Primitives.** `Summon(thrall, target = corpse)` with a fallback
`Summon(skeleton)`; minion behaviour is the §11.1 state machine.

## 6. Knight

**Fantasy.** A martial order knight: the blade and the shield, a little magic.

**Signature: Bulwark**

| Property | Value |
|---|---|
| Resource | Up to **6 s** of shield time per round, drained only while raised; it does not refill during the round. Raising takes 0.25 s; each raise lasts at least 0.5 s |
| Frontal arc | Incoming hits within ±60° of the Knight's view yaw (and −45° to +60° in pitch) |
| Blocks | 100% of frontal projectiles (bolts, darts, shards, arrows, Fireball direct hits) and melee; 70% of frontal hitscan, beam ticks and cone pellets (30% passes). Area damage (splash, fields, explosions) is not blocked |
| While raised | Movement 140 u/s, no casting, no planting or Sealing, no item switch |
| Shield Bash | Alt-fire while raised: 20 damage and a 300 u/s knockback within 64 u, every 0.8 s; it cancels enemy channels (damage and displacement) |

**Passive: Plate Training.** Ward 390, Ward + Hood 600, Hood upgrade 210 (−40%);
carries the **Arming Sword** (slash 40, overhead 100, backstab ×2, 240 u/s)
instead of the Dagger.

**Counterplay.** Flank it: sides and back are open. Area damage ignores it.
Sunburst still blinds. Hitscan still deals 30%, and the Knight cannot shoot
back while shielding. 6 s per round runs out quickly.

**Tuning levers.** Shield time, frontal arc, block percentages, speed while
raised, Bash damage and knockback, ward discount.

**Risks.** A shield in front of a teammate is mobile cover; watch "shield
trains" at chokes. At 140 u/s the Bulwark hits the low-speed friction trap
unless the pmove fix is adopted
([movement-metrics.md §2.1](movement-metrics.md#21-low-speed-friction-trap-blocking-bug-in-the-plans-constants)).
Plate Training saves 400 gold on every full buy, which adds up to one extra
utility item per round.

**Classic rule set.** No Bulwark; Dagger instead of the Arming Sword; normal
ward prices.

**Primitives.** Needs one addition to §10.3: a **`Guard` status** (frontal arc,
block fraction per delivery class, movement override, no-cast flag) applied
while the shield is raised and evaluated in the damage pipeline before
`ApplyDamage`. Shield Bash is melee damage plus `Impulse`.

## 7. Archer

**Fantasy.** A ranger and scout: sees first, moves quietly, draws fast.

**Signature: Hawk Familiar**

| Property | Value |
|---|---|
| Control | The Archer pilots a hawk for up to **5 s**: free 3D flight at **600 u/s**, small 16 × 16 × 16 hull, no gravity. It is blocked by the world, player clip, Barriers and doors |
| Health | 20 (any single bolt kills it) |
| Spotting | Enemies in the hawk's line of sight are spotted on the team radar (server-computed, like normal spotting) while seen and for 1 s after |
| Dive | Attack while piloting: the hawk dives at the enemy nearest the crosshair (5° cone). On contact that enemy is **Revealed for 2 s** (outline and radar for the Archer's team) and the flight ends |
| The Archer's body | Stands still and cannot move or cast while piloting. Taking any damage ends the flight immediately |
| Ends | After 5 s, when the hawk dies, after a dive, when the Archer presses the key again, or when the body is hit |
| Signals | A screech when launched and when diving (audible 2,000 u); the hawk is visible and lit by the light grid like any model |
| Network | While piloting, the Archer receives the entities in the PVS of the hawk's position (§8.8) |

**Passive: Light Step.** Walks at 0.60× instead of 0.52× (still silent),
landing sounds play at 60% volume, and bows draw 15% faster (Longbow full draw
0.55 → 0.47 s).

**Counterplay.** The screech gives it away; one bolt kills it; Fog blinds it;
the Archer's body is a free target for up to 5 s; spotted positions are a
snapshot, so moving after being seen breaks the information.

**Tuning levers.** Flight time, speed, health, spot linger, dive Reveal time,
walk scale, draw bonus.

**Risks.** Recon every round is strong information (pillar 2); keep the flight
short. Light Step makes the Archer the fastest silent mover (150 u/s with the
Dagger): watch silent flank timings on maps. Walking at 0.60× stays in the
walk spread state; it never counts as accurate-speed movement. Hawk flight must not
reveal out-of-bounds areas: maps need player clip over every place a hawk can
fly but a player cannot go.

**Classic rule set.** No Hawk; walk 0.52×; normal landing sounds and draw times.

**Primitives.** `Familiar` (controlled entity, speed, duration, vision sharing)
plus `Reveal` for the dive.

## 8. Data definition

Archetypes and signatures are GDF definitions in
[`content/defs/archetypes.gdf`](../../content/defs/archetypes.gdf),
hot-reloadable like items (§10.2). Passives are a fixed set of modifiers that
the server applies to the player; no passive needs custom code beyond the
modifier list. Excerpt (the file is the source of truth):

```text
archetype wizard {
    display_name    "Wizard"
    school          arcane
    melee           dagger
    signature       arcane_barrier
    passive {
        name                "Studious"
        recharge_time_mult  0.85
    }
}

signature arcane_barrier {
    display_name    "Arcane Barrier"
    delivery        barrier
    charges         1
    kill_reward     300
    range           900
    size            256 128 16
    rise_time       0.75
    health          600
    duration        10
    blocks          [ movement spells vision ]
}
```

| Passive modifier | Archetype | Effect |
|---|---|---|
| `recharge_time_mult 0.85` | Wizard | Recharge −15% |
| `heal_on_kill 15`, `heal_max_health 100` | Warlock | Soul Siphon |
| `utility_slots 5` | Mage | Attunement |
| `minion_lifetime_mult 1.5`, `grave_bell_cost 350` | Necromancer | Grave Pact |
| `ward_cost_mult 0.6`, `ward_hood_cost_mult 0.6`, `melee arming_sword` | Knight | Plate Training (the Hood upgrade follows the same multiplier: 210) |
| `walk_scale 0.60`, `landing_volume_mult 0.6`, `bow_draw_time_mult 0.85` | Archer | Light Step |

Rules in this document that the data file does not express yet (to add when
the signatures are implemented): the Barrier's placement refusals and
non-walkable top, Blink's pitch clamp and arrival spread penalty, the Hex Mark
victim tether, the Hawk's damage-ends-flight rule, and the Bulwark's frontal
arc (the `Guard` status of [spell-list-v1.md §9](spell-list-v1.md#9-gaps-found-while-mapping-items-to-primitives)).

## 9. Implementation (MVP M8)

The Wizard and the Warlock are playable; the other four archetypes stay
paper designs (their keys parse and are ignored). The rules above hold
except where this section says otherwise. As in the item and spell
definitions, an `archetype` or `signature` block whose name is missing or
longer than 31 characters is ignored with a warning.

| Part | Code |
|---|---|
| Definitions (archetypes, signatures, passives), the Barrier's placement geometry | `game/shared/archetypes.{h,cpp}`, `content/defs/archetypes.gdf` |
| The `archetypes` GameSystem: picks, passives, the Barrier, the Hex Mark | `game/server/sv_archetypes.{h,cpp}`, the shared barrier code `game/server/sv_barrier.{h,cpp}` |
| Rules and cvars (`mp_archetypes`, `mp_archetype_limit`) | `game/shared/game_rules.{h,cpp}`, `game/server/sv_mode.cpp` |
| Barriers and Marks in damage, traces, sight and relevancy | `game/server/gw_damage.cpp`, `gw_players.cpp`, `sv_combat.cpp`, `sv_thrown.cpp`, `sv_net.cpp` |
| HUD, the pick, the Barrier and its ghost, Marked enemies | `game/client/cl_hud_archetype.cpp`, `cl_view.cpp`, `cl_radar.cpp`, `cl_menu.cpp` |
| Bots | `game/server/bot_signature.{h,cpp}` ([bots.md §9](bots.md#9-archetypes-and-signatures-m8)) |

**Rules and cvars.** `GameRules::archetypes` and `archetype_limit` (1–5),
set from `mp_archetypes` and `mp_archetype_limit`. The cvar defaults to
**0** in code, so scripted runs, demos and tests are Classic unless they
ask; the shipped `server.cfg` and the offline menu (`ui_offline_archetypes`,
on by default) turn archetypes on. With them off the system does nothing,
and the world's state hash and state dumps leave the archetype fields out,
so Classic recordings are unchanged.

**Picks.** The recorded player action `archetype <wizard|warlock|auto>`
(the console command of the same name; `auto` is a random pick), accepted
during warmup, the countdown, halftime, an overtime intro and the freeze
time of a half's first round (in a sandbox world, always); else refused
with a signature event the HUD shows. A player who spawns without an
archetype gets a random one the team's limit allows (seeded stream); with a
limit of 2 and two playable archetypes, a team's fifth player plays the
Classic loadout. The client's choice is `cl_archetype` (auto, wizard,
warlock: the Play Offline menu's "Your archetype"), sent once per game
state. There is no picker panel with counts yet: the menu row, the console
command and the HUD's slot are the interface.

**Signature input.** The signature is `kButtonSpell`, bound to `+spell` on
`Q` (not a new `+signature` command: the button already existed). One
charge per round, restored at every spawn, never stacked; cast during Live
and RiftPlanted, and in warmup (practice); refused, keeping the charge,
without a charge, in another phase, while planting or Sealing, or for a
Barrier the placement refuses. Every cast, refusal and refund is a spell
event of kind `kSpellEvSignature` (`effect_events.h`).

**Arcane Barrier.** Held, the key shows a ghost where the release would
put it (the client runs the same `barrier_placement` on its own collision
world); released, the server places it (`sv_barrier_placement`): the floor
point under the view, up to 900 u (a view at a wall drops from 8 u in front
of it), with 128 u of headroom, a walkable floor and no overlap with a
living player or minion, the Rift Seed (16 u) or the planted Rift (64 u).
**Difference:** the wall's long axis snaps to the world axis nearest to
perpendicular of the view (an axis-aligned box: collision, hit boxes and
prediction need no rotated boxes). It is an entity `arcane_barrier`
(`EntityType::Barrier`, `BarrierComponent`) that rises over 0.75 s, blocks
movement (a box in pmove and in client prediction), shots (traces stop at
it, hitscan never penetrates it) and sight (bots, minions, Hex Mark lines),
takes damage at face value and breaks at 0, stands 10 s and sinks over
0.5 s, always relevant to every client.

Since arsenal v2 stage B the barrier code is shared (`game/server/sv_barrier.{h,cpp}`:
`sv_barrier_placement`, `sv_barrier_spawn`, `sv_barrier_down`,
`sv_barriers_run`, run by this system's `on_tick_begin`): item casts with
`delivery barrier` (the Frostshard Staff's Ice Wall, the Stone Bulwark;
[spells.md](spells.md) §5.4.1) raise walls through the same rules with their
own size, health, `weak_to` and `walkable`. The Wizard's Barrier is
unchanged (it can be stood on; its `BarrierComponent` keeps `item` 0, and
the world hash covers the new fields only when `item` is set; the
`signatures` replay golden shows the same barrier states).

**Hex Mark.** A bolt (a projectile flagged `kProjectileSignature`) swept
each tick through characters and the world: the first enemy player hit is
Marked for 4 s (`kStatusMarked`, `marked_damage_mult` 1.10 applied in
`apply_damage`, `marked_by`); a minion or a Barrier absorbs it. While
Marked, the entity carries the mode bit of the marking team
(`kMbMarkedByCovenant` / `kMbMarkedByWardens`), is relevant to that team's
clients whatever the PVS, and their clients draw it through walls in the
Marked tint (radar: a dot); the victim's HUD shows the warning and a tether
toward the cast. A Marked player killed by the Warlock's team refunds one
charge (at most 2).

**Passives.** Studious scales recharge and per-charge refill times by 0.85
(`SpellCaster::recharge_scale`); Soul Siphon heals 15 per kill, never above
100.

**Config string.** `kCsArchetypes`: per player slot one character for the
archetype and one for the charges (HUD, scoreboard, the client's own
Studious prediction); empty with archetypes off.

**Tests.** `tests/unit/spells/archetype_test.cpp` (definitions and the
built-in copy, the Classic rule set and the limit, charges per life,
Studious and Soul Siphon, the Barrier's rise, blocking, breaking, duration
and refusals, the Hex Mark's Mark, bonus, mode bits, refund, lapse and
absorption); the replay scenario `signatures`
([tests/golden/replay/README.md](../../tests/golden/replay/README.md));
`tests/unit/bots/bot_signature_test.cpp`; the offline menu rows
(`tests/client/game/cl_menu_test.cpp`).

