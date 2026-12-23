# Map design principles (from community-made maps)

| | |
|---|---|
| **Status** | Research note and design rules, v1 (2026-12-20); v1.1 (2026-12-21): the size, timing and spawn rules follow PREALPHA_PLAN §4.2, and P2 (bunny-hop timing), P6 (envelope), P9 (long lanes) and P43 (spawn sight) are checked by `map_rules` ([map-rules.md](map-rules.md) 2); the other rules are proposals; v1.2 (2026-12-23, D-42): the compact maps. P2, P4, P5, P6, P9, P17, P19 and P41 change, P47 (room size), P48 (texture variety) and P49 (kept decoration) are new |
| **Owners** | Level design lead; game designer (Sunder timings, spell balance) |
| **Inputs** | [PROJECT_PLAN §14](../PROJECT_PLAN.md#14-maps-and-level-design) (metrics, layout, lighting, validation), [map-rules.md](map-rules.md) (what is measured today), [movement-metrics.md](movement-metrics.md) (ledges, gaps, bunny-hop speeds), [utilities.md](utilities.md) and [spell-list-v1.md](spell-list-v1.md) (fog, fire and weapon ranges), [content/maps/README.md](../../content/maps/README.md) (sources and compile) |
| **Consumers** | Mappers of the five launch and post-launch maps, `map_rules` (the rules marked *checkable*), playtest leads |

This note turns what two decades of **community-made** maps for
Counter-Strike, Team Fortress, Day of Defeat and Quake taught their players
into rules for SPELLSTRIKE's Sunder maps. Section 2 is the research, section
3 the rules (each with a check on a compiled map), section 4 reusable
motifs, section 5 the done-checklist.

## 1. Purpose and method

**What was studied.** Community and modded maps that servers kept in
rotation for years without a publisher behind them: the CS 1.6 league pool
that Valve did not make (the `de_cpl_*` family, `de_tuscan`, `de_russka`,
`de_forge`, `de_season`, `de_contra` and similar), the CS 1.6 / CS:S fun
formats (`fy_`, `aim_`, `awp_`, `gg_`, `he_`, `ka_`, `cs_`, oversized maps,
scoutzknivez, deathrun, jailbreak, zombie escape, `surf_`, `bhop_`, `kz_`),
QuakeWorld Team Fortress and Team Fortress Classic custom maps, original Day
of Defeat (HL1 mod) custom maps, and Quake duel and CTF maps. Valorant and
other modern tactical shooters appear only as a contrast.

**How.** Web searches (sources in section 6), community wikis and
retrospectives, and the author's own knowledge of these games. The web
fetches of most level-design sites were refused by the session's network,
so many details come from search snippets or from memory; those are marked
**(m)**. Map history in particular (authors, dates, which league played
what) is uncertain and is marked as such.

**What we do not do.** No layout, room sequence, name or callout of any map
is copied. A lesson is kept only if it can be stated without the map: a
timing, a ratio, a shape, a rule. Section 4's motifs are abstract shapes with
our dimensions, not reproductions. A mapper who finds their gray box reads
like a known map must change it.

**Units.** Source and GoldSrc maps use the same unit as ours (about 1 inch,
player 72 tall, hull 32 wide), and CS run speeds (about 220-250 u/s) are
close to our 240 u/s, so CS dimensions carry over nearly 1:1. Quake units
are the same, but Quake players move at 320 u/s, so Quake distances are
scaled by 0.75 when converted to seconds. At 240 u/s, **1 s of running =
240 u**; bunny-hopping at the 1.15 cap of the MVP averages about 270 u/s
(movement-metrics.md table G), 13% faster; the pre-alpha's cap of 1.20
gives 288 u/s, the speed the map rules time a bunny-hop at.

## 2. What the community maps teach

### 2.1 CS 1.6 competitive community defuse maps

| Map (family) | What it is (history uncertain) | Why it stayed in rotation |
|---|---|---|
| `de_cpl_mill`, `de_cpl_fire`, `de_cpl_strike` | Commissioned for the Cyberathlete Professional League (CPL) and played mostly at its events; "zero fluff, maximum balance" | Small, symmetric-feeling timings; every site reachable three ways; nothing decorative at head height (m) |
| `de_tuscan` | By the mapper "Brute", 2005, a retextured cpl_mill commissioned by CEVO, with the underground B routes replaced by ground routes; a CS:S version in 2007 | A short mid that both teams contest every round, a long lane for the AWP with a covered way round it, fast rotations, and enough boost spots to reward set plays (m for the play details) |
| `de_forge` | By the same mapper: a balanced rework of an official map, adding two areas that give attackers more ways to move | Shows that **adding one route for the side that is losing** fixes balance better than moving cover around |
| `de_russka`, `de_season`, `de_contra` | League/community maps of the mid-2000s (authorship and pools uncertain, m) | Compact (fits in about 4,500 u square, m), clean textures, clear callouts, sites with one strong defensive anchor and one exposed post-plant |

**Lessons.**

* **Timings decide balance.** Community writers name three factors that
  make a map favour one side: rotation times, the number of angles a player
  must clear, and the number of chokes. League maps were tuned by those, not
  by looks. In CS terms (m): terrorists reach the first contested choke a
  second or two after the CTs can see it, a site 12-20 s after spawn, and the
  CTs rotate between sites in 8-15 s.
* **Three lanes beat two.** With two routes the defence always splits 2/3;
  with three the defence must guess, and rotations matter (community
  analysis of the "2-3 lanes" rule attributed to CS's co-creator).
* **Few chokes.** About four central chokes per map; more than that and the
  defence is stretched too thin to hold anything.
* **Short mid, long flanks.** A mid that both teams reach early creates the
  round's first information fight; long outer lanes make the rotation cost
  real.
* **Boost spots and wallbangs are bonuses, not requirements.** League maps
  had a handful of two-player boosts and thin-wall spots; each one had a
  visible counter (m).
* **Sound tells the story.** Distinct floor materials (metal catwalks,
  wooden floors, water) on the approaches tell defenders where an attack is
  coming from without seeing it (m).

### 2.2 CS 1.6 / CS:S fun formats

| Format | Typical examples | What it teaches |
|---|---|---|
| `fy_` (fight yard) | fy_iceworld, fy_pool_day, fy_snow | A team deathmatch with no objective, about 1,500 u across (m), both teams see each other within 2-3 s. Mirror symmetry and four cover blocks are enough for hundreds of rounds. **Readability first:** a flat light, one floor colour, a player is always against a plain wall. fy_iceworld was probably a novice's first map and was still remade for CS:S and other games. |
| `aim_` / `awp_` | aim_map-style, awp_ maps (m) | Two parallel lines of spawns facing each other over 1,000-2,500 u of near-empty floor: pure aim practice. A map without cover is a duel test, not a game; one crate per player is the minimum useful cover. |
| `gg_` / `he_` / `ka_` | GunGame maps, grenade-only, knife arenas (m) | Small loops with no dead ends; splash weapons need walls to bounce off and corners to throw round; melee needs short, broken sightlines (≤ 500 u). |
| `cs_` community hostage maps | cs_assault-style warehouses (m) | An attacker approach with several entrances into one building (vents, roof, front) keeps a strong defence breakable. A long single corridor to the objective is the classic failure. |
| Oversized maps | de_rats-style "giant room" maps (m) | Scale itself is a novelty: oversized props make jump routes and hiding places, but the long open floor makes rounds slow and sightlines huge. A fun map, not a model. |
| scoutzknivez | Floating platforms, low gravity (m) | Movement and one weapon: a map built around a jump arc. Platforms spaced at a fixed jump distance make the skill readable. |
| deathrun / jailbreak | Trap corridors; a prison with mini-games (m) | Scripted rooms entertain once; they lose to replayable spaces. Clear "safe" and "danger" materials matter. |
| zombie escape (`ze_`) | Long one-way escape maps (m) | Split into beginning, middle and end with defend points where the escape waits for a door or a timer; a memorable finale. **A timed door is a pacing tool** (we already use one: Ashford's portcullis). |
| `surf_`, `bhop_`, `kz_` | Surf ramps, bunny-hop and climb courses (m) | Movement skill is readable when geometry is regular: fixed gap widths, 45-60 degree ramps, coloured jump surfaces. Difficulty is a ladder of steps a player can see. In a competitive map the same geometry is an **optional** shortcut. |

### 2.3 CS:S community competitive maps

CS:S ports kept their 1.6 layouts and changed physics, so teams had to
invent new boosts and nade lines (de_tuscan's 2007 port is the documented
example). `de_cache` began as a community map (it later became official; m)
and is the case for **a compact, readable mid that both teams contest**,
with sites that have clear anchor spots. `de_season`, `de_russka` and `de_cpl`
ports stayed on league and pub servers for the same reasons as in 1.6 (m).
**Lesson:** a layout that is good in one physics model is not automatically
good in another; our bunny-hop cap, crouch-jump and fireball-jump change
which gaps and ledges matter, so timings must be measured with our movement,
not borrowed.

### 2.4 QuakeWorld Team Fortress and Team Fortress Classic

| Map (family) | What it teaches |
|---|---|
| Well, 2Fort and Canal Zone (QWTF community maps; Well and 2Fort later had official TFC/TF2 versions) | Two mirrored bases and a middle. Each spawn has **two exits**: one into the base and one onto a platform for a movement-tech launch into the enemy base (the Fortress Forever remake documents this for Well). A water route into the flag room gives a slow, hidden third way. |
| League customs (avanti, monkey, 2kfort5-style variants; m) | League play kept the maps where **defensive set-up spots** (sentry corners, the demoman's choke) have a counter: a second entrance or a high route. |
| Conc and skill maps (concmaps, rocket/pipe jump, ramp, surf) | A separate scene trained movement tech. In the competitive maps the same jumps were **shortcuts** that saved a few seconds or reached a high entry, never the only way. The bridge between two bases was a common practice spot. |

**Lessons.** Verticality gives class and ability identity: a high entrance
only a jumper reaches makes the defence look up. Flag rooms (our sites) need
at least one entrance the defence cannot cover from its main position. A
skill route that skips the whole map (a launch straight to the objective)
breaks the game; one that skips one choke is a reward.

### 2.5 Day of Defeat (HL1 mod) community maps

| Map | What it teaches |
|---|---|
| `dod_orange` and its many variants (custom; m) | A small open yard with two facing buildings: instant combat, sniper windows on both sides and a ground route under them. A fun map: no lanes, no front line. |
| `dod_harrington` and other realistic customs kept in 1.3 custom rotations (m for the layouts) | Three lanes per flag, a front line that moves flag by flag, and **counter-routes for every sniper lane**: a window lane always has a covered ground route that reaches the window's flank. |
| Valve's own DoD design notes (for context) | 4-6 flags per map; nearest flags equidistant from the two spawns so both teams arrive at the same moment; balance exits and entrances; leave line-of-fire lanes for support weapons; never put a flag in a spawn. |

**Lessons.** Cover density per lane sets the pace: dense cover makes a
push slow and safe, sparse cover makes it fast and deadly. Spawns must be
protected by geometry (an exit that turns away from the enemy) rather than
by invisible damage. A sniper lane is fair when crossing it takes less than
about 1 s of exposure (≤ 240 u of open width) or when a covered alternative
exists.

### 2.6 Arena shooters (Quake 3 / QuakeLive / QuakeWorld community maps)

Duel and CTF maps are built from **loops and branches**: the low level forms
the base, the high level closes the circuit, and players run circuits
through item areas that must be controlled (mega health, red armour, quad).
Community guidance: every area has at least two ways in and out; a dead end
with a strong item is camped forever; settle the layout before the items.
Movement is rewarded by geometry: a strafe-jump across a gap or a
rocket-jump to a ledge saves a lap (m). **Lessons for us:** no dead ends
outside the site anchors; the "items" of a tactical map are positions (a
window, a high ledge), and the route to each strong position should be a
loop the enemy can also use.

### 2.7 Valorant and modern tactical shooters (contrast only)

Critics of official Valorant maps name: too many angles to clear when
entering a site ("shot from eight different places"), chokes so narrow that
one smoke or wall shuts them, very open sites with little cover (the most
open maps were called too big), and long lanes that sniper rifles hold once
utility runs out. Defenders of the same maps note that pros liked them
because they did not play like CS. **Lessons:** size chokes for our spells
on purpose (a single fog cloud or one wall should *contest* a choke, not
delete it); count the angles a site entry must clear; keep "cubbies"
(small recesses beside a choke) few and visible from the choke.

### 2.8 General community level-design knowledge

* **Structure:** main paths, chokes, connectors and objectives; three lanes
  plus connectors is the default.
* **Planning:** draw on paper, then block out with dev textures; the core
  layout is hard to change once detailed.
* **Timing parity:** chokes spaced by run speed; equidistant first chokes.
* **Readability:** characters take the brightest and darkest values,
  environments a narrow mid-tone range; clutter belongs out of the play
  space; a consistent visual language (one material always means
  "climbable"). Too much contrast everywhere is its own noise.
* **Performance in BSP/PVS engines (m):** turn corridors (L and S shapes)
  so the next room is not in view; keep large open areas few and cap them
  with high walls; detail brushes (`func_detail`) for small geometry so it
  does not split the BSP; hint brushes where vis portals are poor.
* **Anti-stalemate:** a timer that opens a route, breakable doors, a site
  that can be retaken from at least two sides.

## 3. The SPELLSTRIKE map principles

Each rule has a reason (the lesson of section 2 it comes from) and a check
on the compiled map. **Checkable** = `map_rules` could measure it from the
navmesh, hints and BSP; **checked** = it does ([map-rules.md](map-rules.md)
2 lists what it measures). Speeds: run 240 u/s, bunny-hop 288 u/s (the
pre-alpha's 1.20 cap).

### 3.1 Layout and timing

| # | Rule | Reason | Check |
|---|---|---|---|
| P1 | Three lanes (A, mid, B) and 3-5 connectors that tie mid to **both** lanes on both sides of the front, so a route to one site can become a route to the other late; each Nexus has ≥ 3 entrances: a main from the Covenant side, one from mid, one Warden rotation. | 2.1 three lanes; 2.4 flag rooms; the lead, 2026-12-23 (more overlap between routes) | Count navmesh portals into each Nexus region; **checked** in part: `mid_detour_a_s`, `mid_detour_b_s` (the Covenant's way to a site through mid costs ≤ 4 s more than its fastest). |
| P2 | The timings hold **at bunny-hop speed as well as run speed**: when both sides bunny-hop (288 u/s) the Covenant never reaches the contested mid choke before the Wardens. | 2.3: timings must be measured with our movement | **Checked**: `mid_lead_bhop_s`. |
| P3 | Exactly one *contested* mid choke per map, and no more than 4 chokes that decide a round. | 2.1 four central chokes | Count kind-2 choke hints (≤ 4, ≥ 1 in mid). |
| P4 | The Covenant's cross-map rotation (A main to B main through their own side) is longer than the Wardens' rotation. A defender who guesses wrong must be able to recover. | 2.1 rotation times decide balance | Navmesh path A-main hint to B-main hint vs the §14.1 Warden rotation. |
| P5 | **Fast contact.** When both teams rush at the end of the freeze time, the first sight of an enemy comes 7-10 s in, in at least 2 areas; within 15 s the rushes collide in 3-5 separate areas (chokes, courts, site entries). Nobody is seen before 7 s. | The lead's playtest, 2026-12-23: the maps of the pre-alpha took 11 s to the first contact and half a minute to a site | **Checked**: `first_contact_s`, `early_engagement_areas`, `engagement_areas` ([map-rules.md](map-rules.md) 2, engagement areas). |
| P6 | Playable envelope 2,800-4,200 u on its long side and 2,200-3,500 u on its short side; the Covenant runs to a site in 12-18 s, the Wardens in 5-10 s (PREALPHA_PLAN §4.2). | The lead's playtest, 2026-12-23; 2.1 league maps fit in about 4,500 u; 2.2 oversized maps are slow | **Checked**: `envelope_long_u`, `envelope_short_u` (navmesh bounds), `covenant_to_a_s` and the other timing bands. |

### 3.2 Chokes and sightlines

| # | Rule | Reason | Check |
|---|---|---|---|
| P7 | Main-lane chokes are 192-320 u wide; connector chokes 96-160 u; nothing that players use is between 64 and 96 except crawlspaces marked as such. | 2.7 chokes sized for utility; §14.1 ≥ 128 main | Measure navmesh width at kind-2 hints. |
| P8 | **Fog sizing:** a Fog Scroll cloud is 288 u across (radius 144). A connector (≤ 256 u) is blocked by one cloud; a main choke (192-320 u) is blocked by one well-placed cloud; nothing a team must cross is wider than 576 u (two clouds). | 2.7 one smoke should contest a choke | Width at hints ≤ 576. |
| P9 | No sightline over 2,800 u, at most two lanes over 2,200 u; every sightline over 1,800 u is crossed by a cover break (a pillar, a step, a doorway) within 1,000 u of one end. | 2.5 sniper lanes with counter-routes; the compact envelope | **Checked** in part: `longest_sightline_u`, `long_sightline_lanes`; the cover breaks by review. |
| P10 | Every long lane (> 1,900 u, the Lancet's 4-bolt range) has a covered **counter-route** that reaches the holder's flank, no more than 4 s longer than crossing the lane. | 2.5 counter-routes for every sniper lane | Path from the lane's near end to the sniper hint avoiding the lane's visibility. |
| P11 | Open crossings of a long lane are ≤ 240 u wide (≤ 1 s exposed), or offer cover in the middle. | 2.5 DoD sniper lanes | Width of each lane-crossing on the navmesh. |
| P12 | Angles to clear on a site entry: ≤ 4 positions from which a defender can shoot the entrance threshold, ≤ 2 of them unseen until the attacker is through. | 2.7 "shot from eight places" | Count hold hints (kind 0) visible from the threshold; checkable. |

### 3.3 Sites

| # | Rule | Reason | Check |
|---|---|---|---|
| P13 | A Nexus plant area is 384-640 u across, with 2-4 standing-cover pieces (≥ 80 u) and 1-3 crouch-cover pieces (36-40 u). | 2.1 league sites; 2.7 too-open sites | Site AABB, count cover brushes in it. |
| P14 | Each site has one strong Warden anchor (a position covering ≥ 2 entrances) and one exposed one, and one Covenant post-plant spot that utility can reach (a Fire pool or Thunder Rune thrown from ≤ 1,000 u). | 2.1 one anchor, one exposed post-plant; §14.2 | Hints: ≥ 2 Warden holds, ≥ 1 post-plant; post-plant within throw range of a retake hint. |
| P15 | No plant spot is in a dead end: every plant spot sees ≥ 2 entrances or is reachable from ≥ 2 directions. | 2.6 dead ends are camped | Plant hint: reachable through 2 disjoint navmesh portals. |
| P16 | A and B differ in character: one tight (close range, ≤ 1,200 u inside), one open (mid range, sightlines up to 2,000 u). | 2.1 variety between sites; §14.2 spell-aware | Longest sightline inside each site. |

### 3.4 Rotation and mid

| # | Rule | Reason | Check |
|---|---|---|---|
| P17 | Mid connects to both sites (directly or through one connector). The Warden rotation may pass behind mid but has a way that is out of mid's sight. | 2.1 short mid, long flanks | Rotation path avoids the mid choke hint's visibility. |
| P18 | Mid has ≥ 2 ways for the Covenant to take it (a ground route and a high or side route) so a single Warden cannot hold it alone forever. | 2.4 every defence spot has a counter | Count navmesh portals into mid ≥ 3. |
| P19 | A timed route (portcullis, bridge, floodgate) is optional, once per map at most, never on the only way to a fight, and open within 12 s of the freeze's end. | 2.2 ze_ timed doors; a gate that holds a rush up is dead time (the lead, 2026-12-23) | `func_portcullis` count and `open_delay`. |

### 3.5 Verticality and movement-skill routes

| # | Rule | Reason | Check |
|---|---|---|---|
| P20 | Every main route is walkable: no jump, crouch-jump, ladder or boost is needed on a path the timing rules use. | 2.4 jumps are shortcuts, never the only way | Navmesh built with no jump links connects all hints. |
| P21 | Each map has 3-6 **skill routes**: a crouch-jump ledge (56 u), a strafe-jump gap (216-224 u; a plain running jump clears 160 with every item and up to 200 with the Dagger), a fireball-jump ledge, a wind-leap gap or a two-player boost (≤ 134 u). Each saves 1-3 s or reaches an off-angle, never more than 3 s and never the site directly from spawn. | 2.2 kz/bhop readable ladders; 2.4 conc shortcuts | List of skill routes in the map's notes; time each with a bot or demo. |
| P22 | Ledge heights only from the §14.1 set: 32/40 (jump), 56 (crouch-jump), ≥ 64 (not climbable solo). Gaps on main routes ≤ 160 u; skill gaps 216-224 (a strafe-jump) or wider (wind-leap or fireball only). | movement-metrics.md tables B, J | Scan walkable edges for heights 41-55 and 57-63 u; checkable. |
| P23 | A skill route uses a consistent visual language: the same trim material on every jumpable 56 u ledge and every skill-gap lip. | 2.2 surf/kz regular geometry; 2.8 one material = climbable | Material list per map. |
| P24 | Vertical play stays within 2 storeys (≤ 384 u above the lane floor); a high position always has a way down (a drop ≤ 256 u is safe; `sv_fall_safe` 580 u/s ≈ 280 u). | 2.4 verticality; 2.6 loops close the circuit | Height of hold hints above the nearest lane floor. |

### 3.6 Spell-aware geometry

| # | Rule | Reason | Check |
|---|---|---|---|
| P25 | **Wall sizing:** an ice/arcane wall is 256 × 128. A connector (≤ 256 u) can be sealed by one wall; main chokes (≥ 288 u) cannot, so a wall slows a main push but never shuts it. At most one entrance per site is fully sealable. | 2.7 one ability must not delete a choke | Widths at entrances vs 256. |
| P26 | Each site has a **splash place**: a corner or nook 128-256 u deep where a Fireball (radius damage) or a Fire pool (radius 150) clears a hiding defender. No hiding nook deeper than 256 u. | 2.2 he_ maps: splash needs walls and corners | Nooks in the navmesh with one entrance, depth ≤ 256. |
| P27 | Engagement bands are mixed per lane: close (≤ 500 u, Censer and Gale), mid (500-1,900 u, rifles), long (1,900-3,000 u, Lance and bow). Each lane has two of the three. | §14.2; spell-list-v1.md ranges | Histogram of sightline lengths per lane. |
| P28 | Skeleton (minion) lanes: every lane is ≥ 96 u wide and has no jump on its navmesh path, so a summon can advance to a site. | §14.2 minion-friendly paths | Navmesh path with the minion agent from each lane's start to each site. |
| P29 | Breakables (wood) on at most 2 routes per map; each opens a second entrance into an area that already has one, never the only one. | 2.1 one new route rebalances a map (forge) | `func_breakable` count and position. |

### 3.7 Cover

| # | Rule | Reason | Check |
|---|---|---|---|
| P30 | **Cover helps both sides:** every cover piece in a lane can be used from both directions (no one-sided bunkers outside spawns and sites). | 2.5 front lines move both ways | Review; cover brushes have open space on both sides. |
| P31 | Cover density on attack lanes: a cover piece every 384-768 u of lane length; open stretches ≤ 768 u. | 2.5 cover density sets push pace | Distance between cover brushes along lane paths. |
| P32 | Cover tops are flat and at 36-40 or ≥ 80 u; no 48-72 u "head-peek" cover that shows only a head on one side. | 2.1 clean boost and peek spots; readability | Scan cover brush heights. |

### 3.8 Visibility and lighting

| # | Rule | Reason | Check |
|---|---|---|---|
| P33 | Light floor 12% everywhere (§14.3) **and** a contrast cap: in any combat area, the brightest-to-darkest lit ratio at player height (0-96 u) is ≤ 4:1. | 2.2 fy_ flat light; 2.8 too much contrast is noise | `grimc validate` light floor; sample lightmap luxels at 0-96 u per area. |
| P34 | Backgrounds behind common angles (the wall behind a hold hint, seen from each approach) are mid-tone (value 35-65%) and plain from 0 to 96 u: no stripes, no busy decals, no saturated colours. Light Wardens and dark Covenant must both read against them. | 2.2, 2.8 characters take the extreme values | Screenshot from each hold hint to its threshold; check albedo value. |
| P35 | No strong light source behind a choke as seen from either side (no silhouetting) unless symmetric; light at chokes comes from the side or above. | §14.3; 2.8 | Review screenshots from both sides of each choke hint. |
| P36 | Props and detail (barrels, vines, banners) stay out of the 0-96 u band near chokes and sites, or are solid cover with clear edges. | 2.8 clutter out of the play space | Review: `prop_static` within 512 u of hints. |

### 3.9 Landmarks and callouts

| # | Rule | Reason | Check |
|---|---|---|---|
| P37 | One landmark per area, visible from its entrances: a statue, a brazier, a coloured window. Each area gets a one-word callout name. A is warm, B cool (§14.3). | 2.1 clear callouts | Callout list in the map notes; landmark visible from each area portal. |
| P38 | Each lane has its own floor material near its site end, so footsteps tell the defence which lane is coming. | 2.1 sound tells the story | Material at lane-end navmesh polys. |

### 3.10 Sound

| # | Rule | Reason | Check |
|---|---|---|---|
| P39 | Loud surfaces (metal, water, wood) are placed on approaches, not on the defenders' holding spots; ambient loops stay quiet near chokes so footsteps carry. | 2.1 sound cues | `ambient_sound` positions vs hints; review. |

### 3.11 Performance

| # | Rule | Reason | Check |
|---|---|---|---|
| P40 | Every lane bends at least once (an L or S turn) between spawn and site; no straight run of open space longer than 3,000 u. | 2.8 vis blockers; §14.1 sightlines | Visible-triangle count per leaf ≤ 40k typical, 60k worst (§14.1). |
| P41 | Outdoor areas: enclosed by walls ≥ 288 u high (or terrain that blocks sight), all under one sky height; sizes by P47; 32 u luxels outside hero areas. | 2.8; §14.1 lightmaps | `grimc validate` budgets; PVS stats; map_report `sky_heights`. |
| P42 | All non-structural geometry (trim, steps' fronts, columns under 64 u) is `func_detail`. | 2.8 detail vs structure | qbsp portal and leaf count; review. |

### 3.12 Room size and richness

| # | Rule | Reason | Check |
|---|---|---|---|
| P47 | **No massive rooms.** A roofed room is at most 1,152 u long and 1,000k u² (typical: 500-900 u a side); a yard at most 1,408 u and 1,500k u². Openings wider than 448 u do not divide a room. A big space is broken by solid masses (piers, a furnace block, a hull), not left empty. | The lead's playtest, 2026-12-23: Emberforge's foundry was 2,170 x 1,650 u | map_report `room` (source geometry). |
| P48 | **Variety.** A map draws at least 28 different textures (the shipped maps aim at 45 and more): every room has a base course and a frieze or cornice, its own floor and ceiling, and one thing worth looking at (a statue, a hanging, a window, a medallion). Neighbouring rooms differ in wall or floor. | The lead, 2026-12-23: more textures, better looking maps; memory is far under its ceiling | map_report `variety`; the contact sheet by review. |
| P49 | Decoration never costs readability or movement: patterns stay in the calm bounds of the wall and floor roles ([tools/content_gen/README.md](../../tools/content_gen/README.md)), pictures hang where nobody aims (above 96 u, or beside, not behind, a hold angle), and what sticks out below 104 u is solid cover or not there. | P33-P36 | `assets/validate.py` for the textures; review. |

### 3.13 Spawns

| # | Rule | Reason | Check |
|---|---|---|---|
| P43 | No line of sight between the two buy zones, and none from a team's spawn points to any place the other team reaches in the first 7 s of a round; gratings, windows, bars and doors a player can open count as open (PREALPHA_PLAN §4.2). Spawn exits turn ≥ 90 degrees away from the enemy side. | 2.5 spawn protection by geometry; the MVP playtest (the Wardens saw the Covenant from their spawn) | **Checked**: `spawn_sight_buy_zones`, `spawn_sight_early_reach`; the exits by review. |
| P44 | Each spawn has ≥ 2 exits (one per side of the map), and each spawn point's route time differs by ≤ 1 s from the spawn centre's. | 2.4 two spawn exits; 2.1 fair timings | Per-spawn-point path times. |

### 3.14 Anti-stalemate

| # | Rule | Reason | Check |
|---|---|---|---|
| P45 | Every site can be retaken from ≥ 2 directions that do not share their last 512 u. | 2.8; 2.4 | Two retake hints (kind 4) with disjoint final paths. |
| P46 | No position outside the sites can be held by one player against all approaches: each has ≥ 2 approaches, one of them from above, behind or through utility. | 2.6 dead ends camped | Hold hints: ≥ 2 approach portals. |

## 4. Motifs and themes worth using

Abstract shapes, given in our units. Each is a building block, not a copy;
combine and theme them freely.

| Motif | Shape and dimensions | What it does | Fantasy dressing (ideas) |
|---|---|---|---|
| **Practice court** | A symmetric open court, 1,536 × 1,536 u, four standing cover blocks (128 × 128 × 96) on the diagonals, spawns on opposite sides. | A warm-up or deathmatch map: first contact in 2-3 s, nothing to learn but aim and movement. Not a Sunder map. | A duelling yard at an academy; a frozen tourney ring. |
| **Long hall with a side cubby** | A lane 1,800-2,400 u long, 256-320 u wide; one recess 128 deep × 192 wide, 512-768 u from the defended end, visible from the lane's far end. | A long-range lane with one close-range surprise the attacker can check from range. | A cathedral nave with one chapel niche; a rampart with a guard alcove. |
| **Drop-down one-way** | A ledge 160-256 u above the lower floor (safe fall, not climbable back), 192 u wide, leading into a site or connector. | A fast, committing route: speed for the attacker, no retreat. Add a 56 u crouch-jump return 1,000 u away if the map needs it. | A collapsed floor, a broken bridge, a balcony over a hall. |
| **Underpass** | A tunnel 128-160 u wide, 128 u high, 600-1,200 u long, with one bend, under a mid or a yard. | A tight, quiet route for close-range spells and fire pools; a fog cloud fills it. Good for the B route of an outdoor map. | Catacombs, sewer, root tunnel, cellar. |
| **Window room over mid** | A room 384 × 384 u, floor 128-192 u above mid, with a window 128 wide × 72 tall over mid and a back stair. | Mid's information spot; contested by a jump-up from mid (a 56 u step then stairs) or by utility through the window. | A gatehouse murder-room, a scriptorium window. |
| **Split ramp** | A 256-wide ramp to a site, split by a 96 u wall for its last 384 u. | Two entrances that are one in the rotation: the defence has two angles, the attacker two choices. | Twin stairs to a dais. |
| **Ring room** | A room 768 × 768 u with a solid central block (256-384 square) and 3-4 doors. | A loop: no dead end; a fight can always be flanked. Splash and fire pools around the corners. | A shrine around a reliquary; a library stack. |
| **Catwalk loop** | A walkway 96-128 u wide at 192 u, along two sides of a large room, joined to the floor by stairs at each end. | Verticality in moderation: a high position with two ways down and one way up from each side. | Forge gantries, scaffolding, library galleries. |
| **Gate-timed choke** | A 192-256 u gate between two areas, opening 6-12 s after the freeze ends; a slower side route around it. | Pacing: delays the first rush, then becomes a third entrance. | Portcullis, drawbridge, warded door, flood sluice. |
| **Boost tower** | A 98-134 u ledge reachable only with a teammate (one or two players), next to a 56 u jump-up that reaches half the height. | Team play reward: a two-player set play gives an off-angle. | A broken statue, a wagon and wall. |
| **Fireball step** | A ledge 96-160 u high reachable only by a fireball-jump, with a walkable route to the same place 2-3 s longer. | The rocket-jump shortcut: costs health and a charge, saves seconds. | Ruined tower top, a ship's deck from the quay. |
| **Fog yard** | An open square 768-1,024 u across with two 256 u entrances on each side. | A place where fog decides the fight: two clouds cut it in half. | Market square, courtyard with a well. |

**The five maps.** Two maps with important outdoor sections: build them
from a fog yard, a long hall (as an open lane with walls ≥ 384 u), an
underpass and a gate-timed choke; keep the open yard under 2,000 u square
(P41). Three indoor or mostly indoor maps: build them from ring rooms,
catwalk loops, a window room over mid and drop-down one-ways; give each a
different site pairing (tight/open, P16) and a different signature
movement route (one with a fireball step, one with a boost tower, one with
a strafe-jump gap). The practice court is a separate warm-up map, not one
of the five.

## 5. The checklist before a map is done

Gray box:

- [ ] Paper plan with three lanes, the mid choke and each site's 3 entrances (P1).
- [ ] Timings inside PREALPHA_PLAN §4.2 at 240 u/s, no Covenant lead at mid at 288 u/s (P2); Covenant rotation longer than the Wardens' (P4).
- [ ] First contact in 7-10 s in ≥ 2 areas, 3-5 areas by 15 s (P5); envelope 2,800-4,200 x 2,200-3,500 u (P6); no massive room (P47).
- [ ] Mid joined to both lanes: the way to a site through mid costs ≤ 4 s more (P1).
- [ ] Choke widths: mains 192-320, connectors 96-160, nothing wider than 576 to cross (P7, P8).
- [ ] Sightlines: max 2,800, ≤ 2 lanes over 2,200, each over 1,800 broken (P9); counter-route for every long lane (P10).
- [ ] Site entries: ≤ 4 angles each (P12); plant area 384-640 u with the cover counts of P13.
- [ ] One anchor, one exposed hold, one post-plant per site (P14); no dead-end plant (P15).
- [ ] Main routes walkable without jumps (P20); 3-6 skill routes, each ≤ 3 s saved (P21).
- [ ] Ledges and gaps only at §14.1 / movement-metrics heights and widths (P22).
- [ ] Walls: at most one entrance per site sealable by one 256 u wall (P25); a splash nook per site (P26).
- [ ] Minion paths ≥ 96 wide with no jumps (P28); ≤ 2 breakable routes (P29).
- [ ] Retake from ≥ 2 directions (P45); no single-player fortress (P46).

Detailed map:

- [ ] Light floor and the 4:1 contrast cap at player height (P33).
- [ ] Mid-tone, calm backgrounds behind every hold hint's angle; both team colours read (P34).
- [ ] No silhouetting backlight at chokes (P35); no clutter at 0-96 u near chokes (P36).
- [ ] Landmark and callout per area; A warm, B cool (P37); lane floor materials distinct (P38, P39).
- [ ] Every lane bends; visible triangles ≤ 40k typical, 60k worst (P40); outdoor walls ≥ 288, yards by P47 (P41); detail is `func_detail` (P42).
- [ ] Spawns out of sight of each other and of the enemy's first 7 s, ≥ 2 exits, per-point timing within 1 s (P43, P44).
- [ ] Skill-route trim material consistent (P23).
- [ ] ≥ 28 textures, base course and frieze or cornice in every room, one thing worth looking at per room (P48); nothing in the way of a fight (P49).
- [ ] `grimc validate` and `spellstrike_ds ... +map_rules` pass (pre-alpha limits); a 5v5 bot match and one human playtest per site.
- [ ] Nothing in the layout reads as a known map (section 1).

## 6. Sources

Web pages and search results used (many could not be fetched in full from
this session; their search snippets were used):

* Tuscan history (CEVO commission, Brute, CS:S port): https://blog.cs.money/en/esports/tuscan-the-missing-link/ , https://win.gg/news/amid-rumored-return-the-history-of-csgo-map-de-tuscan/ , https://www.cybersport.ru/counter-strike-go/articles/de_tuscan-chto-eto-za-karta-i-pochemu-vse-khotyat-ee-vernut , https://developer.valvesoftware.com/wiki/List_of_CS:GO_Maps
* CS 1.6 maps and the CPL pool: https://nerdbot.com/2026/05/28/the-top-20-maps-in-counter-strike-1-6-history/ , https://www.hotspawn.com/counter-strike/news/best-cs-1-6-maps , https://www.hotspawn.com/counter-strike/news/complete-competitive-counter-strike-map-pool-history , https://www.gosugamers.net/counterstrike/features/45931-zechs-files-new-maps-please
* CS layout principles: https://dignitas.gg/articles/what-makes-a-map-ct-sided-the-factors-that-define-map-design , https://worldofleveldesign.com/categories/csgo-tutorials/csgo-principles-choke-point-level-design.php , https://worldofleveldesign.com/categories/csgo-tutorials/csgo-how-to-design-gameplay-map-layouts.php , https://developer.valvesoftware.com/wiki/Creating_a_Classic_Counter-Strike_Map , https://www.pcgamer.com/why-its-fun-counter-strike
* fy_iceworld: https://wwwrockpapershotgos.pages.dev/posts/the-legacy-of-fy_iceworld-counter-strikes-divisive-and-hugely-popular-custom-map , https://counterstrike.fandom.com/wiki/Rockworld , https://www.pcgamer.com/10-essential-counter-strike-source-maps
* Zombie escape: https://developer.valvesoftware.com/wiki/Zombie_Escape_Theory , https://developer.valvesoftware.com/wiki/Map_prefixes_and_suffixes
* Team Fortress: https://www.fortress-forever.com/wiki/index.php?title=Well , https://gamespy-archives.quaddicted.com/sites/www.planetfortress.com/killjoy/concguide1.htm , https://docs.momentum-mod.org/guide/gamemodes/conc/ , https://www.speedrun.com/posts/14i5l , https://shacknews.com/article/103827/threading-the-needle-the-making-of-quake-team-fortress
* Day of Defeat: https://developer.valvesoftware.com/wiki/Creating_a_Territorial_Control_Map_for_Day_of_Defeat , https://developer.valvesoftware.com/wiki/Creating_the_main_map_area , https://developer.valvesoftware.com/wiki/Day_of_Defeat , https://steamcommunity.com/app/30/discussions/0/1693843461189585012 , https://steamcommunity.com/groups/kustomkettledod
* Quake: https://www.quake3world.com/forum/viewtopic.php?p=999103 , https://quake3world.com/forum/viewtopic.php?p=989410 , https://developer.valvesoftware.com/wiki/Multi-Player_Mapping_Tips
* Valorant criticism: https://www.ggrecon.com/articles/what-s-wrong-with-valorant-maps , https://esportsinsider.com/valorant-maps-arent-fit-for-competitive-scene , https://gamerant.com/valorant-maps-controversial-icebox-design/ , https://www.vlr.gg/160726/breeze/?view=linear
* Readability: https://gamedeveloper.com/design/how-to-reduce-visual-confusion-in-your-game , https://medium.com/@xavierck/character-readability-in-team-fortress-2-and-overwatch-68c41d454465

**From memory (m):** the layouts and play details of the named maps
(`de_cpl_*`, `de_russka`, `de_season`, `de_contra`, `de_cache`'s origin, the
fun formats other than `fy_iceworld` and `ze_`, the TF league maps, the DoD
customs, the Quake duel maps), the CS timing ranges and map sizes in 2.1,
and the BSP/PVS construction practice in 2.8. They are the author's
recollection, not checked against a source; the rules in section 3 do not
depend on any single one of them.
