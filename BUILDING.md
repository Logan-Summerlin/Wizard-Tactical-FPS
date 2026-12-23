# Building

## 1. Requirements

| | Linux | Windows |
|---|---|---|
| Compiler | GCC 13 or Clang 18 | Visual Studio 2022 |
| Build | CMake ≥ 3.24, Ninja, git, curl, zip, unzip, pkg-config | CMake ≥ 3.24, git |
| Python | ≥ 3.10, with numpy and Pillow for content and render tools | the same |
| Checks, optional | clang-format-18, clang-tidy-18, llvm-18, libclang-rt-18-dev, Xvfb | – |

On Ubuntu 24.04, `python3 tools/setup_env.py` installs all of this, fetches the tools below and fills the library cache
(`--no-apt` leaves the packages alone). On another distribution install the X11, Wayland, GL, ALSA, PulseAudio, D-Bus
and udev development packages; the list is in that script.

## 2. Build and test

```bash
python3 tools/fetch_tools.py          # once per checkout: vcpkg, sokol-shdc, ericw-tools into tools/bin
cmake --preset linux-gcc
cmake --build --preset linux-gcc -j 4
ctest --preset linux-gcc -j 4
```

On Windows use `python` and the preset `windows-msvc`.

The first configure compiles the third-party libraries with vcpkg, which takes a few minutes; later ones use its cache
in `~/.cache/vcpkg`. Run `fetch_tools.py` again when `builtin-baseline` in `vcpkg.json` changes.

| Preset | For |
|---|---|
| `linux-gcc`, `linux-clang`, `windows-msvc` | everyday builds; `dev` is `linux-gcc` with ccache |
| `linux-server` | the dedicated server and the tools, without SDL and graphics |
| `linux-debug` | no optimisation, graphics validation on |
| `linux-asan`, `linux-tsan`, `linux-fuzz`, `linux-coverage` | checks; the libraries are instrumented as well |
| `linux-profile` | Tracy profiler |
| `linux-release`, `windows-release` | packages, with the runtime libraries linked in |

Warnings are errors; `-DGRIM_WERROR=OFF` turns that off while you experiment. `VCPKG_ROOT` uses your own vcpkg clone,
`-DGRIM_VCPKG=OFF` the packages CMake finds. If your network blocks GitHub's archive downloads but allows `git clone`,
configure with `-DGRIM_VCPKG_GIT_ASSETS=ON`.

## 3. Content

```bash
python3 tools/build_content.py --bin build/linux-gcc/bin --out build/linux-gcc/base -j 4
```

It generates the maps and compiles textures, models and maps; only what changed is built again. See
[docs/content.md](docs/content.md).

## 4. Run

```bash
build/linux-gcc/bin/spellstrike                                    # main menu
build/linux-gcc/bin/spellstrike +map ashford_keep                  # straight into a map
build/linux-gcc/bin/spellstrike_ds +map ashford_keep               # dedicated server; join with `connect 127.0.0.1`
```

Without `-basedir` a program uses `base/` next to it or in its build directory. Settings, logs, demos and screenshots go
to `~/.local/share/Spellstrike` or `%APPDATA%\Spellstrike`; `-userdir <dir>` changes that. The console opens with the
backquote key; useful commands are in [docs/client.md](docs/client.md).

## 5. Packages

```bash
cmake --preset linux-release -DSPELLSTRIKE_BUILD_ID=$(python3 tools/package.py --print-version)
cmake --build --preset linux-release -j 4 --target spellstrike spellstrike_ds spike_netsim texc modelc grimc pakc
python3 tools/build_content.py --bin build/linux-release/bin --out build/linux-release/base -j 4 --pack
python3 tools/package.py --build build/linux-release --content build/linux-release/base --out dist
xvfb-run -a python3 tools/ci/package_smoke.py --package dist/SPELLSTRIKE
```

This writes an archive and its checksum to `dist/`. On Windows use `windows-release` and `--config Release`. Client and
server must come from the same build, so set the build id only for packages. Pushing a tag `mvp-<milestone>` lets the
`release` workflow build, test and publish both packages, with [PLAYTESTING.md](PLAYTESTING.md) as release notes. The
Linux package is built on Ubuntu 22.04 so that it runs with glibc 2.35.

## 6. Cloud sessions

The setup script of the Claude Code cloud environment runs `tools/setup_env.py`. It must finish within about five
minutes: only then is its result kept and reused by later sessions. Compiling the libraries takes half an hour, so the
script first unpacks `vcpkg-archives.tar` of the release `library-cache` into `~/.cache/vcpkg/archives`. The workflow
`library-cache` publishes that file when the libraries or the compiler change. vcpkg finds an archive by a hash of its
port, triplet, compiler and tools; what has no match is compiled as usual, and the script stops waiting for it after
three and a half minutes. The next `cmake --preset` then continues.
