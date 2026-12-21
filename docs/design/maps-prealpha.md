# The five pre-alpha maps

| | |
|---|---|
| **Status** | Design briefs, v1 (2026-12-20). Each map's author fills in its "As built" table |
| **Owners** | Level design lead; one author per map |
| **Inputs** | [PREALPHA_PLAN.md](../PREALPHA_PLAN.md) §4 (the size, timing and spawn-sight bands; acceptance), [map-design-principles.md](map-design-principles.md) (the rules P1 to P46 and the motifs), [map-rules.md](map-rules.md) (what is measured), the map kit's guide (`tools/content_gen/mapgen/README.md`) |

Every map here is original. A brief names motifs from
[map-design-principles.md](map-design-principles.md) §4, never a map of
another game. Directions: +X east, +Y north; the Covenant (attackers)
start in the south, the Wardens (defenders) in the north.

## 1. What all five share

* **Size** (PREALPHA_PLAN §4.2): the playable envelope's long side is
  5,300–6,400 u and its short side 4,400–5,600 u. The MVP map was
  4,064 × 3,584 u and played at least 30% too small.
* **Spawns out of sight** (PREALPHA_PLAN §4.2, P43): no line of sight
  between the two buy zones, and none from a spawn to any place the other
  team can reach in the first 8 s. Each spawn's exits turn at least 90°
  before they open toward the map; gratings and windows count as open.
* **Three lanes, two sites, one contested mid** (P1, P3); each Nexus has a
  main entrance from the Covenant side, one from mid and the Wardens'
  rotation; at most one of them can be sealed by a 256 u wall (P25).
* **Sites differ** (P16): one tight, one open. Nexus A is warm, Nexus B
  cool (P37).
* **Movement** (P20 to P23): every main route walks; each map has three to
  six optional skill routes on one trim material, and one signature route
  named in its brief.
* **Visibility** (PREALPHA_PLAN §6): light floor 22%, mean luxel 85–150,
  mid-tone calm walls at player height, no backlit chokes.
* **Performance** (P40 to P42): lanes bend, detail is `func_detail`, at
  most one large open yard.

## 2. Ashford Keep (`ashford_keep`)

*A castle at golden hour (`sky_gold`). Outdoors: the outer ward, the inner
bailey, the west rampart, the chapel court.* Rebuilt at the new size; the
MVP layout stays as the test map `ashford_mvp`.

```text
            [ great hall: NEXUS A ]----[ keep: Warden spawn ]----[ chapel court: NEXUS B ]
              |  stair tower             (exits west and east,       |        |
   west rampart (long lane,               the keep block hides       east garden  catacomb stair
   guard alcove)                          mid from the spawn)        |        |
              |         [ gatehouse room over mid ]                  |        |
   stable row (covered  [ inner bailey: MID, well, wagon ]-----------+   catacombs (underpass)
   counter-route)       [ gatehouse, timed portcullis  ]                      |
              |                    |                                          |
   [ outer ward west ]---[ siege camp: Covenant spawn ]---[ outer ward east ]-+
```

| | |
|---|---|
| Mid | A gate-timed choke (the portcullis rises 8 s after the freeze) into a fog yard: the inner bailey, about 1,000 u across, with a well and a wagon as cover. A window room over mid in the gatehouse gives the Wardens information and can be taken from below |
| Nexus A | The great hall: tight, pillars in a ring round the throne dais, a splash nook behind the dais. Main: the stair tower at the end of the west rampart (a long lane, 2,400 u, with one guard alcove). Counter-route: the stable row under the rampart |
| Nexus B | The chapel court: open to the sky, mid-range, tombs as cover. Main: the catacombs (an underpass with one bend) from the east outer ward. From mid: the east garden |
| Spawns | The Covenant's siege camp lies outside the curtain wall; the gatehouse and the wall hide it. The Wardens start inside the keep, whose exits face west and east |
| Signature route | A fireball step from the bailey wagon to the battlement over the gate |
| Other skill routes | A crouch-jump ledge onto the well house; a strafe gap between two rampart merlons; a wind leap up the chapel's side roof |
| Light | Low warm sun from the west; torches in the hall (warm), violet lanterns in the chapel court (cool) |

## 3. Mirewood Abbey (`mirewood_abbey`)

*A ruined monastery in a marsh under a bright overcast (`sky_mire`).
Outdoors: the cloister garth, the roofless nave, the marsh boardwalk.*

```text
       [ north transept ]----[ dormitory: Warden spawn ]----[ scriptorium stair ]
              |                                                     |
   [ roofless nave: NEXUS A ]   [ cloister: arcade ring round ]   [ scriptorium: NEXUS B ]
   [ side chapel (cubby)    ]---[ the garth, MID             ]---[ gallery above        ]
              |                          |                          |
        narthex (west door)       chapter passage             flooded undercroft
              |                   (the mid choke)             (underpass, shallow water)
   marsh boardwalk (planks)              |                          |
              +-----------[ boat landing: Covenant spawn ]----- east causeway
```

| | |
|---|---|
| Mid | The cloister: a covered arcade ring round an open garden (a ring room at the scale of a fog yard). The contested choke is the chapter passage on its south side; the Covenant can also come over the west garden wall by a skill route (P18) |
| Nexus A | The roofless nave: open, a long hall with one side chapel as its cubby, fallen columns as cover. Main: the narthex, from the marsh boardwalk. A drop-down one-way from the triforium ledge |
| Nexus B | The scriptorium: tight, desks and shelves, a gallery on two sides (a catwalk loop). Main: the flooded undercroft, where water makes steps loud and storm spells electrify it |
| Spawns | The Covenant lands by boat behind the outer cellar wall. The Wardens start in the dormitory north of the cloister; its doors open to the transept and the scriptorium stair, not to the garth |
| Signature route | A strafe-jump gap across the broken boardwalk that cuts the corner to the narthex |
| Other skill routes | The garden wall into mid (a 56 u ledge from a tomb); a fireball step to the bell tower's stump over the garth; a wind leap from the undercroft's sluice to the scriptorium gallery |
| Breakables | Two wooden barricades: one on the boardwalk's side branch, one cellar door of the undercroft (P29) |
| Light | Shadowless overcast daylight outdoors; candles in the nave's chapel (warm), blue-green glass lamps in the scriptorium (cool) |

## 4. Spire of Vel'Thar (`velthar_spire`)

*A mage academy tower at night; `sky_stars` through tall windows. Indoors.*
The vertical map: three floor heights inside the two-storey limit (P24).

```text
        [ observatory stair ]----[ faculty hall: Warden spawn ]----[ lab stair (down) ]
              |                              |                            |
   [ observatory: NEXUS A ]      [ library atrium: MID          ]   [ alchemy labs: NEXUS B ]
   [ upper floor, +256    ]------[ orrery in the middle,        ]---[ lower floor, -128     ]
              |                  [ galleries at +192, balcony   ]         |
      grand west stair           [ window over mid              ]    east service stair
      (split ramp)                           |                            |
              +----------[ portal undercroft: Covenant spawn ]------------+
```

| | |
|---|---|
| Mid | The library atrium: a ring room round a great orrery, with galleries on two sides at +192 (a catwalk loop) and the librarian's balcony as the window room over mid. The contested choke is the atrium's south arch |
| Nexus A | The observatory on the upper floor: open, round the telescope's pier, sightlines across the dome. Main: the grand west stair, a split ramp. From mid: the west gallery |
| Nexus B | The alchemy labs on the lower floor: tight, vats and shelves in a ring. Main: the east service stair. From mid: a drop-down one-way through the broken atrium floor |
| Rotation | A one-way teleporter for the Wardens from behind Nexus A to behind Nexus B; it is loud (`world/teleport`). The way back is on foot |
| Spawns | The Covenant arrives in the portal undercroft below the south wall; its two ramps turn before they reach the stairs. The Wardens start in the faculty hall on the north side |
| Signature route | Two updraft pads (`trigger_push`): atrium floor to the east gallery, and lab floor to the atrium's drop-down edge |
| Other skill routes | Bookshelf tops along the atrium (56 u steps); a strafe gap between the gallery ends; a fireball step onto the orrery |
| Light | Bright interiors against the night: candles and brass in the observatory (warm), alchemical blue-green in the labs (cool), violet arcane lanterns in the atrium |

## 5. Emberforge (`emberforge`)

*A dwarven forge under a mountain; `sky_ember` up the crater shaft over the
foundry. Indoors.*

```text
       [ bellows gallery ]----[ forgemaster's hall: Warden spawn ]----[ pump room ]
              |                              |                            |
   [ great anvil: NEXUS A ]      [ foundry hall: MID, casting   ]   [ quench pools: NEXUS B ]
   [ open, the anvil block ]-----[ floor with moulds, the crane ]---[ tight, pillars, water ]
              |                  [ gantry above, a lava channel ]         |
      west mine (underpass,      [ with two bridges             ]    slag causeway (long
      then a drop into A)                    |                       lane with a cubby)
              +-------------[ ore gate: Covenant spawn ]-------------------+
```

| | |
|---|---|
| Mid | The foundry hall: a casting floor with moulds as cover, a crane gantry at +192 (a catwalk loop), and a lava channel (it hurts) crossed by two bridges no wider than 240 u of open ground. The contested choke is the south bridge head |
| Nexus A | The great anvil: open, a ring round the anvil block, bellows platforms on two sides. Main: the west mine, a tight underpass that ends in a drop-down one-way into the hall, with a stair beside it for the way back |
| Nexus B | The quench pools: tight, pillars and shallow water that storm spells electrify. Main: the slag causeway, the long lane (2,200 u) lit from the lava at its side, with one tool alcove; its counter-route is the pump tunnel |
| Spawns | The Covenant enters by the ore gate behind the slag heap; both tunnels turn before they open. The Wardens start in the forgemaster's hall |
| Signature route | A strafe-jump gap over the lava channel between the bridges |
| Other skill routes | Crane-hook crouch-jumps up to the gantry; a fireball step to a bellows platform; a boost onto a mine cart and from it to a ledge |
| Breakables | Timber shoring in the west mine that opens a second mouth into its last chamber |
| Light | Lava and forge fires (warm) with enough fill that no corner is dark; the quench pools under blue crystal lamps (cool) |

## 6. Frostmere Harbor (`frostmere_harbor`)

*A frozen port at dawn under an aurora (`sky_aurora`). Mostly indoors; the
quay is its one outdoor lane.*

```text
        [ fish stair ]----[ guild hall: Warden spawn ]----[ sail loft ]
              |                        |                        |
   [ market hall: NEXUS A ]   [ customs warehouse: MID,   ]   [ boathouse: NEXUS B on the  ]
   [ open, stalls         ]---[ harbourmaster's office    ]---[ deck of the ice-bound ship ]
              |               [ over the floor            ]         |            |
     the quay (outdoors,      [ the big door: mid choke   ]    ice cellar    frozen dock
     the long lane) and the               |                    (underpass)   (short, open)
     ropewalk beside it                   |                         |            |
              +------------[ slipway shed: Covenant spawn ]---------+------------+
```

| | |
|---|---|
| Mid | The customs warehouse: crate stacks in rows, the harbourmaster's office as the window room over mid, rafters above. The contested choke is the warehouse's big door on the south side, which rises on a timer (the map's one timed route, P19) with a wicket door beside it |
| Nexus A | The market hall: open, stalls as cover, a splash nook behind the fishmonger's counter. Main: the quay, the long outdoor lane (2,400 u) with a crane and cargo as cover breaks. Counter-route: the ropewalk, a long covered shed beside it |
| Nexus B | The boathouse: the Nexus is on the deck of a ship locked in ice, 64 u above the floor, with gangplanks on two sides and a walk round the walls (a catwalk loop); tight round the hull. Main: the ice cellar, an underpass. Second way: the frozen dock, short and open |
| Spawns | The Covenant starts in the slipway shed behind the sea wall. The Wardens start in the guild hall north of the warehouse |
| Signature route | A boost tower at the quay crane: two players reach the crane cab's ledge over the lane |
| Other skill routes | Crate-stack crouch-jumps to the warehouse rafters; a fireball step from the dock ice to the ship's stern; a strafe gap between two pier heads |
| Light | Cold bright dawn on the quay; oil lamps in the market hall (warm), ice-blue lanterns in the boathouse (cool). Snow and ice are blue-grey mid-tones, never white, so the Wardens' white reads against them |

## 7. As built

The rule values are the game's own (`map_rules`, read from
`grim_tests_bots` "map rules: every shipped map..." on the compiled maps,
2026-12-21). Mean luxel is `tools/ci/map_report.py`'s at each author's last
pass. The round shares are headless bot matches at Normal (PREALPHA_PLAN
§4.5): 20 matches a map (seeds 1000–1019, archetypes on, the nightly job's
set) with the bots of 2026-12-21 ([bots.md §10](bots.md#10-the-arsenal-v2-and-the-larger-maps-pre-alpha)
and the three fixes of that day in §5: the aim at what shows of a target,
the carrier's weapon, the walk round an obstacle with a dagger); the
Covenant's share of each site's rounds follows in brackets. With the MVP's
bots they were 51.7%, 63.3%, 57.1%, 58.8% and 55.5%.

| Map | Envelope (u) | Covenant to A / B (s) | Wardens to A / B (s) | Rotation (s) | Mid lead (s) | Longest sightline (u) | Spawn sight | Mean luxel | Covenant round share |
|---|---|---|---|---|---|---|---|---|---|
| `ashford_keep` | 5,544 × 4,488 | 26.6 / 26.5 | 10.9 / 12.1 | 17.3 | 4.6 | 3,487 (one lane over 3,000) | 0 / 0 | 97.4 | 57.0% of 456 rounds (A 48.0%, B 64.1%) |
| `mirewood_abbey` | 5,696 × 4,712 | 25.1 / 26.5 | 10.6 / 11.4 | 21.5 | 4.1 | 2,850 | 0 / 0 | 103.4 | 55.1% of 443 rounds (A 50.8%, B 60.8%) |
| `velthar_spire` | 5,704 × 5,448 | 26.8 / 26.9 | 12.1 / 13.0 | 19.1 | 4.5 | 2,831 | 0 / 0 | 92.7 | 61.6% of 474 rounds (A 65.7%, B 56.2%) |
| `emberforge` | 5,896 × 5,512 | 27.0 / 27.2 | 10.9 / 11.2 | 18.4 | 3.4 | 2,852 | 0 / 0 | 88.8 | 43.5% of 448 rounds (A 39.4%, B 48.7%) |
| `frostmere_harbor` | 5,704 × 5,064 | 26.4 / 25.5 | 10.9 / 11.9 | 20.2 | 3.8 | 2,835 | 0 / 0 | 95.7 | 53.0% of 436 rounds (A 68.7%, B 41.7%) |

Spawn sight is the two rules `spawn_sight_buy_zones` and
`spawn_sight_early_reach`: lines between the buy zones, and lines from a
spawn to a place the other team reaches in its first seconds. The MVP's map
(now the test map `ashford_mvp`) measured 3,936 × 3,456 with 92 lines
between the spawns.

Known deviations, each recorded in its layout module's docstring:

* **P25** (one wall seals at most one entrance per site): Mirewood's
  scriptorium (B) has two sealable entrances, kept for balance.
* **P1** (three entrances per site): Mirewood's B has two open entrances and
  a breakable third.
* **Strafe gaps** are 220 wide on Mirewood, Vel'Thar, Emberforge and
  Frostmere (the kit's corrected width); Ashford Keep has none.
* **Skill routes** are checked against the movement metrics by numbers; none
  was timed by a player.
* **Mirewood Abbey's B** (the scriptorium) went to the Covenant in 77.5% of
  its rounds with the stage C bots. The cause was the bots, not the map
  (bots.md §5, 2026-12-21: a bot aimed at the hidden chest of an enemy whose
  head showed over a parapet; a carrier fought with the seed in its hand).
  With them corrected B is at 60.8% (seeds 1000–1019) and 70.7% (seeds
  2000–2019), 66.4% over the 40 matches, the map at 60.0%. A redesign of B
  tried the same day (a loft with a parapet over the parlour, a 192 west
  door, a second Warden door onto the gallery) measured 74.2% at B and 64.4%
  for the map over the same 40 matches and was not kept.
* **Sites over 64%** in the 20-match run: Frostmere Harbor's A (68.7% of 182
  rounds; B 41.7%) and Vel'Thar's A (65.7% of 271). In the 12-match run with
  the stage C bots they were at 59.6% and 57.1%: a site's share moves by
  several points between runs of this size and between bot versions, so no
  layout was changed for them. Each map as a whole is inside 35–65%.
* **Frostmere Harbor's fish loft drop** (128 u into site A) is not used by
  bots: the navmesh has no off-mesh links (bots.md §10).
