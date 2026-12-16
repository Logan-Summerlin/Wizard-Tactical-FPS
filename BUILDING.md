# Building and running SPELLSTRIKE

Third-party libraries come from [vcpkg](https://github.com/microsoft/vcpkg)
in manifest mode, pinned exactly ([vcpkg.json](vcpkg.json); versions and
toolchain pins in [third_party/VERSIONS.md](third_party/VERSIONS.md);
[ADR-0015](docs/adr/ADR-0015-vcpkg-dependencies.md)). CMake installs them
while configuring. Three external programs are fetched into `tools/bin/`
(not committed), never linked: vcpkg itself, sokol-shdc (shader compiler,
only to regenerate shaders) and ericw-tools (the Phase 1 map compiler
bridge).

## 1. Requirements

| | Linux | Windows |
|---|---|---|
| Compiler | GCC 13 or Clang 18 | Visual Studio 2022 (MSVC) |
| Build | CMake ≥ 3.24, Ninja, git, curl, zip/unzip, pkg-config (vcpkg) | CMake ≥ 3.24 (Visual Studio generator), git |
| Client libraries | X11/Wayland, GL and audio development packages (below) | none (Windows SDK) |
| Content and QA tools | Python ≥ 3.10 (numpy and Pillow for the render tools), Xvfb for headless client runs | Python ≥ 3.10 |
| Analysis (optional) | clang-format-18, clang-tidy-18, llvm-18, libclang-rt-18-dev (fuzzing, TSan, coverage) | — |

Ubuntu 24.04 packages (the CI list):

```bash
sudo apt-get install -y --no-install-recommends ninja-build ccache clang-18 llvm-18 libclang-rt-18-dev \
  libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxss-dev libxfixes-dev libxkbcommon-dev \
  libwayland-dev wayland-protocols libgl1-mesa-dev libegl1-mesa-dev libasound2-dev libpulse-dev \
  libdbus-1-dev libudev-dev pkg-config xvfb mesa-utils libgl1-mesa-dri python3-numpy python3-pil
```

`tools/setup_env.py` does all of section 1 and 2's set-up in one go on
Ubuntu 24.04 (also as a cloud environment's setup script): the packages above
plus clang-format/clang-tidy 18 and the MinGW-w64 cross compiler (the Windows
syntax check of `dev.py lint`), `tools/fetch_tools.py`, and a configure of
`linux-gcc` and `linux-asan`, which fills vcpkg's binary cache for both
triplets (so `dev.py test-sanitize` does not rebuild the libraries later):

```bash
python3 tools/setup_env.py [--no-apt] [--presets "linux-gcc linux-asan linux-clang"] [--git-assets]
```

Networks that refuse GitHub's archive downloads (`github.com/<owner>/<repo>/archive/...`)
but allow `git clone`: configure with `GRIM_VCPKG_GIT_ASSETS=1` in the
environment (or `-DGRIM_VCPKG_GIT_ASSETS=ON`; `setup_env.py --git-assets`).
vcpkg then gets those archives through `tools/vcpkg_git_assets.py`, which
rebuilds them with `git archive` from a clone; vcpkg still checks every
archive's SHA512, so the sources are the pinned ones.

## 2. Build and test

Once per checkout (and again when `builtin-baseline` in `vcpkg.json` changes),
fetch the pinned vcpkg into `tools/bin/vcpkg`:

```bash
python3 tools/fetch_tools.py --only vcpkg
```

```bash
cmake --preset linux-gcc
```

The first configure builds the libraries for the preset's triplet (about a
minute and a half on 4 cores; SDL3 is most of it) into
`build/<preset>/vcpkg_installed/`; vcpkg's binary cache (`~/.cache/vcpkg/archives`,
or `VCPKG_DEFAULT_BINARY_CACHE`) makes every later build directory fast.
Sanitizer, fuzzing and profiling presets get their own triplet, so
third-party code is instrumented like ours (`cmake/GrimVcpkg.cmake`). A vcpkg
clone of your own works too (`VCPKG_ROOT`, with the `builtin-baseline`
commit), and `-DGRIM_VCPKG=OFF` uses packages found on `CMAKE_PREFIX_PATH`
instead (unpinned).

```bash
cmake --build --preset linux-gcc -j 4
```

```bash
ctest --preset linux-gcc -j 4
```

Other presets: `linux-clang`, `linux-asan` (ASan + UBSan), `linux-server`
(dedicated server and tools only, no SDL3), `linux-debug` (graphics
validation on by default), `linux-release` (C++ runtime linked in, for
packages), `linux-profile` (Tracy, frame
pointers), `linux-tsan`, `linux-coverage`, `linux-fuzz` (Clang 18), `dev`
(linux-gcc with ccache), `windows-msvc` (triplet `x64-windows-static-md`)
and `windows-release` (static runtime, triplet `x64-windows-static`, client
without a console window; ADR-0020):

```powershell
python tools/fetch_tools.py --only vcpkg
cmake --preset windows-msvc
cmake --build --preset windows-msvc --parallel
ctest --preset windows-msvc
```

Warnings are errors on every compiler (`-DGRIM_WERROR=OFF` to experiment).

## 3. Content

```bash
python3 tools/fetch_tools.py
```

```bash
python3 tools/build_content.py --bin build/linux-gcc/bin --out build/linux-gcc/base -j 4
```

This compiles textures (`texc`), models (`modelc`), maps (`grimc` through
ericw-tools), copies sounds, definitions, fonts, configs and the bunny-hop
demos into `build/linux-gcc/base` (`--pack` also writes `pak0.gpk`). The
`content` CMake target does the same.

## 4. Run

```bash
build/linux-gcc/bin/spellstrike -basedir build/linux-gcc/base +map ashford_gb
```

Without `-basedir` the client uses `base/` next to the executable, else
`<build>/base` (`build/linux-gcc/bin/spellstrike +map ashford_gb` works too).
`spellstrike -version` prints the version and build id and exits.

Maps: `gb_box`, `ashford_gb`, `lab_movement`, `spike_d`. Keys (default.cfg):
WASD, SPACE jump, CTRL crouch, SHIFT walk, MOUSE1 cast, MOUSE2 alt cast, R
recharge, 1–5 items, Q last item, ` console. Useful console commands:
`bot_add [name] [idle|wander|<route>] [covenant|wardens]`, `sv_cheats 1` then
`noclip`, `god`, `freecam`, `setviewpos`, `setpos`, `setang`, `bot_goto`,
`bot_use`; `net_graph 3`, `cl_showspeed 1`;
`record <name>` / `stop`, `playdemo <name>`, `timedemo bhop_ashford_keep`
(writes `benchmarks/timedemo_<name>.json` in the user directory). Client
options: `-width N -height N`, `-windowed`, `-nosound`, `-userdir <dir>`,
`-gfxdebug -gfxstrict` (graphics validation; exit code 3 on errors).

Dedicated server and the netcode spike:

```bash
build/linux-gcc/bin/spellstrike_ds -basedir build/linux-gcc/base +map ashford_gb +bot_add a wander wardens
```

```bash
build/linux-gcc/bin/spike_netsim --clients 10 --seconds 30 --lag 50 --loss 2
```

`connect 127.0.0.1` in the client joins a dedicated server. Other tools:
`modelview` (models and effects), `movelab` (movement lab), `grimc`, `texc`,
`modelc`, `pakc`.

## 5. Playtest package

A downloadable package (the client, the dedicated server, `base/pak0.gpk`,
`PLAYTEST.md`, licences; [docs/design/packaging.md](docs/design/packaging.md))
from a `linux-release` build and content built with `--pack`:

```bash
cmake --preset linux-release -DSPELLSTRIKE_BUILD_ID=$(python3 tools/package.py --print-version)
cmake --build --preset linux-release -j 4 --target spellstrike spellstrike_ds texc modelc grimc pakc
python3 tools/build_content.py --bin build/linux-release/bin --out build/linux-release/base -j 4 --pack
python3 tools/package.py --build build/linux-release --content build/linux-release/base --out dist
```

This writes `dist/SPELLSTRIKE-mvp-<build id>-linux-x64.tar.gz` and its
`.sha256`; `python3 tools/ci/package_smoke.py --package dist/SPELLSTRIKE`
(under `xvfb-run`) tests the staged folder. On Windows use the
`windows-release` preset (static runtime, no console window) and
`--config Release`. The `release` workflow does both on an `mvp-*` tag.

## 6. Checks

`python3 tools/dev.py <task>` runs any check the way CI does (`lint`, `test`,
`test-sanitize`, `test-tsan`, `test-render`, `test-replay`, `test-fuzz`,
`benchmark`, `profile`, `coverage`, `verify`); see
[docs/design/quality.md](docs/design/quality.md). Headless client runs need
a display:

```bash
xvfb-run -a -s "-screen 0 1280x720x24" python3 tools/dev.py test-render
```
