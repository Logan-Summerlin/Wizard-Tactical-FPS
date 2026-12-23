# The five pre-alpha maps

| | |
|---|---|
| **Status** | v2 (2026-12-23): all five maps rebuilt compact after the lead's playtest (D-42). Each section describes the map as built |
| **Owners** | Level design lead; one author per map |
| **Inputs** | [PREALPHA_PLAN.md](../PREALPHA_PLAN.md) §4 (the size, timing and spawn-sight bands; acceptance), [map-design-principles.md](map-design-principles.md) (the rules P1 to P49 and the motifs), [map-rules.md](map-rules.md) (what is measured), the map kit's guide (`tools/content_gen/mapgen/README.md`) |

Every map here is original. A brief names motifs from
[map-design-principles.md](map-design-principles.md) §4, never a map of
another game. Directions: +X east, +Y north; the Covenant (attackers)
start in the south, the Wardens (defenders) in the north.

## 1. What all five share

* **Fast contact** (P5, [map-rules.md](map-rules.md) 2): two teams that
  rush see each other after 7 to 10 s in at least two places, and meet in 3
  to 5 separate places within 15 s.
* **Close sites, small map** (PREALPHA_PLAN §4.2, P6): the Covenant runs to
  either Nexus in 12 to 18 s, the Wardens in 5 to 10 s; the playable
  envelope is 2,800-4,200 x 2,200-3,500 u. No massive rooms (P47).
* **Overlapping routes** (P1): mid ties into both lanes on both sides of
  the front, so an attack on one site can turn into one on the other late;
  going through mid costs at most 4 s more.
* **Spawns out of sight** (P43): no line of sight between the two buy
  zones, and none from a spawn to any place the other team can reach in the
  first 7 s. Each spawn's exits turn at least 90° before they open toward
  the map; gratings and windows count as open.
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
* **Rich rooms** (P48, P49): walls with a base course and a frieze, floors
  and ceilings of their own, a landmark built for each area; more than 28
  different textures a map, none of it in the way of a fight.
* **Performance** (P40 to P42): lanes bend, detail is `func_detail`.

## 2. Ashford Keep (`ashford_keep`)

*A castle stormed at golden hour (`sky_gold`), half of it outdoors: the
barbican, the ward, the tilt yard, the chapel court, the bailey, the rampart
and the garden.* Rebuilt on 2026-12-23: compact and plain to read, because it
is the first map a player sees. The MVP layout stays as the test map
`ashford_mvp`.

```text
  [ kitchen ]==[ cellar   ]==[ undercroft (-128) ]==stair==[ great hall:       ]==[ armoury ]
      |        [ larder's hatch ]                          [ NEXUS B (roofed,  ]      |
      |             |                                      [ cool)             ]      |
      |             |                                          | buttery              |
  [ barbican: ]     +----------[ inner bailey: MID         ]---+---store---+          |
  [ Covenant  ]                [ well, wagon | wall | oak  ]                [ keep: Warden spawn ]
  [ spawn     ]     +--guard---[ arch, breach, arch        ]-------lodge---+          |
      |             |              |  rampart (+176)   |                   |          |
  [ outer ward, market ]==stair====+===================+====stair======[ garden, fountain ]
      |                            | postern           | cloister          |          |
  [ gatehouse ]==[ tilt yard, trebuchet ]==A gate==[ chapel court: NEXUS A ]==[ chapel ]
                                                   [ (open, warm)          ]
```

| | |
|---|---|
| Mid | The inner bailey, 896 x 1,024, cut in two by a broken curtain wall: an arch at either end (192 wide) and a breach in the north that only a skill route crosses. The rampart looks down on it from the south. The cloister leads on to A, the buttery to B |
| Nexus A | The chapel court: open to the sky, warm, mid-range; the founder's plinth, his tomb house and two tomb chests as cover before the chapel's rose window. Main: the ward, the gatehouse passage and the tilt yard. A balcony of the rampart hangs over it |
| Nexus B | The great hall: roofed, cool, close; four pillars and long tables before the throne dais. Main: the kitchen, then the wine cellar or the larder's hatch, the vaulted undercroft and the crypt stair |
| Spawns | The Covenant holds the barbican behind the outer gate it has broken with its ram; doors south to the ward and north to the kitchen. The Wardens start in the keep's solar, with doors south to the garden and north to the armoury |
| Signature route | The breach: two crouch-jump ledges (56) over the curtain wall's stump (112) |
| Other skill routes | A 220 strafe jump from the balcony onto the tomb house over Nexus A; the gap in the rampart's parapet (a 176 drop into the bailey); the royal stand in the tilt yard (a 56 ledge) |
| Breakables | None |
| Light | Warm sun from the north-west, falling steeply enough to reach the yards' floors; torches, hearths and lanterns in the rooms (warm); moon-coloured fills, arcane lanterns and crystal braziers in the great hall and the undercroft (cool) |

## 3. Mirewood Abbey (`mirewood_abbey`)

*A ruined monastery on the edge of a marsh under a bright overcast
(`sky_mire`), half outdoors: the graveyard, the cloister garth, the roofless
nave, the marsh walk. Rebuilt on 2026-12-23: compact, an arcade ring at mid, a
flooded low route under it.*

```text
  [ refectory: Warden spawn ]====[ warming house ]====[ library ]====[ scriptorium:  ]
        |                         |            |                     [ NEXUS B       ]==[ marsh north ]
     vestry ----------------------+            |                     [ (tight, cool) ]    |  |     |
        |                                      |                            |             |  |     |
  [ roofless nave: ]             [ cloister: arcade ring ]=========[ parlour (u) ]=window=+  |   broken
  [ NEXUS A        ]             [ round a garth with a  ]                            boathouse  jetty
  [ (open, warm)   ]====slype====[ fountain, MID (u)     ]                                   |   (gap)
        |    |            |                    |                                             |     |
        |  boards         |                    |                                             |     |
        |    |            |                    |                                             |     |
        |   [ physic garden ]            [ sacristy ]=====[ larder ]=====================[ marsh south ]
        |           |                          |                                                |
  [ narthex ]==[ infirmary ]=======[ chapter house (u) ]=====[ graveyard: Covenant spawn ]==lych-gate

  (u): a way into the flooded undercroft under mid
```

| | |
|---|---|
| Mid | The cloister, 960 x 960: a covered arcade ring round a small garth whose fountain hides one half from the other; the ways in lie at offset corners. The contested choke is the east side of the garth. Under its south half runs the low route, a flooded undercroft from the chapter house to the parlour, where storm spells electrify the water |
| Nexus A | The roofless nave: long, open to the sky, warm; broken piers, fallen drums and a tomb as cover, a great window over the choir. Main: the chapter house, the infirmary and the narthex. Through mid: the slype |
| Nexus B | The scriptorium: tight, indoors, cool; book presses cut it into three aisles. Main: the marsh walk, past the boathouse, to the east door. Through mid: the parlour. The Wardens come by the library |
| Spawns | The Covenant enters by the graveyard, with ways out west (chapter house) and north (lych-gate). The Wardens start in the refectory, with doors south (vestry, A) and east (warming house, mid and B) |
| Signature route | A 220 strafe jump across the broken jetty outside the boathouse |
| Other skill routes | The parlour window (56 crouch-jump); three crouch-jumps up to the nave's triforium; a book press in the scriptorium; the undercroft's dry ledge; the drop through the hole in the garth |
| Breakables | One: the boarded arch from the physic garden into the south nave (P29) |
| Light | Bright overcast with a veiled sun outdoors; braziers and candles in the nave (warm), blue-green lamps in the scriptorium (cool), green in the undercroft |

## 4. Spire of Vel'Thar (`velthar_spire`)

*A mage academy tower at night; `sky_stars` through tall windows. Indoors.*
The vertical map: four floor heights inside the two-storey limit (P24),
labs -128, students 0, masters +96, gallery and observatory +176.

```text
   [ porch (T) ]----------[ clock landing ]----[ faculty: Warden spawn ]----[ herb garden (t) ]
         |                  |     |      +------[ portrait gallery ]----------+      |
   [ observatory:  ]        |  [ north stacks ]                                [ cellar stair ]
   [ NEXUS A, +176 ]      stair up   |                                               |
   [ telescope     ]--star--[ library atrium: MID, 0   ]                     [ labs:          ]
         |         passage  [ orrery on a drum of books ]--[ stores ]--stair-[ NEXUS B, -128  ]
         |                  [ ring gallery +176         ]       +------hatch-[ still, basin   ]
   [ grand stair ]                   |                                               |
         |                     south stacks                                  [ sigil chamber ]
         +---passage--[ study ]--[ rotunda ]----[ cloak hall ]                       |
         |               |                         |    |                    [ rune corridor ]
   [ dormitory ]---------+                         |    +----[ lecture hall ]--------+
         +----------[ portal crypt: Covenant spawn ]
```

| | |
|---|---|
| Mid | The library atrium, 896 x 896: a ring gallery at +176 round a drum of books that carries the orrery. Two walls of shelves tie the drum to the gallery, so the floor is two aisles. One stair to the gallery from each half. The contested choke is the west aisle |
| Nexus A | The observatory at +176: open, round the telescope's pier. Main: the grand stair. From mid: the gallery and the star passage |
| Nexus B | The alchemy labs at -128: tight, between the still, racks, benches and a water basin. Main: the rune corridor through the sigil chamber. From mid: the stores, by the stair or by the hatch (a drop) |
| Rotation | Behind mid: porch, clock landing, portrait gallery, herb garden. A one-way teleporter from the porch (T) to the herb garden (t) shortens the way from A to B; the way back is on foot |
| Spawns | The Covenant arrives through a portal in the crypt; its doors lead west and east. The Wardens start in the faculty hall; both its doors lead away from mid |
| Signature route | The updraft pad (`trigger_push`) in the library's south aisle, up to the south gallery |
| Other skill routes | A 220 strafe jump over the gallery's stair opening; crouch-jump ledges beside the grand stair; a jump from the east gallery onto the orrery's drum; an updraft pad from the labs back up through the hatch |
| Light | Bright interiors against the night: candlelight and brass in the observatory (warm), blue with glowing flasks in the labs (cool), violet in the library, the crypt and the rune corridor; moonlight through the oculus and the dome's slit |

## 5. Emberforge (`emberforge`)

*A dwarven forge under a mountain; `sky_ember` down three shafts (the ore
yard, the furnace, the causeway). Indoors. Rebuilt on 2026-12-23: compact,
carved, no big empty hall.*

```text
  [ bellows gallery ]-----[ rune hall: Warden spawn ]-----[ pump room, water wheel ]
          |        \                                      /            |
          |         +----------[ the hoard ]-------------+             |
  [ great anvil:   ]                 | arch                    [ quench pools:   ]
  [ NEXUS A (open, ]==anvil run==[ foundry: MID          ]==run==[ NEXUS B (tight, ]
  [ warm)          ]             [ blast furnace, lava   ]       [ cool, -64)      ]
          |                      [ channel, two bridges  ]--crane walk   |
   shoring (+64)                 [ and the crane walk    ]      |     valve room, window
          |                         |               |           |        |
   drift, timber cut ==[ crusher ]==[ tally ]==[ press ]==[ stair ]  causeway, slag trench
          |                 |                       |  \                 |
   minehead ==adit==[ ore yard ]==[ ore gate: ]==[ slag yard ]==culvert== boiler room
                                  [ Covenant  ]          (pump tunnel: press to boiler room)
```

| | |
|---|---|
| Mid | The foundry, 1,024 x 928, round a blast furnace that blocks the view through it. A lava channel (it hurts) with two bridges, 192 and 128 wide; the crane walk crosses it at +160. The contested choke is the west bridge |
| Nexus A | The great anvil: warm, open, a ring round the anvil's dais, with a hearth, a king's niche and a bellows platform (+128). Main: the mine, through two caverns and up a wooden stair to +64, then down corner steps into the hall |
| Nexus B | The quench pools: cool, tight, four steps down, round the quench vat, with columns and a stone tank. Main: the boiler room, then the causeway beside its slag trench, then the valve room or its window. Counter-route: the pump tunnel from the press |
| Spawns | The Covenant enters by the ore gate, whose two doors open sideways on the ore yard and the slag yard. The Wardens start in the rune hall, with doors west and east |
| Signature route | A 220 strafe jump over the lava at the channel's west end |
| Other skill routes | Two pig-iron steps up to the crane walk; the valve window (56 crouch-jump); a fireball jump onto the bellows platform |
| Breakables | None |
| Light | Forge fires and lava (warm) with a fill light in every room; the quench side under ice-blue lanterns and crystals (cool). Rune strips on the walls: ember to A, ice blue to B |

## 6. Frostmere Harbor (`frostmere_harbor`)

*A frozen port at dawn under an aurora (`sky_aurora`). Half outdoors: streets,
a square and a quay between timber houses.*

```text
   [ chandlery ]------------------[ harbour-master: Warden spawn ]---------[ keepers' yard ]
        |      \                                                          |       |
        |    chandlers' row --[ sailmaker, sail loft +176 ]------- keepers' lane   |
   [ market hall: ]  |                      |                       |       |      |
   [ NEXUS A      ]--+-- market row --[ harbour square: MID ]-------+--- net passage --[ boathouse:    ]
   [ gallery +176 ]                   [ fountain | bridge   ]                          [ NEXUS B, ship ]
        |                             [ (+176) above        ]        ice cellar -------[ ice -64       ]
   [ forecourt ]                         |              |            (-176)                   |
        |                          coopers' row    customs row --------+                 [ basin ]
   [ chart room ]---- ledgers ------------+---[ customs  ]---+                                |
        |                                 |   [ house,   ]   +------[ fish house ]--------[ quay ]
   [ ropewalk ]                           |   [ loft +176]   |                                |
        |                                 |                  |                                |
   [ cooperage ]--------------------------+          [ customs yard ]-------------------------+
        +------------[ cove: Covenant spawn ]----------------+
```

| | |
|---|---|
| Mid | The harbour square, 960 x 672, bent by the covered bridge that crosses it from south to north: the frozen mermaid fountain in the west half, the herring seller's hut in the east half. The contested choke is the space under the bridge's arches |
| Nexus A | The market hall: open, stalls and fish counters round an inlaid floor, a great hearth. Main: cooperage, ropewalk, chart room and forecourt. From mid: Market Row, or the bridge and the sail loft to the gallery |
| Nexus B | The boathouse with the ship frozen in: her deck and the walkways are 64 u above the ice, the hull is the cover. Main: the quay and the basin, through the water gate or along the landing stage; the fish house is the covered way beside the quay. From mid: the net passage; from Customs Row the ice cellar |
| High route | Customs loft, covered bridge, sail loft, link bridge, gallery: at +176 from one half of the map to the other and into A |
| Spawns | The Covenant lands in a cove beside its beached longship. The Wardens start in the harbour-master's hall |
| Signature route | The market climb: a crouch-jump, a jump and a crouch-jump over the fish counters up to the gallery behind the Wardens' hold |
| Other skill routes | A crate climb in Coopers' Row into the customs loft; the gap in the bridge's parapet, a drop beside the fountain; the base of the quay crane |
| Light | Low rose-gold sun and a bright aurora on the streets; amber hearths, chandeliers and windows in the houses (A warm), ice-blue lanterns in the boathouse and the cellar (B cool). Snow and ice are blue-grey mid-tones, never white, so the Wardens' white reads against them |

## 7. As built

The rule values are the game's own (`map_rules`, read from
`grim_tests_bots` "map rules: every shipped map..." on the compiled maps,
2026-12-23); mean luxel and textures are `tools/ci/map_report.py`'s. The round
shares are headless bot matches at Normal (PREALPHA_PLAN §4.5): 24 matches a
map (`bot_matches.py`, seeds from 2000 on, archetypes on) with the bots of
2026-12-23 ([bots.md §4](bots.md#4-team-plans)); no bot got stuck and no round
stood still. A site's share follows in brackets.

| Map | Envelope (u) | Covenant to A / B (s) | Wardens to A / B (s) | Rotation (s) | Mid lead (s) | First contact (s); areas | Longest sightline (u) | Mean luxel | Textures | Covenant round share |
|---|---|---|---|---|---|---|---|---|---|---|
| `ashford_keep` | 3,384 × 3,272 | 13.0 / 12.4 | 7.9 / 7.5 | 11.9 | 0.3 | 7.1; 4 | 2,250 (one lane over 2,200) | 110.8 | 84 | 56.5% of 503 rounds (A 51.4%, B 60.1%) |
| `mirewood_abbey` | 3,176 × 3,096 | 14.7 / 13.3 | 5.7 / 7.2 | 10.8 | 1.7 | 7.3; 5 | 2,375 (one lane) | 111.4 | 75 | 53.7% of 510 rounds (A 48.6%, B 58.6%) |
| `velthar_spire` | 3,240 × 3,080 | 12.6 / 14.0 | 8.0 / 7.9 | 12.5 | 0.3 | 7.1; 4 | 2,188 | 91.4 | 72 | 44.8% of 581 rounds (A 46.6%, B 42.6%) |
| `emberforge` | 3,424 × 3,296 | 13.4 / 13.9 | 6.8 / 7.8 | 11.0 | 1.7 | 7.1; 5 | 2,408 (one lane) | 89.4 | 71 | 51.7% of 538 rounds (A 45.0%, B 60.2%) |
| `frostmere_harbor` | 3,304 × 3,240 | 13.5 / 14.5 | 7.6 / 7.9 | 12.2 | 0.9 | 7.4; 4 | 2,181 | 118.3 | 82 | 55.8% of 523 rounds (A 58.9%, B 52.1%) |

On every map the two spawn-sight rules (between the buy zones, and from a
spawn to a place the other team reaches in its first seconds) count 0 lines.
`tools/ci/map_report.py` draws `pace.png`, who is first in every room and
where two rushes meet.

The first pre-alpha maps (until 2026-12-22, D-41) were 5,500-5,900 u long;
the Covenant took 25 to 27 s to a site and the Wardens led at mid by 3.4 to
4.6 s.

Known deviations, each recorded in its layout module's docstring:

* **P25** (one wall seals at most one entrance per site): the compact maps'
  doorways are 128 to 224 u wide, so one 256 u wall seals any single one of
  them; only Mirewood's south nave (288) and Frostmere's water gate (288) are
  wider. Every site keeps at least two other ways in.
* **P7**: the doors along Mirewood's A lane and its lych-gate are 160, under
  the 192 of a main choke; Frostmere's sea door and a hatch are 96.
* **P34**: Frostmere's house fronts are plain boards, but painted red and
  blue, as the theme asks.
* **Skill routes** are checked against the movement metrics by numbers; none
  was timed by a player. Strafe gaps are 220 u wide.
* **Bots do not use scopes** ([bots.md §10](bots.md#10-the-arsenal-v2-and-the-larger-maps-pre-alpha)).
  In one of 537 rounds of an earlier run on Ashford Keep two lances missed
  each other for 30 s while nobody moved.
