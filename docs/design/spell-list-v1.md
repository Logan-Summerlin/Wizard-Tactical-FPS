# Spell list v1

| | |
|---|---|
| **Status** | Phase 0 paper design, v1 (2026-12-14) |
| **Owners** | Game designer (systems and balance); VFX/technical artist and sound designer own each item's effect kit |
| **Inputs** | [PROJECT_PLAN §9.8](../PROJECT_PLAN.md#98-the-arsenal) (numbers), §9.6 (damage), §9.7 (resources), §9.9–9.10 (accuracy, penetration, interactions), §9.14 (readability), §10.3 (primitives) |
| **Machine-readable copy** | [`tools/design/arsenal.csv`](../../tools/design/arsenal.csv); the GDF files in `content/defs/` are generated from or checked against it |
| **Related** | [ttk-tables.md](ttk-tables.md), [economy.md](economy.md), [archetypes.md](archetypes.md) |

Every purchasable item and attack in the v1 arsenal, with its numbers, its role,
how to play against it, how it reads on screen, and how it is built from the
§10.3 effect primitives. Numbers are the plan's initial tuning targets; values
the plan does not give are marked *assumed* and listed in
[ttk-tables.md §11](ttk-tables.md#11-assumptions-values-not-given-in-the-plan).

## 1. Conventions

* **Schools and colours** (§9.14, fixed): Fire orange-red, Frost cyan-white,
  Storm electric blue-white, Arcane violet, Death sickly green. Items with no
  school (steel, arrows) use neutral colours. A colourblind palette remaps all
  of them.
* **Cast sounds** carry 2,000–3,000 u with near and far layers; only the Hand
  Crossbow is near-silent. Every cast has a first-person flare, a third-person
  flare, a projectile or tracer, an impact, a dynamic light and a decal (§15.5).
* **Tags** drive the §9.10 interactions through one rule table: `fire`, `frost`,
  `fog`, `blast`, `storm`, `wood_breaker`.
* **Spread** values are in degrees. Only the Stormcaller's full spread table is
  in the plan (§7.6); every other item gets its table during Phase 2–4 tuning in
  the Spell Workbench.
* Penetration power (§9.9): wands 1, Stormcaller and Lancet 2, Thunder Rod 2,
  Void Lance 3; projectiles and cones never penetrate. Material resistance per
  8 u of thickness: glass 0.5, wood 1, thin metal 2, stone 4.

## 2. Melee (free, always carried)

### Dagger

| Slash | Stab | Backstab | Range | Speed | Reward |
|---|---|---|---|---:|---:|
| 25, every 0.4 s | 65, every 1.0 s | slash 90, stab 180 | 48 / 32 u | 250 | 1,500 |

* **Role:** the fastest movement item (250 u/s, 4.0 s per 1,000 u) and an eco-round jackpot. Two stabs or a backstab stab kill.
* **Counterplay:** keep distance; it is loud on a whiff; backstabs need the attacker behind the victim (attack direction within 90° of the victim's facing).
* **Readability:** steel, no school; a bright whoosh. The 1,500 reward is announced in the kill feed with a dagger icon.
* **Primitives:** short-range `Hitscan` (range 48 / 32, an 8 u hull trace, no spread) with a backstab multiplier. *Gap:* §10.3 has no melee primitive; add `hull` and `backstab_mult` parameters to `Hitscan` (preferred) or a `Melee` primitive. Ward penetration *assumed* 85%.

### Arming Sword (Knight)

| Slash | Overhead | Backstab | Range | Speed | Reward |
|---|---|---|---|---:|---:|
| 40, every 0.55 s | 100, every 1.1 s, visibly telegraphed | ×2 | 64 u | 240 | 1,500 |

* **Role:** the Knight's melee; an overhead one-shots an unwarded player.
* **Counterplay:** the overhead wind-up is the tell: step back or shoot during it.
* **Readability:** a long glint on the overhead wind-up (§9.14 telegraph rule).
* **Primitives:** same melee `Hitscan` as the Dagger, range 64.

## 3. Wands (secondary slot)

| Item | Side | Cost | Damage | Head | Ward pen | Interval | Charges / reserve | Recharge | Speed | Reward |
|---|---|---:|---:|---|---:|---|---|---|---:|---:|
| Hex Wand | Covenant | 0 | 28 | ×4 | 47% | 0.15 s | 20 / 120 | 2.2 s | 240 | 300 |
| Warden Wand | Wardens | 0 | 35 | ×4 | 50% | 0.17 s | 12 / 24 | 2.2 s | 240 | 300 |
| Arcane Darts | Both | 300 | 3 × 20 | ×3 | 60% | 0.5 s per burst | 6 / 24 bursts | 2.4 s | 240 | 300 |
| Hand Crossbow | Both | 500 | 70 | ×3 | 75% | 1.6 s reload | 1 / 12 | — | 240 | 300 |
| Thunder Rod | Both | 700 | 63 | ×4 | 93% | 0.25 s | 7 / 35 | 2.2 s | 230 | 300 |

### Hex Wand (Covenant default)

* **Role:** the attackers' free pistol: high fire rate and a big reserve; alt-fire is a 3-bolt burst. One headshot kills an unhooded target; 4 body bolts kill unwarded.
* **Counterplay:** buy a Ward: body damage to health drops to 13.2 per bolt (8 bolts). A Hood stops the one-tap.
* **Readability:** Death school (green) bolt with a thin tracer; a dry hiss.
* **Primitives:** `Hitscan` (penetration 1); alt-fire `Hitscan` × 3 burst. `on_hit`: decal, fx.

### Warden Wand (Wardens default)

* **Role:** the defenders' precise, quiet pistol: perfect first shot, 3 body bolts unwarded, one-tap headshots on unhooded targets, but only 12 / 24 charges.
* **Counterplay:** force it to recharge (12 charges); a Ward doubles the body bolts it needs (3 → 6, 0.34 → 0.85 s).
* **Readability:** Arcane (violet) bolt, quieter cast (2,000 u far layer, the low end of the range).
* **Primitives:** `Hitscan` with a `first_cast` spread of 0.

### Arcane Darts

* **Role:** pistol-round and eco burst damage: 3 darts at 6,000 u/s per burst; 2 darts to the head kill an unhooded target.
* **Counterplay:** darts are projectiles (no wallbangs) with a visible trail; strafing at range makes the later darts miss.
* **Readability:** Arcane violet pixel-particle trails (§6.7 trails); a three-note chime.
* **Primitives:** `Projectile` × 3 (speed 6,000, no gravity), burst spacing *assumed* 0.05 s.

### Hand Crossbow

* **Role:** the only near-silent cast: a stealth niche. 70 damage (2 body shots in any ward state, one headshot kills even through a Hood: 210 × 75%).
* **Counterplay:** 1.6 s reload between shots; slight drop and 4,500 u/s flight make long shots hard; the bolt itself is visible.
* **Readability:** no school; a dark bolt with a short trail and a soft click, audible only nearby (deliberate exception to the "casting is never silent" rule).
* **Primitives:** `Projectile` (speed 4,500, light gravity); fast-projectile lag compensation (§8.7).

### Thunder Rod

* **Role:** the "heavy pistol": two body bolts kill through a Ward (93% penetration) and one headshot kills through a Hood. A force-buy pick.
* **Counterplay:** big kick and 0.25 s between bolts punish missed first shots; 7 charges.
* **Readability:** Storm (blue-white) bolt with a jagged beam tracer, a loud crack.
* **Primitives:** `Hitscan` (penetration 2), `on_hit` Shock, `on_water` electrify (§9.10).

## 4. Primary foci (primary slot)

| Item | Side | Cost | Role | Damage | Head | Ward pen | Interval | Charges / reserve | Speed | Reward |
|---|---|---:|---|---|---|---:|---|---|---:|---:|
| Frostshard Staff | Both | 1,250 | SMG | 26 | ×3 | 60% | 0.075 s | 30 / 120 | 240 | 600 |
| Hellfire Censer | Covenant | 1,100 | Close range | 8 × 14 | ×1.5 | 50% | 0.85 s | 7 / 28 | 230 | 900 |
| Gale Staff | Wardens | 1,200 | Close range | 9 × 13 | ×1.5 | 50% | 0.9 s | 6 / 24 | 230 | 900 |
| Hunter's Longbow | Both | 1,700 | Scout sniper | 88 | ×4 | 85% | draw 0.55 s + nock 0.6 s | 1 / 20 | 230 | 300 |
| Fireball Staff | Both | 2,100 | Heavy / splash | 65 + up to 55 | — | 70% | 1.0 s | 4 / 12 | 215 | 300 |
| Stormcaller Staff | Covenant | 2,700 | Rifle | 36 | ×4 | 77.5% | 0.100 s | 30 / 90 | 221 | 300 |
| Arcane Lancet | Wardens | 3,000 | Rifle | 33 | ×4 | 70% | 0.090 s | 25 / 75 | 225 | 300 |
| Chain Lightning Tome | Both | 3,500 | Heavy beam | 9 per tick | ×1.5 | 80% | 20 ticks/s | heat | 200 | 300 |
| Void Lance | Both | 4,750 | AWP-class sniper | 115 | ×4 | 97.5% | 1.5 s | 5 / 30 | 200 (150 zoomed) | 100 |

### Frostshard Staff

* **Role:** the force-buy and anti-eco SMG: 4 body shards kill unwarded in 0.225 s; *Chill* slows the target (−20% per hit for 0.5 s, up to −40%). The 600 reward refunds it in three kills.
* **Counterplay:** wards nearly double its time to kill (7 shards); 5,000 u/s shards travel visibly, so it loses long-range fights to hitscan.
* **Readability:** Frost cyan-white shards with short ribbon trails; crystalline cast sound; frost-patch decals.
* **Primitives:** `Projectile` (5,000 u/s) → `ApplyStatus(chill, 0.5 s, 20%)`; tag `frost`.

### Hellfire Censer (Covenant)

* **Role:** close-range burst: 8 flame pellets in a cone, 500 u reach; all 8 to the body kill an unwarded target in one blast; *Burn* (4 dps for 3 s) finishes survivors. 900 reward.
* **Counterplay:** range: pellets spread and fall off; wards make it a two-blast kill; Fog extinguishes the Burn.
* **Readability:** Fire orange-red cone of embers with a roar; it lights the caster (§9.14 light reveals).
* **Primitives:** `Cone` (8 pellets, 500 u, falloff) → `ApplyStatus(burn)`; per-charge recharge; tag `fire`.

### Gale Staff (Wardens)

* **Role:** the defenders' close-range cone: 9 wind pellets, 450 u, knockback that cancels plants (displacement) and shoves attackers off angles; parts Fog for 3 s.
* **Counterplay:** range; the knockback also pushes enemies out of reach of a follow-up blast; wards make it two blasts.
* **Readability:** Storm blue-white streaks with visible air distortion sprites; a deep whoosh.
* **Primitives:** `Cone` (9 pellets, 450 u) + `Impulse` (knockback); tag `blast` (parts fog).

### Hunter's Longbow

* **Role:** scout sniper: headshots kill in every ward state, two body arrows otherwise (a stomach arrow one-shots unwarded targets: 110 damage, see [ttk-tables.md §10](ttk-tables.md#10-balance-targets-check-915)). 2× zoom, 230 u/s.
* **Counterplay:** draw time (0.55 s) plus nock (0.6 s) between shots; arrow drop and 5,500 u/s flight; partial draws are weak.
* **Readability:** no school; arrow with a feather trail; the draw creak is audible nearby.
* **Primitives:** `Projectile` (gravity, speed scales with draw), draw/charge-up resource; fast-projectile lag compensation.

### Fireball Staff

* **Role:** heavy splash to flush corners: 65 direct + up to 55 splash (radius 160) kills an unwarded target on a direct hit; *Burn* on direct hits; destroys wooden barricades; self-knockback enables Fireball jumping (about 25 HP). Alt-fire **Greater Fireball**: hold 1.2 s, 2 charges, 1,100 u/s, splash radius 220, up to 70 splash.
* **Counterplay:** 1,650 u/s projectile (dodgeable at range), 4 charges, 1.0 s interval; warded targets survive a direct hit (16 HP left); the glow lights the caster.
* **Readability:** Fire orange flipbook core with ember trail and a strong orange dynamic light; the Greater Fireball's charge glow is visible to enemies (§9.14 telegraph).
* **Primitives:** `Projectile` → `on_impact` `Explosion` (radius 160, max 55, falloff, knockback, self-damage scale tuned for about 25 HP) + `ApplyStatus(burn)` on the direct target; tags `fire`, `wood_breaker`.

### Stormcaller Staff (Covenant)

* **Role:** the attackers' rifle: hitscan lightning, 3 body bolts unwarded (0.2 s), 4 warded (0.3 s), one-shot headshots even through a Hood up close. Penetration 2. Recharge 2.5 s.
* **Counterplay:** Arcane Drift (the learnable recoil pattern) and the 221 u/s speed; range falloff (0.98 per 500 u) makes it a 4-bolt body kill beyond about 1,900 u and stops hooded one-shots beyond about 2,700 u.
* **Readability:** Storm blue-white jagged beam tracer (12 segments, re-randomised at 20 Hz), a sharp crack audible 2,600 u, a brief blue dynamic light at the caster.
* **Primitives:** `Hitscan` (falloff, penetration 2, spread table, drift pattern) → `ApplyStatus(shock)`, `on_water` electrify; the full GDF is the §10.2 example.

### Arcane Lancet (Wardens)

* **Role:** the defenders' rifle: less drift, quieter, 4 body bolts unwarded (0.27 s), 5 warded (0.36 s), one-shot headshots except through a Hood. 25 charges.
* **Counterplay:** a Hood saves you from its headshot (7.6 HP left); it costs 300 more than the Stormcaller.
* **Readability:** Arcane violet straight bolt with a thinner tracer and a harmonic chime cast.
* **Primitives:** `Hitscan` (penetration 2, its own drift pattern).

### Chain Lightning Tome

* **Role:** a heavy beam for holding chokes: 9 damage per tick at 20 ticks/s (180 dps), 1,400 u range, arcs to one more enemy within 220 u for 50%. Heat: overheats after 4 s of continuous casting and locks for 2.5 s.
* **Counterplay:** the beam lights up the caster and is visible across the map; slow (200 u/s); 0.55 s to kill an unwarded body, slower than rifles; overheating.
* **Readability:** Storm blue-white branching beam with arcs, the brightest light in the game after the Rift.
* **Primitives:** `Beam` (tick rate 20, range 1,400, heat per tick, chain count 1, chain radius 220, chain scale 0.5); `on_water` electrify; tag `storm`.

### Void Lance

* **Role:** the sniper: one body shot kills in every ward state except on the legs; penetration 3; 2.5× and 6× zoom; inaccurate unzoomed; 1.5 s re-attune between shots.
* **Counterplay:** the charge glint while zoomed is visible to enemies; the lingering violet trail reveals the shooter; 200 u/s (150 zoomed); 4,750 cost and a 100 reward make it the riskiest buy.
* **Readability:** Arcane violet beam with a long-lingering trail sprite and a deep resonant shot audible map-wide.
* **Primitives:** `Hitscan` (penetration 3, zoom spread tables) + cosmetic trail and glint (`fx`, `dlight`).

## 5. Scrolls and runes (utility; carry 4, Mage 5)

| Item | Cost | Max | Delivery | Effect | Pages |
|---|---:|:-:|---|---|---:|
| Fog Scroll | 300 | 1 | Thrown, blooms on rest | Opaque fog, radius 144, 18 s; parted 3 s by Thunder Rune or Gale; extinguishes fire | 1 |
| Sunburst Rune | 200 | 2 | Thrown, 1.6 s fuse | Blinds players with line of sight up to 4.5 s (by view angle and distance), then an afterimage | 1 |
| Dragonfire Flask | 400 | 1 | Thrown, shatters on impact (2 s airburst) | Fire pool, radius 150, 7 s, 35 dps plus Burn; destroys wooden barricades | 1 |
| Thunder Rune | 300 | 1 | Thrown, 1.6 s fuse | Blast radius 350, up to 98 damage with falloff (ward reduces it); parts fog | 1 |
| Rime Rune | 250 | 1 | Thrown, sticks | Frost field radius 180, 6 s: −45% speed, no jumping, loud ice-crunch footsteps even when walking; extinguishes fire | 1 |
| Grave Bell | 500 (Necromancer 350) | 1 | Thrown | Raises 2 Skeletons (60 HP) for 20 s; they advance along the throw, then guard | 2 |
| Scrying Eye | 400 | 1 | Launched, bounces once, sticks | Pulses at 1 s and 3 s reveal enemies in line of sight within 900 u for 1.5 s; destructible (1 HP) | 1 |

All thrown items use the fuse model of §9.7: primary throws long, alt-fire
throws short, both together throw at medium range; `+jumpthrow` is built in.

### Fog Scroll

* **Role:** vision denial; the backbone of executes and retakes. Fog spheres count as occluders for network relevancy (§8.8).
* **Counterplay:** Thunder Rune or Gale blast parts it for 3 s; Sunburst inside fog lights it up and blinds only players inside; wait it out (18 s).
* **Readability:** grey-white opaque volume, identical on every preset (§6.11); a soft whump on bloom. School: Frost (water mist).
* **Primitives:** `Thrown` (bloom on rest) → `AreaField(sphere 144, 18 s, blocks_vision)`; tag `fog`.

### Sunburst Rune

* **Role:** the flash: blinds everyone with line of sight, teammates and the thrower included.
* **Counterplay:** turn away (blindness scales with view angle), break line of sight during the 1.6 s fuse; the fuse hiss is audible.
* **Readability:** a white-gold rune with a rising hiss, then a whiteout with an afterimage of the last frame (§6.9). School: Arcane (divination light).
* **Primitives:** `Thrown` (fuse 1.6 s) → `ApplyStatus(blind)` with an area selector: line of sight required, duration scaled by view angle and distance, up to 4.5 s. *Gap:* the selector (line of sight plus view-angle scaling) is not a §10.3 parameter yet.

### Dragonfire Flask

* **Role:** area denial and delay: a fire pool that blocks a choke for 7 s or flushes a corner; destroys wooden barricades.
* **Counterplay:** Fog or Rime extinguishes it (whichever lands second wins, §9.10); go around.
* **Readability:** Fire orange-red pool with flame sprites and a strong orange light; scorch decals.
* **Primitives:** `Thrown` (shatter on impact or airburst after 2 s) → `AreaField(radius 150, 7 s, 35 dps, ApplyStatus(burn))`; tags `fire`, `wood_breaker`. Ward penetration *assumed* 50%.

### Thunder Rune

* **Role:** the grenade: damage (98 at the centre to an unwarded target), parts fog for 3 s.
* **Counterplay:** ward (assumed 50% penetration halves it), distance (falloff), cover; the 1.6 s fuse.
* **Readability:** Storm blue-white flash, a crack-boom and a shockwave ring sprite; screen shake.
* **Primitives:** `Thrown` (fuse) → `Explosion(radius 350, max 98, falloff, knockback)`; tag `blast`. Ward penetration *assumed* 50%.

### Rime Rune

* **Role:** slows and reveals: −45% speed, no jumping and loud footsteps (even when walking) inside the field; extinguishes fire.
* **Counterplay:** Dragonfire thrown onto it melts it (second one wins); go around; the field is 6 s.
* **Readability:** Frost cyan-white ice sheet decal and rising frost particles; the ice-crunch footstep layer.
* **Primitives:** `Thrown` (stick) → `AreaField(radius 180, 6 s, slow 0.55, no_jump, footstep override)`; tag `frost`.

### Grave Bell

* **Role:** pressure and information: two Skeletons advance along the throw direction up to 1,500 u on the navmesh, then guard; they fight enemies within 600 u and cancel channels with their hits.
* **Counterplay:** any headshot kills a Skeleton (60 HP); 0.4 s wind-up before each swing; Fog blinds them; 50 gold per Skeleton killed.
* **Readability:** Death green glow on rising Skeletons, a tolling bell audible far away.
* **Primitives:** `Thrown` → `Summon(skeleton × 2, 20 s, advance then guard)`; caps of §9.11.

### Scrying Eye

* **Role:** recon: two pulses reveal enemies in line of sight within 900 u for 1.5 s each.
* **Counterplay:** shoot it (1 HP) before the pulses; break line of sight; the launch and each pulse are audible.
* **Readability:** Arcane violet eye sprite with a pulse ring on each reveal.
* **Primitives:** `Thrown` (bounce once, stick) → `Reveal(radius 900, line of sight, 1.5 s, pulses at 1 s and 3 s)`; destructible.

## 6. Equipment

| Item | Cost | Effect | Pages |
|---|---:|---|---:|
| Ward | 650 (Knight 390) | 100 ward points covering the body; damage to the ward drains at half rate (§9.6) | 1 |
| Ward + Hood | 1,000 (350 as an upgrade; Knight 600 / 210) | Adds head coverage | 2 |
| Sealing Sigil (Wardens) | 400 | Seal 10 s → 5 s; kept by survivors, dropped on death | 1 |

## 7. Signature spells

Signatures are free, one charge per round, and belong to the archetypes; full
rules are in [archetypes.md](archetypes.md).

| Signature | Archetype | Primitives |
|---|---|---|
| Arcane Barrier | Wizard | `Barrier` |
| Hex Mark | Warlock | `Projectile` → `ApplyStatus(marked)` → `Reveal` (team, through walls) |
| Blink | Mage | `Blink` |
| Raise Thrall | Necromancer | `Summon(thrall)` on a corpse, else `Summon(skeleton)` |
| Bulwark and Shield Bash | Knight | *New* `Guard` status (frontal block) + melee `Hitscan` + `Impulse` |
| Hawk Familiar | Archer | `Familiar` + `Reveal` (dive) |

## 8. Interaction tags (§9.10)

| Rule | Implemented as |
|---|---|
| Frost meets fire: whichever lands second wins | `frost` field spawned on a `fire` field removes the fire, and vice versa |
| Fog extinguishes fire inside it | `fog` field removes `fire` fields it overlaps |
| Thunder Rune or Gale parts fog for 3 s | `blast` impacts cut a 3 s hole in `fog` fields within their radius |
| Storm magic electrifies water | `storm` impacts on water contents spawn an electrify field (radius 96, 7.5 damage, Shock) |
| Fire breaks wood | `wood_breaker` impacts damage `func_breakable` with material wood |
| Sunburst inside fog | A Sunburst whose centre is inside a `fog` field blinds only players inside that field |

## 9. Gaps found while mapping items to primitives

These are proposed additions to §10.3, needed before the items are built:

1. **Melee:** add `hull` and `backstab_mult` to `Hitscan` (Dagger, Arming Sword,
   Shield Bash, minion swings).
2. **`Guard` status:** directional damage filter for the Bulwark.
3. **Flash selector:** line of sight plus view-angle and distance scaling for
   `ApplyStatus(blind)` (Sunburst).
4. **Draw resource:** projectile speed and damage scaling with draw time (Longbow,
   Greater Fireball) is described in §9.7 but not as a primitive parameter.
5. **Missing numbers:** melee and utility ward penetration, dart spacing, Shield
   Bash and Thrall intervals, spread tables for every item except the
   Stormcaller (see [ttk-tables.md §11](ttk-tables.md#11-assumptions-values-not-given-in-the-plan)).

## 10. Data consistency with the runtime definitions

`content/defs/items.gdf` is what the game loads; `tools/design/arsenal.csv` is
this document's machine-readable copy. Where the plan leaves a value open, both
use the same assumption. `tools/design/check_arsenal.py` compares them (exit
status 1 on any mismatch, suitable for CI):

<!-- BEGIN GENERATED: python3 tools/design/check_arsenal.py -->

Compared `tools/design/arsenal.csv` with `content/defs/items.gdf`: **0 mismatches**, 0 values defined only in the GDF.

<!-- END GENERATED -->
