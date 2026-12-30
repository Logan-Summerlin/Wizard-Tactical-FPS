# Render tests

`tools/ci/render_check.py` takes one screenshot per case of `cases.json` with a frozen clock and compares it with
`tests/golden/render/<renderer>/<case>.png`. Two runs on one machine give identical pictures.

```bash
xvfb-run -a -s "-screen 0 1280x720x24" python3 tools/ci/render_check.py --build build/linux-gcc --cases 'light_*'
```

It needs the client, `modelview`, compiled content and ericw-tools. A failed case leaves `actual.png` and `diff.png` in
`<build>/render_check/cases/<case>/`.

**A case** in `cases.json` has a `name`, an `about` (what it proves), a `map` and a `camera` (x y z pitch yaw), and
optionally `cvars`, `commands`, `time`, `wait`, `size`, `app: "modelview"`, and

* `frac_above`: a larger share of differing pixels than the default tolerance;
* `regions`: statements about a part of the picture, which hold on any renderer;
* `log`: a regular expression that the program's output must contain;
* `same_as`: the picture equals that of another case; with `max_triangles` that one drew fewer triangles (visibility
  culling);
* `reference: false`: no reference picture, only the other checks.

The `rt_*` test maps are written by `make_maps.py`; add a room there for a new feature. A case shows one feature; a
picture of everything breaks with every change and explains nothing.

**Updating references** (`--update --cases <pattern>`): look at every new picture and say in the commit why it changed.
References belong to Mesa llvmpipe on Ubuntu 24.04 (`profile.json`); do not loosen a tolerance to make another driver
pass. `--perturb "r_fullbright 1"` shows which cases notice a change, `--repeat 2` proves that a case is deterministic.
