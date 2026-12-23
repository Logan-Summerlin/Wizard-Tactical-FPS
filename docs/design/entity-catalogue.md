# Entity catalogue

<!-- GENERATED from content/defs/entities.gdf by `defc catalogue`; do not edit.
     `python3 tools/dev.py validate --fix` regenerates it. -->

Every map entity class of the project, generated from the entity schema
([content/defs/entities.gdf](../../content/defs/entities.gdf); format and rules in
[entity-schema.md](entity-schema.md)). Inherited keys are listed with the
base that declares them. *Hidden* classes and keys are valid in maps but
not offered by the editor. Every entity may also carry `classname`,
`origin` (point classes), `model` (solid classes, `*N` after compilation)
and TrenchBroom's `_tb_*` keys.

| Class | Kind | Description |
|---|---|---|
| [`worldspawn`](#worldspawn) | solid | World |
| [`info_player_start`](#info_player_start) | point | Sandbox / practice start. Used by the single-player sandbox and as a fallback spawn. |
| [`info_player_covenant`](#info_player_covenant) | point | Ashen Covenant (attacker) spawn point. Place at least 5, inside a func_buyzone. |
| [`info_player_warden`](#info_player_warden) | point | Lantern Wardens (defender) spawn point. Place at least 5, inside a func_buyzone. |
| [`info_player_deathmatch`](#info_player_deathmatch) | point, hidden | Quake name of info_player_start, accepted for imported maps. |
| [`func_buyzone`](#func_buyzone) | solid | Buy zone: players of the given team can buy while inside this volume (use the trigger texture). |
| [`func_nexus`](#func_nexus) | solid | Ley Nexus site: the Rift Seed can be planted and sealed inside this volume (use the trigger texture). |
| [`info_target_dummy`](#info_target_dummy) | point | Training dummy for the sandbox: takes damage, shows hits, respawns. |
| [`info_map_params`](#info_map_params) | point | Map-wide parameters (one per map). |
| [`info_nav_hint`](#info_nav_hint) | point | Navigation / bot hint for the navmesh annotations (Phase 3). |
| [`func_detail`](#func_detail) | solid | Detail brushes: solid and lit like the world, but they do not seal the map or split visibility. Use for props, trim, pillars, walkways. |
| [`func_detail_wall`](#func_detail_wall) | solid, hidden | ericw-tools detail variant: like func_detail, but does not clip other world brushes. |
| [`func_detail_illusionary`](#func_detail_illusionary) | solid | Detail brushes that are drawn and lit but do not collide: ivy, chains, cobwebs, cornices. Players, spells and the navmesh pass through; never use them for something that looks like cover. |
| [`func_detail_fence`](#func_detail_fence) | solid, hidden | ericw-tools detail variant for alpha-tested fences. |
| [`func_group`](#func_group) | solid, hidden | TrenchBroom group (merged into the world by the compiler). |
| [`func_wall`](#func_wall) | solid | Solid brush entity that is not part of the world: does not seal or block visibility. Use for grates ({ textures) and toggled walls. |
| [`func_door`](#func_door) | solid | Sliding door. Opens when touched or used, or when triggered if it has a targetname. |
| [`func_portcullis`](#func_portcullis) | solid | Portcullis: a vertical gate driven by the round timer (opens open_delay seconds after the buy freeze ends, closes at round start). |
| [`func_breakable`](#func_breakable) | solid | Breakable barricade, door or window. Fire spells destroy wood (§9.10). |
| [`func_plat`](#func_plat) | solid | Lift. Draw it in its raised position; it starts lowered and rises when a player stands on it. |
| [`func_illusionary`](#func_illusionary) | solid, hidden | Brush entity without collision (Quake). |
| [`func_ladder`](#func_ladder) | solid | Climbable volume (200 u/s). The brush is drawn with its texture (ladder1); players can strafe or jump off. |
| [`func_ivy`](#func_ivy) | solid | Climbable ivy: behaves like func_ladder with rustling sounds. Use grass1 or an ivy texture. |
| [`func_water`](#func_water) | solid | Water volume as a brush entity (swimmable; electrified by Storm spells). |
| [`trigger_hurt`](#trigger_hurt) | solid | Damages players inside the volume. |
| [`trigger_push`](#trigger_push) | solid | Pushes players and objects (jump pads, wind). |
| [`trigger_teleport`](#trigger_teleport) | solid | Teleports players to the info_teleport_destination named by target. |
| [`info_teleport_destination`](#info_teleport_destination) | point | Teleport destination; players arrive facing its yaw. |
| [`light`](#light) | point | Point light (baked into the lightmap and light grid). |
| [`light_spot`](#light_spot) | point | Spot light. The bridge turns it into an ericw-tools light with mangle and cone. |
| [`light_environment`](#light_environment) | point | Sun / moon and sky dome (one per map; place anywhere). Lights every surface that sees a sky face. |
| [`light_style_controller`](#light_style_controller) | point | Runtime light style driver: when triggered, switches or replaces the pattern of one light style (not baked). |
| [`env_glow`](#env_glow) | point | Glow halo sprite that fades when occluded (lanterns, braziers, runes). |
| [`env_sprite`](#env_sprite) | point | Animated sprite (flames, sparks, magic). |
| [`env_fog_volume`](#env_fog_volume) | solid | Fog inside this brush volume (cellars, marsh pockets). |
| [`env_fog_plane`](#env_fog_plane) | point | Ground fog layer: a horizontal fog slab whose top is at this entity's height. |
| [`env_cubemap`](#env_cubemap) | point | Reflection probe for High-preset environment reflections. |
| [`env_3dsky_camera`](#env_3dsky_camera) | point | Origin of the 3D skybox: geometry around it is drawn behind the world, scaled up. |
| [`ambient_sound`](#ambient_sound) | point | Positional ambient sound (looping unless flagged). |
| [`prop_static`](#prop_static) | point | Static model, baked into the world (lit by the light grid). |

## Base classes

## World

### worldspawn

World

Kind: solid

| Key | Type | Default | Range / choices | Meaning | Notes |
|---|---|---|---|---|---|
| `mapversion` | integer |  |  | Map format version: Written by TrenchBroom (220 = Valve). | hidden |
| `message` | string |  |  | Map title |  |
| `_minlight` | integer | `32` |  | Minimum light: Light floor for every surface (ericw units; 32 gives the 12% floor of §14.3). |  |
| `_minlight_color` | color255 | `255 255 255` |  | Minimum light colour |  |
| `_bouncescale` | float | `0.5` |  | Bounce scale: Scale of bounced light (the bridge compiles without texture pixels, so keep it at 0.5). |  |
| `_dirt` | choices | `0` | `0` Off<br>`1` On | Ambient occlusion |  |

## Players and game rules

### info_player_start

Sandbox / practice start. Used by the single-player sandbox and as a fallback spawn.

Kind: point · bases: `Angle`, `PlayerHull`

| Key | Type | Default | Range / choices | Meaning | Notes |
|---|---|---|---|---|---|
| `angle` | integer | `0` |  | Yaw: Facing direction in degrees (0 = +X / east, 90 = +Y / north). | from Angle |

### info_player_covenant

Ashen Covenant (attacker) spawn point. Place at least 5, inside a func_buyzone.

Kind: point · bases: `Angle`, `PlayerHull`

| Key | Type | Default | Range / choices | Meaning | Notes |
|---|---|---|---|---|---|
| `angle` | integer | `0` |  | Yaw: Facing direction in degrees (0 = +X / east, 90 = +Y / north). | from Angle |

### info_player_warden

Lantern Wardens (defender) spawn point. Place at least 5, inside a func_buyzone.

Kind: point · bases: `Angle`, `PlayerHull`

| Key | Type | Default | Range / choices | Meaning | Notes |
|---|---|---|---|---|---|
| `angle` | integer | `0` |  | Yaw: Facing direction in degrees (0 = +X / east, 90 = +Y / north). | from Angle |

### info_player_deathmatch

Quake name of info_player_start, accepted for imported maps.

Kind: point (hidden) · bases: `Angle`, `PlayerHull`

| Key | Type | Default | Range / choices | Meaning | Notes |
|---|---|---|---|---|---|
| `angle` | integer | `0` |  | Yaw: Facing direction in degrees (0 = +X / east, 90 = +Y / north). | from Angle |

### func_buyzone

Buy zone: players of the given team can buy while inside this volume (use the trigger texture).

Kind: solid · bases: `Team`

| Key | Type | Default | Range / choices | Meaning | Notes |
|---|---|---|---|---|---|
| `team` | choices | `0` | `0` Both teams<br>`1` Ashen Covenant (attackers)<br>`2` Lantern Wardens (defenders) | Team | from Team |

### func_nexus

Ley Nexus site: the Rift Seed can be planted and sealed inside this volume (use the trigger texture).

Kind: solid · bases: `Targetname`

| Key | Type | Default | Range / choices | Meaning | Notes |
|---|---|---|---|---|---|
| `site` | choices | `A` | `A` Nexus A<br>`B` Nexus B | Site |  |
| `targetname` | target_source |  |  | Name: Name other entities use to trigger this one. | from Targetname |

### info_target_dummy

Training dummy for the sandbox: takes damage, shows hits, respawns.

Kind: point · bases: `Angle`, `PlayerHull`

| Key | Type | Default | Range / choices | Meaning | Notes |
|---|---|---|---|---|---|
| `health` | integer | `100` | 1 .. 100000 | Health |  |
| `ward` | choices | `0` | `0` None<br>`1` Ward<br>`2` Ward + Hood | Ward |  |
| `respawn` | float | `3` | -1 .. 3600 | Respawn delay (s): Seconds after death before it stands up again (-1 = never). |  |
| `angle` | integer | `0` |  | Yaw: Facing direction in degrees (0 = +X / east, 90 = +Y / north). | from Angle |

| `spawnflags` bit | Meaning | Editor default | Declared by |
|---|---|---|---|
| 1 | Strafes left and right | off | info_target_dummy |
| 2 | Crouches periodically | off | info_target_dummy |

### info_map_params

Map-wide parameters (one per map).

Kind: point · editor box: -16 -16 -16 to 16 16 16

| Key | Type | Default | Range / choices | Meaning | Notes |
|---|---|---|---|---|---|
| `roundtime` | integer | `115` |  | Round time (s): Overrides mp_roundtime for this map (0 = use the cvar). |  |
| `palette` | string | `""` |  | Palette: Shared 256-colour palette name for the palette pass (r_palette_mode). |  |
| `skyname` | string | `sky_dusk` |  | Sky: Sky cube map: textures/sky/<name>_{ft,bk,lf,rt,up,dn}. |  |
| `fog_color` | color255 | `48 52 72` |  | Fog colour |  |
| `fog_start` | integer | `1536` | 0 .. 1000000 | Fog start distance |  |
| `fog_end` | integer | `6000` | 0 .. 1000000 | Fog end distance |  |
| `ambient_color` | color255 | `255 255 255` |  | Model ambient tint: Tint applied to the light grid for models. |  |

### info_nav_hint

Navigation / bot hint for the navmesh annotations (Phase 3).

Kind: point · editor box: -8 -8 0 to 8 8 16

| Key | Type | Default | Range / choices | Meaning | Notes |
|---|---|---|---|---|---|
| `hint` | choices | `0` | `0` Cover<br>`1` Sniper spot<br>`2` Choke point<br>`3` Plant spot<br>`4` Retake path<br>`5` Jump link<br>`6` Crouch-jump link<br>`7` Avoid | Hint |  |
| `team` | choices | `0` | `0` Both teams<br>`1` Ashen Covenant<br>`2` Lantern Wardens | Team |  |
| `radius` | integer | `64` |  | Radius |  |

## Brush geometry

### func_detail

Detail brushes: solid and lit like the world, but they do not seal the map or split visibility. Use for props, trim, pillars, walkways.

Kind: solid

### func_detail_wall

ericw-tools detail variant: like func_detail, but does not clip other world brushes.

Kind: solid (hidden)

### func_detail_illusionary

Detail brushes that are drawn and lit but do not collide: ivy, chains, cobwebs, cornices. Players, spells and the navmesh pass through; never use them for something that looks like cover.

Kind: solid

### func_detail_fence

ericw-tools detail variant for alpha-tested fences.

Kind: solid (hidden)

### func_group

TrenchBroom group (merged into the world by the compiler).

Kind: solid (hidden)

### func_wall

Solid brush entity that is not part of the world: does not seal or block visibility. Use for grates ({ textures) and toggled walls.

Kind: solid · bases: `Targetname`

| Key | Type | Default | Range / choices | Meaning | Notes |
|---|---|---|---|---|---|
| `targetname` | target_source |  |  | Name: Name other entities use to trigger this one. | from Targetname |

### func_door

Sliding door. Opens when touched or used, or when triggered if it has a targetname.

Kind: solid · bases: `Targetname`, `Target`, `MoverSounds`

| Key | Type | Default | Range / choices | Meaning | Notes |
|---|---|---|---|---|---|
| `angle` | integer | `0` |  | Move direction: Yaw in degrees; -1 = up, -2 = down. |  |
| `speed` | integer | `100` | 1 .. 10000 | Speed (units/s) |  |
| `lip` | integer | `8` | -4096 .. 4096 | Lip: Units of the door left visible when fully open. |  |
| `wait` | float | `3` | -1 .. 3600 | Close delay (s): -1 = stays open. |  |
| `dmg` | integer | `2` | 0 .. 10000 | Crush damage: Damage per tick to anything blocking it. |  |
| `health` | integer | `0` | 0 .. 100000 | Health: Above 0: the door opens when damaged. |  |
| `message` | string | `""` |  | Message: Shown to a player who touches a locked door. |  |
| `targetname` | target_source |  |  | Name: Name other entities use to trigger this one. | from Targetname |
| `target` | target_destination |  |  | Target: Entity triggered or used as a destination. | from Target |
| `sounds` | choices | `0` | `0` Silent<br>`1` Stone grind<br>`2` Metal chains (portcullis)<br>`3` Wooden creak<br>`4` Arcane hum | Sounds | from MoverSounds |

| `spawnflags` bit | Meaning | Editor default | Declared by |
|---|---|---|---|
| 1 | Starts open | off | func_door |
| 4 | Don't link with touching doors | off | func_door |
| 32 | Toggle (wait for the next trigger) | off | func_door |
| 256 | Use only (not opened by touch) | off | func_door |

### func_portcullis

Portcullis: a vertical gate driven by the round timer (opens open_delay seconds after the buy freeze ends, closes at round start).

Kind: solid · bases: `Targetname`, `MoverSounds`

| Key | Type | Default | Range / choices | Meaning | Notes |
|---|---|---|---|---|---|
| `open_delay` | float | `20` | 0 .. 3600 | Open delay (s): Seconds after the freeze time ends. |  |
| `speed` | integer | `48` | 1 .. 10000 | Speed (units/s) |  |
| `lip` | integer | `8` | -4096 .. 4096 | Lip: Units left visible below the lintel when open. |  |
| `height` | integer | `0` | 0 .. 65536 | Travel: Distance moved up (0 = brush height minus lip). |  |
| `targetname` | target_source |  |  | Name: Name other entities use to trigger this one. | from Targetname |
| `sounds` | choices | `0` | `0` Silent<br>`1` Stone grind<br>`2` Metal chains (portcullis)<br>`3` Wooden creak<br>`4` Arcane hum | Sounds | from MoverSounds |

| `spawnflags` bit | Meaning | Editor default | Declared by |
|---|---|---|---|
| 1 | Starts open | off | func_portcullis |
| 2 | Also opens when used | off | func_portcullis |

### func_breakable

Breakable barricade, door or window. Fire spells destroy wood (§9.10).

Kind: solid · bases: `Targetname`, `Target`

| Key | Type | Default | Range / choices | Meaning | Notes |
|---|---|---|---|---|---|
| `health` | integer | `100` | 1 .. 1000000 | Health |  |
| `material` | choices | `0` | `0` Wood<br>`1` Glass<br>`2` Stone<br>`3` Metal<br>`4` Plaster | Material: Breaking effects and sounds; also sets the bullet penetration resistance. |  |
| `targetname` | target_source |  |  | Name: Name other entities use to trigger this one. | from Targetname |
| `target` | target_destination |  |  | Target: Entity triggered or used as a destination. | from Target |

| `spawnflags` bit | Meaning | Editor default | Declared by |
|---|---|---|---|
| 1 | Only fire can break it | off | func_breakable |
| 2 | Immune to melee | off | func_breakable |
| 4 | Breaks when touched by a moving player | off | func_breakable |

### func_plat

Lift. Draw it in its raised position; it starts lowered and rises when a player stands on it.

Kind: solid · bases: `Targetname`, `MoverSounds`

| Key | Type | Default | Range / choices | Meaning | Notes |
|---|---|---|---|---|---|
| `height` | integer | `0` | 0 .. 65536 | Travel: Distance travelled (0 = brush height minus 8). |  |
| `speed` | integer | `150` | 1 .. 10000 | Speed (units/s) |  |
| `wait` | float | `3` | 0 .. 3600 | Wait at the top (s) |  |
| `targetname` | target_source |  |  | Name: Name other entities use to trigger this one. | from Targetname |
| `sounds` | choices | `0` | `0` Silent<br>`1` Stone grind<br>`2` Metal chains (portcullis)<br>`3` Wooden creak<br>`4` Arcane hum | Sounds | from MoverSounds |

| `spawnflags` bit | Meaning | Editor default | Declared by |
|---|---|---|---|
| 1 | Low trigger (only triggers at the bottom) | off | func_plat |

### func_illusionary

Brush entity without collision (Quake).

Kind: solid (hidden) · bases: `Targetname`

| Key | Type | Default | Range / choices | Meaning | Notes |
|---|---|---|---|---|---|
| `targetname` | target_source |  |  | Name: Name other entities use to trigger this one. | from Targetname |

### func_ladder

Climbable volume (200 u/s). The brush is drawn with its texture (ladder1); players can strafe or jump off.

Kind: solid

### func_ivy

Climbable ivy: behaves like func_ladder with rustling sounds. Use grass1 or an ivy texture.

Kind: solid

### func_water

Water volume as a brush entity (swimmable; electrified by Storm spells).

Kind: solid · bases: `Targetname`

| Key | Type | Default | Range / choices | Meaning | Notes |
|---|---|---|---|---|---|
| `liquid` | choices | `0` | `0` Water<br>`1` Murky water<br>`2` Lava | Liquid |  |
| `current_speed` | integer | `0` |  | Current speed: Push along the angle direction (u/s). |  |
| `angle` | integer | `0` |  | Current direction |  |
| `targetname` | target_source |  |  | Name: Name other entities use to trigger this one. | from Targetname |

## Triggers

### trigger_hurt

Damages players inside the volume.

Kind: solid · bases: `Targetname`

| Key | Type | Default | Range / choices | Meaning | Notes |
|---|---|---|---|---|---|
| `dmg` | integer | `10` | 0 .. 100000 | Damage per second |  |
| `damagetype` | choices | `0` | `0` Generic<br>`1` Fire (applies Burn)<br>`2` Frost (applies Chill)<br>`3` Crush / fall<br>`4` Drown<br>`5` Instant kill (out of bounds) | Damage type |  |
| `targetname` | target_source |  |  | Name: Name other entities use to trigger this one. | from Targetname |

| `spawnflags` bit | Meaning | Editor default | Declared by |
|---|---|---|---|
| 1 | Start off | off | trigger_hurt |
| 2 | Players only | off | trigger_hurt |

### trigger_push

Pushes players and objects (jump pads, wind).

Kind: solid · bases: `Targetname`

| Key | Type | Default | Range / choices | Meaning | Notes |
|---|---|---|---|---|---|
| `angle` | integer | `0` |  | Push direction: Yaw in degrees; -1 = up, -2 = down. |  |
| `speed` | integer | `1000` | 0 .. 10000 | Speed (u/s) |  |
| `targetname` | target_source |  |  | Name: Name other entities use to trigger this one. | from Targetname |

| `spawnflags` bit | Meaning | Editor default | Declared by |
|---|---|---|---|
| 1 | Once only | off | trigger_push |
| 2 | Players only | off | trigger_push |

### trigger_teleport

Teleports players to the info_teleport_destination named by target.

Kind: solid · bases: `Targetname`, `Target`

| Key | Type | Default | Range / choices | Meaning | Notes |
|---|---|---|---|---|---|
| `targetname` | target_source |  |  | Name: Name other entities use to trigger this one. | from Targetname |
| `target` | target_destination |  |  | Target: Entity triggered or used as a destination. | from Target |

| `spawnflags` bit | Meaning | Editor default | Declared by |
|---|---|---|---|
| 1 | Players only | on | trigger_teleport |
| 2 | Silent | off | trigger_teleport |
| 4 | Keep momentum | off | trigger_teleport |

### info_teleport_destination

Teleport destination; players arrive facing its yaw.

Kind: point · bases: `Targetname`, `Angle`, `PlayerHull`

| Key | Type | Default | Range / choices | Meaning | Notes |
|---|---|---|---|---|---|
| `targetname` | target_source |  |  | Name: Name other entities use to trigger this one. | from Targetname |
| `angle` | integer | `0` |  | Yaw: Facing direction in degrees (0 = +X / east, 90 = +Y / north). | from Angle |

## Lights

### light

Point light (baked into the lightmap and light grid).

Kind: point · bases: `LightBase` · editor box: -8 -8 -8 to 8 8 8

| Key | Type | Default | Range / choices | Meaning | Notes |
|---|---|---|---|---|---|
| `light` | integer | `300` |  | Brightness: Light intensity (ericw-tools units; about 2x the luxel value at the light). | from LightBase |
| `_color` | color255 | `255 255 255` |  | Colour: Light colour, 0-255 per channel. | from LightBase |
| `wait` | float | `1` |  | Fade distance scale: Below 1 the light reaches further, above 1 it fades faster. | from LightBase |
| `delay` | choices | `0` | `0` Linear<br>`1` Inverse distance (1/x)<br>`2` Inverse square (1/x^2)<br>`3` None (infinite range)<br>`5` Inverse square, softened | Falloff | from LightBase |
| `_falloff` | integer | `0` |  | Linear falloff distance: Distance at which a linear light reaches zero (0 = use the brightness value). | from LightBase |
| `_deviance` | float | `0` |  | Soft shadow radius: Jitter the light over this radius for soft shadows (ericw-tools). | from LightBase |
| `_samples` | integer | `16` |  | Soft shadow samples: Samples used with _deviance. | from LightBase |
| `targetname` | target_source |  |  | Name: Name other entities use to trigger this one. | from Targetname |
| `style` | choices | `0` | `0` Normal<br>`1` Torch flicker<br>`2` Slow pulse<br>`3` Fast pulse<br>`4` Candle<br>`5` Fluorescent buzz<br>`6` Strobe<br>`7` Gentle breathe<br>`8` Lantern sway<br>`9` Flicker out<br>`10` Arcane throb<br>`11` Storm flash | Light style: Animated brightness pattern (content/defs/lightstyles.gdf). Lights with a targetname get a switchable style 32-63 automatically. | from LightStyle |

| `spawnflags` bit | Meaning | Editor default | Declared by |
|---|---|---|---|
| 1 | Start off (switchable lights only) | off | LightBase |

### light_spot

Spot light. The bridge turns it into an ericw-tools light with mangle and cone.

Kind: point · bases: `LightBase` · editor box: -8 -8 -8 to 8 8 8

| Key | Type | Default | Range / choices | Meaning | Notes |
|---|---|---|---|---|---|
| `mangle` | string | `0 -90 0` |  | Direction: Yaw pitch roll in degrees; pitch -90 points straight down. |  |
| `_cone` | integer | `40` |  | Outer cone (deg): Full angle of the light cone. |  |
| `_softangle` | integer | `0` |  | Inner cone (deg): Full angle of the fully lit inner cone (0 = hard edge). |  |
| `light` | integer | `300` |  | Brightness: Light intensity (ericw-tools units; about 2x the luxel value at the light). | from LightBase |
| `_color` | color255 | `255 255 255` |  | Colour: Light colour, 0-255 per channel. | from LightBase |
| `wait` | float | `1` |  | Fade distance scale: Below 1 the light reaches further, above 1 it fades faster. | from LightBase |
| `delay` | choices | `0` | `0` Linear<br>`1` Inverse distance (1/x)<br>`2` Inverse square (1/x^2)<br>`3` None (infinite range)<br>`5` Inverse square, softened | Falloff | from LightBase |
| `_falloff` | integer | `0` |  | Linear falloff distance: Distance at which a linear light reaches zero (0 = use the brightness value). | from LightBase |
| `_deviance` | float | `0` |  | Soft shadow radius: Jitter the light over this radius for soft shadows (ericw-tools). | from LightBase |
| `_samples` | integer | `16` |  | Soft shadow samples: Samples used with _deviance. | from LightBase |
| `targetname` | target_source |  |  | Name: Name other entities use to trigger this one. | from Targetname |
| `style` | choices | `0` | `0` Normal<br>`1` Torch flicker<br>`2` Slow pulse<br>`3` Fast pulse<br>`4` Candle<br>`5` Fluorescent buzz<br>`6` Strobe<br>`7` Gentle breathe<br>`8` Lantern sway<br>`9` Flicker out<br>`10` Arcane throb<br>`11` Storm flash | Light style: Animated brightness pattern (content/defs/lightstyles.gdf). Lights with a targetname get a switchable style 32-63 automatically. | from LightStyle |

| `spawnflags` bit | Meaning | Editor default | Declared by |
|---|---|---|---|
| 1 | Start off (switchable lights only) | off | LightBase |

### light_environment

Sun / moon and sky dome (one per map; place anywhere). Lights every surface that sees a sky face.

Kind: point · editor box: -16 -16 -16 to 16 16 16

| Key | Type | Default | Range / choices | Meaning | Notes |
|---|---|---|---|---|---|
| `angle` | integer | `0` |  | Yaw: Direction the light travels, in degrees. |  |
| `pitch` | integer | `-60` |  | Pitch: -90 = straight down (noon), -10 = low (dusk). |  |
| `_light` | integer | `200` |  | Brightness: Sun intensity (ericw _sunlight). |  |
| `_color` | color255 | `255 255 255` |  | Colour |  |
| `_ambient` | integer | `0` |  | Sky dome brightness: Soft light from the whole sky (ericw _sunlight2). |  |
| `_ambient_color` | color255 | `255 255 255` |  | Sky dome colour |  |
| `_penumbra` | float | `0` |  | Penumbra (deg): Softens sun shadows. |  |

### light_style_controller

Runtime light style driver: when triggered, switches or replaces the pattern of one light style (not baked).

Kind: point · bases: `Targetname` · editor box: -8 -8 -8 to 8 8 8

| Key | Type | Default | Range / choices | Meaning | Notes |
|---|---|---|---|---|---|
| `style` | integer | `32` | 0 .. 63 | Style: Light style index 0-63 (32-63 are switchable). |  |
| `pattern` | string | `""` |  | Pattern: Brightness letters a (dark) .. m (normal) .. z (double) at 10 Hz; empty = from lightstyles.gdf. |  |
| `targetname` | target_source |  |  | Name: Name other entities use to trigger this one. | from Targetname |

| `spawnflags` bit | Meaning | Editor default | Declared by |
|---|---|---|---|
| 1 | Start off | off | light_style_controller |

## Environment and effects

### env_glow

Glow halo sprite that fades when occluded (lanterns, braziers, runes).

Kind: point · bases: `Targetname` · editor box: -8 -8 -8 to 8 8 8

| Key | Type | Default | Range / choices | Meaning | Notes |
|---|---|---|---|---|---|
| `model` | sprite | `sprites/glow_soft` |  | Sprite |  |
| `rendercolor` | color255 | `255 255 255` |  | Colour |  |
| `renderamt` | integer | `200` |  | Brightness (0-255) |  |
| `scale` | float | `1` |  | Scale |  |
| `fade_distance` | integer | `2048` |  | Fade distance: Fully faded beyond this distance. |  |
| `targetname` | target_source |  |  | Name: Name other entities use to trigger this one. | from Targetname |

### env_sprite

Animated sprite (flames, sparks, magic).

Kind: point · bases: `Targetname` · editor box: -8 -8 -8 to 8 8 8

| Key | Type | Default | Range / choices | Meaning | Notes |
|---|---|---|---|---|---|
| `model` | sprite | `sprites/ember` |  | Sprite |  |
| `framerate` | float | `10` |  | Frame rate |  |
| `scale` | float | `1` |  | Scale |  |
| `rendermode` | choices | `0` | `0` Additive<br>`1` Alpha blend<br>`2` Alpha test | Render mode |  |
| `rendercolor` | color255 | `255 255 255` |  | Colour |  |
| `renderamt` | integer | `255` |  | Opacity (0-255) |  |
| `targetname` | target_source |  |  | Name: Name other entities use to trigger this one. | from Targetname |

| `spawnflags` bit | Meaning | Editor default | Declared by |
|---|---|---|---|
| 1 | Start off | off | env_sprite |
| 2 | Play once | off | env_sprite |

### env_fog_volume

Fog inside this brush volume (cellars, marsh pockets).

Kind: solid · bases: `Targetname`

| Key | Type | Default | Range / choices | Meaning | Notes |
|---|---|---|---|---|---|
| `fog_color` | color255 | `64 64 80` |  | Colour |  |
| `fog_density` | float | `0.002` |  | Density: Exponential density per unit. |  |
| `fog_max` | float | `0.85` |  | Maximum opacity |  |
| `targetname` | target_source |  |  | Name: Name other entities use to trigger this one. | from Targetname |

### env_fog_plane

Ground fog layer: a horizontal fog slab whose top is at this entity's height.

Kind: point · bases: `Targetname` · editor box: -16 -16 -4 to 16 16 4

| Key | Type | Default | Range / choices | Meaning | Notes |
|---|---|---|---|---|---|
| `fog_color` | color255 | `90 95 110` |  | Colour |  |
| `fog_height` | integer | `48` |  | Thickness |  |
| `fog_density` | float | `0.01` |  | Density |  |
| `radius` | integer | `0` |  | Radius (0 = whole map) |  |
| `targetname` | target_source |  |  | Name: Name other entities use to trigger this one. | from Targetname |

### env_cubemap

Reflection probe for High-preset environment reflections.

Kind: point · editor box: -8 -8 -8 to 8 8 8

| Key | Type | Default | Range / choices | Meaning | Notes |
|---|---|---|---|---|---|
| `cubemapsize` | choices | `64` | `32` 32<br>`64` 64<br>`128` 128<br>`256` 256 | Resolution |  |

### env_3dsky_camera

Origin of the 3D skybox: geometry around it is drawn behind the world, scaled up.

Kind: point · editor box: -16 -16 -16 to 16 16 16

| Key | Type | Default | Range / choices | Meaning | Notes |
|---|---|---|---|---|---|
| `scale` | integer | `16` |  | Scale: World units per 3D sky unit. |  |

### ambient_sound

Positional ambient sound (looping unless flagged).

Kind: point · bases: `Targetname` · editor box: -8 -8 -8 to 8 8 8

| Key | Type | Default | Range / choices | Meaning | Notes |
|---|---|---|---|---|---|
| `noise` | sound | `world/torch_loop` |  | Sound: Sound name from sounds.gdf, e.g. world/wind_loop. | required |
| `volume` | float | `1` |  | Volume: 0-1, multiplies the sound's own volume. |  |
| `radius` | integer | `512` |  | Radius: Audible distance in units. |  |
| `pitch` | integer | `100` |  | Pitch (%) |  |
| `targetname` | target_source |  |  | Name: Name other entities use to trigger this one. | from Targetname |

| `spawnflags` bit | Meaning | Editor default | Declared by |
|---|---|---|---|
| 1 | Start silent | off | ambient_sound |
| 2 | Play once (not looped) | off | ambient_sound |

### prop_static

Static model, baked into the world (lit by the light grid).

Kind: point · editor box: -16 -16 0 to 16 16 32

| Key | Type | Default | Range / choices | Meaning | Notes |
|---|---|---|---|---|---|
| `model` | studio | `""` |  | Model: Model path under models/, e.g. models/props/barrel.gltf. |  |
| `angles` | string | `0 0 0` |  | Pitch yaw roll |  |
| `modelscale` | float | `1` |  | Scale |  |
| `skin` | integer | `0` |  | Skin |  |
| `solid` | choices | `1` | `0` Not solid<br>`1` Bounding box<br>`2` Model hull | Collision |  |
