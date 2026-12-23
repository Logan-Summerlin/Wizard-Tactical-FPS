# Item viewmodels: one module per item

Each item of `content/defs/items.gdf` that is held in the hand has its own
first-person model, `models/viewmodels/v_<item>`: the object, a texture atlas
and animation clips of its own. One Python module here generates all three.
`kit.py` holds what the modules share (read its header first: the view-space
axes and the rig); `glove.py` holds the gloved arms, which are the same in
every model; `__init__.py` lists the modules.

## Look at it while you work

```sh
python3 tools/content_gen/preview.py viewmodel hex_wand --out /tmp/p/hex_wand                # a sheet per clip
python3 tools/content_gen/preview.py viewmodel hex_wand --out /tmp/p/hex_wand --clip cast --frames 12
python3 tools/content_gen/preview.py viewmodel hex_wand --out /tmp/p/hex_wand --clip cast --times 0,0.03,0.06
```

The tool generates only that module into the `--out` directory, compiles it
and renders it in the engine's model viewer exactly as the game draws it
(16:9 view, `viewmodel_fov 68`, the green cross is the crosshair). It
prints the clip checks that fail. One run takes about two seconds.

## What a module defines

| Name | Meaning |
|---|---|
| `NAME` | `"v_<item>"`: the model and atlas name |
| `SHOWS` | one line for the `.gqc` header: what the player sees |
| `CAST_INTERVAL`, `ALT_INTERVAL` | seconds between casts, from `items.gdf`; `ALT_INTERVAL` only for an item with an alt cast that is not a zoom |
| `RECHARGE_SECONDS` | the recharge time the `recharge` clip is authored at; `None` for an item without charges |
| `LEFT_HAND` | `True` adds a left forearm and an open gloved hand (`arm_l`, `hand_l`) |
| `JOINTS` | extra joints `(name, parent, (x, y, z))` after the rig's, bind positions in view space |
| `RECTS` | extra atlas rects `name: (x, y, w, h)` inside `kit.FREE_AREAS` (parts of the top left 256 x 256 of the 512 x 512 atlas; the gloves fill the rest) |
| `PALETTE` | overrides of `modeltex.VSTAFF_PALETTE` (the gloves, below; wood, metal, crystal ...) |
| `build(mb, rig)` | adds the object's geometry to the `MeshBuilder`; returns the focus tip's offset from the grip |
| `paint(atlas, rng)` | optional: paints the module's `RECTS` or repaints a shared rect |
| `ANIMS` | `[(clip name, seconds, loops, function)]` |
| `EVENTS` | `[(clip, frame at 30 fps, event name)]`; `cast_release` marks the frame the spell leaves |

Geometry is in inches in view space. Skin every vertex to a joint: the object
to `staff` (it then follows the hand), a moving part to one of the module's
own `JOINTS`. The right hand is closed around the grip axis at `rig.G` and
fits a shaft of 0.6 in radius; keep that part of the object.

## The gloves

Nobody shows bare hands: hands are hard to model, gloves are not. Every
viewmodel wears the gloves of `glove.py`: a fist closed round the grip axis
(right), an open hand (left), both with fingers of one size from knuckle to
tip, a plate with a gem on the back, and a flared gauntlet with a wrist strap
over the end of the sleeve. The gauntlet is rigid to the forearm joint and
the hand starts with a ball round the wrist joint inside it, so no gap opens
when a clip bends the wrist. The shape is shared and must
not be copied into a module; an item sets the colours in its `PALETTE`:

| Key | Colours |
|---|---|
| `sleeve` | the cloth between the gauntlet and the edge of the screen |
| `glove`, `glove_dark` | the leather; its dark parts (palm, creases, finger tips, strap) |
| `glove_trim` | the rim of the gauntlet and the inlay round the plate |
| `glove_metal`, `glove_gem` | the plate and the buckle; the gem, which glows |
| `stitch` | the seams |

Keep the leather clearly away from any skin tone: the validator rejects a
glove region that reads as bare skin (`validate.check_gloves`). A part of the
object that passes through the fist (a spine, a strap) must stay within 0.6 in
of the grip axis, or it comes out between the fingers.

## Clips

A clip is a function `(rig, t, dur) -> pose`. A pose is
`K.pose(rot={joint: quaternion}, move={joint: (x, y, z)})`: rotations about
the joint and offsets in inches from its bind position; joints left out stay
at bind. Build clips from keyed poses with `K.keyframed`, layer a sway with
`K.add`, and use `K.blend` for anything else. The exporter samples 30 keys
per second.

| Clip | When the client plays it | Length |
|---|---|---|
| `idle` | whenever nothing else plays; loops | free; every period in it must divide the length |
| `draw` | the item is selected | exactly 0.5 s: the item can cast at that moment |
| `cast` | each primary cast; a new cast restarts it | at most `CAST_INTERVAL`; the motion that sells the cast belongs in the first 0.1 s |
| `cast_alt` | each alt cast (Dagger stab, Arming Sword overhead) | at most `ALT_INTERVAL` |
| `recharge` | a recharge starts | authored at `RECHARGE_SECONDS`; the client stretches it to the real time (an archetype can shorten it), and on a per-charge item (Hellfire Censer, Gale Staff) repeats it once per charge |
| `inspect` | the inspect key, while idle | 2 to 5 s |

Rules the exporter checks (`kit.check`):

* every one-shot clip **ends on idle's first frame**: the client cuts to
  `idle` at time 0 there. End each clip with the key `idle(rig, 0.0,
  IDLE_SECONDS)`;
* `cast`, `cast_alt`, `recharge` and `inspect` start within 0.6 in of the idle
  pose (the client cross-fades the rest);
* only `idle` loops; lengths as in the table.

A pose that does not mention `arm_l` or `hand_l` keeps the left arm below
the screen; mention either to bring it in.

## What makes a clip read in first person

* The crosshair stays clear: nothing of the model crosses the screen centre
  for more than a frame or two of a cast, and never in `idle`.
* A cast is anticipation (one or two frames), a snap, and a settle with a
  small overshoot (`K.back_out`). The return may take the rest of the clip.
* Move the object, not only the camera: rotate `arm_r`, `hand_r` and `staff`;
  `root` alone makes the whole arm slide like a picture.
* Keep `idle` quiet: under a degree and a tenth of an inch at the root.
* The game mirrors the model for left-handed players (`cl_righthand 0`):
  check `--left-handed` once.
