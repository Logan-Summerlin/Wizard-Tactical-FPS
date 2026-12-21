# Open decisions

| | |
|---|---|
| **Status** | Living document; v1 (2026-12-14), Phase 0 |
| **Owner** | Producer (keeps it current); each decision has its own owner |
| **Inputs** | [PROJECT_PLAN §23](../PROJECT_PLAN.md#23-open-decisions), Phase 0 design work (this folder) and ADRs |

This file tracks every decision that is still open, with an owner, a deadline
and the evidence needed to make it. When a decision is made it is marked
**DECIDED** here with a short record, and if it has lasting architectural
consequences it also gets an ADR ([docs/adr/](../adr/README.md)).

Owners are roles (PROJECT_PLAN §20), never names. Deadlines are phase gates;
nominal dates follow the §19.2 roadmap (Phase 0 from 2027-01-04, 60 days;
Phase 1, 120 days; Phase 2, 90 days; Phase 3 and 4, 150 days each):

| Gate | Nominal date |
|---|---|
| Phase 0 gate (Spikes) | 2027-03-05 |
| Phase 1 gate (First Light) | 2027-07-03 |
| Phase 2 gate (First Blood) | 2027-10-01 |
| End of Phase 3 (Vertical slice) | 2028-02-28 |
| End of Phase 4 (Closed alpha) | 2028-07-27 |

## 1. PROJECT_PLAN §23 decisions

| # | Decision | Status | Outcome or recommendation | Owner | Needed by |
|---|---|---|---|---|---|
| D-1 | Business model | Open | Recommendation: low-price premium at launch; revisit free-to-play after launch | Producer, with game designer and community lead | End of Phase 3 |
| **D-2** | **Archetypes** | **DECIDED** (2026-12-14) | **Hybrid archetypes, with the `mp_archetypes 0` Classic rule set for leagues** | Game designer, technical director, producer | Phase 0 gate |
| D-3 | Ranked matchmaking at launch | Open | Recommendation: community servers plus official casual at launch; ranked within 3 months | Producer, network and server engineer | Phase 4 |
| D-4 | Platforms at launch | **DECIDED for the MVP 2026-12-15**, [ADR-0019](../adr/ADR-0019-offline-mvp.md); launch platforms still open | MVP builds: Windows 10 and later, and Linux. For launch, recommendation: Windows plus Linux/Steam Deck. The GL backend (now **GL 4.1 core**, ADR-0004) is required for CI and Linux anyway. See also D-16 | Technical director, producer | Phase 3 |
| D-5 | Client anti-cheat vendor | Open | Recommendation: EOS Anti-Cheat (free, cross-store, Linux support) | Network and server engineer, producer | Phase 4 |
| D-6 | Bunny-hop default | **DECIDED (provisional) for the MVP 2026-12-15**, [ADR-0019](../adr/ADR-0019-offline-mvp.md) | Recommendation: `sv_bhop_cap 1.15` **with** the proposed landing penalty (D-12). Paper numbers: +9% average speed over running with the Dagger, +13% with the Stormcaller ([movement-metrics.md §4.4](movement-metrics.md#44-bunny-hopping-table-g)). Playtest 1.15/penalty, 1.0/penalty and 1.15/no penalty **MVP: `sv_bhop_cap 1.15` with the landing penalty; re-check in MVP playtests.** **Pre-alpha (2026-12-21, the lead): `sv_bhop_cap 1.20`, landing penalty kept** ([arsenal-v2.md §5](arsenal-v2.md#5-movement-d-6-revised)). | Game designer, gameplay engineer (movement) | Phase 2 gate |
| D-7 | Friendly fire default | **DECIDED (provisional) for the MVP 2026-12-15**, [ADR-0019](../adr/ADR-0019-offline-mvp.md) | Reduced: 33% direct, 50% area, used by [sunder-rules.md §8](sunder-rules.md#8-team-damage-and-team-kills); bots avoid team damage. Confirm in MVP playtests and Phase 3 5v5 nights | Game designer | Phase 3 |
| D-8 | Voice chat | Open | Recommendation: in-house Opus (cross-store, server-moderated) | Network and server engineer | Phase 4 |
| **D-9** | **Open-source the engine** | **DECIDED** (2026-12-14) | **Closed engine, open modding SDK; revisit after launch** | Technical director, producer | Phase 0 gate |
| D-10 | Final title and faction names | Open; placeholders kept in MVP builds ([ADR-0019](../adr/ADR-0019-offline-mvp.md)) | Naming exercise plus a trademark search on the shortlist | Producer (with legal counsel) | End of Phase 3 |
| **D-30** | **Map compiler** (plan §23 #11) | **DECIDED** (2026-12-15), [ADR-0018](../adr/ADR-0018-roadmap-scope.md) | **Keep the ericw-tools bridge; no native compiler is scheduled.** It returns if a needed lighting or visibility feature cannot be produced, a full compile of a launch map exceeds 10 minutes, or ericw-tools can no longer be given to modders | Technical director, tools engineer | Decided |
| D-31 | Menu layout (plan §23 #12) | **DECIDED 2026-12-15**, [ADR-0019](../adr/ADR-0019-offline-mvp.md) | **Anchor layout as in the HUD; no Clay.** The Clay library only if a menu needs flow layout | UI/UX designer, client engineer | Phase 2 |
| D-32 | Server list and accounts (plan §23 #13) | Open, leaning to the recommendation | Store platform services; a master server or back end of our own only where the game ships without them, in a separate repository | Producer, network engineer | Phase 4 |
| D-33 | In-game tuning editor, the Spell Workbench (plan §23 #14) | Open | Definition reload and the generated design reports first; decide from playtest tuning experience | Game designer, tools engineer | Phase 2 gate |

### D-2 record: hybrid archetypes with a Classic rule set

* **Decision:** ship six archetypes, each with one passive and one free signature
  spell per round, on top of a shared arsenal. Leagues and purists use the
  Classic rule set, `mp_archetypes 0`: no passives, no signatures, everyone
  carries the Dagger.
* **Why:** archetypes give identity, utility play and a reason to come back
  (§2.3, the Valorant-style "small signature" without full hero kits), while
  the shared arsenal keeps the Counter-Strike-style economy and gunplay as the
  core. The Classic switch costs almost nothing (passives are a modifier list,
  signatures are one item slot) and removes the strongest objection from
  competitive purists.
* **Consequences:** [archetypes.md](archetypes.md) defines all six and their
  Classic behaviour; [modes.md](modes.md) ships a `sunder_classic` bundle; Phase 3
  ships Wizard and Warlock, Phase 4 the other four. Balance work covers both rule
  sets (for example the Marked breakpoints only exist with archetypes on).
* **Revisit if:** telemetry shows one archetype above 30% pick rate or a 5-point
  win-rate swing, or leagues reject the Classic rule set in Phase 4–5 playtests.

### D-9 record: closed engine, open modding SDK

* **Decision:** Grimoire stays proprietary. Players and community servers get
  an open modding SDK: the TrenchBroom game configuration and FGD, `grimc`,
  `texc`, `modelc`, `pakc`, GDF schemas and documentation (Phase 5).
* **Why:** owning the engine IP is one of the reasons to build it (ADR-0002);
  a permissive or GPL release now would add licence review and support load
  during production. The modding culture of pillar 6 needs tools and formats,
  not engine source. All runtime dependencies are permissive (no GPL linkage),
  so the decision can be revisited at any time without re-licensing work.
* **Consequences:** GPL tools (TrenchBroom, ericw-tools) stay separate programs,
  never linked ([third_party/LICENSES.md](../../third_party/LICENSES.md)); file
  formats are documented publicly ([formats.md](formats.md)) so the SDK can ship
  them; `sv_pure` and pack checksums protect competitive play from modified
  content.
* **Revisit:** after launch (Phase 6), or earlier if a platform or community
  partner makes source access a condition.

## 2. Decisions raised by the Phase 0 design work

| # | Decision | Status | Options and recommendation | Owner | Needed by |
|---|---|---|---|---|---|
| **D-11** | Low-speed friction trap in pmove | **DECIDED 2026-12-14 (technical director): fix B** | `sv_accelerate_min_speed` (REPLICATED, default 120 u/s) floors the ground-acceleration *rate*; the target stays the wish speed. Running feel is unchanged; every slow state reaches its target in 0.08-0.28 s ([movement-metrics.md §2.1](movement-metrics.md#21-low-speed-friction-trap-blocking-bug-in-the-plans-constants)). Implemented in pmove v1 and covered by golden tests | Gameplay engineer (movement), game designer | Done (Phase 1) |
| D-12 | Landing penalty definition | **DECIDED (provisional) 2026-12-14** | Adopted the proposal as the pmove v1 default: 0.5 s timer from 0.80x to 1.0x, scaling ground wish speed and the next jump's bunny-hop cap; cvars `sv_landing_time` (0.5) and `sv_landing_slow` (0.80), gated by `sv_landing_penalty`. Numbers to be confirmed by the movement feel panel together with D-6 | Gameplay engineer (movement), game designer | Feel panel at the Phase 1 gate |
| D-13 | Slope ground model (ramp launches) | **DECIDED 2026-12-14** | Model B (horizontal ground velocity clipped per tick), implemented in pmove v1; launch speeds match the sheet within 1 u/s ([spike-b.md](spike-b.md)) | Gameplay engineer (movement) | Done (Phase 1) |
| D-14 | Accurate-speed comparison | **DECIDED 2026-12-15**, [ADR-0019](../adr/ADR-0019-offline-mvp.md) | Crouch speed (0.34×) equals the accurate threshold (34%) exactly; compare with a +0.5 u/s tolerance so crouch-walking is accurate **Decided: +0.5 u/s tolerance (implemented with the spread tables, MVP M2).** | Gameplay engineer (spells), game designer | Spread implementation (Phase 2) |
| D-15 | Enemy damage cancels plant and Seal channels | **DECIDED (provisional, on) for the MVP 2026-12-15**, [ADR-0019](../adr/ADR-0019-offline-mvp.md) | The plan says minions interrupt channels by dealing damage; read as a general rule (`mp_channel_interrupt_on_damage 1`) with the 50% Seal checkpoint as the counterweight. Alternatives: off (Counter-Strike style) or a stall instead of a cancel. Playtest **MVP: on, with the 50% Seal checkpoint; re-check in MVP playtests.** | Game designer | Phase 3 5v5 nights |
| D-16 | Minimum OS given Windows 10's end of support | **DECIDED 2026-12-15**, [ADR-0019](../adr/ADR-0019-offline-mvp.md) | **Keep Windows 10 as the minimum** (the 2 GB audience requires it); MVP builds target Windows 10 and later, and Linux. Background: Windows 11 needs 4 GB, so the 2 GB audience runs Windows 10 (out of consumer support from October 2026) or Linux | Technical director, producer | With D-4 (Phase 3) |
| D-17 | Stormcaller range falloff versus §9.15 | **DECIDED (provisional) for the MVP 2026-12-15**, [ADR-0019](../adr/ADR-0019-offline-mvp.md) | 0.98 per 500 u ends the 3-bolt body kill at 1,905 u and the hooded one-shot at 2,716 u. Accept as long-range softening and update §9.15, or use 0.99 per 500 (3,829 u and 5,460 u) ([ttk-tables.md §10](ttk-tables.md#10-balance-targets-check-915)) **MVP: keep 0.98 per 500 u (Stormcaller and Lancet) as long-range softening; §9.15 is updated if playtests confirm it.** | Game designer | Phase 2 (Stormcaller is a Phase 2 item) |
| D-18 | Longbow stomach one-shot | **DECIDED (provisional) for the MVP 2026-12-15**, [ADR-0019](../adr/ADR-0019-offline-mvp.md) | 88 × 1.25 = 110 one-shots unwarded stomachs, against "two body shots". Accept, or lower to 79 damage **MVP: keep 88 damage; the stomach one-shot is accepted; re-check in MVP playtests.** | Game designer | Phase 2 (Longbow is a Phase 2 item) |
| D-19 | Damage numbers missing from the plan | **DECIDED (provisional) for the MVP 2026-12-15**, [ADR-0019](../adr/ADR-0019-offline-mvp.md) | Melee ward penetration (85%), Thunder Rune (60%) and Dragonfire (50%) ward penetration, Arcane Darts burst spacing, Shield Bash and Thrall intervals, spread tables for every item except the Stormcaller, recharge times, and **range falloffs for the wands, Thunder Rod, Lancet and cones**. The falloffs chosen in `content/defs/items.gdf` are strong: the Warden Wand's 3-bolt body kill holds only within 191 u and the Censer's one-blast kill within 82 u ([ttk-tables.md §6.2](ttk-tables.md#62-every-item-with-a-falloff), [§11](ttk-tables.md#11-assumptions-values-not-given-in-the-plan)) **MVP: the values in `items.gdf` and the ttk-tables §11 assumptions are the starting numbers, tuned in playtests.** | Game designer | Phase 2 (melee, Phase 2 items); Phase 3–4 (utility, signatures) |
| D-20 | Effect primitives missing from §10.3 | **Plan text applied 2026-12-15** (numbers open: D-19) | Melee parameters on `Hitscan`, a `Guard` status (Bulwark), a flash target selector (Sunburst), a draw resource (Longbow, Greater Fireball) ([spell-list-v1.md §9](spell-list-v1.md#9-gaps-found-while-mapping-items-to-primitives)) | Gameplay engineer (spells) | Phase 2 (melee, draw); Phase 3–4 (Guard, flash) |
| D-21 | Economy details | **DECIDED for the MVP 2026-12-15**, [ADR-0019](../adr/ADR-0019-offline-mvp.md) | Ward top-up price (full or pro-rated) and `mp_starting_loss_level` (0 by default; 1 if pistol winners sweep rounds 1–3 more than 85% of the time) ([economy.md §7](economy.md#7-anti-snowball-analysis)) **Decided for the MVP: full-price ward top-up; `mp_starting_loss_level 0`. Revisit from playtests (telemetry is not in the MVP).** | Game designer | Phase 3 telemetry |
| D-22 | Short formats for casual Sunder and Spellbook | **DECIDED for Sunder 2026-12-15**, [ADR-0019](../adr/ADR-0019-offline-mvp.md); Spellbook open | Proposals: casual Sunder MR8 (first to 9), Spellbook MR6 (first to 7) ([modes.md](modes.md)) **Decided for Sunder: MR8 (first to 9) is the MVP menu's short match, next to MR12.** | Game designer | Phase 4 |
| **D-23** | **OpenGL floor** | **DECIDED** (2026-12-14), [ADR-0004](../adr/ADR-0004-sokol-gfx-rhi.md) | **GL 4.1 core instead of GL 3.3**: the pinned sokol_gfx and sokol-shdc no longer support GL 3.3. No minimum-spec GPU is affected | Technical director, rendering engineer | Phase 0 |
| D-24 | Air acceleration creeps up non-standable slopes | **DECIDED (provisional) 2026-12-14** | Keep: holding forward climbs slopes under about 67° slowly (77 u in 4 s on 46-50°), which is what the §7.5 air acceleration produces and what makes surfing work. Map rule: a surface meant to stop players must be ≥ 70° or backed by a `clip` brush ([spike-b.md §3.3](spike-b.md)). Re-check with the feel panel | Gameplay engineer (movement), level design lead | Feel panel (Phase 1 gate) |
| D-25 | Gap metrics with edge friction | **DECIDED 2026-12-14** | Keep `sv_edgefriction 2`. Edge friction starts when the hull front crosses the drop, so the best take-off is there: a running jump clears 160 u and a strafe-jump 192 u (the sheet said 200/224). Competitive maps design gaps at ≤ 160 (jump) and ≤ 192 (strafe-jump); 224 u and wider are Arena-only (`sv_bhop_cap 0`). The lab keeps its 224/256/288 gaps as limit tests ([spike-b.md §3.2](spike-b.md)) | Level design lead, gameplay engineer (movement) | Done (Phase 1) |
| D-26 | Fall damage after a fireball jump | **DECIDED (provisional) for the MVP 2026-12-15**, [ADR-0019](../adr/ADR-0019-offline-mvp.md) | A fireball jump's self-damage and knockback are in (spells replay scenario), but whether the landing then also takes fall damage is undecided. Options: normal fall damage (today), none for a short window after a self-knockback, or capped. Feel panel and playtests **MVP: normal fall damage (today's behaviour); re-check with the D-6 playtest.** | Game designer, gameplay engineer (movement) | Phase 2 (Fireball is a Phase 2 item) |
| D-27 | Lag-compensation settings in GDEM demos | Open (known limitation) | GDEM v1 records MoveVars, GameRules, seed, players and commands, but not `sv_unlag`, `sv_maxunlag` or `sv_hitbox_model`; a demo recorded with other values re-simulates hitscan differently. Options: add them to the header (GDEM v2, a format bump with a reader for v1), or fold them into GameRules | Network engineer | Before demos are used for match review (Phase 4) |
| D-28 | Map identity of relit builds | **DECIDED 2026-12-14**, hash v2 2026-12-15 | The ericw-tools `light` and `vis` compilers are not deterministic (lightmaps always; one PVS byte in one of three `ashford_gb` builds), so a rebuilt map's checksum changes even when nothing else did. Replays and client demo playback identify a map by `map_simulation_hash()` v2 (entities, collision lumps, materials and the face fields brush surfaces read; never the PVS, render vertices or lighting) through the `.checkpoints` file shipped with a demo; world hashes of a relit map are not compared (`DemoPlaybackReport::hashes_comparable`). Superseded once the native `grimc` lightmapper (Phase 3) is deterministic | Technical director, tools engineer | Done (Phase 1) |
| D-29 | Player-contact prediction errors (Spike C) | **DECIDED (provisional) 2026-12-15** | Accept and keep them out of the Spike C gate. They come from other players' unknown commands and 1/8 u quantised origins while bodies touch (7.8% of predictions in the 40 s jam-heavy run, 0.2 u average, < 10 u maximum after the two client-side mitigations in [spike-c.md](spike-c.md)); every authoritative-server shooter has them and smoothing (`cl_smooth_time`) hides them. Revisit if Phase 2 playtests report visible snapping in body blocks; options then: no player-player collision prediction, or soft (push-apart) collisions | Network engineer, game designer | Phase 2 playtests |
| D-34 | Weapon damage halved after the MVP playtest | **DECIDED 2026-12-16 (playtest)**; new §9.15 targets open | Playtesters found fights too short: every weapon's damage is halved (melee and backstabs, wands, foci, splash, electrify), except the Void Lance, the Hunter's Longbow and the utilities (Thunder Rune, Dragonfire, the Grave Bell's Skeletons); burn (4 dps), fall and Rift damage are unchanged. The §9.15 time-to-kill targets predate it and no longer hold ([ttk-tables.md §10](ttk-tables.md#10-balance-targets-check-915)): rifles kill an unwarded body in 6–7 bolts and no rifle headshot kills; a dagger backstab no longer kills. Open: confirm in the next playtest and set new §9.15 targets | Game designer | Next MVP playtest |
| D-35 | Press-to-fire wands in a fire-rate band; no automatic, burst, charged or drawn casts | **DECIDED 2026-12-17 (playtest)**; numbers and §9.15 targets open | Playtesters found every wand too fast and disliked automatic fire. Every item now casts once per press with a flat damage. The snipers keep their pace (Void Lance 1.5 s between casts, Hunter's Longbow 1.2 s); the others cast at 2 to 5 times the Void Lance's rate: Frostshard Staff 0.30 s, Hex Wand 0.375, Warden Wand 0.43, Arcane Lancet 0.46, Stormcaller Staff 0.50, Thunder Rod 0.60, Hellfire Censer, Gale Staff and Fireball Staff 0.75. Removed: the Longbow's draw (an arrow always flies at full speed and damage), the Hex Wand's 3-bolt burst and the Greater Fireball. (Since D-39 the two channelled spells, held streams and beams, are the one exception to press-to-cast.) Damage per bolt was raised and charges cut so that a body kill takes about as long as before (Stormcaller: 2 bolts in 0.5 s where 6 took 0.5 s; [ttk-tables.md](ttk-tables.md)). Consequences: a headshot with a rifle, the Thunder Rod or the Frostshard kills an unwarded target again (D-34 had ended that), and so does one with a default wand at close range; a miss costs more; the §9.15 targets (bolts to kill) hold even less than after D-34. The `automatic`, burst, `charge_time` and `draw` primitives stay in the spell code with unit tests on definitions of their own; no shipped item uses them. Open: confirm the rates and the one-shot headshots in the next playtest; delete the unused primitives if they are not coming back | Game designer | Next MVP playtest |
| D-36 | Roster characters above the §15.2 character budget | **DECIDED 2026-12-21** ([PREALPHA_PLAN §9](../PREALPHA_PLAN.md#9-decisions-taken-here)) | Was: the ten roster characters had 4,152–4,586 triangles at LOD 0 (7,806–9,088 with the outline shell) against §15.2's 1,500–2,200. **Decided: the characters keep their detail, 6,500 / 2,500 / 950 triangles per LOD (13,000 at LOD 0 with the shell); the shell stays on LOD 0 only; Classic and Low never draw LOD 0 (`r_model_lod_bias 1`, at most 2,500 triangles per character); planar shadows project the next coarser LOD.** Measured (informational: llvmpipe on the dev VM, 1280x720, [render-models-fx.md §14](render-models-fx.md#cost-of-the-characters-d-36)): ten characters at LOD 0 with shells 85,000 triangles and 39.9 ms per frame, at LOD 1 19,300 and 22.1 ms, at LOD 2 7,500 and 16.6 ms (empty scene 4.5 ms); skinning setup under 0.1 ms. Recommended generator thresholds: LOD 1 below 0.20 of the screen height, LOD 2 below 0.07 (were 0.14 / 0.05). Open: the minimum-spec run on the hardware lab, then the thresholds (`r_model_lod_scale` tunes them without regenerating) | Art director, rendering engineer | Hardware lab run of the pre-alpha ([hardware-lab.md](hardware-lab.md)) |
| D-37 | First-cast accuracy after 0.2 s, once the drift has settled; casts leave from the camera eye | **DECIDED 2026-12-18 (playtest)**; numbers open | A playtester saw shots land beside, above or below the crosshair when standing still or after a counter-strafe. Every shipped item with `first_cast` now waits 0.2 s after the last cast (was 0.55–0.85 s; PROJECT_PLAN §7.6 said 0.4 s), the Thunder Rod's first cast is perfect (spread 0, was 0.15°), and a first cast also needs the Arcane Drift or view kick to have settled to zero, so the perfect cast goes where the crosshair points. Casts (and throws) leave from the smoothed camera eye (`spell_eye` = `pmove_eye_position`) instead of the hull eye, which was up to 34 u above the camera while crouching or standing up. Consequences: every `first_cast` item casts slower than 0.2 s apart, so a tap at the refire rate while standing or crouching is a first cast when nothing is left to settle: the Warden Wand is perfect and the Hex Wand at 0.20° at full rate, and their stand and crouch spreads no longer apply to taps; the Stormcaller, Lancet, Frostshard and Thunder Rod wait for their drift or kick to settle (about 0.05–0.25 s past the refire). Bot matches (`dev.py test-bots`, 20 Normal matches on `ashford_keep`): the Covenant won 65.8% of 491 rounds (59.6% of 441 before), just outside the 35–65% gate of the nightly job; the eye change alone moves nothing (65.8% with the hull eye too), so the shorter wait favours the Covenant's Stormcaller and Hex Wand over the Wardens' Lancet and Warden Wand. Open: confirm in the next playtest; bring the side balance back inside the gate (per-item idle_time, the rifles' drift recovery, or the bots' buys); raise idle_time per item or give the wands a view kick if the wands are too accurate at full rate | Game designer | Next MVP playtest |
| D-39 | Arsenal v2: spell kits with channelled streams and beams, chains, auras, ricochets, alternate spells | **DECIDED 2026-12-20** ([PREALPHA_PLAN.md](../PREALPHA_PLAN.md) §9, [arsenal-v2.md](arsenal-v2.md)); stage A built 2026-12-21, numbers open | The pre-alpha arsenal replaces the MVP's one-weapon-per-class items with spell kits: most foci gain an alternate spell, the Hellfire Censer becomes a held flame stream and the Chain Lightning Tome a held beam that chains, the Stormcaller and Thunder Rod chain once, the Prism Wand and the Arcane Orb ricochet, Ball Lightning arcs while it flies and the Flame Carpet leaves a fire field. **Exception to D-35:** the two channelled spells (the stream, the arc) are held, not pressed: one tick every 1/16 s while the button stays down, spending fuel (the `per_charge` resource), and a new press after the fuel runs out. Everything else still casts once per press. The lead ruled on 2026-12-20 that the MVP's aiming system (spread by movement state, first cast, drift, view kick; D-14, D-37) carries over unchanged: there is no accuracy on the move; new casts take the closest MVP item's spread table, the beam sprays per tick from its table. Stage B built 2026-12-21: heal, slow and no-jump fields (the Grounded status), the proximity fuse with `on_blast` statuses (the Snare Glyph), item barriers sharing the Wizard's Barrier code (the Ice Wall, `weak_to fire 2.0`, not walkable; the Stone Bulwark, walkable), the leap (Wind Leap), the real Rime Rune, the Sanctuary Rune and `sv_bhop_cap` 1.20. Open: the numbers; whether a player on a non-walkable wall should be predicted sliding (today the client predicts standing and is corrected); whether minions and dummies should set off glyphs and take field effects (today only players). Stage C built 2026-12-21: the bots buy and use the new arsenal, rotate and retake by the map's rotation time ([bots.md §10](bots.md#10-the-arsenal-v2-and-the-larger-maps-pre-alpha)); Normal bots on the five maps: 43.8–61.7% Covenant. Open (stage C): Mirewood Abbey's B at 77.5% for the Covenant came from two bot faults fixed on 2026-12-21, not from the layout (60.8% and 70.7% over two sets of 20 matches since; [maps-prealpha.md §7](maps-prealpha.md#7-as-built)); bots never take a jump-down (no off-mesh links in the navmesh); the Sanctuary Rune is bought far more often than its rule throws it (54 buys, 2.6 throws a match) | Game designer; gameplay engineers | Pre-alpha playtest |
| D-38 | Home hosting without port forwarding | Open | Evaluate P2P, ICE signalling and relay cost after direct-IP playtests (ADR-0021) | Network and server engineer | Phase 2 |
| D-40 | Team schemes and team colours | **DECIDED 2026-12-21** ([PREALPHA_PLAN §9](../PREALPHA_PLAN.md#9-decisions-taken-here)) | Wardens light (white, gold, light blue), Covenant dark (black, dark red, dark blue). Team colours crimson (0.60, 0.08, 0.10) and sky blue (0.55, 0.78, 0.98) replace ember and azure on the models' team mask, the HUD, the scoreboard, the kill feed, the radar and the banners, from one definition (`game/client/cl_team_colors.h`); the HUD uses a lighter crimson (240, 80, 88) for text on its dark panels (5.6:1 contrast; crimson itself 2.3:1). Every character gets a light floor of 45% and a rim light in its team's outline colour ([render-models-fx.md §4](render-models-fx.md#4-models-modelh)). Open: the colourblind override (PROJECT_PLAN §17) for the new pair | Art director, UI designer | Pre-alpha integration |
| **D-41** | **Pre-alpha maps: five maps, light floor 22%, size, timing and spawn-sight bands** | **DECIDED 2026-12-20** ([PREALPHA_PLAN §9](../PREALPHA_PLAN.md#9-decisions-taken-here)) | Five maps for the pre-alpha, named as in PROJECT_PLAN §14.4; light floor 22%; the size, timing and spawn-sight bands of PREALPHA_PLAN §4.2 replace the timing rows of PROJECT_PLAN §14.1. Measured by the game's map rules with the pre-alpha limits ([map-rules.md](map-rules.md); the MVP layout keeps the MVP limits) and by `grimc validate` with the `min_spec_720p` profile (the gray-box and test maps keep 12% in `test_maps`, [projects.md](projects.md) 1). The bunny-hop pass of the mid-lead rule uses 288 u/s (240 x the 1.20 cap) | Level design lead, game designer | Decided |

### Plan text to update after these decisions

The plan is the lead's document. Status of the requested edits:

* **Not applied (D-34, D-35):** PROJECT_PLAN §9.7 (resources: automatic
  fire, the draw), §9.8 (the item table's damage, rates and charges) and
  §9.15 (time-to-kill targets) still describe the arsenal before the two
  playtests, and so do [spell-list-v1.md](spell-list-v1.md) (the plan's
  transcription) and [spike-d.md](spike-d.md) (the record of the first
  spell spike). The numbers in force are `content/defs/items.gdf`,
  `tools/design/arsenal.csv` and the generated
  [ttk-tables.md](ttk-tables.md) and [economy.md](economy.md).
* **Plan v0.2 (2026-12-15):** the lead asked for the plan to follow the
  repository's current direction. It now states the engine/game boundary
  (§5.11), scope rules for every phase (§19.0), what is built today (§19.1),
  engine work per phase with the game need that pulls it, and a list of what
  is not scheduled (§19.4). Decision record: ADR-0018; new entries D-30 to
  D-33 above.
* **Applied (2026-12-14):** §1 key decisions, §3.1 GPU row, §4.2, §4.4 (sokol
  row), §4.5, §5.10 (`shaders/` comment), §21 risk 4 and §23 #4 now say
  "OpenGL 4.1 core" and "GLSL 4.10" (D-23).
* **Applied:** §4.6 now says "ADR-0001 through ADR-0013".
* **Applied:** §7.3 lists `sv_accelerate_min_speed`, `sv_landing_time` and
  `sv_landing_slow` (D-11, D-12).
* **Applied:** §7.7 crouch-jump ledges now read "about 62 (design ledges at
  56)", confirmed by pmove v1 (crouch-jump apex 62.97, 56 mounted, 64 not).
* **Applied (2026-12-15):** §10.3 lists the D-20 primitives: melee `hull` and
  `backstab_mult` on `Hitscan`, the `draw` resource on `Projectile`, the `flash`
  target selector on `ApplyStatus`, and the `Guard` status row. Their numbers
  stay open under D-19.
