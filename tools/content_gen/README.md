# tools/content_gen — procedural placeholder content

Phase 0/1 needs real content to load long before artists deliver any. Everything
under `content/textures`, `content/sprites`, `content/sounds` and
`content/models` is generated here by deterministic Python (numpy + Pillow),
written from scratch for this project: no third-party art, audio, fonts or
trademarks are used (PROJECT_PLAN §22).

| Script | Output | Owner |
|---|---|---|
| `generate_assets.py` (this package: `assets/`) | textures, sky, model textures, sprites, sounds, models | assets |
| `build_maps.py` | `content/maps/*.map` (gray-box and test maps) | maps agent; see that script for details |

The maps reference the texture names listed below; `build_maps.py` is not part
of this package.

## Quick start

```sh
python3 tools/content_gen/generate_assets.py                 # generate everything, then validate
python3 tools/content_gen/generate_assets.py --only sounds   # textures,sky,modeltex,sprites,sounds,models,preview
python3 tools/content_gen/generate_assets.py --validate-only # re-check the files on disk
python3 tools/content_gen/generate_assets.py --content /tmp/x  # generate into another content root
python3 tools/content_gen/assets/validate.py                 # validator on its own (exit 1 on failure)
```

* **Deterministic:** each random stream is seeded from the asset name
  (`common.rng_for`), so a re-run reproduces byte-identical files with the
  same Python/numpy/Pillow versions, and adding an asset never changes another.
* **Fast enough:** `modeltex` and `models` take about 120 s together on
  this VM; the ten roster characters (30 clips each, their swinging joints
  simulated per frame) are most of it; the other steps take seconds, and
  `preview.py` builds one module in about ten.
* **Small:** about 55 MB in total (budget 64 MB, raised from 32 MB for the
  pre-alpha's clips and characters): 29 MB of it is `content/models` (the
  roster about 2.1 MB a character), as glTF with embedded base64 buffers.
  The compiled models are about a third of that.
* **Requirements:** Python 3.10+, numpy, Pillow. No network, no SciPy.

## Inventory

### World textures — `content/textures/<name>.png`

All are palette-quantised to at most 64 colours (median cut) and stored as RGB
PNG (RGBA for `{` alpha-tested textures). `texc` re-palettises and compresses.
Material textures are authored at 2x/4x, box-downsampled and **tile seamlessly**
(the validator checks it). No baked lighting: only subtle crevice grime.

| Name (map/material) | File | Size | Notes |
|---|---|---|---|
| `gb_floor` | `gb_floor.png` | 128×128 | dev gray-box, darker grey (92), 16/64-unit grid, faint size label |
| `gb_wall` | `gb_wall.png` | 128×128 | dev gray-box, mid grey (128) |
| `gb_ceil` | `gb_ceil.png` | 128×128 | dev gray-box (112) |
| `gb_trim` | `gb_trim.png` | 64×64 | dev trim with two recessed bands |
| `gb_orange` | `gb_orange.png` | 128×128 | team ember (attackers) gray-box |
| `gb_blue` | `gb_blue.png` | 128×128 | team azure (defenders) gray-box |
| `gb_nexus_a` | `gb_nexus_a.png` | 128×128 | floor marker: warm ring + large "A" |
| `gb_nexus_b` | `gb_nexus_b.png` | 128×128 | floor marker: cool ring + large "B" |
| `stone_brick1` | `stone_brick1.png` | 256×256 | running-bond castle stone, mortar, moss |
| `stone_floor1` | `stone_floor1.png` | 256×256 | irregular flagstones |
| `stone_block1` | `stone_block1.png` | 128×128 | large dressed ashlar blocks |
| `wood_plank1` | `wood_plank1.png` | 128×128 | horizontal floor planks, nails |
| `wood_beam1` | `wood_beam1.png` | 64×128 | vertical timber beam (grain along v) |
| `metal_plate1` | `metal_plate1.png` | 128×128 | riveted iron plates with rust |
| `{grate1` | `{grate1.png` | 64×64 RGBA | iron grate, binary alpha cut-out (alpha 0 = hole) |
| `rock1` | `rock1.png` | 256×256 | natural rock face |
| `dirt1` | `dirt1.png` | 128×128 | earth with pebbles |
| `grass1` | `grass1.png` | 128×128 | muted grass with bare patches |
| `plaster1` | `plaster1.png` | 128×128 | stained plaster |
| `roof_tile1` | `roof_tile1.png` | 128×128 | clay roof tiles; ridge toward the image top, eaves toward the bottom |
| `crate1` | `crate1.png` | 64×64 | crate face (world brush version) |
| `door_wood1` | `door_wood1.png` | 128×256 | plank door, iron straps, ring handle at the right |
| `rune_glow1` | `rune_glow1.png` | 64×64 | glowing violet warding glyph on dark stone (use as fullbright/self-illum) |
| `ladder1` | `ladder1.png` | 64×128 | ladder rails + rungs on a dark backing, tiles vertically |
| `*water1` | **`water1.png`** | 128×128 | liquid; see naming rule below |
| `sky_dusk` | `sky_dusk.png` | 128×128 | sky-surface stand-in for the editor/WAD (the forward face); the renderer uses the cubemap |
| `sky_gold` `sky_mire` `sky_stars` `sky_ember` `sky_aurora` | `<name>.png` | 128×128 | the same for the painted skies |
| `clip` `skip` `hint` `trigger` `origin` `nodraw` | `<name>.png` | 64×64 | tool textures, labelled, distinct colours |
| — | `detail_grain.png` | 128×128 **L** | detail texture, mean exactly 128 so "multiply ×2" is neutral |
| — | `_preview_sheet.png` | 1000×1250 | contact sheet of all world textures (documentation only) |

**Naming rules (bridge rule, architecture §6):** ≤ 15 characters, flat
namespace. File lookup is `content/textures/<name>.png`, with one exception:
names starting with `*` (liquids) drop the `*` in the file name, because `*`
is not a legal file-name character on Windows. So the map/material name
`*water1` maps to `content/textures/water1.png`. The `{` prefix is kept
(`{grate1.png`). Files whose name starts with `_` are documentation, not
textures; content builds should skip them.

### Theme sets of the pre-alpha maps (`assets/theme_textures.py`)

One set per map (PREALPHA_PLAN §4.3, §4.4), generated with the world
textures (`generate_assets.py --only textures`), each registered in
`content/defs/materials.gdf` with its footstep `surface`. The MVP `ak_`
textures above stay byte-identical (render goldens); the sets add to them.

| Set | Walls | Floors (one per site lane, P38) | Trim, props, accents |
|---|---|---|---|
| `ak_` Ashford Keep (golden hour) | `ak_sandstone` `ak_plaster` | `ak_flagstone` `ak_yard` `ak_planks` `ak_grass` | `ak_timber` (trim) `ak_rooftile` `ak_door`; the MVP `ak_trim` `ak_nexus_a/b` `ak_sign_a/b` |
| `mw_` Mirewood Abbey (overcast) | `mw_stone` `mw_plaster` | `mw_flag` `mw_board` `mw_mud` `mw_reeds` | `mw_trim` `mw_slate` `mw_glass` (fullbright) `*mw_water` |
| `vt_` Spire of Vel'Thar (night) | `vt_marble` `vt_panel` `vt_plaster` | `vt_checker` `vt_carpet` `vt_parquet` | `vt_brass` `vt_books` `vt_rune` `vt_window` (both fullbright) |
| `ef_` Emberforge | `ef_basalt` `ef_rock` `ef_brick` | `ef_flag` `ef_iron` `ef_timber` | `ef_bronze` `{ef_grate` `ef_ember` (fullbright floor accent) `*ef_lava` (fullbright liquid) |
| `fm_` Frostmere Harbor | `fm_timber` `fm_stone` | `fm_cobble` `fm_ice` `fm_snow` `fm_deck` | `fm_trim` `fm_canvas` `fm_crate` `fm_barrel` `fm_shingle` |
| `kit_` every map | | | `kit_ban_cov` (Covenant crimson) `kit_ban_war` (Wardens sky blue) team banners; `kit_skill`, the one skill-route trim (P23); `kit_jumppad` `kit_tele` floor pads (fullbright) |

**Visibility rule (PREALPHA_PLAN §6, principles P34).** Every theme texture
whose role is `wall` or `floor` is mid-tone and calm: mean HSV value
0.35-0.65, luma standard deviation at most 0.09, high-frequency luma
deviation (minus a 3-texel blur) at most 0.05. `paint.calm` sets
the value and caps the contrast while painting; the validator
(`check_theme_textures`) measures the PNG. Emissive textures (role
`accent`: runes, windows, glass, ember cracks, pads) belong above head height
or on floors; materials.gdf gives them `fullbright`.

**The rich sets (2026-12-23, `ornament.py` and `hangings.py`).** The compact
maps draw at least 28 different textures (P48), so each theme got about 16
more: architecture in bands and panels, patterned floors and ceilings, and
pictures. Same roles and checks as above, plus the role `band` (a base course
or frieze, 128 x 64: it tiles sideways only, and `mapgen.negspace.Walls` puts
its top edge on the band's top).

| Set | Walls | Bands, columns | Floors | Ceilings | Pictures (`P.hanging`, `P.floor_inlay`) | Cut-outs and lights |
|---|---|---|---|---|---|---|
| `ak_` | `ak_bigstone` `ak_oldwall` `ak_panel` | `ak_base` `ak_frieze` `ak_column` | `ak_tile` `ak_herring` | `ak_coffer` | `ak_medal` `ak_rug` `ak_tapestry` `ak_rack` | `{ak_shield` `{ak_ivy` `ak_window` (fullbright) |
| `mw_` | `mw_bigstone` `mw_ruin` `mw_arcade` | `mw_base` `mw_frieze` `mw_column` | `mw_tile` `mw_moss` | `mw_coffer` | `mw_medal` `mw_tapestry` `mw_relief` `mw_slab` | `{mw_vine` `mw_candle` (fullbright) |
| `vt_` | `vt_ashlar` `vt_damask` `vt_sigil` | `vt_base` `vt_frieze` `vt_column` | `vt_hex` `vt_herring` | `vt_stars` `vt_coffer` | `vt_medal` `vt_rug` `vt_tapestry` `vt_relief` | `{vt_rail` `vt_crystal` (fullbright) |
| `ef_` | `ef_bigstone` `ef_runewall` `ef_ore` | `ef_base` `ef_frieze` `ef_column` | `ef_hex` `ef_tread` | `ef_coffer` | `ef_medal` `ef_banner` `ef_king` `ef_rack` | `{ef_shield` `ef_rune` `ef_crystal` (both fullbright) |
| `fm_` | `fm_bigstone` `fm_redboard` `fm_blueboard` `fm_panel` | `fm_base` `fm_frieze` `fm_column` | `fm_slate` `fm_herring` | `fm_coffer` | `fm_medal` `fm_rug` `fm_sail` `fm_relief` `fm_chart` | `{fm_icicle` `{fm_net` `fm_window` (fullbright) |
| `kit_` | | | | | | `kit_lamp` (fullbright) `{kit_chain` `{kit_web` `{kit_iron` |

The painters are split by what they know: `paint.py` (value and contrast
control, bonds, planks, cracks, moss), `ornament.py` (carving, friezes,
panels, coffers, tiles), `hangings.py` (emblems, medallions, tapestries,
reliefs, windows, ivy, chains); `theme_textures.py` says which theme uses what
in which colours.

### Sky cubemap — `content/textures/sky/<name>_{ft,bk,lf,rt,up,dn}.png`

| Sky | Map | Faces | Look |
|---|---|---|---|
| `sky_dusk` | the test maps (render goldens) | 256×256 RGB, one shared 64-colour dithered palette | dusk gradient, sun glow at the horizon, cloud bands, two hill layers. **Frozen**: `DuskSky` must keep producing byte-identical faces |
| `sky_gold` | Ashford Keep | 512×512 RGB, full colour | golden hour: low warm sun, high cirrus and altocumulus with orange and pink rims over a blue zenith, far hills, a distant castle, a tree line |
| `sky_mire` | Mirewood Abbey | 512×512 RGB | bright grey-teal overcast with pale breaks, a veiled sun with a ray fan, misty tree lines, dead trees |
| `sky_stars` | Spire of Vel'Thar | 512×512 RGB | deep night: dense stars with glints, a violet-blue nebula band overhead, a large gibbous moon and a small red moon, thin moonlit cirrus, a dark range |
| `sky_ember` | Emberforge | 512×512 RGB | volcanic red-orange: ash clouds glowing from below near the horizon and dark overhead, smoke columns, drifting embers, black jagged peaks |
| `sky_aurora` | Frostmere Harbor | 512×512 RGB | pre-dawn: green-cyan aurora curtains overhead, a pale gold band at the horizon, stars fading toward the dawn, snowy peaks, harbour roofs and masts |

`_<name>_preview.png` next to the faces is a cross of the six faces
(documentation; the content build skips it).

**Format.** The painted skies are 512×512 RGB PNGs with no palette (PROJECT_PLAN
§15.2: 6×512² High). The renderer decodes any sky to RGBA8 and builds its own
mip chain (`engine/render/sky.cpp`), so a sky costs 6 × 512² × 4 × 4/3 =
**8.4 MB** of GPU memory whatever it is stored as (2.1 MB for 256² faces), and
only one sky is loaded at a time. `tools/build_content.py` therefore compiles
them with `texc --cubemap ... --format rgba8 --palette 0 --no-mips` (6.3 MB
`.gtex` on disk, about 0.6–1.2 MB of PNG source per sky). A 256-colour palette or
BC1 would bring back the banding and 4×4-block blotches the old dusk sky
had; `sky_dusk` keeps its old build (default palette + BC1) because the render
goldens were made with it.

**The painter** (`assets/sky.py`, `PaintedSky`) evaluates a `SkyDef` per
texel *direction* (all six faces at once), so the faces are seamless by
construction. Angles: azimuth = engine yaw, `atan2(y, x)` in degrees (0 = +X,
90 = +Y); elevation in degrees above the horizon. A `SkyDef` has:

| Field | What it paints |
|---|---|
| `key_az`, `key_el` | the key light (sun, moon or glow): the warm side of the gradient, cloud lighting, rims on silhouettes |
| `gradient` | colour stops by elevation toward and away from the key light, `spread`, `ground` colour below the horizon |
| `bodies` | `Body`: sun or moon disc (anti-aliased), wide glow, corona; a moon is shaded (`phase`, `phase_angle`, maria); `veiled` draws the disc under the clouds |
| `stars` | three hashed star grids in direction space (faint, medium, bright with glints), magnitude and colour-temperature spread, `dawn_fade` toward the key light |
| `band` | nebula / milky-way band on a great circle (`pole_az`, `pole_el`, `width`) with dust lanes; stars are denser inside it |
| `aurora` | `Curtain`s ray-marched as vertical sheets between two altitudes: bright lower edge, vertical rays, colour by height |
| `clouds` | `Clouds` decks on a plane above the viewer (true perspective toward the horizon) from a periodic noise tile with a mip chain; lit from the key light (bright rims, shaded cores, forward scatter near the light) or from below (`under_lit`), soft value terraces (`steps`), haze into the sky colour with distance. Highest deck first |
| `rays` | a god-ray fan below the key light |
| `smoke`, `embers` | smoke columns rising from the horizon (lit from below), drifting ember specks |
| `layers` | silhouette `Layer`s far to near (atmospheric perspective: far light and hazy, near dark), each a list of `Shape`s: `hills`, `peaks` (jagged, two-tone facets, optional snow), `forest`, `woods`, `castle`, `roofs` (heightfields over azimuth), `masts` and `deadtrees` (drawn into a sprite strip) |
| `mists` | horizontal mist bands drawn after silhouette layer `after` |
| `horizon_glow` | a glow band along the horizon at the key azimuth |
| `light` | the matching `light_environment` (below) |

**Light for the map.** `sky.SKY_LIGHTS[name]` (from each `SkyDef.light`) is
the `light_environment` that agrees with the sky. Convention (the maps' and
`entities.gdf`'s): `angle` is the yaw the light *travels* = source azimuth +
180, `pitch` is negative downward = −source elevation.

| Sky | Source (az, el) | `angle` | `pitch` | `_light` | `_color` | `_ambient` | `_ambient_color` |
|---|---|---|---|---|---|---|---|
| `sky_gold` | sun (140, 20) | 320 | -20 | 240 | 255 214 160 | 120 | 150 168 210 |
| `sky_mire` | veiled sun (60, 38) | 240 | -38 | 130 | 222 230 214 | 170 | 170 188 184 |
| `sky_stars` | large moon (35, 40) | 215 | -40 | 110 | 170 186 255 | 70 | 70 70 130 |
| `sky_ember` | down the smoke shafts from the glow side (-120, 70) | 60 | -70 | 150 | 255 150 90 | 90 | 170 70 50 |
| `sky_aurora` | dawn side, high (110, 50) | 290 | -50 | 120 | 180 210 235 | 110 | 90 120 160 |

`sky_ember` and `sky_aurora` have no disc to match: their key glow sits at the
horizon (elevation 4 and −6), which would light nothing inside a map, so the
light comes from the glow's azimuth but steep. A map names its sky in
`info_map_params` (`"skyname" "sky_gold"`): that is required, because the
schema's default `skyname` is `sky_dusk` and it wins over the `skybox` of the
sky brushes' material. The sky textures of the same names (`sky_gold` ...)
exist for the editor and the WAD.

**Adding a sky.** Write a `SkyDef` in `assets/sky.py` and add it to `SKIES`;
add `<name>` to `mapgen/textures.py` (128×128) and a `material "<name>"` to
`defs/materials.gdf` (the flat stand-in texture comes from the `SKIES` entry
in `assets/textures.py`); run `generate_assets.py --only sky` and check
`_<name>_preview.png`, then look at it in the engine (a room with sky walls
and ceiling, e.g. `tests/data/maps/render/rt_sky.map` with another
`skyname`). The validator checks every sky: face size and mode, seams,
the GL recipe, no banding (`sky_banding`) and detail overhead
(`sky_overhead_detail` on the up face and the top third of every side face).

**Convention.** Engine axes: **+X forward, +Y left, +Z up**. Each face image is what a viewer at
the cube centre sees looking along the face's forward axis **F**, with the
image's right edge toward **R** and its top edge toward **T** (R = F × T, an
ordinary right-handed camera):

| Face | F (looking along) | R (image right, +u) | T (image top, −v) | Same as |
|---|---|---|---|---|
| `ft` | +X | −Y | +Z | looking forward |
| `bk` | −X | +Y | +Z | looking back |
| `lf` | +Y | +X | +Z | looking left |
| `rt` | −Y | −X | +Z | looking right |
| `up` | +Z | +Y | +X | stand facing −X, look straight up |
| `dn` | −Z | −Y | +X | stand facing +X, look straight down |

Sampling a world direction **d**: choose the face whose F has the largest
`dot(d, F)`, then

```
u = 0.5 + 0.5 * dot(d, R) / dot(d, F)        (u = 0 at the image's left edge)
v = 0.5 - 0.5 * dot(d, T) / dot(d, F)        (v = 0 at the image's top row)
```

**GL / D3D11 upload recipe** (both APIs use the same face layout when rows are
uploaded top row first): sample with the lookup vector `g = (d.x, d.z, d.y)` and
upload the faces in API order +X, −X, +Y, −Y, +Z, −Z as
`ft, bk, up rotated 90° clockwise, dn rotated 90° clockwise, lf, rt`.
`assets/sky.py::gl_face_images` builds that list; `validate.py` checks it
against the GL face equations (OpenGL 4.6, table 8.19) and checks that every
face edge is seamless with its neighbour under the convention above.

### Model textures — `content/textures/models/`

| File | Size | Content |
|---|---|---|
| `blockout.png` | 256×256 RGB | character albedo atlas: head (face at u = 0.5), torso, arm, leg, glove (hand), foot, neck, caps, tabard, pauldron, belt, plus a painted legend |
| `blockout_mp.png` | 256×256 RGBA | multipurpose map (PROJECT_PLAN §6.5): **R** specular/reflection mask (pauldrons, buckle, strap), **G** self-illumination (chest rune gem), **B** team change-colour mask (tabard panel and pauldron band), **A** detail-texture mask (cloth/leather 1.0, metal 0.6, skin 0.35) |
| `covenant.png`, `warden.png` | 256×256 RGB | faction mage atlases, one layout (`MAGE` in `assets/layout.py`): head, robe above the waist (torso), robe below it (skirt, front at u = 0.25), sleeve, cloak outside and lining, headgear (hood, or hat crown), mantle, hat brim, belt, glove (hand), foot, neck, dark insides (shadow), caps. The Covenant's cloth is black with a navy cloak and dark red piping, the Wardens' white with a pale blue cape and gold piping (the team schemes) |
| `covenant_mp.png`, `warden_mp.png` | 256×256 RGBA | their multipurpose maps. **B** team mask (about a quarter of each atlas): the stripe down the front of the robe, the hem band, the cuffs, the cloak's border, sigil and lining, the whole hood (Covenant), the hat, the underside of its brim and the mantle (Wardens). **G**: the amulet gem. **R**: amulet setting, belt buckle, hat band buckle, mantle clasp |
| `<character>.png`, `<character>_mp.png` | 512×512 RGB, RGBA | one atlas and multipurpose map per roster character (ten names, below). Each module lays out and paints its own: face, hair, skin, outfit, swatches of flat colour. **B** covers at least 16% of her surface |
| `v_staff.png` | 512×512 RGB | viewmodel atlas: leather grip, staff wood, metal, glowing violet crystal and the sleeve in the top left quarter; the gloves (back of the hand, open hand, finger, thumb, gauntlet, strap, plate, gem) in the rest. Full colour, not quantised, like every viewmodel atlas |
| `v_<item>.png`, `v_<item>_mp.png` | 512×512 RGB, RGBA | one atlas and multipurpose map per item viewmodel (sixteen names, below): the `v_staff` layout with the item's own palette, plus the regions its module adds in the free areas. **G** marks what glows (crystals, embers, runes, the gem of the gloves) |
| `props.png` | 128×128 RGB | crate face, crate top, torch wood, torch iron, pitch-soaked torch head |
| `w_foci.png`, `w_foci_mp.png` | 256×256 RGB, RGBA | the held foci (`assets/foci.py`): wood, leather, gold, steel, dark iron, paper, string and a crystal rect with **B** (school colour) and **G** (glow) |

Team-colour regions are painted light grey (≈196) in the albedo so the
renderer can multiply by the team colour where `B` is set. UV rects are in
`assets/layout.py` (shared by the painter and the mesh builder).

## Sprites — `content/sprites/*.png` + `sprites.gdf`

All RGBA. **Additive/glow** sprites have a black background and are
premultiplied-friendly (RGB ≤ A, A = brightest channel). **Alpha** sprites use
straight alpha with the RGB bled into transparent texels. Flipbook frames are
row-major from the top-left.

| Sprite | Sheet | Frames | fps | Render | Orientation | Usage |
|---|---|---|---|---|---|---|
| `fireball` | 512×64 | 8 (8×1, 64²) | 15, loop | additive | facing | effect |
| `flame`, `flame_cold` | 256×64 | 8 (8×1, 32×64) | 12, loop | additive | facing | effect (a torch, brazier or hearth flame with its foot at the bottom edge; the cold one is blue) |
| `explosion_fire` | 256×256 | 16 (4×4, 64²) | 24 | additive | facing | effect |
| `glow_soft` | 64×64 | 1 | 0 | glow | facing | effect (white, tinted) |
| `flare_cast` | 64×64 | 1 | 0 | glow | facing | effect (white star flare, tinted) |
| `spark` | 16×16 | 1 | 0 | additive | facing | particle |
| `pixel` | 4×4 | 1 | 0 | alpha | facing | particle (solid white, Quake II-style pixel particles) |
| `smoke_puff` | 256×64 | 4 (4×1, 64²) | 0 (variants) | alpha | facing | particle |
| `ember` | 16×16 | 1 | 0 | additive | facing | particle |
| `beam_lightning` | 128×32 | 1 | 0 | additive | axial | beam (soft core along +u, tiles along u; the beam renderer displaces geometry) |
| `bolt_impact` | 256×32 | 8 (8×1, 32²) | 20 | additive | facing | effect (blue-white) |
| `scorch` | 64×64 | 1 | 0 | alpha | facing | decal |
| `frost_patch` | 64×64 | 1 | 0 | alpha | facing | decal |
| `crosshair` | 32×32 | 1 | 0 | alpha | facing | hud (plus centred on texel corner 16,16) |

`sprites.gdf` schema (one block per sprite):

```text
sprite <name> {
    texture      "sprites/<name>"   // relative to content/, no extension
    frames       <n>
    columns      <n>                // frame grid, row-major from the top-left
    rows         <n>
    frame_size   <w> <h>            // pixels
    fps          <f>                // 0 = static, or frames are random variants
    loop         true|false
    render       additive|alpha|alphatest|glow
    orientation  facing|axial
    usage        effect|particle|beam|decal|hud
}
```

## Sounds — `content/sounds/**/*.wav` + `sounds.gdf`

16-bit PCM mono WAV, 44100 Hz except `spells/dryfire`, `world/door_stop`,
`world/torch_loop` and `world/wind_loop` at 22050 Hz (period crunch). Every
file peaks at exactly −1 dBFS. Perceived level (maximum momentary K-weighted
loudness, BS.1770-style) is matched per sound: quiet sounds are raised with
gentle saturation, loud ones get a `volume` below 1.0 in `sounds.gdf`, so
`file × volume` lands on the sound's target. Loops are synthesised with
circular operations only (FFT-shaped noise, whole-cycle modulation, wrapped
events), so **the whole file loops seamlessly: loop start = first sample, loop
end = last sample**. One-shots start and end in silence.

| Sound | Length | Loop | Audible | Class | Priority |
|---|---|---|---|---|---|
| `player/footstep_stone1..4` | 0.24 s | no | 1100 | footstep | 8 |
| `player/footstep_wood1..2` | 0.30 s | no | 1100 | footstep | 8 |
| `player/jump` | 0.40 s | no | 800 | footstep | 7 |
| `player/land` | 0.45 s | no | 1100 | footstep | 8 |
| `player/land_hard` | 0.65 s | no | 1400 | footstep | 8 |
| `player/hurt` | 0.50 s | no | 1200 | voice | 7 |
| `spells/fireball_cast` | 0.85 s | no | 2400 | spell | 9 |
| `spells/fireball_loop` | 2.00 s | **yes** | 900 | spell | 6 |
| `spells/fireball_explode` | 1.90 s | no | 3000 | spell | 9 |
| `spells/storm_cast` (crack + zap, near layer) | 0.65 s | no | 2600 | spell | 9 |
| `spells/storm_cast_far` (low distant layer) | 1.80 s | no | 3000 | spell | 8 |
| `spells/bolt_impact` | 0.42 s | no | 1500 | spell | 7 |
| `spells/dryfire` | 0.20 s | no | 400 | spell | 5 |
| `world/door_move` | 2.00 s | **yes** | 1500 | world | 4 |
| `world/door_stop` | 0.75 s | no | 1500 | world | 4 |
| `world/plat_move` | 1.50 s | **yes** | 1500 | world | 4 |
| `world/torch_loop` | 3.00 s | **yes** | 400 | world | 2 |
| `world/wind_loop` | 6.00 s | **yes** | 2048 | world | 1 |
| `world/water_splash` | 0.95 s | no | 1000 | world | 6 |
| `ui/click`, `ui/hitmarker`, `ui/headshot`, `ui/kill_confirm`, `ui/ward_break` | 0.07–0.85 s | no | 0 (2D) | ui | 10 |
| `ui/buy`, `ui/round_start`, `ui/round_win`, `ui/round_lose`, `objective/planted`, `objective/sealed`, `objective/seed_pickup` (Sunder, MVP M3) | short | no | 0 (2D) | ui | 10 |
| `objective/rift_pulse`, `objective/erupt` | short / long | no | 1500, 4000 | world | 9, 10 |
| `world/item_pickup` | 0.25 s | no | 800 | world | 6 |
| `player/spawn` | 0.90 s | no | 900 | world | 6 |
| `spells/hex_cast`, `warden_cast`, `darts_cast`, `crossbow_cast`, `frost_cast`, `censer_cast`, `gale_cast`, `bow_release`, `lancet_cast`, `void_cast` (temporary item casts, MVP M2) | 0.3–0.9 s | no | 400–3000 | spell | 8–9 |
| `spells/lancet_cast_far`, `spells/void_cast_far` (far layers) | 1.2 s, 1.8 s | no | 4000, 5000 | spell | 8 |
| `spells/chain_loop` | 1.00 s | **yes** | 1500 | spell | 7 |

Pre-alpha additions (PREALPHA_PLAN §4–5, [arsenal-v2.md](../../docs/design/arsenal-v2.md)).
Rates are 44100 Hz except the `_far` layers, the 4–8 s loops and `world/gate_open` (22050 Hz).

| Sound | Length | Loop | Audible | Class | Priority |
|---|---|---|---|---|---|
| `player/footstep_dirt1..4`, `_grass1..4`, `_metal1..4`, `_water1..4` (wading), `_snow1..4` | 0.26–0.50 s | no | 1100 | footstep | 8 |
| `player/footstep_carpet1..2`, `_mud1..2`, `_ice1..2` (stone pitched up + a squeak) | 0.19–0.40 s | no | 1100 | footstep | 8 |
| `player/land_soft` (dirt, grass, snow, carpet, mud), `player/land_water` | 0.45 s, 1.10 s | no | 1100, 1400 | footstep | 8 |
| `player/cloth1..3` (jumps, sharp turns) | 0.25–0.33 s | no | 500 | footstep | 5 |
| `player/draw_wand`, `draw_staff`, `draw_tome`, `draw_blade` (item switch) | 0.45–0.60 s | no | 600 | footstep | 6 |
| `player/heal_tick` (a Sanctuary heal) | 0.40 s | no | 500 | world | 6 |
| `spells/stream_start` + `_far`, `spells/arc_start` + `_far` (channel openings) | 0.5–1.0 s | no | 2200–2400 (far 3500–4000) | spell | 9 (far 8) |
| `spells/stream_loop` (flame jet), `spells/arc_loop` (continuous lightning) | 2.0 s, 1.5 s | **yes** | 1600, 1800 | spell | 8 |
| `spells/ball_cast`, `spells/ball_loop` (orb in flight), `spells/ball_zap` (aura hit) | 0.8 s, 1.5 s, 0.3 s | ball_loop | 2400, 1500, 1500 | spell | 9, 7, 7 |
| `spells/prism_cast` + `_far`, `spells/prism_bounce` (glassy ping) | 0.45, 0.8, 0.45 s | no | 2000 (far 3500), 1200 | spell | 9, 8, 7 |
| `spells/orb_cast`, `cinder_cast`, `carpet_cast` (alternate casts) | 0.70–0.85 s | no | 2000–2200 | spell | 9 |
| `spells/icewall_rise`, `icewall_break`, `bulwark_rise`, `bulwark_break` | 1.0–1.3 s | no | 2000 | spell | 9 |
| `spells/leap` (Wind Leap) | 0.80 s | no | 1500 | spell | 8 |
| `spells/sanctuary_bloom`, `spells/sanctuary_loop` (field) | 1.5 s, 4.0 s | sanctuary_loop | 2000, 900 | spell | 9, 6 |
| `spells/glyph_arm` (quiet), `spells/glyph_trigger` | 0.4 s, 1.3 s | no | 500, 2500 | spell | 7, 9 |
| `spells/rime_burst`, `spells/rime_loop` (field) | 1.2 s, 4.0 s | rime_loop | 2000, 900 | spell | 9, 6 |
| `world/marsh_loop`, `water_loop`, `forge_loop`, `lava_loop`, `library_loop`, `harbor_loop`, `fire_loop` (map ambience) | 4–8 s | **yes** | 700–2048 | world | 1–2 |
| `world/teleport`, `world/jump_pad`, `world/wood_break` | 0.7–1.2 s | no | 1400–1800 | world | 7 |
| `world/gate_open` (chain, grind, clank) | 2.6 s | no | 2000 | world | 5 |
| `voice/<character>/<id>` (160 lines, see Voices below) | 0.3–2.0 s | no | 1400 (hurt, death 1200) | voice | 6 (callouts, hurt, death 7) |

`sounds.gdf` schema (one single-line block per sound; the name is the path
under `sounds/` without extension):

```text
sound "<path>" { file "sounds/<path>.wav"  volume <0..1>  loop true|false  audible <units>
                 class footstep|spell|world|ui|voice  priority <0..10> }
```

`audible 0` means a 2D/local sound (UI). Higher `priority` = more important;
lower-priority voices are stolen first.

### Voices — `content/sounds/voice/<character>/<id>.wav`

The script is [`content/defs/voices.gdf`](../../content/defs/voices.gdf) (its
header documents the format, the sixteen line ids and when the client plays
each). `assets/voice.py` reads it, so the text has one source: every line
becomes a `SoundSpec` (22050 Hz mono 16-bit, class `voice`, audible 1400,
`hurt` and `death` 1200; priority 7 for the callouts `plant`, `seal`,
`utility`, `spotted`, `low_health`, `last_alive` and for `hurt`/`death`, 6
otherwise). The 160 files take about 7.2 MB (mean 1.0 s per line).

**The placeholder synthesiser** is a formant "babble" voice:

1. *Text → plan.* Words split into rough syllables (onset consonants, vowel
   letters → a vowel or diphthong of an adult female formant table, the
   word's final consonants). Stops are a closure and a noise burst,
   fricatives shaped noise, nasals and glides voiced with their own formants.
   Syllable length = 1 / (rate × emotion speed × `TEMPO`), stressed × 1.15,
   unstressed × 0.85, phrase-final × 1.3; commas, full stops and ellipses
   insert 0.08 / 0.12 / 0.2 s pauses. Pitch: an accent on stressed
   syllables, −2 semitones of declination per phrase, +5 st at `?`, a fall at
   `.` and `!`, a continuation rise at `,`.
2. *Plan → sound.* A band-limited sawtooth follows the pitch (vibrato,
   jitter, shimmer; period doubling for rough voices; a creaky drop at
   phrase ends for `fry`), plus aspiration noise gated by the glottal phase.
   Four moving formant resonances (a Klatt-style cascade) and a spectral
   tilt are applied frame by frame as minimum-phase filters
   (`dsp.ola_filter`: 256-sample Hann frames, 1024-point FFT, vectorised);
   fricative noise has its own band filter.
3. *Emotion* per line id (`voice.EMOTION`): pitch offset, pitch range,
   speed, vocal effort (brighter, higher F1), extra breath and the loudness
   target (−14 for `big_spell` and `death` … −18 for `healed` and
   `defeat`). `hurt` is a 0.3–0.4 s pressed grunt, `death` a 0.9–1.2 s
   rising-then-falling cry.

| Character | f0 Hz | Formant scale | Breath | Syll./s | Pitch range | Vibrato st @ Hz | Rough | Fry | Brightness |
|---|---|---|---|---|---|---|---|---|---|
| cinder_witch | 225 | 1.03 | 0.16 | 5.6 | 1.30 | — | 0.04 | — | 1.05 |
| grave_warlock | 176 | 0.96 | 0.34 | 4.2 | 0.55 | — | 0.06 | 0.7 | 0.78 |
| blood_hexer | 212 | 1.00 | 0.10 | 4.8 | 1.25 | 0.22 @ 5.6 | — | — | 1.10 |
| storm_oni | 148 | 0.91 | 0.22 | 5.2 | 1.20 | — | 0.38 | 0.1 | 0.92 |
| thorn_shaman | 190 | 0.95 | 0.30 | 4.6 | 1.55 | 0.45 @ 4.2 | 0.05 | — | 0.85 |
| star_scholar | 248 | 1.07 | 0.16 | 5.8 | 1.15 | — | — | — | 1.10 |
| frost_oracle | 218 | 1.08 | 0.50 | 4.0 | 0.40 | 0.15 @ 4.5 | — | — | 0.90 |
| lantern_knight | 192 | 0.99 | 0.08 | 4.9 | 0.95 | — | 0.03 | — | 1.15 |
| gale_dancer | 272 | 1.12 | 0.20 | 6.4 | 1.35 | — | — | — | 1.20 |
| moon_priestess | 205 | 1.02 | 0.30 | 4.4 | 0.75 | 0.30 @ 5.0 | — | — | 0.75 |

The rates are relative: `TEMPO` (1.7) speeds every voice up to brisk
call-out pace, which keeps the set near the size budget.

**Replacing a placeholder with a recording.** Deliver the take as a mono
16-bit PCM WAV at 22050 Hz, 0.3–2.0 s, trimmed to ~20 ms of silence before
and ~50 ms after the voice, peak-normalised to −1 dBFS, named
`content/sounds/voice/<character>/<id>.wav` (the same file name): nothing
else in the game changes, the caption stays in `voices.gdf`. The generator
synthesises every line today and would overwrite a recording, so the first
recordings come with a small change to `sounds.py` (not built before it is
needed): a line whose recording exists is copied and measured instead of
synthesised, its `volume` in sounds.gdf is computed from its loudness as
for any sound, and the validator keeps checking format, duration, the
loudness target and the set's size (`VOICE_BUDGET_BYTES`).

## Models — `content/models/**.gltf` + `.gqc`

glTF 2.0, one `.gltf` JSON file per model with one embedded base64 buffer.
Convention: **metres, +Y up, +Z forward (the model faces +Z), +X = the
model's left**. One bufferView per accessor (no byteStride); vertex views have
target 34962, index views 34963, animation/inverse-bind views have none;
POSITION and animation inputs carry exact min/max; JOINTS_0 is UNSIGNED_BYTE
VEC4, WEIGHTS_0 FLOAT VEC4 summing to 1 with at most 2 non-zero influences;
indices UNSIGNED_SHORT. Materials reference their PNG by relative URI so
viewers show them textured; the engine binds by material **name**. Verified
with the validator and with the vendored cgltf (`cgltf_validate`).

**Every joint has an identity bind rotation** (bind pose = translations only),
so bone space is model space shifted to the joint, and the inverse bind
matrices are pure translations.

### `characters/blockout.gltf` — skinned humanoid, 72 in (1.83 m), T-pose bind

* Meshes `Body_LOD0` (2032 tris), `Body_LOD1` (1002, 49%), `Body_LOD2` (466,
  23%), all on the same skin; material `models/blockout`. It wears the roster's
  gloves (`assets/characters/glove.py`), one level of detail lower.
* 20 joints (parents precede children), bind positions in inches, glTF axes:

| Joint | Parent | Position (x, y, z) in |
|---|---|---|
| `root` | — | 0, 0, 0 (ground, between the feet) |
| `pelvis` | root | 0, 38, 0 |
| `spine` | pelvis | 0, 44, 0 |
| `chest` | spine | 0, 51, 0 |
| `neck` | chest | 0, 60.5, 0 |
| `head` | neck | 0, 64, 0 |
| `clavicle_l` / `clavicle_r` | chest | ±1.5, 58, 0 |
| `upper_arm_l` / `upper_arm_r` | clavicle | ±7.5, 58, 0 |
| `forearm_l` / `forearm_r` | upper_arm | ±18.5, 58, 0 |
| `hand_l` / `hand_r` | forearm | ±28.5, 58, 0 |
| `thigh_l` / `thigh_r` | pelvis | ±4, 37, 0 |
| `shin_l` / `shin_r` | thigh | ±4, 20.5, 0 |
| `foot_l` / `foot_r` | shin | ±4, 3.5, 0 |

(`_l` = +X = the model's left.) Elbows, knees, shoulders, hips, wrists, ankles,
neck and spine have 75/25 and 50/50 blend rings, never more than 2 joints per
vertex.

* Animations, 30 fps, LINEAR, every joint has a rotation channel and
  `root`/`pelvis` have translation channels (locomotion is in place; the
  engine moves the entity). Loops repeat their first key at the end. Feet are
  placed with two-bone IK (heel/ball roll), and every frame is ground-clamped
  so no LOD0 vertex goes below the floor.

| Anim | Duration | Keys | Loop | Notes |
|---|---|---|---|---|
| `idle` | 2.0 s | 61 | yes | ready stance, right hand forward holding a focus, breathing |
| `walk` | 1.0 s | 31 | yes | IK feet; left heel strike at frame 0, right at 15 |
| `run` | 0.8 s | 25 | yes | IK feet, forward lean, arm pump; left at 0, right at 12 |
| `crouch_idle` | 2.0 s | 61 | yes | hunched kneel, right knee down; eye ≈ 34.5 in, head top ≈ 39.6 in (crouched hull 36, gameplay eye 30) |
| `cast` | 0.6 s | 19 | no | right-arm thrust, release at frame 6 |
| `death` | 1.2 s | 37 | no | falls backwards, lies on its back (feet toward +Z) |
| `jump` | 0.4 s | 13 | no | crouch, push-off, airborne tuck (hold the last frame) |

The 23 clips after these seven (`assets/clips.py`) are on every character
too (blockout, faction mages, roster). The seven above are unchanged and the
server's hit box table is built from `idle`, `run` and `crouch_idle` at t = 0.
Upper-body actions keep the legs in the idle stance: the client layers them
from `spine` up over the locomotion legs.

| Anim | Duration | Loop | What it shows | Events |
|---|---|---|---|---|
| `idle_alt` | 4.0 s | yes | the idle with a look left, a look right and a hand to her hair; weight shifts, feet planted | — |
| `walk_back` | 1.0 s | yes | walking backward (the walk reversed: toe first), slight lean back | `footstep` 11, 26 |
| `run_back` | 0.8 s | yes | backpedal at run speed, shorter stride | `footstep` 14, 2 |
| `strafe_left`, `strafe_right` | 0.8 s | yes | side steps at run speed, hands ready; the trailing foot crosses in front, the leading one behind | `footstep` 0, 12 |
| `crouch_walk` | 1.2 s | yes | low crouched walk (pelvis 25 in), hands ready | `footstep` 0, 18 |
| `fall` | 0.6 s | yes | airborne: knees up, arms out, a slow paddle | — |
| `land` | 0.3 s | no | feet hit, knees absorb, rises into the idle pose | `footstep` 1 |
| `cast_wand` | 0.35 s | no | one-hand flick: cock back, snap forward, follow-through | `cast_release` 4 |
| `cast_stream` | 1.0 s | yes | both hands braced forward, pushing, with a tremble | `cast_release` 0 |
| `cast_tome` | 1.0 s | yes | the right (focus) hand holds the book flat in front of her chest, the left sweeps over it | `cast_release` 0 |
| `cast_bow` | 0.9 s | no | the right (focus) arm holds the bow out upright, the left draws to the cheek and looses | `cast_release` 19 |
| `cast_throw` | 0.6 s | no | overhand throw with the left hand, release at 0.3 s | `cast_release` 9 |
| `melee` | 0.45 s | no | a quick right-hand slash, high right to low left | `cast_release` 5 |
| `recharge` | 2.0 s | no | the focus raised upright, the left hand passes up over it twice | — |
| `flinch` | 0.3 s | no | hit reaction, back to the idle | — |
| `plant` | 2.0 s | yes | kneeling on one knee, both hands working at the ground in front | — |
| `seal` | 2.0 s | yes | kneeling, hands raised over a point in front, weaving in opposite circles | — |
| `death_front` | 1.2 s | no | knees buckle, falls on her face | `body_drop` 28 |
| `death_left`, `death_right` | 1.2 s | no | crumples sideways onto her side | `body_drop` 28 |
| `victory` | 2.5 s | no | a dip, then the focus raised high, the other fist on the hip (hold the last frame) | — |
| `defeat` | 2.5 s | no | shoulders drop, sinks to both knees, head bowed (hold the last frame) | — |

* Attachments (engine units/axes, from the bone): `hand_r`, `hand_l`, `focus`
  (right palm, where a held focus goes), `eyes`, `chest`, `overhead`.
* Events: `footstep` (walk 0/15, run 0/12), `cast_release` (cast 6),
  `body_drop` (death 28), and those of the table above.
* Hitboxes (16): `head` (head+neck), `chest`, `spine`→stomach,
  `pelvis`→stomach, `upper_arm`/`forearm`/`hand` ×2 → arm, `thigh`/`shin`/`foot`
  ×2 → leg; tight AABBs of the vertices weighted ≥ 0.5 to each bone, so
  neighbouring boxes meet at the blend rings. They are measured on a LOD0 body
  with bare hands that no model shows (`build_blockout_mesh(bare_hands=True)`):
  gloves are not targets.

### `characters/covenant.gltf`, `characters/warden.gltf` — the faction mages (fallback art)

The players' models until the roster (next section) replaced them; the client
now draws one only when a roster model fails to load. Their atlases follow the
team schemes: a black Covenant robe with a navy cloak and dark red piping, a
white Warden robe with a pale blue cape and gold piping. Robed mages on the blockout's rig: the same 20 joints, animations,
attachments, events and hit boxes (the `.gqc` files differ from
`blockout.gqc` only in the model name and source). Hit boxes are the bare
blockout's, so cloth and headgear are not targets. Each has its own material
and atlas (`models/covenant`, `models/warden`); `blockout.png` is not used.

| Model | `Body_LOD0` | `Body_LOD1` | `Body_LOD2` | Outfit |
|---|---|---|---|---|
| `covenant` (Ashen Covenant, attackers) | 2914 tris | 1564 | 622 | deep pointed hood with a cowl over the shoulders, all in the team colour; cloak down the back to the ankles |
| `warden` (Lantern Wardens, defenders) | 2550 tris | 1344 | 582 | pointed hat with a wide brim and a shoulder mantle, both in the team colour; cape to the knees that ends in a point |

* Shared (`build_mage_mesh`): the blockout's torso, neck, head and feet; the
  roster's gloves; a floor-length robe (a skirt from the waist to 3 in above the floor)
  with a belt; wide sleeves that open into a bell at the wrist. **The legs
  are not in the mesh**: only the boots show under the hem.
* Cloth is skinned to the existing joints, two per vertex
  (`_hang_weights`): below the hips a vertex follows the pelvis and the foot
  of its own side, with the foot's share growing toward the hem; the hem
  itself follows only the feet (blended from one foot to the other across
  the middle 8 in), so it strides with the legs and stays above the floor.
  A cloak follows the chest and spine on the back and hangs like the skirt
  below the hips, so the two never cross. Hood and hat follow the head;
  cowl and mantle follow the chest.
* Hood and cloak are open sheets with a second, inward-facing side (models
  are drawn with back-face culling): the hood's inside is dark, the cloak's
  lining is the team colour.
* Known limits of cloth without cloth bones: in `death` the corpse lies on
  its cloak, which ends up under the floor (up to 5 in); in `crouch_idle`
  the robe bunches at the knees; in `cast` the raised sleeve passes through
  the cowl or mantle at the shoulder.

### The character roster — ten mages, five per side

`characters/<name>.gltf`, one module each in `assets/characters/`. The
authoring guide is
[assets/characters/README.md](assets/characters/README.md); the client's list
of them is `game/client/cl_roster.cpp`.

| Model | Side | `Body_LOD0` (with outline) | `Body_LOD1` | `Body_LOD2` | Joints | Who she is |
|---|---|---|---|---|---|---|
| `cinder_witch` | Covenant | 6500 (12248) | 2449 | 850 | 20 + 9 | Cinder Witch: A cocky fire witch with a smouldering hat she has burnt more than once and a braid that ends in embers. |
| `grave_warlock` | Covenant | 6434 (12656) | 2377 | 886 | 20 + 10 | Grave Warlock: A sleepy necromancer in a deep hood and a deer-skull mask; her lantern burns green. |
| `blood_hexer` | Covenant | 6348 (12400) | 2451 | 886 | 20 + 12 | Blood Hexer: A haughty noble curse-caster in drill curls, a tilted top hat and a three-tiered gothic dress. |
| `storm_oni` | Covenant | 6486 (12692) | 2462 | 904 | 20 + 11 | Storm Oni: A grinning half-ogre storm warlock who beats the thunder out of a ring of floating drums. |
| `thorn_shaman` | Covenant | 6426 (11858) | 2317 | 806 | 20 + 11 | Thorn Shaman: A bog witch-doctor crowned with dead branches; the trees whisper to her, and she answers. |
| `star_scholar` | Wardens | 6374 (12016) | 2399 | 841 | 20 + 7 | Star Scholar: An absent-minded astrologer who charts the sky between fights and reads the battle like a star map. |
| `frost_oracle` | Wardens | 6456 (12128) | 2364 | 876 | 20 + 9 | Frost Oracle: A serene seer of the far north under a crown of ice: she speaks rarely and is always right. |
| `lantern_knight` | Wardens | 6438 (12504) | 2318 | 806 | 20 + 9 | Lantern Knight: The Wardens' battle-mage captain: plate, oath and a lantern that never goes out. |
| `gale_dancer` | Wardens | 6386 (12280) | 2358 | 816 | 20 + 17 | Gale Dancer: The Wardens' wind-footed messenger: twin streaming tails, a scarf that never stops flying. |
| `moon_priestess` | Wardens | 6431 (12758) | 2428 | 944 | 20 + 11 | Moon Priestess: Keeper of the night shrine: a crescent halo, a fox mask and sleeves that sway like lantern light. |

* **Skeleton:** the blockout's 20 joints first, at the blockout's bind
  positions, then her own joints (the "+ n" column): hair tails, skirt
  panels, ribbons, hat tips, charms. Her own joints swing from the body's
  motion (`rig.Dangle`: a damped lag computed when the clips are generated,
  not at run time). At most 48 joints (`gmdl::kMaxBones`).
* **Team schemes:** Wardens light (white, gold, sky blue panels), Covenant
  dark (black, navy, crimson panels); `kit.check` measures the value rule
  (assets/characters/README.md §6).
* **Clips, attachments, events and hit boxes** are the blockout's: the
  `.gqc` files carry the same entries, and the server traces the blockout's
  hit box table for every character, so hair, hats and cloth are not targets.
* **Outline:** `Body_LOD0` holds the body and an inverted-hull shell around
  it (the body's vertices pushed out along their normals, faces turned
  inside out): round the outfit in her side's outline colour (deep blue round
  a Warden, deep crimson with a half glow round a Covenant mage), round skin
  and hair in a plain dark ink (dark blue, dark maroon). Models are drawn with back-face culling, so the
  shell shows only as a line around the silhouette. LOD 1 and LOD 2 have no
  shell.
* **Face shading:** the normals of the face are tilted toward the light
  (`kit.FACE_LIGHT`), so a face is lit like the neck under it instead of
  going grey where the cheeks curve down.
* **Triangle budget (a recorded deviation):** PROJECT_PLAN §15.2 gives a
  character 1,500–2,200 triangles at LOD 0 (open decision D-36). A roster character has up to
  6,500 without the shell and up to 13,000 with it (PREALPHA_PLAN §5); LOD 1 (≤ 2,500) and LOD 2
  (≤ 950) are drawn below 14% and 5% of the screen height. Ten players at
  LOD 0 are about 90,000 triangles. The cost has not been measured on the
  hardware lab (docs/design/hardware-lab.md).
* Known limits: no cloth simulation, so a long hem or hair end can lie in
  the floor (at most 0.75 in; 2.5 in in the kneeling clips `crouch_idle`,
  `plant`, `seal`, `defeat`) and in the deaths; some LOD 2
  silhouettes lose small parts (a hat ornament, a ribbon).

### `world/w_<class>.gltf` — the held foci

Seven small rigid models a third-person character holds (`assets/foci.py`),
one per focus class. The origin is the character's `focus` attachment (the
right palm) and the axes are the hand's bind axes, so the client draws one
with the attachment's transform: it sits in the closed right hand in `idle`
and points forward in `cast`. One atlas, `textures/models/w_foci.png`
(256×256) and `w_foci_mp.png`: the crystal of each focus has the team mask
(**B**: the client tints it with the spell school's colour through the
team-colour input) and glows (**G**). Each `.gqc` has a `tip` attachment
(where a spell leaves it, `bone root` = the model origin).

| Model | Tris | Shape |
|---|---|---|
| `w_wand` | 166 | 15 in wand along the hand's aim (forward, tipped up), a crystal tip |
| `w_staff` | 320 | 52 in staff, crystal in four gold claws, butt behind the hand |
| `w_censer` | 224 | short handle in the fist, a chain and a lidded censer hanging below (a glowing coal) |
| `w_tome` | 120 | a closed book hanging below the fist by its edge, sigil stones, a ribbon |
| `w_bow` | 134 | 34 in recurve bow standing through the fist, string on the archer's side |
| `w_lance` | 248 | 50 in lance with a vamplate and a crystal point |
| `w_dagger` | 172 | 10 in dagger, gold guard, a gem in the guard |

### `viewmodels/v_staff.gltf` — first-person staff (3386 tris)

* Joints: `root` (0, 0, 0) → `arm_r` (elbow, −7.7, −11.4, −0.4 in) → `hand_r`
  (wrist, −6.1, −6.7, 10.2) → `staff` (grip on the staff axis, −5.4, −5.2, 12.5).
* Authored for `viewmodel_fov 68` with the camera at the model origin looking
  down glTF +Z (engine +X): the gloved hand sits lower-right and the staff
  points up and forward so the violet crystal rests right of and just below
  the crosshair. Material `models/v_staff`.
* Animations: `idle` 2.0 s loop (subtle sway), `cast` 0.35 s (recoil thrust;
  keys every 1/30 s plus an exact end key at 0.35), `draw` 0.5 s (raise from
  below), `inspect` 2.0 s (bring the staff in, spin it in the hand, return).
  `root` has a translation channel; all joints have rotation channels.
* Attachments: `focus_tip` (bone `staff`, crystal centre), `hand_r`.
  Event: `cast_release` at cast frame 1.

### `viewmodels/v_<item>.gltf` — the sixteen item viewmodels

One model per held item of `content/defs/items.gdf`, named after the item
(`viewmodel "models/viewmodels/v_<item>"`), each from its own module in
`assets/viewmodels/`. The authoring guide is
[assets/viewmodels/README.md](assets/viewmodels/README.md).

| Model | Triangles | Joints | Clips (seconds) | What the player sees |
|---|---|---|---|---|
| `v_dagger` | 2402 | 4 | `idle` 4, `draw` 0.5, `cast` 0.4, `cast_alt` 0.62, `inspect` 3.5 | an athame: a leaf-bladed ritual dagger with a ring pommel |
| `v_arming_sword` | 2378 | 4 | `idle` 4, `draw` 0.5, `cast` 0.55, `cast_alt` 1.1, `inspect` 3.8 | arming sword: a knightly sword with a fuller, cruciform guard and wheel pommel |
| `v_hex_wand` | 3654 | 7 | `idle` 4, `draw` 0.5, `cast` 0.36, `recharge` 2.2, `inspect` 3.6 | a crooked blackthorn hex wand with a bird skull clamping a green crystal |
| `v_warden_wand` | 3822 | 8 | `idle` 4, `draw` 0.5, `cast` 0.4, `recharge` 2.2, `inspect` 4 | the Warden Wand: a pale ash wand with a silver ring pommel and a violet crystal lantern |
| `v_prism_wand` | 2276 | 7 | `idle` 6, `draw` 0.5, `cast` 0.4, `recharge` 2.4, `inspect` 3.4 | a lacquered conductor's baton with a violet crystal tip and three orbiting crystal darts |
| `v_hand_crossbow` | 3654 | 12 | `idle` 2, `draw` 0.5, `cast` 1.6, `recharge` 1.6, `inspect` 4 | a hand crossbow: walnut tiller, steel prod, one bolt in the groove |
| `v_thunder_rod` | 3702 | 10 | `idle` 2, `draw` 0.5, `cast` 0.6, `recharge` 2.2, `inspect` 3.6 | thunder rod: a heavy iron lightning-rod fork with a copper coil and a spinning collar |
| `v_frostshard_staff` | 3516 | 13 | `idle` 4, `draw` 0.5, `cast` 0.3, `recharge` 2.6, `inspect` 4 | frostshard staff: a silver-bound birch staff crowned with a turning halo of ice shards |
| `v_hellfire_censer` | 2920 | 9 | `idle` 2, `draw` 0.5, `cast` 0.75, `recharge` 0.5, `inspect` 3.6 | hellfire censer: a spiked iron thurible swinging on a chain from a hooked handle |
| `v_gale_staff` | 2708 | 14 | `idle` 4, `draw` 0.5, `cast` 0.75, `recharge` 0.55, `inspect` 4.2 | gale staff: a white wood staff with a brass hoop, a spinning feather turbine and three ribbons |
| `v_hunters_longbow` | 3716 | 11 | `idle` 4, `draw` 0.5, `cast` 1.2, `recharge` 2.4, `inspect` 3.6 | a hunter's yew longbow with an arrow nocked at half-draw |
| `v_fireball_staff` | 3627 | 11 | `idle` 4, `draw` 0.5, `cast` 0.75, `recharge` 2.8, `inspect` 4.2 | fireball staff: a charred oak staff with an iron brazier head holding a burning ember |
| `v_stormcaller_staff` | 3699 | 8 | `idle` 4, `draw` 0.5, `cast` 0.42, `recharge` 2.5, `inspect` 4 | a fire-blackened iron-strapped staff with a blue-white crystal held between three horned prongs |
| `v_arcane_lancet` | 3720 | 10 | `idle` 6, `draw` 0.5, `cast` 0.46, `recharge` 2.4, `inspect` 4.2 | an arcane lancet: a pale staff with a violet needle crystal in a silver mount and three stabiliser rings |
| `v_chain_lightning_tome` | 3340 | 12 | `idle` 4, `draw` 0.5, `cast` 0.5, `recharge` 2.5, `inspect` 4 | the Chain Lightning Tome, a grimoire held open in the right hand |
| `v_void_lance` | 3808 | 8 | `idle` 4, `draw` 0.5, `cast` 1.5, `recharge` 3.6, `inspect` 4.2 | the Void Lance: a long dark lance with a split head and a void core floating in the slot |

* The first four joints are `v_staff`'s (`root`, `arm_r`, `hand_r`, `staff`)
  at the same bind positions, so the right arm and the gloved fist
  (`assets/viewmodels/glove.py`) are the same in every model; a module adds joints for the object's moving parts
  (prongs, rings, pages, a bow string) and, where the item needs two hands,
  a left forearm and hand (`arm_l`, `hand_l`).
* Each has its own material and atlas (`models/v_<item>`).
* Clips: `idle` (loop), `draw`, `cast`, `inspect`; `cast_alt` where the item
  has an alternate cast that is not a zoom; `recharge` where the item has
  charges. `cast` is no longer than the item's cast interval and `recharge`
  is authored at the item's recharge time; the client plays it at the rate
  that fits the real time left (docs/design/client.md §4.2).
* Attachments: `focus_tip` (where the spell leaves) and `hand_r`. Event:
  `cast_release` on the frame the spell leaves.
* Utilities (scrolls, runes, flasks) have no viewmodel of their own yet; the
  client draws `v_staff` for them.

### `props/crate.gltf` (12 tris) and `props/torch.gltf` (184 tris)

Rigid (no skin): scene node `root` (identity) with the mesh node as its child.
Material `models/props`. The crate is 32×32×32 in with its origin at the
centre of its base. The torch's origin is the wall mount point: the wall plane
is glTF z = 0 and the torch sticks out along +Z (engine +X). Attachment
`flame` (bone `root` = the model origin on rigid models) marks where the fire
sprite and light go.

### `.gqc` sidecar schema (GDF)

```text
model <name> {
    source "models/characters/blockout.gltf"    // relative to content/
    scale 39.3701                               // glTF metres -> engine inches
    lod 0 "Body_LOD0"                           // glTF mesh name per LOD; optional 3rd value =
    lod 1 "Body_LOD1" 0.25                      //   min projected screen-height fraction
    lod 2 "Body_LOD2" 0.1
    anim idle loop                              // animations to export; 'loop' optional
    anim cast
    hitbox { bone head  group head  mins -4.2 -4 -4.5  maxs 4.5 4 8.2 }
    attachment { name focus  bone hand_r  offset 0 -3.2 -0.6 }
    event { anim cast  frame 6  name cast_release }
}
```

* Hitbox `group`: `generic | head | chest | stomach | arm | leg` (gmdl
  `HitGroup`).
* **Hitbox mins/maxs and attachment offsets are engine units on engine axes
  (+X forward, +Y left, +Z up), measured from the bone's bind-pose origin
  with model-space orientation.** Because every bind rotation is identity,
  that is also the bone-space orientation; modelc only has to convert the
  axes and stay relative to the bone.
* modelc's axis conversion: `engine.x = gltf.z, engine.y = gltf.x,
  engine.z = gltf.y`, then multiply positions by `scale`.
* Event frames index 30 fps frames from the start of the animation.
* GDF single-line rule: inside braces on one line, the first token after a key
  is a value; every further unquoted token starting with a letter or `_` starts
  a new key.

## Validation

`assets/validate.py` re-opens every file and checks: exact texture names,
sizes and modes, ≤ 64 colours, seamless tiling, detail mean 128, sky seams and
the GL upload recipe; no skin tones in the glove regions of the character and
viewmodel atlases (nobody shows bare hands); sprite sheet sizes, premultiplied additive sprites with
clear frame borders, `sprites.gdf` ↔ files; WAV format/rate, −1 dBFS peaks,
loop seams, silent one-shot tails, loudness × volume vs target,
`sounds.gdf` ↔ files; `voices.gdf` ↔ voice sounds ↔ files (the roster and
sides, the sixteen ids, captions, 0.3–2.0 s, the voice set's size) and the
sounds `surfaces.gdf` names (its order, the appended surfaces' keys); glTF structure (buffers, views, targets, alignment,
accessor bounds, normals, UV range, node hierarchy), skins (inverse binds,
joint indices < joint count, weights sum to 1, ≤ 2 influences), triangle
budgets, animations (LINEAR, 30 fps, durations, unit quaternions, valid
targets), `.gqc` references (meshes, animations, bones, event frames); the
faction mages (skeleton, animation keys and `.gqc` entries equal to the
blockout's, at most twice its triangles per LOD, no vertex below the floor in
any animation but `death`, team mask over at least 15% of the atlas); the
roster characters (the blockout's joints first and unmoved, at most 48
joints, the blockout's clips and `.gqc` entries, triangle limits per LOD, a
team mask, no vertex further below the floor than the kit allows, the value
rule of the team schemes — a module still marked `SCHEME_PENDING` only warns,
unless `GRIM_STRICT_SCHEMES=1` — and the same ten names in
`game/client/cl_roster.cpp`); the held foci (rigid, 120–400 triangles, the
`w_foci` material, a `tip` attachment; the atlas has team and glow masks); the item viewmodels (the
`v_staff` joints first, 800–4,000 triangles, the clips and lengths of the
module's `ANIMS`, and one model for every `viewmodel` of `items.gdf`); total
size < 64 MB.

## Package layout

```text
generate_assets.py     entry point (steps, timing, validation)
assets/common.py       paths, seeding, colour ramps, PNG finalisation (quantise)
assets/font.py         original 5x7 bitmap font for labels
assets/noise.py        tileable noise: spectral, value/fBm, cellular, warps, 3D lattice
assets/textures.py     world, gray-box, tool, detail textures; preview sheet
assets/paint.py        shared painting helpers: value and contrast control, bonds, planks, cracks, moss
assets/ornament.py     carved stone and wood: friezes, panels, coffers, patterned tiles
assets/hangings.py     emblems, medallions, tapestries, reliefs, windows, ivy, chains
assets/theme_textures.py  the five theme sets and the kit textures: which pattern in which colours
assets/sky.py          sky painter, the six skies, their map lights, face convention, GL recipe
assets/layout.py       UV atlas rects shared by models and model textures
assets/modeltex.py     blockout, faction mage, v_staff and props atlases; calls the two packages below
assets/sprites.py      sprites + sprites.gdf
assets/dsp.py          filters, envelopes, loudness, WAV I/O
assets/sounds.py       sound designs + sounds.gdf
assets/voice.py        voice script reader (content/defs/voices.gdf) and the formant babble synthesiser
assets/quat.py         quaternion helpers
assets/mesh.py         tubes, boxes and cloth sheets with UVs, skin weights, auto-smooth normals
assets/gltf.py         glTF 2.0 writer
assets/models.py       skeletons, IK, the blockout's seven clips, meshes, .gqc writer
assets/clips.py        the other 23 character clips (locomotion, casts per focus class, kneeling, deaths, end poses)
assets/foci.py         the held foci (world/w_<class>) and their atlas
assets/characters/     the roster: kit.py (body, primitives, outline, checks, export), rig.py (joints, clips,
                       swinging joints), paint.py (atlas, face, hair), glove.py (gloved hands), one module per
                       character, README.md
assets/viewmodels/     the item viewmodels: kit.py (rig, clips, export), glove.py (the gloved arms), one module per
                       item, README.md
preview.py             renders one character or viewmodel module in the engine (contact sheets)
assets/gdf.py          minimal GDF reader (validator, voices.gdf)
assets/validate.py     validator
```

To change an asset, edit its generator and re-run; commit the regenerated
files together with the code change. Do not hand-edit generated files.
