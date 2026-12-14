# Render reference images

Approved screenshots for the render regression tests
([tests/render/README.md](../../render/README.md), `tools/ci/render_check.py`).
One directory per **renderer profile**; a case's reference is
`<profile>/<case name>.png` (RGB, PNG optimised, zlib level 9).

## Profiles

| Profile | Renderer | Made with | Cases | Size |
|---|---|---|---:|---:|
| `llvmpipe` | Mesa llvmpipe, GL 4.5 core (software rasteriser; Xvfb) | **Mesa 25.2.8** (`25.2.8-0ubuntu0.24.04.5`), **LLVM 20.1.2** (256-bit), GCC 13 dev build, 2026-12-14 | 47 | 5.5 MB |

`<profile>/profile.json` records the exact renderer and version strings of the
last update. render_check picks the profile from the renderer string the
client logs (`render: GL | llvmpipe (...) | ...` -> `llvmpipe`; other GPUs get
a slug such as `gl-nvidia-geforce-...`) unless `--profile` is given. A profile
without references gives a compare-only report (exit 2), never a pass.

When the renderer or version differs from `profile.json` (for example a CI
runner with an older Mesa), render_check reports a `renderer-mismatch`
warning and still compares with the tolerances of `tests/render/cases.json`.
If a different Mesa version produces systematic differences beyond them, add
a separate profile (e.g. `llvmpipe-mesa24`) rather than loosening the
tolerances, and make the profile selection explicit (`--profile`).

## Update policy

References are approved outputs (QA principles section 13). They change only
when the rendering is *meant* to change:

1. Never overwrite a reference because a comparison failed. First find out
   why the image changed (`<out>/cases/<name>/diff.png`, `actual.png`,
   `log.txt`); a failure is a regression until shown otherwise.
2. Regenerate only the affected cases, explicitly and with a reason:

   ```sh
   python3 tools/ci/render_check.py --build build/dev --cases 'light_*' \
       --update --reason "lightmap gamma fix: luxels were decoded without the RGBM range"
   ```

   `--update` refuses to run without `--reason` (8+ characters) or together
   with `--perturb`, writes only cases whose run passed every other check
   (exit code, error log lines, determinism with `--repeat`, region
   assertions, `same_as`), rewrites `<profile>/profile.json` and appends an
   entry to `CHANGELOG.md` (date, profile, renderer, cases, reason). It is
   never invoked automatically.
3. Commit the images, `profile.json` and `CHANGELOG.md` with a
   `Golden-Update: <reason>` trailer in the final paragraph of the commit
   message (`tools/ci/check_goldens.py` rejects changes under
   `tests/golden/**` without it).
4. An independent reviewer (a person, or a fresh-context AI review per
   quality.md) looks at every changed image next to the old one and its diff
   and confirms the change is the intended one before the merge.

Changes to tolerances, masks or region assertions in `tests/render/cases.json`
are test-infrastructure changes: they need the same review and must never be
made to turn a failing case green.

## Size budget

Keep the whole directory under about 6 MB: default viewport 640x360 (one
1280x720 case), RGB without alpha, optimised PNG. Prefer test-map views
(gray-box textures compress well) over detailed shipping-map views.
