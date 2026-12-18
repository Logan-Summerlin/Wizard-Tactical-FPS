# Roster characters: authoring guide

One module of this package is one playable character: an anime-style mage on
the blockout's skeleton. `kit.py` (meshes, checks, export), `rig.py` (joints,
clips, swinging joints) and `paint.py` (atlas, face, hair) hold what the
characters share. `example.py` is a complete small character that uses every
part of the kit: read it first.

```
python3 tools/content_gen/preview.py character <module> --out <scratch dir>
python3 tools/content_gen/preview.py character <module> --out <scratch dir> --sheets face,clips
```

The preview builds only that module into the scratch directory, renders it in
the engine and writes `turnaround.png`, `bind.png`, `face.png`, `clips.png`,
`lods.png`, `ingame.png` (as a player sees her at 350 and 900 units, in both
team colours) and `atlas.png`. It prints the triangle counts, the share of
the team colour and every failed check. Nothing under `content/` changes.

## 1. What a module defines

| Name | Meaning |
|---|---|
| `NAME` | Model and atlas name: `models/characters/<NAME>`, `textures/models/<NAME>.png`. The module's file name. |
| `TEAM` | `"covenant"` (Ashen Covenant, attackers, ember) or `"wardens"` (Lantern Wardens, defenders, azure). |
| `TITLE`, `BLURB` | Her name in menus and one sentence about her. |
| `BUILD` | `kit.Build(bust, waist, hips, shoulders, arms, legs, head)`: proportions, 1.0 = default. Optional. |
| `SWATCHES` | Flat colours for small parts: `{name: (r, g, b)}` or `P.Swatch(colour, spec, illum, team)`. Each becomes a rect of that name. |
| `JOINTS` | Her own joints: `(name, parent, bind position, Dangle or None)`. Optional. |
| `STANCE` | Extra rotations of upper-body joints in every clip (at most 25 degrees). Optional. |
| `OUTLINE`, `OUTLINE_COLOUR` | Thickness (default 0.17 in) and colour of the outline. Optional. |
| `build(fig)` | Adds her geometry to a `kit.Figure`. Called once per level of detail. |
| `paint(canvas, rng)` | Paints her atlas on a `paint.Canvas`. `rng` is seeded by her name. |

## 2. Space, body and limits

Inches, +Y up, +Z forward (she faces +Z), +X her LEFT. Feet on y = 0; the
bind pose is a T-pose with the arms along X at y = 58. Azimuth `az` in
degrees: 0 front, 90 her left, 180 back, -90 her right.

Landmarks of the default body: ankle 3.5, knee 20.5, hip joint 37, widest hip
35.6 (half-width 6.7), waist 43.4 (half-width 4.5), bust 52.2, shoulder 58
(half-width 6.9; shoulder joints at x = 7.5), neck 59.4 to 63.8, chin 62.3,
eye line 66.3, crown 72.6, head half-width 4.35. Thighs reach x = 7.2 at
y = 31. Elbow at x = 18.5, wrist 28.5, finger tips 34.

The skeleton, the clips (idle, walk, run, crouch_idle, cast, death, jump) and
the hit boxes are the blockout's and cannot change: the server traces one hit
box table for every character. So keep the body where it is: do not move the
head, lengthen limbs or widen the torso. Hair, hats, cloth and ornaments may
stand out as far as they like (they are not targets), up to 88 in tall.

Checks (`kit.check`, run by the preview and by the generator):

* triangles without the outline: LOD 0 at most 4,600, LOD 1 at most 2,500 and
  62% of LOD 0, LOD 2 at most 950 and 25% of LOD 0;
* at most 48 joints in all (the body has 20);
* the team colour covers at least 16% of her surface (LOD 0);
* nothing under the floor in the bind pose, nor more than 0.75 in under it in
  any clip but `death`.

## 3. Building (`kit.Figure`)

Every primitive thins itself for the far levels. `upto=1` drops a part at
LOD 2, `upto=0` keeps it at LOD 0 only: use it for everything small, and keep
what makes her silhouette (hat, long hair, cape, skirt) at every level.
`fig.pick(a, b, c)` chooses a value by level; `fig.lod` is the level.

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
| `fig.shell(part, lo, hi, rect, offset, sides)` | A tube that follows `torso`, `arm_l/r` or `leg_l/r` between two positions (heights; for arms the distance from the body axis), `offset` inches off the skin (a number or a function of 0..1): bodice, corset, collar, belt, sleeve, glove cuff, boot, bracer. |
| `fig.head_point(az, y, out)`, `fig.torso_point(az, y, out)` | A point on the head or torso surface, `out` inches off it: where hair, horns, ears and brooches start. |
| `fig.hair_cap(thick, hairline, temple, ear, nape, flare)` | The mass of hair on the skull, open over the face. |
| `fig.lock(path, width, thick, skin)` | A pointed lock of hair along a path of points: bangs, side locks, tails, spikes, braids (several short locks). |
| `fig.sweep(path, radii, rect, skin, sides, up)` | A tube along any curved path with a radius pair per point: hat crowns, horns, tails, straps, staffs, antlers. |
| `fig.grid(rows, rect, skin, outward, back_rect, closed)` | A sheet through a grid of points: veils, shawls, sleeves that hang, anything flat. `back_rect` paints the other side. |
| `fig.skirt(rows, rect, skin, columns, hem, under)` | A skirt, dress or robe around the body; `hem(az)` shapes the hem. |
| `fig.cape(rows, rect, lining, skin, point)` | A cape or cloak down the back. |
| `fig.disc(centre, r_in, r_out, rect, skin, under, droop, wave)` | A flat ring: hat brim, halo, ruff, tutu. |
| `fig.ball`, `fig.gem`, `fig.box`, `fig.tube` + `fig.ring` | Buns, pompoms, orbs, beads; crystals; buckles, books; plain tubes. |

Rules that save time:

* **Layers need air.** Cloth sits at least 0.2 in off the body, a layer over
  cloth 0.2 in off that; skirts clear the hips (half-width at least 7.4 at
  y = 38, more below). If skin shows through, raise the offset or leave the
  covered body part out.
* **Short skirts** (hem above the knees) follow the thighs; a thigh can still
  poke through the front in `run` and `jump` if the skirt is tight: keep it
  flared. **Long skirts and robes** hang from hips to feet and hide the legs:
  leave the legs out and keep the feet.
* **Two-sided sheets** (`back_rect`, capes, brims) get no outline; closed
  shapes (tubes, locks, balls) do. Build chunky hair from `lock`s: the
  outlines between the locks are the anime look.
* **Facing.** `grid` needs `outward=` (a point inside or behind the sheet)
  unless you are sure of the winding; a part that is invisible from outside
  is facing the wrong way.
* `with fig.no_outline():` leaves parts out of the outline (glowing or very
  thin things).

## 4. Joints that swing (`rig.Dangle`)

A joint with a `Dangle` is animated by the kit in every clip: a damped
pendulum from the joint to its `tip` (default: its first child joint). Chains
work (a long ponytail: two or three joints). `stiffness` 35 to 60 for hair and
ribbons, 100 to 300 for springy or stiff things; `damping` 4 to 10; `hang` 1 =
keeps hanging the way it hangs in the bind pose (long hair), 0 = turns with
its parent (a hat tip, a horn with a charm); `limit` in degrees. Skin the
geometry with `fig.chain_skin(parent, joint, ...)`. Typical: twin tails,
ponytail, braid, long back hair (weight the lower part), hat tip, ribbons,
scarf ends, cape, sleeve ends, tassels, a lantern on a chain, a tail.

A joint without a `Dangle` stays rigid on its parent (rarely needed).

## 5. Painting (`paint.Canvas`)

The atlas is 512 x 512 with the rects of `paint.RECTS` (what the kit's body
parts expect is in the comments there) plus your swatches. Unpainted rects are
black. Style: flat colours and hard-edged shadows, no noise, no gradients
except in steps. The albedo is quantised to 64 colours, so use a small
palette: about 4 hues with a base and a shadow tone each (`P.shade(colour)`),
plus skin, hair and metal.

* `P.paint_skin(canvas, skin, shade)` first (skin, hand, arm, leg), then
  `P.paint_bands(canvas, "leg", [(v0, v1, colour)])` for stockings, boots,
  gloves and sleeves painted on the limbs.
* `P.paint_face(canvas, P.Face(...))`: eye shape (`round sharp cat droopy
  sleepy gentle`), iris colours, pupil (`round slit star ring none`), lashes,
  eyeshadow, brows (`soft stern worried raised flat`), mouth (`smile line open
  smirk pout fang frown cat`), blush, marks (`mole_l tear_r freckles scar_l
  stripes fangs sigil`), hairline. The face is the focus of the character:
  look at `face.png` every time.
* `P.paint_hair(canvas, base, dark, light)`: streaks and the highlight ring.
* `canvas.put(rect, image, spec, illum, team)` paints a rect; build the image
  with `P.flat`, `P.mix(image, colour, mask)` and the masks `P.band`,
  `P.disc`, `P.segment`, `P.stripes`, `P.zigzag`, `P.scallop`, `P.star`,
  `P.scatter`, `P.folds`, `P.steps` on `u, v = canvas.uv(rect)`.
* `canvas.set_team(rect, mask)` makes part of a rect team-coloured (the game
  multiplies a light grey by the team's colour: ember for the Covenant, azure
  for the Wardens). `canvas.set_glow(rect, mask)` makes it glow in the dark
  (gems, runes, eyes); `canvas.set_spec(rect, mask, amount)` makes it shine
  (metal 0.5 to 0.8).

## 6. Design rules

* **Team first.** A player must tell the sides apart at a glance and at range:
  put the team colour on her headgear or hair ornament AND on a large garment
  area (cape, coat, skirt, sash). Check `ingame.png`. Her own palette avoids
  the other side's colour (no big blue areas on a Covenant character, no big
  orange or red areas on a Warden).
* **Silhouette.** Each of the ten has a different outline: hat, hood, horns,
  halo, hair shape, sleeves, skirt length. Read your brief and make it
  unmistakable at 900 units.
* **Original.** Her design is your own: no character, costume or emblem from
  an existing anime, game or other work.
* **A fighter in a tactical game.** Adult, capable, dressed for the job her
  title names; expressive face; nothing revealing.
* Deterministic code only (no time, no unseeded random; use the `rng` given
  to `paint`). The module starts with a docstring that says who she is and
  what she wears; short functions; no dead code.
