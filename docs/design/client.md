# Game client (Phase 1 Wave 3D, MVP M2–M4)

The playable sandbox: `apps/spellstrike` with the game client in
`game/client`. It replaces the Phase 0 map viewer and is the "listen server
plus client" process of [PROJECT_PLAN §5.3](../PROJECT_PLAN.md#53-executables-and-process-model).
Netcode: [netcode.md](netcode.md) (`NetClient`, `NetServer`). Server host and
world: [game.md](game.md). Rendering: [render.md](render.md),
[render-world.md](render-world.md), [render-models-fx.md](render-models-fx.md).
Plan references: §5.4 (main loop), §6.9 (first-person view), §8.1–8.6, §8.11
(net_graph), §13.1 (HUD), §19.1 Phase 1.

| Path | Contents |
|---|---|
| `game/client/cl_main.{h,cpp}` | Lifetime, the listen server (`NetServer` over a `LoopbackTransport`), the `NetClient`, map binding, frame assembly, `connect` / `disconnect` / `reconnect` |
| `game/client/cl_input.{h,cpp}` | Key buttons (`+forward` ...), item selection, mouse look, `ClientInput` (the `CmdSource` of the local player) |
| `game/client/cl_binds.{h,cpp}` | Key bindings (`bind`, `unbind`, `unbindall`, `bindlist`; Quake semantics), `binds_find` for the key settings |
| `game/client/cl_menu.{h,cpp}` | The menus (section 8): state, navigation, Esc, `togglemenu`, `menu_open`, main, Play Offline, pause, settings index, credits |
| `game/client/cl_menu_settings.cpp` | The settings pages (video, audio, mouse, keys, crosshair and HUD) and the controls help |
| `game/client/cl_menu_draw.cpp` | Drawing of the menus and their mouse hit test |
| `game/client/cl_menu_matchend.cpp` | The match-end table (built from the player config strings) and its drawing |
| `game/client/cl_crosshair.cpp` | The crosshair of both HUDs and the settings preview (`cl_crosshair_*`) |
| `game/client/cl_viewed.{h,cpp}` | Whose eyes the first-person view shows: the own player or the spectated teammate, with its held item and running channel |
| `game/client/cl_map_fx.{h,cpp}` | The glows and flames a mapper placed (`env_glow`, `env_sprite`), read from the bound map's entity lump and drawn every frame; the server sends nothing for them |
| `game/client/cl_view.cpp` | Camera, character models and animation, brush movers, projectile and loop effects, the viewmodel, event sounds and effects |
| `game/client/cl_roster.{h,cpp}` | The playable characters: which character model a team and a player slot select (section 4.1) |
| `game/client/cl_viewmodel_anim.{h,cpp}` | Which clip of the held item's first-person model plays and how far in it is (section 4.2) |
| `game/client/cl_hud.{h,cpp}` | HUD v0, `net_graph`, kill feed, damage and hit feedback; dispatches to HUD v1 in Sunder |
| `game/client/cl_hud_sunder.cpp` | HUD v1 (Sunder): score, clock, Rift status, gold, item slots, plant and Seal bars, banners, hints, scoreboard ([sunder.md](sunder.md) 7) |
| `game/client/cl_radar.cpp` | The radar (Nexus outlines, teammates, spotted enemies, the seed, the Rift) |
| `game/client/cl_buymenu.cpp` | The buy menu (`buymenu`, B): the server's menu from the `kCsBuyMenu` config strings; categories and items by number key or mouse; runs `buy <item>` |
| `game/client/cl_defs.cpp` | The client's lazily loaded `SpellTable` (zoom factors, draw state, "not yet" items) |
| `game/client/cl_demo.{h,cpp}` | `playdemo` (visual) and `timedemo` (benchmark with a JSON report) |
| `game/client/cl_freecam.{h,cpp}` | The free camera, `setviewpos`, `testdlight`, `model_offset`, `benchmark_world` (the former Spike A viewer) |
| `game/client/cl_local.h` | `ClientFrame` and the interfaces between those files |
| `apps/spellstrike/main.cpp` | Process: platform, files, configs, window, renderer, audio, console, binds, the main loop |
| `tests/client/game/` | Input, command, menu, roster and viewmodel clip tests (no window) |

## 1. Process and main loop

```text
main:  cmdline -> memory -> (-version: fs, game.gdf, version line, exit)
       -> platform -> fs (-basedir, -game) -> binds + default.cfg,
       [firstrun.cfg], config.cfg, autoexec.cfg -> window -> render_init ->
       fonts -> render_scene_init -> world_init -> audio_init (-nosound: null
       device) -> cl_init -> +commands and -benchmap, or the main menu when
       there are none
frame: poll events (console first, then the menus and the buy menu, then
       binds; mouse motion -> cl_mouse_motion) -> cbuf_execute -> cl_update(dt)
       -> render_begin_frame -> cl_draw (or the title scene without a map)
       -> cl_draw_menu -> render_end_frame
       -> cl_end_frame (benchmark / timedemo samples) -> fps_max sleep
exit:  cl_shutdown -> audio -> world -> render scene -> render -> window -> fs
```

Without `-basedir` the base directory is `<exe_dir>/base` (a playtest
package) or else `<exe_dir>/../base` (a build tree); when neither exists the
error box lists both. A command line with no `+commands` and no `-benchmap`
opens the main menu (section 8; [packaging.md](packaging.md)); when the user
directory has no `config.cfg` yet, that start also runs `firstrun.cfg`
after `default.cfg` (borderless at the desktop resolution, the `medium`
preset, the default sensitivity). Scripted starts (tests, benchmarks) get
neither, so they behave as before. `config.cfg` (binds and archived cvars)
is written on exit and by `writeconfig`, which leaving the settings runs.
The build id (CMake
`SPELLSTRIKE_BUILD_ID`, `dev` by default) is in the first log line, the
`version` command, the window title and the console overlay.

`cl_update(dt)`:

1. A demo is playing: the live game is disconnected (Quake semantics) and the
   demo advances (section 6).
2. Listen server: `sv_frame()` once per 64 Hz tick of the accumulated frame
   time (at most 8 per frame), else `NetServer::poll_idle()` (no map, or
   paused: `r_fixed_time` (section 7) or an open menu, section 8).
3. `NetClient::update(now, &input)`: receive the gamestate and snapshots,
   reconcile, generate the due user commands (`ClientInput::build_cmd`),
   predict, interpolate, release events.
4. Map binding: the world renderer and the model/effects scene follow the map
   the frame shows (the `NetClient`'s map, or the demo world's), rebinding on
   every new load (`NetClientStats::map_loads`).

`cl_draw` builds one `ClientFrame` (map, config strings, item table,
interpolated entities, the viewed player's state and render origin, view
angles, events due this frame) from the `NetClient` or the demo, computes the
view, plays the events, records the scene and draws the HUD. Live play and
demos draw through the same code.

## 2. Listen server and connections

The client owns a `NetServer` on the server endpoint of a `LoopbackHub` and
installs a `ServerNetHook` that forwards to it. game/server's `map` command
loads the world; the hook's `on_map_loaded` then connects the `NetClient`
over the client endpoint (first time) and **pumps the handshake
synchronously** (`NetClient::update` and `NetServer::poll_idle` alternately,
at most 64 rounds) until the client has loaded the map and its player is in
the world. So `map <name>` returns with the map loaded in the server, the
client and the world renderer: commands after it in the same batch
(`setviewpos`, `model_offset`) work. The loopback server takes one network
client (bots live in the world); ADR-0011's 4 MiB network budget holds.

`connect <host[:port]> [password]` stops the listen server and joins a
dedicated server over the transport of `net_transport` (a password given
here sets the `password` cvar, which is never archived); `disconnect` leaves (the listen server comes back idle, ready for
the next `map`); `reconnect` repeats the last `connect` (or restarts the
local map). Remote clients take their cheat permission from the server's
replicated rules: while connected, replicated cvars (`sv_cheats`, the move
vars) are locked against local changes (`cvar_set_replicated_locked`), and
when the server disallows cheats the free camera, test lights, a frozen
light style clock and a console benchmark are turned off at once
(`freecam_revoke_cheats`).

Every user command crosses the loopback, so the local player is predicted
and reconciled exactly like a remote one; `net_graph 3` shows the
prediction error counter (0 in the sandbox).

## 3. Input

Held actions are counted buttons (two keys on `+forward`: releasing one keeps
moving). Taps shorter than a command tick still reach one command (edge
counters). Item selection (`slot1`..`slot8`, `invnext`, `invprev`,
`lastinv`) is momentary: `slot1`..`slot5` select by item slot (primary, wand,
melee, utility, Rift Seed; utilities cycle), `slot6`..`slot8` by inventory
index. While the buy menu is open it takes the number keys, Esc and the mouse
(`cl_key_event` and `cl_mouse_position` run before the binds; the mouse is
released from relative mode). The menus (section 8) come before the buy menu
once open and take every key press. `m_rawinput 0` applies the system's
pointer speed and acceleration to relative motion
(`set_relative_mouse_raw`, engine/platform); `m_pitch` below 0 inverts. Player commands (`buy`, `drop`, `give`, ...)
run on the listen server, or travel to a remote server as `kClcCommand`. While input is disabled (free camera) commands carry
only the view angles; requests made meanwhile are dropped. The view angles
are floats updated every frame from the mouse (`sensitivity`, `m_yaw`,
`m_pitch`); `build_cmd` quantises them once per command, so prediction and
the server see identical angles. Server-forced angles (spawn, teleport) apply
once per `forced_angles_seq`.

## 4. Presentation

| Element | Source | Notes |
|---|---|---|
| Camera | predicted render origin + eye height, view angles + punch | free camera: section 7; dead: 40° roll |
| Characters (players, dummies) | interpolated `EntityState` and the events | one of the team's five roster characters, chosen by the entity number (section 4.1); `characters/blockout` when the entity has no team; team colour, layered animation with aim pitch (section 4.1), the held focus (section 4.3), hit flash on `kEfHurt` |
| Brush movers | `EntityState` origin offset + yaw | pushed only on change, so a static brush entity never overrides `model_offset` |
| Projectiles, thrown items | the Spell/Projectile event's flight fx, attached | joined mid-flight: the entity's `anim_seq` (else `fireball`) |
| Area fields (fog, fire pools) | the field's look (`anim_seq` = fx id) while the entity lasts | a parted fog cloud (`kEfFieldParted`) stops emitting and thins out; utilities.md 5 |
| Fog cover, Blind whiteout | the view inside an unparted fog cloud (`view_fog_cover`); `status_blind_whiteout` of the viewed player | drawn by the HUD even with `cl_drawhud 0` (fog under the HUD, the whiteout over everything) |
| Loop sounds | `EntityState::loop_sound` | started/stopped/moved per entity |
| Viewmodel | the held item of the viewed character (`viewed_character`, `cl_viewed.h`: the own player or the spectated teammate), its `viewmodel`: every wand, staff, focus and weapon has a model with clips of its own (`viewmodels/v_<item>`); an item without one, such as a utility, gets `viewmodels/v_staff` (logged once per missing model) | the clips of section 4.2, run bob (`cl_bob`), `cl_righthand`, `r_drawviewmodel`; zoom divides the FOV by `spell_zoom_factor` |
| Dropped items | `DroppedItem` entities | the item's viewmodel on its side (temporary: items have no world models yet); the Rift Seed is a glow (`rift_seed_glow`) instead; the planted Rift pulses faster as the eruption nears (`objective/rift_pulse`, dynamic light) |
| Spectating | a dead player's view follows a living teammate (`ClientFrame::spectated`) | first person at the teammate's origin and angles, with its viewmodel, cast and recharge clips and running channel (from its replicated `EntityState` and events: its charges are not known); attack cycles |
| Events | Sound, Fx, Impact, DamageTaken, Kill, Footstep, Jump, Land, ItemSwitch, Mover*, Water, Message, Spell (Cast, Tracer, Projectile, Explosion, Fizzle, DryFire, RechargeStart, Melee), ItemPickup / ItemDrop, Mode (Sunder: round start / end, plant, Seal, eruption, buy, rewards) | sounds by config-string name (`sounds.gdf`), effects by name (`fx.gdf`), cast/explosion dynamic lights; footsteps by surface (section 4.4), voice lines (section 4.5) |
| Light styles | config strings `kCsLightStyles` | "" restores the `lightstyles.gdf` pattern |
| Music, objective chants | `cl_music.cpp`: no world: `music/menu_theme.wav`; a Sunder round with 10 s or less on the round clock or the Rift timer: `music/last_ten.wav` (music bus, `snd_musicvolume`); a plant or a Seal in progress (`SunderHud` planter / sealer): `objective/plant_chant` / `objective/seal_chant` as 2D loops, heard map-wide | MVP M7 temporary audio (MVP_PLAN 4.5) |

Per-entity presentation state lives in fixed tables indexed by entity number
and is dropped when an entity leaves the frame or its handle changes. Nothing
allocates per frame.

### 4.1 The character roster

Each team has five characters of its own (`cl_roster.cpp`; the art is
described in [tools/content_gen/README.md](../../tools/content_gen/README.md)):

| Ashen Covenant (attackers) | Lantern Wardens (defenders) |
|---|---|
| `characters/cinder_witch` | `characters/star_scholar` |
| `characters/grave_warlock` | `characters/frost_oracle` |
| `characters/blood_hexer` | `characters/lantern_knight` |
| `characters/storm_oni` | `characters/gale_dancer` |
| `characters/thorn_shaman` | `characters/moon_priestess` |

* **Who shows which.** A player shows character `slot % 5` of the player's
  team (`roster_model`). Nothing is sent: every client draws the same
  character for the same player, and five team-mates in slots that follow
  each other, or in every second slot, get five different characters. A
  dummy is drawn the same way from its entity number. The choice is not the
  player's yet (section 10).
* **The look changes nothing else.** Every roster model starts with the
  blockout's 20 joints at the blockout's positions and has its 30 clips,
  hit boxes, attachments and events (`validate.py` compares each `.gqc` with
  `blockout.gqc`), so the server still traces the one hit box table of
  `sv_hitbox_model`. A character's own joints (hair, hat tips, sleeves,
  charms) come after those 20 and only swing.
* **Clips.** The blockout, the faction mages and the roster share 30 clips
  (tools/content_gen/assets/clips.py; the list, lengths, loops and events are
  in [tools/content_gen/README.md](../../tools/content_gen/README.md)): the
  first seven (`idle`, `walk`, `run`, `crouch_idle`, `cast`, `death`, `jump`),
  directional locomotion (`walk_back`, `run_back`, `strafe_left`,
  `strafe_right`, `crouch_walk`), `idle_alt`, `fall`, `land`, upper-body
  actions per focus class (`cast_wand`, `cast_stream`, `cast_tome`,
  `cast_bow`, `cast_throw`, `melee`, `recharge`, `flinch`: legs in the idle
  stance, to be layered from `spine` up), `plant`, `seal`, `death_front`,
  `death_left`, `death_right`, `victory` and `defeat`.
* **Held foci.** `models/world/w_<class>` (wand, staff, censer, tome, bow,
  lance, dagger) are rigid and drawn at the `focus` attachment with its
  transform; their crystal takes the spell school's colour through the team
  colour input.
* **Team first.** The model's team mask takes the team colour
  (MVP_PLAN 4.6); the roster's kit requires it on at least 16% of each
  character's surface, and the team schemes (PREALPHA_PLAN 5) a light Warden
  and a dark Covenant outfit. A roster model has at most 6,500 triangles at
  LOD 0 without its outline shell, 2,500 at LOD 1, 950 at LOD 2 and 48
  joints. The team colours are crimson (Covenant) and sky blue
  (Wardens), decision D-40, defined once in `game/client/cl_team_colors.h`
  for the models, the rim light and the HUD: `team_mask_color`,
  `team_rim_color`, `team_ui_color`. The UI colours are tuned for the dark
  HUD panels (contrast against rgb 12 12 16: crimson's UI variant
  240 80 88 reaches 5.6:1, sky blue 10.8:1; white text on sky blue would
  only reach 1.8:1, so a sky-blue fill under text needs a darker sky).
  They colour the score, the scoreboard headers, the kill feed names, the
  round and match banners, the plant and Seal progress and the radar: team
  mates in their colour, spotted enemies in the enemy's colour (a red enemy
  dot would look like a crimson team mate).
* **Readable in any light** (PREALPHA_PLAN §6). Every character and minion
  is drawn with `MODEL_MIN_LIGHT` (the light floor, `r_character_light_floor`
  0.45) and players with a rim light in their team's outline colour
  (`team_rim_color`: blue-white round the light Wardens, bright crimson
  round the dark Covenant); see [render-models-fx.md](render-models-fx.md) §4.
  The client counter `client.characters` (benchmark `cpu_ms_avg`) times the
  characters' animation and skinning setup.
* **Loading and fallbacks.** The first character drawn loads the ten roster
  models and the three older ones (`characters/covenant`,
  `characters/warden`, `characters/blockout`) at once, so a player who comes
  into view later costs no load. A roster model that is missing is replaced
  by the team's older model, and that by the blockout.

**Animation** (`cl_character_anim.h`: a pure state machine with unit tests;
`cl_character.cpp`: its input from the replicated state and the events, and
the pose). The 30 clip names are the model contract of
[tools/content_gen/README.md](../../tools/content_gen/README.md); a model
without a clip plays its fallback (`character_clip_fallback`: strafe -> run,
`death_left` -> `death` ...), so the minions' blockout keeps working.

| Layer | Bones | Plays | From |
|---|---|---|---|
| Base | all | locomotion: `idle` (now and then `idle_alt`), `walk` / `run` (over 170 u/s, back under 150), `walk_back` / `run_back`, `strafe_left` / `strafe_right`, `crouch_idle` / `crouch_walk`; in the air `jump` then `fall` (a fall without a jump after 0.12 s), `land` after 0.25 s or more in the air (cut after 0.1 s when moving on) | ground bit, velocity relative to the facing yaw (quadrants with 12° of hysteresis), `duck_frac`, the Jump event |
| Base, full-body override | all | `plant` / `seal` (loop), a death, `victory` / `defeat` (held to the next round) | `kMbChannelling` and the team (Covenant plants, Wardens seal); `kEfDead` with the Kill event's direction; the Sunder phase `RoundEnd` and its winner, for the living |
| Upper | `spine` and below it (`bone_mask_subtree`) | the cast clip of the held focus class (section 4.3; a utility `cast_throw`, a Melee event `melee`), the channel loop (`cast_tome` for a tome, else `cast_stream`), `recharge`, `flinch` | Spell Cast / Melee events, the channel bit (below), `kEfSpellRecharging` with the RechargeStart event's length (else the item's `recharge_time`), DamageTaken; a minion's wind-up (`anim_cycle` 255) holds `cast` |

* **Priorities.** Cast > channel > recharge > flinch on the upper layer; a
  cast or a flinch plays out; nothing plays above the waist during a
  full-body override.
* **Playback rate.** Locomotion plays at speed / design speed (walk 100,
  run 240, strafe 230, crouch walk 85 u/s), clamped to 0.4..1.75, so feet do
  not slide; a recharge is stretched to the real recharge (0.25..4 times
  its speed), as the viewmodel's.
* **Blending.** Every change of clip on a layer cross-fades for 0.15 s from
  the clip that was playing (sampled at its running time; a change of mind
  mid-fade keeps fading from the clip that still dominates); a death snaps
  in 0.06 s. The upper layer's weight (`blend_masked`) and the aim bend ramp
  in and out over 0.15 s.
* **`idle_alt`** replaces `idle` once after 6-14 s of quiet idle (the delay
  is a hash of the entity number and the count), never while she turns
  faster than 45°/s, within 2 s of a cast or while the upper layer plays.
* **Aim pitch.** After the layers, `character_aim_bend` bends spine, chest
  and neck (30/35/35%) by 60% of the replicated view pitch (clamped to
  ±60°) about the character's left axis, in model space, so the head, the
  arms and the held focus point where she aims.
* **The channel bit.** `kEfSpellChanneling` comes with the gameplay merge;
  until then `input_of` in `cl_character.cpp` sets `channeling` to false on
  the one line marked `CHANNEL BIT`.
* Presentation only: the server's hit boxes do not see any of this. No
  allocation per frame (per-entity state in a fixed table, static poses).

### 4.2 Viewmodel clips

`cl_viewmodel_anim.h` picks the clip; `cl_view.cpp` samples it. The clips a
model may have, and what the content tools guarantee about them, are listed
in [tools/content_gen/assets/viewmodels/README.md](../../tools/content_gen/assets/viewmodels/README.md).

| Clip | Starts when | Notes |
|---|---|---|
| `idle` | nothing else plays | loops |
| `draw` | another item's model is held, or a new life begins | 0.5 s, the deploy time |
| `cast` | a `Cast` or `ChannelStart` spell event of the own player | a new cast starts it again; while a channel runs it holds at 35% of its length (below) |
| `cast_alt` | a `Cast` event with `kSpellEvAltFlag` | a model without it plays `cast` |
| `recharge` | a `RechargeStart` event, or the item is seen recharging while idle | played at the speed that makes it end with the recharge (the event's tick count, or `recharge_end_tick`), between a quarter and four times its authored speed; started again while the item goes on recharging, so the Gale Staff repeats it once per charge. Fuel (an item with a channel) refills without it. From idle it starts only when at least 40% of its length is left |
| `inspect` | the inspect key (`+inspect`, `F` in `default.cfg`) goes down while idle | any event above interrupts it |

* A clip other than `idle` ends on `idle`'s first frame, so the change back
  needs no blending. While the item is empty and has a reserve, a finished
  clip keeps its last frame for up to 0.25 s instead: the Hand Crossbow's
  `cast` ends without a bolt, and the bolt must not flash back in during the
  frames before the server's recharge event arrives.
* A clip that interrupts another starts from the pose on the screen: the
  difference between that pose and the new clip's first frame is added to
  the new clip and fades out over 0.12 s. A cast out of idle has no such
  difference and plays exactly as authored.
* Only the own player's first-person view has a viewmodel; other players
  hold their item's world focus (section 4.3).

### 4.3 Held foci

Every third-person character, bots and the own player in the free camera
included, holds the world model of its held item's **focus class** at the
model's `focus` attachment (`attachment_transform` of the final, aim-bent
pose). The class is data: `content/defs/held.gdf` (`held <item> { focus
<class> }`, typed schema `held` at the end of `defschema.gdf`, checked by
`dev.py validate`), loaded by `cl_held.h`.

| Class | Model | Cast clip | Drawn with |
|---|---|---|---|
| wand | `world/w_wand` | `cast_wand` | `player/draw_wand` |
| staff | `world/w_staff` | `cast` | `player/draw_staff` |
| bow | `world/w_bow` | `cast_bow` | `player/draw_staff` |
| lance | `world/w_lance` | `cast` | `player/draw_staff` |
| dagger | `world/w_dagger` | `melee` | `player/draw_blade` |
| tome | `world/w_tome` | `cast_tome` | `player/draw_tome` |
| censer | `world/w_censer` | `cast_stream` | `player/draw_staff` |
| thrown | nothing | `cast_throw` | - |
| none | nothing | `cast` | - |

* The focus's crystal (the team mask of the foci atlas) takes the item's
  spell school colour through the instance's team-colour input
  (`cl_school_colors.h`, the client's one school palette, also the HUD's).
* An item missing from `held.gdf` is held by its slot (melee dagger,
  secondary wand, primary staff, utility thrown, the rest none) and
  reported once. The Rift Seed, equipment and an empty hand hold nothing;
  a dead character drops nothing visible.
* The seven models load with the first character drawn; a missing model is
  reported once and that class holds nothing.
* An ItemSwitch event plays the new item's draw sound at the player.

### 4.4 Footsteps by surface

`cl_footsteps.h` plays the Footstep, Jump and Land events from
`content/defs/surfaces.gdf`'s `footsteps`, `footstep_pitch`,
`footstep_volume` and `land_sound` by surface id (the events' `id`, 1-based
file order as `game/shared/surfaces.h`; 0 or unknown sounds like the first
surface, stone). Walking stays silent (the Footstep event's audible flag).
A jump carries no surface: it plays a step of the surface of the
character's last step or landing. A hard landing adds `player/land_hard` to
the surface's landing; jumps and landings add a quiet cloth rustle
(`player/cloth1..3`, audible 500 units). Without the file every step is
stone.

### 4.5 Voice lines and captions

`cl_voice.h` implements `content/defs/voices.gdf`, whose header is the
specification (the sixteen line ids, triggers, who hears them, pacing). A
player's voice is her roster character's (section 4.1).

| Line | Trigger in the client |
|---|---|
| `round_start` | the Sunder phase goes from freeze time to live: one living player per team (the own player when alive) |
| `kill`, `kill_streak` | a Kill event of an enemy; the second and later kill of the round is `kill_streak` |
| `hurt` | DamageTaken that does not kill (the own hurt replaces `player/hurt`; with `cl_voice 0` the old sound plays) |
| `death` | the victim of a Kill event |
| `low_health` | the own player under 30 health with no enemy damage for 2 s, once per life (other players' health is not replicated) |
| `plant`, `seal` | PlantStart / SealStart (the channeller), Planted (a living Warden: "they have planted"), SealStart (a living Covenant player) |
| `utility`, `big_spell` | a Cast event of a utility; an alternate (`kSpellEvAltFlag`) cast |
| `ally_down` | the nearest living team-mate within 1200 units of a dead player |
| `last_alive` | during a live round a team drops to one living player |
| `spotted` | the radar spots an enemy (`kMbSpottedBy<team>`) while none was spotted: the team-mate nearest to her |
| `victory`, `defeat` | the Sunder phase becomes `RoundEnd`: one player per team (living if any) |
| `healed` | not wired: the Sanctuary's heal event comes with the gameplay merge (marked `HEALED` in `voice_event`) |

The round's Mode events (`RoundLive`, `RoundEnd`) name no entity and no
position, so the server does not send them to the clients (`event_relevant` in `sv_net.cpp`); the
client therefore takes the round's phases from the Sunder state.

* **Pacing** (`voice_pacing_allow`): every line plays on the speaker's voice
  channel (one at a time; a new one replaces hers); at most one non-pain
  line per 2.5 s; `plant`, `seal`, `last_alive` and `death` always play and
  are not cut by ordinary lines; `hurt` at most every 0.6 s and never over
  another line; `spotted` at most every 8 s.
* **Hearing** (`voice_heard`): team lines (round_start, low_health, plant,
  seal, utility, healed, ally_down, last_alive, spotted, victory, defeat)
  only for the speaker's team, positional at the speaker (2D at half volume
  when the client does not see her); the others for everyone within the
  line's audible radius (sounds.gdf: 1400, hurt and death 1200). Own lines
  are 2D.
* **Captions**: "<Character>: <text>" in the speaker's team UI colour over a
  dark band, centred above the Sunder HUD's bottom rows, at most four
  stacked (the oldest goes), each for the line's length + 1.5 s (2.5..6 s);
  hurt and death have none.
* **Cvars** (archived): `cl_voice` 0/1 (Audio page: Character voices),
  `snd_voicevolume` 0..1 (Audio page: Voice volume, multiplies the line's
  volume under `volume` and `snd_sfxvolume`), `cl_captions` 0/1 (Crosshair
  and HUD page: Captions).
* **Memory.** The 160 voice files are definitions of `sounds/sounds.gdf`,
  which the client precaches whole at start-up; every roster character can
  appear in a 5v5, so no voice set is left out (`audio.sfx`, see
  [audio.md](audio.md) section 3).

### 4.6 Channels (arsenal v2)

A channelled spell (the Hellfire Stream, Arc Lightning; [spells.md](spells.md)
5.4) sends one `ChannelStart` and one `ChannelStop`, no event per tick. The
client draws it from state, not events:

* **Own player:** `spell_channel_cast()` on the replicated (predicted) spell
  state says whether a channel runs. Its effect starts at the viewmodel's
  `focus_tip` attachment mapped into the main view
  (`model_viewmodel_to_world`; a point in front of the eye when the model
  has none) and follows the view. Seen along the view, the caster's own
  stream is drawn at `kOwnStreamAlpha` (0.18) of its opacity with
  `FX_SPAWN_OWNER` (every flame of the jet stacks over the crosshair), and
  the own beam starts `kOwnBeamLead` (6) units ahead of the focus at
  `kOwnBeamScale` (0.3) of its width and jitter, so it runs visibly from the
  focus to the crosshair instead of covering the screen.
* **Other characters:** `kEfSpellChanneling` in the entity state, the held
  item from `held_item`; the effect starts in front of the eye along the
  replicated view angles.
* The effect is the cast's `channel_fx`, a persistent effect moved every
  frame (`fx_set_motion`, and `fx_set_endpoints` for a beam). A beam's end
  is the first solid point along the caster's view, traced with the
  client's own collision world (full range in a demo). The cast's
  `loop_sound` loops at the focus while it lasts. The stream's effect
  (`censer_stream`) is an additive jet of flame tongues that widens with
  the cone and dies at its range (speed × life), so a player is still seen
  through it (PREALPHA_PLAN §6).
* The viewmodel plays `cast` once at the `ChannelStart` and holds it at
  `kViewmodelChannelHoldShare` (35%) of its length until the channel ends,
  then lets it run on to idle.

## 5. HUD v0 (`cl_drawhud 0` hides it)

In a Sunder match (`kCsMode` is `sunder`) the client draws **HUD v1**
instead, with the radar, the scoreboard (Tab), the buy menu and the
spectating view: [sunder.md](sunder.md) 7. The kill feed of both HUDs shows
team colours and the item's initials as its icon. HUD v0 remains for the
sandbox:

`cl_drawhud 0` hides the HUD, the free camera's status line and the
benchmark line (not the fog cover and the whiteout: gameplay, utilities.md
5); the console, the `r_speeds` overlay and the viewmodel
(`r_drawviewmodel`) are separate. Integer-scaled 640×360 canvas: the largest
integer scale that keeps it on screen, or at most `cl_hud_scale` when that
is set (`hud_canvas_scale`). The crosshair of both HUDs comes from
`cl_crosshair_style` (cross, cross and dot, dot, T), `_size`, `_gap`,
`_thickness` (HUD units), `_color` (`"r g b [a]"`) and `_outline`; the
defaults draw the HUD v0 crosshair. Bottom left: health and ward bars (hood
marker), and above them the statuses that change movement or hurt
(BURNING, CHILLED, RIME, GROUNDED) while they last. Bottom right: held item, charges / reserve, recharge, deploy or
heat. Centre: crosshair, hit marker (white, headshot yellow, kill red),
`cl_showspeed`. Edges: damage flash toward the attacker (blue while the ward
absorbs). Top right: fps (`cl_showfps`), kill feed (6 s). Top left: status
(demo, `REC`, connection state). `net_graph 1..3`: ping, jitter, loss,
choke; rates, snapshot size, server frame time; prediction errors, command
lead, interpolation delay.

## 6. Demos

`record <name>` / `stop` are game/server's: the server restarts the map at
tick 0 and records every input of the world (GDEM, `demos/<name>.gdem` in
the user directory). Demos are re-simulated, never stored as snapshots:

* `playdemo <name>`: the client installs a demo viewer
  (`sv_set_demo_viewer`), so `playdemo` plays visually; the dedicated server
  keeps the headless check, available everywhere as `demo_verify <name>`.
  Playback disconnects the live game, runs a separate `GameWorld` through
  `DemoPlayback` at 64 ticks/s, and draws it through the normal presentation
  (entity origins interpolated between the last two ticks, the watched
  player's command angles). `stopdemo` ends it. The client stays open at the
  end, also after `+playdemo` on the command line (only `timedemo` quits).
* `timedemo <name>`: one tick per rendered frame with vsync and `fps_max`
  off; at the end `benchmarks/timedemo_<name>.json` (frames, seconds, average
  fps, median / p95 / p99 / max frame time, 1% low, simulation ms per tick,
  hash mismatches, determinism, world triangles, draw calls, tracked and
  resident memory, renderer, size) and one log line
  `timedemo <name>: <frames> frames <s> s <fps> fps ...`. Started from the
  command line (`+timedemo`), it quits the client (smoke tests); when the demo
  is missing or refused (a map whose simulation data changed) the client
  exits with code 1 instead of 0, so no run passes without a measurement.
* Relit maps: the light and vis compilers are not deterministic, so a rebuilt map has
  another checksum than the recording. With `demos/<name>.checkpoints` next
  to the demo (the replay goldens ship them, `build_content.py` copies the
  bunny-hop demos of `ashford_keep` and `lab_movement` into `base/demos`) and
  an equal map simulation hash, the demo plays; the per-tick world hashes
  then cover a different checksum and are not compared
  (`"deterministic": null`, `"relit_map": true`).

## 7. Free camera and the render test contract

The free camera (the former map viewer) renders while it is explicitly active
(`setviewpos`, `freecam 1`, `benchmark_world`) and while the client has no
player view yet. It sits at the first `info_player_*` (eye 28 above its
origin) after a map load, which is exactly the old viewer's spawn view. No
viewmodel is drawn in it.

The contract of [tests/render/README.md §2](../../tests/render/README.md#2-the-render-test-contract)
is kept, with two clarifications:

* Cheat-protected items (`r_fixed_time`, `setviewpos`, `freecam`,
  `model_offset`, `testdlight`, `lightstyle`, `lightstyle_time`,
  `benchmark_world`, `r_gfx_selftest`) need `sv_cheats 1` on the listen
  server.
  `render_check.py` and `smoke.py` pass it.
* While `r_fixed_time` freezes the render clock, the listen server does not
  tick (the world stands still). Render-test screenshots therefore do not
  depend on frame timing: no snapshot arrives, and the camera is the free
  camera at the spawn or wherever `setviewpos` put it.

## 8. Menus and settings (MVP M4)

Play Online opens Join (`menu_open online`). Select a field with Enter or a click. Type printable ASCII, Backspace to delete, Enter to accept or Esc to discard. The name and last server persist. The masked password stays in memory. Connect accepts DNS or IPv4 and an optional port. Cancel returns to Join. The online pause screen shows the server and Disconnect.

The menus are game code on the HUD's anchor layout (D-31: the integer-scaled
640×360 canvas, rows anchored to its centre and edges, no UI library).
`cl_menu.h` describes the interface. A screen is a list of rows built every
frame from the cvars and the binds (`menu_rows`), so the menu always shows
what the game uses; keyboard (arrows, Enter, Esc, Backspace) and mouse
(hover, click, wheel; clicking a slider's bar sets it) act on the same rows,
and every change is a console command or a `cvar_set` with the console's
rules (`COMPETITIVE_LOCKED` and the rest apply).

| Screen | Rows |
|---|---|
| Main | Play Offline, Settings, Controls, Credits, Quit; the version and build id in the corner |
| Play Offline | Side (`mp_humanteam`: auto, covenant, wardens), Bot difficulty (`bot_difficulty`), Match length (`ui_offline_rounds`: 16 short MR8, 24 full MR12), Archetypes (`ui_offline_archetypes`: On, Off = the Classic rule set; M8), Your archetype (`cl_archetype`: auto, wizard, warlock; disabled with archetypes off), Map (`ui_map`: the shipped maps that are built, Random) with the map's description under it, Start |
| Pause (Esc in a game) | Resume, Settings, Controls, Leave match (`mp_bots 0; disconnect`, back to the main menu) |
| Settings | Video, Audio, Mouse, Keys, Crosshair and HUD |
| Video | `r_preset` (the preset the cvars match, `preset_matching`, or Custom), window mode and resolution (`vid_mode`, `vid_width`, `vid_height`; the display's modes, `display_mode_sizes`; applied together by Apply, `vid_apply`), `fov_desired`, brightness (`r_gamma`) |
| Audio | `volume`, `snd_sfxvolume`, `snd_musicvolume`, `snd_voicevolume`, `cl_voice` |
| Mouse | `sensitivity`, invert (the sign of `m_pitch`), raw input (`m_rawinput`) |
| Keys | 25 actions with their keys; Enter waits for a key (Esc cancels, `` ` `` is the console's), a third key replaces an action's two, Backspace clears |
| Crosshair and HUD | the `cl_crosshair_*` cvars with a live preview, `cl_hud_scale`, `cl_captions` |
| Controls | every action and its keys (read-only) |
| Match end | the winner, the score and per player kills, deaths, assists and MVPs; Back to menu |

**Start** runs `mp_mode sunder; mp_maxrounds N; mp_humanteam X;
bot_difficulty D; mp_archetypes A; mp_bots 1; map <map>` after one frame that shows
"Loading" (`offline_start_commands`). The server fills both teams to
`mp_team_size` (5) with bots around the human.

**The map picker** (`cl_maps.h`). `content/defs/maps.gdf` lists the shipped
maps (`map <name> { title description sky }`, typed schema `map` at the end
of `defschema.gdf`): `ashford_keep`, `mirewood_abbey`, `velthar_spire`,
`emberforge`, `frostmere_harbor`. The Map row offers those whose
`maps/<name>.gbsp` exists in the game data (all five in a full content
build), then Random, cycled with left / right or a click like
the other value rows; the row under it shows the map's one-line
description. The choice is remembered in `ui_map` (archived: a map name or
`random`; Random draws a built map when Start runs). Without a choice, or
when the chosen map is not built, the picker shows `ui_offline_map`, which
stays data: a `default.cfg` line, not archived (it names `ashford_keep`), the
default and the map of scripts; without `maps.gdf` there is no Map row and
Start loads `ui_offline_map`. `tools/ci/mem_check.py` measures the maps of
the same file that are built.

**Esc** is not rebindable: with no menu open it opens the pause menu (a game
is shown) or the main menu (none is); inside a menu it goes back (to the
settings index, then the main or pause menu). `togglemenu` (bound to Esc in
`default.cfg`, usable on any key) does the same and `menu_open <screen>`
opens a screen by name. While a menu is open it takes every key press, except
keys bound to `screenshot` or `toggleconsole`; releases still reach the
binds, so held `+commands` end. Opening a menu releases every held button.
The console (`` ` ``) stays on top of the menus.

**Pausing.** While a menu is open the local game does not run: the listen
server does not tick (`sv_frame` is skipped, the connection is kept alive)
and the client sends no user commands, exactly as under `r_fixed_time`, so
prediction stays consistent and the round clock stands still; when the world
resumes the client re-syncs its clock (`NetClient::resync_clock`,
[netcode.md](netcode.md) 6.2) instead of bursting the gap's commands. Connected to a
remote server (`connect`), the menu opens but the game goes on; the local
player only sends view angles. Demos pause too.

**Flow.** A new world on screen (Start, or `map` in the console) closes the
menu. When the world goes away (Leave match, a lost connection) the main
menu returns, unless the session is scripted and nobody opened a menu (tests
are unaffected). When the frame's Sunder state enters `MatchEnd`, the client
copies the final table (`match_end_build`) and opens the match-end screen;
offline the server waits there (the menu pauses it), so no new match starts
underneath; Esc closes the screen and lets the server go on to the next
warmup.

**Saving.** Leaving the settings runs `writeconfig` (also run on exit):
`config.cfg` in the user directory holds the binds and every archived cvar
that differs from its value after `default.cfg` (`cvar_set_archive_baseline`,
recorded before `firstrun.cfg` and `config.cfg` run), so menu changes survive
restarts, also a value `default.cfg` overrides (the Medium preset's
`r_dlights_max 6` against `default.cfg`'s 4).

Engine pieces the menus use, general to any game: `display_mode_sizes` and
`set_relative_mouse_raw` (engine/platform), `preset_matching`
(engine/render/presets.h), `cvar_set_archive_baseline` (engine/core/cvar.h),
`to_upper_ascii` (engine/core/string_util.h).

## 9. Archetypes (MVP M8)

With archetypes on ([archetypes.md §9](archetypes.md#9-implementation-mvp-m8)):

* **The pick.** `cl_archetype` (archived: auto, wizard, warlock) is sent as
  the `archetype` command once per game state when the player first appears
  (`archetype_frame`); the server's refusal (a closed pick window, the
  team's limit) shows on the HUD.
* **The signature.** `+spell` (`kButtonSpell`) is bound to `Q` in
  `default.cfg` (`lastinv` moves to `X`) and listed as "Signature spell" in
  the Keys page. Held as a Wizard, the view shows the Barrier's ghost where
  the release would put it (the client runs the server's placement on its
  own collision world); a refused cast plays the dry-fire click.
* **HUD** (`cl_hud_archetype.cpp`, HUD v1 and v0): the signature slot (key,
  name, charges from `kCsArchetypes`), "release to raise the Barrier" while
  held, the Marked warning with a tether toward where the curse came from,
  and short messages for a refund, Soul Siphon and a refused pick.
* **The world.** Barriers are drawn with their model (fullbright, more
  transparent while rising and sinking): the Wizard's violet and a little
  translucent, an item's from its `barrier { model }` (cached per model id),
  a Frost item's wall (the Ice Wall) pale and see-through, any other item's
  (the Bulwark) opaque. An item's wall shows its rise and its fall: when it
  is first seen rising, and when it goes down (broken, expired or replaced),
  the client spawns `ice_wall_rise` / `ice_wall_break` (a Frost item) or
  `stone_wall_rise` / `stone_wall_break` (any other) at four points along
  its base (`barrier_phase_fx`; the walls stand along a world axis). Area
  fields draw their `fx` at the field's radius: scale = radius / 100
  (`kFieldFxRadius`), so one effect marks the edge of fields of several
  sizes. A thrown entity whose look (`anim_seq`) changes
  respawns its effect (an armed Snare Glyph shows `glyph_armed`); Skeletons in the undead tint
  ([minions.md](minions.md)); an enemy Marked by the player's team in the
  Marked tint, through walls (depth hack), and as a radar dot.

## 10. Not yet

Chat, crosshair codes and the remaining crosshair options of PROJECT_PLAN
13.3 (alpha, dynamic spread), the HUD styles (Classic / Clean), the
gameplay and accessibility settings pages, free-roaming spectator modes,
client-side lag-compensation display and sound occlusion tuning are later
work. The title scene behind the main menu is still the bootstrap texture
grid. A player cannot choose a character: the roster character follows from
the slot (section 4.1); a choice would travel in the user info like the
archetype. A dropped item is still its viewmodel lying on its side, arm
included (the held foci are drawn in the hand only). Item
selection by slot key is not predicted (the server confirms it a round trip
later). The listen server is loopback only (`connect` joins
dedicated servers over ENet; LAN listen servers come with Phase 2 server
browsing).
