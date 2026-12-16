# Game client (Phase 1 Wave 3D, MVP M2–M3)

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
| `game/client/cl_view.cpp` | Camera, character models and animation, brush movers, projectile and loop effects, the viewmodel, event sounds and effects |
| `game/client/cl_hud.{h,cpp}` | HUD v0, `net_graph`, kill feed, damage and hit feedback; dispatches to HUD v1 in Sunder |
| `game/client/cl_hud_sunder.cpp` | HUD v1 (Sunder): score, clock, Rift status, gold, item slots, plant and Seal bars, banners, hints, scoreboard ([sunder.md](sunder.md) 7) |
| `game/client/cl_radar.cpp` | The radar (Nexus outlines, teammates, spotted enemies, the seed, the Rift) |
| `game/client/cl_buymenu.cpp` | The buy menu (`buymenu`, B): the server's menu from the `kCsBuyMenu` config strings; categories and items by number key or mouse; runs `buy <item>` |
| `game/client/cl_defs.cpp` | The client's lazily loaded `SpellTable` (zoom factors, draw state, "not yet" items) |
| `game/client/cl_demo.{h,cpp}` | `playdemo` (visual) and `timedemo` (benchmark with a JSON report) |
| `game/client/cl_freecam.{h,cpp}` | The free camera, `setviewpos`, `testdlight`, `model_offset`, `benchmark_world` (the former Spike A viewer) |
| `game/client/cl_local.h` | `ClientFrame` and the interfaces between those files |
| `apps/spellstrike/main.cpp` | Process: platform, files, configs, window, renderer, audio, console, binds, the main loop |
| `tests/client/game/` | Input and command tests (no window) |

## 1. Process and main loop

```text
main:  cmdline -> memory -> (-version: fs, game.gdf, version line, exit)
       -> platform -> fs (-basedir, -game) -> binds + default.cfg,
       config.cfg, autoexec.cfg -> window -> render_init -> fonts ->
       render_scene_init -> world_init -> audio_init (-nosound: null device) ->
       cl_init -> +commands and -benchmap, or playtest.cfg when there are none
frame: poll events (console first, then binds; mouse motion -> cl_mouse_motion)
       -> cbuf_execute -> cl_update(dt) -> render_begin_frame
       -> cl_draw (or the title scene without a map) -> render_end_frame
       -> cl_end_frame (benchmark / timedemo samples) -> fps_max sleep
exit:  cl_shutdown -> audio -> world -> render scene -> render -> window -> fs
```

Without `-basedir` the base directory is `<exe_dir>/base` (a playtest
package) or else `<exe_dir>/../base` (a build tree); when neither exists the
error box lists both. `playtest.cfg` exists only in playtest packages
([packaging.md](packaging.md)): it is what the game does when started with no
arguments until the main menu exists (MVP M4). The build id (CMake
`SPELLSTRIKE_BUILD_ID`, `dev` by default) is in the first log line, the
`version` command, the window title and the console overlay.

`cl_update(dt)`:

1. A demo is playing: the live game is disconnected (Quake semantics) and the
   demo advances (section 6).
2. Listen server: `sv_frame()` once per 64 Hz tick of the accumulated frame
   time (at most 8 per frame), else `NetServer::poll_idle()` (no map, or
   paused, see below).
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

`connect <host[:port]>` stops the listen server and joins a dedicated server
over ENet; `disconnect` leaves (the listen server comes back idle, ready for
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
released from relative mode). Player commands (`buy`, `drop`, `give`, ...)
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
| Characters (players, dummies) | interpolated `EntityState` | `characters/blockout`, team colour, clip from state (idle, walk, run, crouch_idle, jump, death), hit flash on `kEfHurt` |
| Brush movers | `EntityState` origin offset + yaw | pushed only on change, so a static brush entity never overrides `model_offset` |
| Projectiles | the Spell/Projectile event's flight fx, attached | joined mid-flight: `fireball` |
| Loop sounds | `EntityState::loop_sound` | started/stopped/moved per entity |
| Viewmodel | the held item's `viewmodel` (temporary art for every item: the staff's arm and clips holding a dagger, sword, wand, lance, tome, censer, bow or crossbow), else `viewmodels/v_staff` (logged once per missing model) | idle / draw / cast / recharge clips, run bob (`cl_bob`), `cl_righthand`, `r_drawviewmodel`; zoom divides the FOV by `spell_zoom_factor` |
| Dropped items | `DroppedItem` entities | the item's viewmodel on its side (temporary: items have no world models yet); the Rift Seed is a glow (`rift_seed_glow`) instead; the planted Rift pulses faster as the eruption nears (`objective/rift_pulse`, dynamic light) |
| Spectating | a dead player's view follows a living teammate (`ClientFrame::spectated`) | first person at the teammate's origin and angles; attack cycles |
| Events | Sound, Fx, Impact, DamageTaken, Kill, Footstep, Jump, Land, Mover*, Water, Message, Spell (Cast, Tracer, Projectile, Explosion, Fizzle, DryFire, RechargeStart), ItemPickup / ItemDrop, Mode (Sunder: round start / end, plant, Seal, eruption, buy, rewards) | sounds by config-string name (`sounds.gdf`), effects by name (`fx.gdf`), cast/explosion dynamic lights |
| Light styles | config strings `kCsLightStyles` | "" restores the `lightstyles.gdf` pattern |

Per-entity presentation state lives in fixed tables indexed by entity number
and is dropped when an entity leaves the frame or its handle changes. Nothing
allocates per frame.

## 5. HUD v0 (`cl_drawhud 0` hides it)

In a Sunder match (`kCsMode` is `sunder`) the client draws **HUD v1**
instead, with the radar, the scoreboard (Tab), the buy menu and the
spectating view: [sunder.md](sunder.md) 7. The kill feed of both HUDs shows
team colours and the item's initials as its icon. HUD v0 remains for the
sandbox:

`cl_drawhud 0` hides the HUD, the free camera's status line and the
benchmark line; the console, the `r_speeds` overlay and the viewmodel
(`r_drawviewmodel`) are separate. Integer-scaled 640×360 canvas. Bottom left: health and ward bars (hood
marker). Bottom right: held item, charges / reserve, recharge, deploy or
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
  bunny-hop demos of `ashford_gb` and `lab_movement` into `base/demos`) and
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

## 8. Not yet

Menus (M4), chat, the crosshair editor, free-roaming spectator modes,
client-side lag-compensation display and sound occlusion tuning are later
work. Item selection by slot key is not predicted (the server confirms it a
round trip later). The listen server is loopback only (`connect` joins
dedicated servers over ENet; LAN listen servers come with Phase 2 server
browsing).
