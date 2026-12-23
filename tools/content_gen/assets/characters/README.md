# Roster characters: authoring guide

One module of this package is one playable character: an anime-style mage on
the blockout's skeleton. `kit.py` (body, meshes, checks, export), `rig.py`
(joints, swinging joints, baking the clips), `paint.py` (atlas, face, hair,
the team schemes), `glove.py` (the gloved hands) and `../clips.py` (the
shared clips) hold what the characters share. `example.py` is a complete small character that uses every
part of the kit: read it first. `lantern_knight.py` (Wardens) and
`cinder_witch.py` (Covenant) are the worked examples of the team schemes.

**Everything you change lives in your own module.** Never edit the kit, the
other modules or a shared file for your character: what the kit lets a
character choose (outline colour, held focus, proportions, stance) is a
module attribute with a default per side.

```
python3 tools/content_gen/preview.py character <module> --out <scratch dir> --build build/stable
python3 tools/content_gen/preview.py character <module> --out <scratch dir> --sheets face,clips
```

The preview builds only that module into the scratch directory, renders it in
the engine (modelview) and writes:

| Sheet | What it shows |
|---|---|
| `turnaround.png`, `bind.png` | six views in `idle` holding her focus; the T-pose front and back |
| `face.png` | face, 3/4, profile, bust, from above, back of the head, the right hand (fist), the left hand, the feet |
| `clips_move.png`, `clips_actions.png`, `clips_full.png` | every clip of `../clips.py` at 2 to 4 moments, holding her focus |
| `lods.png`, `ingame.png` | LOD 0/1/2; as a player sees her at 350 and 900 units in both team colours (crimson, sky) |
| `backgrounds.png` | against a dark, a mid-grey and a bright room, near and at 350 and 900 units |
| `foci.png` | her holding each of the seven focus classes in `idle`, the `cast` thrust and `cast_wand` |
| `atlas.png` | her albedo atlas |

It prints the triangle counts, the share of the team colour, the outfit's
value (section 3) and every failed check. `--team crimson|sky|none` overrides
the team colour (the kit's colours, passed to modelview as RGB). Nothing
under `content/` changes.

## 1. What a module defines

| Name | Meaning |
|---|---|
| `NAME` | Model and atlas name: `models/characters/<NAME>`, `textures/models/<NAME>.png`. The module's file name. |
| `TEAM` | `"covenant"` (Ashen Covenant, attackers, dark) or `"wardens"` (Lantern Wardens, defenders, light). |
| `TITLE`, `BLURB` | Her name in menus and one sentence about her. |
| `FOCUS` | The focus class she is shown with (`wand staff censer tome bow lance dagger`). Optional: `kit.DEFAULT_FOCUS` (Wardens staff, Covenant wand). Preview only; the game gives her the focus of the item she holds. |
| `SCHEME_PENDING` | `True` while she is not yet in her side's scheme: the value rule only warns. **Delete the line when she passes it.** |
| `BUILD` | `kit.Build(bust, waist, hips, shoulders, arms, legs, head)`: proportions, 1.0 = default. Optional. |
| `SWATCHES` | Flat colours for small parts: `{name: (r, g, b)}` or `P.Swatch(colour, spec, illum, team)`. Each becomes a rect of that name. |
| `JOINTS` | Her own joints: `(name, parent, bind position, Dangle or None)`. Optional. |
| `STANCE` | Extra rotations of upper-body joints in every clip but the deaths (at most 25 degrees). Optional. |
| `OUTLINE`, `OUTLINE_COLOUR`, `INK_COLOUR` | Thickness of the outline (default 0.17 in), its colour round the outfit and its colour round skin and hair. Optional: the defaults are her side's (section 3). |
| `build(fig)` | Adds her geometry to a `kit.Figure`. Called once per level of detail. |
| `paint(canvas, rng)` | Paints her atlas on a `paint.Canvas`. `rng` is seeded by her name. |

## 2. Space, body and limits

Inches, +Y up, +Z forward (she faces +Z), +X her LEFT. Feet on y = 0; the
bind pose is a T-pose with the arms along X at y = 58, palms down, thumbs
forward. Azimuth `az` in degrees: 0 front, 90 her left, 180 back, -90 her
right.

Landmarks of the default body: ankle 3.5, knee 20.5, hip joint 37, widest hip
35.6 (half-width 6.7), waist 43.4 (half-width 4.5), bust 51.4 (two lobes at
az ±22, `kit.torso_bump`), shoulder 58 (half-width 6.9; shoulder joints at
x = 7.5), neck 59 to 63.8, chin 62.3, eye line 66.3, crown 72.6, head
half-width 4.35. Thighs reach x = 7.2 at y = 31. Elbow at x = 18.5, wrist
28.5, knuckles 31.7, finger tips about 34.9.

The skeleton, the blockout's seven clips and the hit boxes cannot change:
the server traces one hit box table for every character. So keep the body
where it is: do not move the head, lengthen limbs or widen the torso. Hair,
hats, cloth and ornaments may stand out as far as they like (they are not
targets), up to 88 in tall.

**The body** (`fig.body()`): round limbs (14 sides at LOD 0) with a deltoid,
a tapering forearm, a knee cap, a calf; a torso with a ribcage, a narrow
waist, hips, a seat, shoulder blades and a bust (the `torso_bump` every torso
shell follows, so a corset over it keeps its distance); a neck that flares
into the trapezius; feet with a rounded heel, a high instep, a flat toe box
and a flat sole. Elbows and knees have five blend rings each, so they keep
their volume when they bend. **Hands** are always gloved.

**The gloves** (`glove.py`). Nobody shows bare hands. `fig.hand(side)` builds
a glove: a flared cuff over the end of the arm, a solid palm and back of the
hand, four thick fingers as one part with a groove between each two, and a
thumb (a smooth finger block at LOD 1, a mitten with its cuff at LOD 2). The
right hand is a fist closed round the focus attachment, the thumb over the
fingers (`pose="grip"`); the left is open and relaxed (`pose="open"`). The bare
arm ends inside the cuff at `kit.ARM_END`. `glove.Cut(top, flare)` shapes the
cuff: `top` is where its rim lies along the arm (25.4 by default; the wrist is
at 28.5), `flare` how far the rim stands off the arm. Under a sleeve or a fur
ring that reaches the wrist use a short, narrow cuff (`frost_oracle`: 26.9,
0.3); over a vambrace a long, wide one (`lantern_knight`: 24.4, 1.05).
`glove.paint(canvas, glove.Look(...))` paints the rect `hand` in her own
materials:

| `Look` | Meaning |
|---|---|
| `leather`, `shade`, `light` | the glove, its shadow tone (palm, grooves, creases) and its raised knuckles |
| `trim`, `team=True` | the rim of the cuff; the rim in the team colour instead |
| `plate`, `gem` | a plate on the back of the hand and a glowing stone in it |
| `buckle` | a strap round the wrist with a buckle of this colour |
| `seam` | stitches from the plate to the knuckles |
| `style` | `leather` (padded joints, dark tips), `silk` (plain fingers), `plate` (metal lames; give it `spec`), `wraps` (bandages over the whole hand) |

Gloves are outfit: they count for the value rule and take the outfit's
outline. The validator rejects a `hand` rect painted in her skin tone
(`validate.check_gloves`).

Checks (`kit.check`, run by the preview, the generator and the validator):

* triangles without the outline: LOD 0 at most **6,500**, LOD 1 at most
  **2,500** and 62% of LOD 0, LOD 2 at most **950** and 25% of LOD 0 (the
  outline shell, LOD 0 only, may double LOD 0);
* at most 48 joints in all (the body has 20); at most 2 joints per vertex;
* a 512 x 512 atlas and multipurpose map;
* the team colour covers at least 16% of her surface (LOD 0);
* the value rule of her side (section 3), unless `SCHEME_PENDING`;
* nothing under the floor in the bind pose, nor more than 0.75 in under it
  in any clip (2.5 in in the kneeling clips `crouch_idle`, `plant`, `seal`,
  `defeat`, where a long hem lies on the floor) but the deaths.

## 3. Team schemes

A player tells the sides apart by **value first** (light against dark), then
by hue (sky blue against crimson). `paint.WARDENS` and `paint.COVENANT` hold
the colours; use them by name (`P.WARDENS.cloth`), not as copied numbers.

| | Wardens (defenders) | Covenant (attackers) |
|---|---|---|
| Team colour (the game multiplies the team panels by it) | sky blue (0.55, 0.78, 0.98) | crimson (0.60, 0.08, 0.10) |
| `cloth` / `cloth_shade` / `cloth_light` | white (240, 238, 232) / (196, 200, 222) / (252, 252, 248) | black (44, 40, 48) / (28, 26, 34) / (70, 64, 76) |
| `second` / `second_shade` (linings, underskirts) | pale blue (206, 226, 248) / (160, 182, 222) | dark navy (34, 40, 78) / (24, 28, 56) |
| `trim` / `trim_shade` | gold (236, 196, 96) / (186, 140, 66) | dark red (128, 26, 36) / (86, 18, 30) |
| `metal` / `metal_shade` | white enamel (232, 234, 240) / (168, 176, 204) | blackened silver (96, 92, 104) / (56, 54, 64) |
| `outline`: the shell round the outfit (self-illuminated `outline_glow`) | deep blue (28, 46, 118), glow 1.0 | deep crimson (170, 22, 32), glow 0.55 |
| `ink`: the shell round skin and hair, no glow | dark blue (22, 34, 92) | dark maroon (70, 16, 24) |
| Hair that supports the scheme | blonde, silver, white, pastels | black, deep purple, dark red; stark white as a single accent |

**The outline has two swatches.** The kit picks one per part of the shell:
`outline_ink` round the face, scalp, neck and plain skin, the hair rect and anything the atlas marks as skin or hair (`body=True`,
`canvas.set_body`); `outline` round everything else (clothes, gloves, hats,
capes, boots, ornaments). So the face and hair get clean dark ink lines and the
silhouette keeps its side's coloured edge (the renderer's rim light carries
the glow in dark corners). A part painted in her own hair colour on another
rect (a hat's fur trim) gets the outfit line; leave it out of the outline
with `fig.no_outline()` if that reads badly.

Never pure black (keep cloth at least about 0.10 in value so folds read) or
pure white (leave room for the cel shadow). Skin and hair are free.

**The value rule** (`kit.outfit_value`): the area-weighted mean luminance of
her outfit at LOD 0 (everything but skin, hair and eyes), with her team's
colour on the team panels, is **at least 0.58 for a Warden** and **at most
0.26 for a Covenant mage**. What `P.paint_skin`, `P.paint_hair` and
`P.paint_face` paint counts as skin, hair and eyes; `P.paint_bands` over a
limb makes that band outfit again; a rect you paint yourself is outfit unless
you pass `canvas.put(..., body=True)` or call `canvas.set_body(rect, mask)`
(skin under a dress, a painted bare midriff). The worked examples measure
0.82 (Lantern Knight) and 0.18 (Cinder Witch). The team panels still cover
at least 16% of her surface.

`SCHEME_PENDING = True` in a module (the eight characters not yet converted
carry it): the rule is reported (`PENDING` in the preview, a warning in the
validator) but does not fail. The validator fails on the flag itself only
with `GRIM_STRICT_SCHEMES=1`. Delete the line from your module when she
passes.

## 4. Building (`kit.Figure`)

Every primitive thins itself for the far levels. `upto=1` drops a part at
LOD 2, `upto=0` keeps it at LOD 0 only: use it for everything small, and keep
what makes her silhouette (hat, long hair, cape, skirt) at every level.
`fig.pick(a, b, c)` chooses a value by level; `fig.lod` is the level. Spend
the triangles where the silhouette, the face and the hands need them, not
uniformly.

**Skin.** Wherever a primitive takes `skin`: a joint name (`"head"`), a tuple
`("chest", "spine", 0.5)` (half and half), or a function of the point:
`fig.chain_skin("head", "tail_l", "tail_l2")` (along a chain of joints),
`fig.leg_skin(hem_height)` (a short skirt: follows the thighs),
`fig.hang_skin()` (a robe to the ankles: hangs between hips and feet; leave
the legs out with `fig.body(legs=False)`), `fig.back_skin()` (a cape lying on
the back).

| Call | Makes |
|---|---|
| `fig.body(legs=True, arms=True, torso_lo=33.2)` | Torso, neck, head, arms, hands, legs, feet. Or call `torso`, `neck`, `head`, `arm(side)`, `hand(side)`, `leg(side)`, `foot(side, heel=)` yourself. |
| `fig.hand(side, pose=None, cut=glove.Cut())` | A gloved hand with its cuff (section 2, "The gloves"): `pose="grip"` (the right's default: a fist round the focus) or `"open"` (the left's). `glove.paint` paints it. |
| `fig.foot(side, heel=0.0)` | A shoe; `heel` lifts the back (a high heel). The `foot` rect: heel at v = 0, toes at 1, u = 0.5 on top. |
| `fig.shell(part, lo, hi, rect, offset, sides)` | A tube that follows `torso`, `arm_l/r` or `leg_l/r` between two positions (heights; for arms the distance from the body axis), `offset` inches off the skin (a number or a function of 0..1); a torso shell follows the bust and the back: bodice, corset, collar, belt, sleeve, boot, bracer. `sides` may be a number or a `(lod0, lod1, lod2)` tuple. |
| `fig.head_point(az, y, out)`, `fig.torso_point(az, y, out)` | A point on the head or torso surface, `out` inches off it: where hair, horns, ears and brooches start. |
| `fig.hair_cap(thick, hairline, temple, ear, nape, flare)` | The mass of hair on the skull, open over the face. |
| `fig.lock(path, width, thick, skin)` | A pointed lock of hair along a path of points: bangs, side locks, tails, spikes, braids (several short locks). |
| `fig.sweep(path, radii, rect, skin, sides, up)` | A tube along any curved path with a radius pair per point: hat crowns, horns, tails, straps, staffs. |
| `fig.grid(rows, rect, skin, outward, back_rect, closed)` | A sheet through a grid of points: veils, shawls, sleeves that hang, anything flat. `back_rect` paints the other side. |
| `fig.skirt(rows, rect, skin, columns, hem, under)` | A skirt, dress or robe around the body; `hem(az)` shapes the hem. |
| `fig.cape(rows, rect, lining, skin, point)` | A cape or cloak down the back. |
| `fig.disc(centre, r_in, r_out, rect, skin, under, droop, wave)` | A flat ring: hat brim, halo, ruff, tutu. |
| `fig.ball`, `fig.gem`, `fig.box`, `fig.tube` + `fig.ring` | Buns, pompoms, orbs, beads; crystals; buckles, books; plain tubes. |

Shading aids the kit applies to every character: the face's normals are
tilted toward the light (`FACE_LIGHT`), the hair's a little (`HAIR_LIGHT`, so
its highlight band stays lit), and the normals of whatever uses the `skirt`
rect lean away from the body axis (`SKIRT_SOFTEN`: folds shade as one soft
cone).

Rules that save time:

* **Layers need air.** Cloth sits at least 0.2 in off the body, a layer over
  cloth 0.2 in off that; skirts clear the hips (half-width at least 7.4 at
  y = 38, more below). If skin shows through, raise the offset or leave the
  covered body part out.
* **Short skirts** (hem above the knees) follow the thighs; a thigh can still
  poke through the front in `run`, `jump` and `strafe_*` if the skirt is
  tight: keep it flared. **Long skirts and robes** hang from hips to feet and
  hide the legs: leave the legs out and keep the feet.
* **Two-sided sheets** (`back_rect`, capes, brims) get no outline; closed
  shapes (tubes, locks, balls) do. Build chunky hair from `lock`s: the
  outlines between the locks are the anime look.
* **Facing.** `grid` needs `outward=` (a point inside or behind the sheet)
  unless you are sure of the winding; a part that is invisible from outside
  is facing the wrong way.
* `with fig.no_outline():` leaves parts out of the outline (glowing or very
  thin things).
* **Keep the right hand free** of big cuffs past the wrist: the focus
  (section 6) comes out of the fist.

## 5. Joints that swing (`rig.Dangle`)

A joint with a `Dangle` is animated by the kit in every clip: a damped
pendulum from the joint to its `tip` (default: its first child joint). Chains
work (a long ponytail: two or three joints). `stiffness` 35 to 60 for hair and
ribbons, 100 to 300 for springy or stiff things; `damping` 4 to 10; `hang` 1 =
keeps hanging the way it hangs in the bind pose (long hair), 0 = turns with
its parent (a hat tip, a horn with a charm); `limit` in degrees. Skin the
geometry with `fig.chain_skin(parent, joint, ...)`. Typical: twin tails,
ponytail, braid, long back hair (weight the lower part), hat tip, ribbons,
scarf ends, cape, sleeve ends, tassels, a lantern on a chain, a tail. Every
clip drives them: loops are recorded on their third pass so they close, and a
one-shot starts with the cloth at rest in its first pose.

A joint without a `Dangle` stays rigid on its parent (rarely needed).

## 6. Clips and held foci

Every character plays the same 30 clips (`../clips.py`; names are a contract
with the client). Your module never animates the body; it shapes the clips
only through `STANCE` and its swinging joints. Look at every clip sheet: what
to look for is in the last column.

| Clip | s | Loop | Must show; look for |
|---|---|---|---|
| `idle` | 2.0 | yes | ready stance, focus forward; nothing clips the forearm |
| `idle_alt` | 4.0 | yes | look left, look right, a hand to her hair: the hand must not vanish in the hair or the hat brim |
| `walk`, `run` | 1.0, 0.8 | yes | IK feet, arm swing; the skirt clears the thighs; a long focus may touch the floor |
| `walk_back`, `run_back` | 1.0, 0.8 | yes | backward steps |
| `strafe_left`, `strafe_right` | 0.8 | yes | side steps, the trailing foot crossing in front: skirts must clear the crossed legs |
| `crouch_idle`, `crouch_walk` | 2.0, 1.2 | yes | kneel / low walk: hems on the floor, the knees |
| `jump`, `fall`, `land` | 0.4, 0.6, 0.3 | no, yes, no | knees up; landing dip into the idle |
| `cast` | 0.6 | no | the two-hand staff thrust (the blockout's) |
| `cast_wand`, `cast_throw`, `melee` | 0.35, 0.6, 0.45 | no | a flick, an overhand left-hand throw, a slash: sleeves through the shoulders or the collar? |
| `cast_stream`, `cast_tome` | 1.0 | yes | braced two-hand push; the book held flat in the right hand, the left sweeping over it |
| `cast_bow` | 0.9 | no | the bow out in the right hand, the left draws to the cheek: hair and collar |
| `recharge`, `flinch` | 2.0, 0.3 | no | the focus upright, the left hand over it; a hit reaction |
| `plant`, `seal` | 2.0 | yes | kneeling, hands to the ground / raised and weaving |
| `death`, `death_front`, `death_left`, `death_right` | 1.2 | no | falls back, forward, to each side; she may lie on her clothes |
| `victory`, `defeat` | 2.5 | no | focus raised high, fist on the hip / on both knees, head bowed (last frame held) |

The upper-body actions keep the legs in the idle stance: the game plays them
from `spine` up over the walking or running legs.

**Held foci** (`../foci.py`, `content/models/world/w_<class>`): the game draws
the focus of her item at the `focus` attachment (the right palm), oriented by
the hand. They sit in the fist the kit builds, so keep the right hand a fist
(`fig.hand("r")`) and the space round it clear. The crystal of a focus takes
the spell school's colour and glows.

## 7. Painting (`paint.Canvas`)

The atlas is 512 x 512 with the rects of `paint.RECTS` (what the kit's body
parts expect is in the comments there) plus your swatches. Unpainted rects are
black. Style: flat colours and hard-edged shadows, no noise, no gradients
except in steps. The albedo is quantised to 64 colours, so use a small
palette: your side's scheme (`P.WARDENS` / `P.COVENANT`: cloth, second,
trim, metal, each with its shade) plus skin, hair and one accent.

* `P.paint_skin(canvas, skin, shade)` first (skin, arm, leg), then
  `P.paint_bands(canvas, "leg", [(v0, v1, colour)])` for stockings, boots
  and sleeves painted on the limbs, and `glove.paint(canvas, look)` for the
  hands.
* `P.paint_face(canvas, P.Face(...))`: eye shape (`round sharp cat droopy
  sleepy gentle`), iris colours, pupil (`round slit star ring none`), lashes,
  eyeshadow, brows (`soft stern worried raised flat`), mouth (`smile line open
  smirk pout fang frown cat`), blush, marks (`mole_l tear_r freckles scar_l
  stripes fangs sigil`), hairline. The face is the focus of the character:
  look at `face.png` every time.
* `P.paint_hair(canvas, base, dark, light)`: streaks and the highlight ring.
* `canvas.put(rect, image, spec, illum, team, body=False)` paints a rect;
  build the image with `P.flat`, `P.mix(image, colour, mask)` and the masks
  `P.band`, `P.disc`, `P.segment`, `P.stripes`, `P.zigzag`, `P.scallop`,
  `P.star`, `P.scatter`, `P.folds`, `P.steps` on `u, v = canvas.uv(rect)`.
* `canvas.set_team(rect, mask)` makes part of a rect team-coloured (the game
  multiplies a light grey by the team's colour: crimson for the Covenant, sky
  blue for the Wardens). `canvas.set_glow(rect, mask)` makes it glow in the
  dark (gems, runes, eyes); `canvas.set_spec(rect, mask, amount)` makes it
  shine (metal 0.5 to 0.8); `canvas.set_body(rect, mask)` marks skin or hair
  for the value rule.

## 8. Design rules

* **Team first.** Value first: a Warden is light (white, gold, sky blue), a
  Covenant mage dark (black, navy, crimson). Put the team colour on her
  headgear or hair ornament AND on a large garment area (cape, coat, skirt,
  sash, corset). Her own palette avoids the other side's colour.
* **Silhouette.** Each of the ten has a different outline: hat, hood, horns,
  halo, hair shape, sleeves, skirt length. Make it unmistakable at 900 units.
* **Original.** Her design is your own: no character, costume or emblem from
  an existing anime, game or other work.
* **A fighter in a tactical game.** Adult, capable, dressed for the job her
  title names; expressive face; nothing revealing.
* Deterministic code only (no time, no unseeded random; use the `rng` given
  to `paint`). The module starts with a docstring that says who she is, what
  she wears and her scheme; short functions; no dead code.

## 9. How to judge your character

Run all sheets and check each line:

1. **Silhouette at LOD 2** (`lods.png`, `ingame.png` at 900): her shape (hat,
   hair, skirt) is still hers; nothing important vanished.
2. **Face** (`face.png`): eyes, brows and mouth read at the bust view; no
   hair lock through the face; the profile has a nose and a chin.
3. **Hands** (`face.png`): the right fist round the focus, the left hand open,
   both read as gloves of her outfit; the arm does not poke through the cuff,
   no sleeve swallows the fist.
4. **Team read** (`backgrounds.png`, `ingame.png`): on the dark, the mid-grey
   and the bright room, near, at 350 and at 900 units, her side is obvious
   from value alone; the outline separates her from each background; the
   report's value passes (then delete `SCHEME_PENDING`).
5. **Every clip** (`clips_*.png`): nothing through the body, hems clear of the
   legs in strafes and runs, no floating hair, the hat stays on in the deaths
   and kneels, the focus sits in the hand (`foci.png`).
6. **Budgets**: the report shows no `CHECK FAILED`.

## 10. Known behaviour of the kit, and what to do about it

Found while the ten roster characters were modelled. Each line is how the
kit behaves today; the workaround lives in the named module.

**Preview**

* `--sheets` takes `turnaround`, `face`, `clips`, `lods`, `backgrounds` and
  `foci`. `ingame.png` is written with `lods`; `clips_move.png`,
  `clips_actions.png` and `clips_full.png` are written with `clips`;
  `atlas.png` and `bind.png` only by a full run.
* Do not pipe the preview into `head`: it stops when the pipe closes and
  sheets go missing. Redirect it to a file.

**Geometry at the far LODs**

* `fig.ball` has 3 sides and 3 stacks at LOD 2, and the row thinning keeps
  only its two poles: the ball disappears. For a ball that must stay (a
  skull, a lantern glass), draw a double cone at LOD 2
  (`grave_warlock._orb`).
* `fig.sweep` thins its path at the far LODs: a curve with few points
  becomes a zigzag. Give a curved sweep more points there
  (`fig.pick(21, 25, 31)` in `moon_priestess`), or drop it at LOD 2
  (`storm_oni`'s drum ring).
* Thin parts (antlers, a crown of twigs) vanish at 900 units unless they are
  drawn thicker at LOD 1 and LOD 2 (`thorn_shaman`, `grave_warlock`: × 1.2
  and × 1.5).

**Mapping and paint**

* `fig.shell`, `fig.arm` and `fig.leg` map the rect's v onto the part they
  build (`lo` to `hi`), not onto the whole limb. A band painted at a body
  height lands elsewhere on a shortened limb: pass an explicit `v`
  (`blood_hexer._limb`).
* `set_team(keep_shading=True)` clamps the whole panel dark when a light
  detail (lacing, a pale line) lies inside the mask. Keep light details out
  of team panels.
* On a dark outfit the team grey under crimson reads maroon. Lift the
  masked texels (`cinder_witch._lift_team`: × 1.24, capped at 0.97).
* The team share is measured per triangle at its centre, not per texel: a
  band that starts inside a row of triangles counts only for the triangles
  whose centres it covers.
* `EYE_SHAPES` has no half-lidded shape with a raised outer corner, and
  `P.Face` cannot draw a dark lash line under pale lashes. Overpaint the
  eyes in the module on the kit's geometry: the eyes sit 2.1 in from the
  middle and are 1.14 by 1.02 in (`blood_hexer`, `frost_oracle`). This
  breaks if `paint_face` moves the eyes.

**Cloth**

* `fig.hang_skin` ties each half of a skirt to the foot on its side, split
  at x = 0. A wide divided skirt turns inside out at the front when the
  feet cross in a strafe: blend the middle between both feet
  (`moon_priestess._skirt_skin`).
* A closed skirt with one-sided faces shows the outline shell's inner faces
  (a self-lit band in the outline colour) when the camera sees under the
  hem. Line it with a `back_rect` (`gale_dancer`), or leave the outline off
  the lower band and add an inward-facing lining (`frost_oracle`).
* A skirt whose hem is closed by `under=` hides the torso and the thighs
  above it: leave them out and spend the triangles elsewhere
  (`lantern_knight`, `cinder_witch`).
* A wide sheet skinned with `chain_skin` swings far off its joint in the
  kneeling clips, because the joint's roll carries its outer points. Narrow
  the sheet (`lantern_knight`'s waist-cape).

**Checks that do not exist**

* The floor check ignores the held focus: a staff or a lance goes through
  the floor in `plant` and `defeat` and is not reported. The guide allows
  it for a long focus.
* `kit.check` counts triangles per LOD, not per part; `kit.foot` has no
  bare-foot shape (`thorn_shaman` paints toes on a wrapped foot).
