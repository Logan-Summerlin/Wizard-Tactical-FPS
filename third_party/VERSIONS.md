# Third-party dependency versions

Every library comes from vcpkg in manifest mode and is pinned exactly
([ADR-0015](../docs/adr/ADR-0015-vcpkg-dependencies.md)); until 2026-12-15 the
same versions were vendored in this directory (ADR-0012). Where the pins live:

* [`vcpkg.json`](../vcpkg.json): `builtin-baseline` (the vcpkg registry commit,
  also the commit `tools/fetch_tools.py --only vcpkg` checks out) and an
  `overrides` entry with the exact version of every registry port;
* [`vcpkg/ports/`](vcpkg/ports): overlay ports, each with an upstream commit or
  tag and the SHA512 of its archive, for what the registry does not have at our
  version or builds differently;
* [`vcpkg/triplets/`](vcpkg/triplets): how the libraries are compiled (static,
  `-march=x86-64-v2`, sanitizer / fuzzer / frame-pointer variants), chosen by
  `cmake/GrimVcpkg.cmake`.

Update one library per commit: change its override (registry port) or its
overlay's REF and SHA512, this table, and run the checks the library touches
(render goldens for sokol/SDL3, fuzz corpora for stb/cgltf, replay goldens for
LZ4/xxHash). The upstream sources were byte-identical to the former vendored
files when they were removed (ADR-0015).

| Library | Version / commit | Source | vcpkg port |
|---|---|---|---|
| SDL3 | 3.2.26 | https://github.com/libsdl-org/SDL/releases/tag/release-3.2.26 | overlay `sdl3`: no GPU, render, camera, audio or dialog subsystems (ADR-0003); `SDL_REVISION` of the release tarball |
| sokol (sokol_gfx.h, sokol_log.h) | `6658226af31cb10cc5857b188a10925a30409350` | https://github.com/floooh/sokol | overlay `sokol` (headers; the registry has 2023-10-07) |
| sokol-shdc | latest `sokol-tools-bin` | https://github.com/floooh/sokol-tools-bin | **not a library**: fetched by `tools/fetch_tools.py`; generated shader headers are committed |
| miniaudio | 0.11.26 | https://github.com/mackron/miniaudio | registry `miniaudio` (header) |
| stb (image, image_write, truetype, rect_pack, vorbis, dxt) | `21866938dc8288aec83f31bb02e655a0d3847cd7` | https://github.com/nothings/stb | overlay `stb` (headers and `stb_vorbis.c`) |
| cgltf | 1.15 | https://github.com/jkuhlmann/cgltf | registry `cgltf` (headers; reader only is compiled) |
| meshoptimizer | 0.24 | https://github.com/zeux/meshoptimizer | registry `meshoptimizer` |
| LZ4 | 1.10.0 | https://github.com/lz4/lz4 | registry `lz4` (library only, no `tools` feature) |
| xxHash | 0.8.3 | https://github.com/Cyan4973/xxHash | registry `xxhash` |
| Recast & Detour | 1.6.0 (port-version 1) | https://github.com/recastnavigation/recastnavigation | registry `recastnavigation` (MVP M5: Detour in `engine/nav`, Recast in grimc; [nav.md](../docs/design/nav.md)) |
| GameNetworkingSockets | 1.6.1 | https://github.com/ValveSoftware/GameNetworkingSockets | overlay `gamenetworkingsockets`: the registry port without ICE, and compiled against static protobuf on Windows (the registry port leaves `PROTOBUF_USE_DLLS` set, which does not link with a static triplet); OpenSSL and protobuf from the registry baseline |
| ENet | 1.3.18 | https://github.com/lsalzman/enet | registry `enet` |
| doctest | 2.4.12 | https://github.com/doctest/doctest | registry `doctest` (header) |
| Tracy (client) | 0.12.2 | https://github.com/wolfpld/tracy | overlay `tracy` (client library; the registry skips 0.12) |
| rgbcx (bc7enc_rdo) | `b9438627eef73a1157e84201b6fa6eb2ffd6d9f0` | https://github.com/richgel999/bc7enc_rdo | overlay `rgbcx` (`rgbcx.*` only; not in the registry) |
| vcpkg (registry and tool) | `4c3c271350022492292f2353fab73a8d3b00ed31` | https://github.com/microsoft/vcpkg | `builtin-baseline` of `vcpkg.json`; the tool version is the one that commit's bootstrap script downloads |

Not in the tree yet (PROJECT_PLAN §4.4; a library is added in the change that
first uses it, ADR-0018). Planned with a first user: Recast/Detour (Phase 3,
minions), Opus (Phase 4, only for in-house voice), Steamworks (Phase 5). Only if their condition in
PROJECT_PLAN §19.4 is met: Dear ImGui, Clay, zstd. Not scheduled: Embree (the
native map compiler is deferred).

External programs (never linked, GPL): ericw-tools v0.18.1 (Phase 1 map
compile bridge), TrenchBroom (level editor). Both are fetched or installed
separately.

## Toolchain

What the builds and checks are pinned to or validated with. "Pinned" means a
script or preset refuses or selects that exact version; "validated" means CI
and the dev VM run it, but nothing enforces the version. Update this table
together with the preset, workflow or script that names the version.

| Tool | Version | Where it is set | Pinned? |
|---|---|---|---|
| CMake | ≥ 3.24 | `cmake_minimum_required(VERSION 3.24)` in `CMakeLists.txt`, `cmakeMinimumRequired` in `CMakePresets.json` (presets schema 6) | minimum |
| Ninja | Ubuntu 24.04 `ninja-build` (1.11) | generator of every Linux preset (`base`) | validated |
| GCC | 13 (Ubuntu 24.04 `g++`, 13.3) | `linux-gcc` and the presets that inherit it (`linux-asan`, `linux-server`, `linux-debug`, `linux-release`, `linux-profile`, `dev`) use the unversioned `gcc` / `g++` | validated |
| Clang | 18 (`clang-18`, 18.1) | `linux-clang18` sets `clang-18` / `clang++-18`; `linux-tsan`, `linux-coverage` and `linux-fuzz` inherit it. `linux-clang` uses the unversioned `clang` (18 on Ubuntu 24.04); the CI `lint` job configures it with `clang-18` explicitly | pinned (`linux-clang18` family) |
| compiler-rt | `libclang-rt-18-dev` | ASan/UBSan, TSan and libFuzzer runtimes of the Clang 18 presets (installed by every CI job that uses Clang) | pinned (must match Clang) |
| clang-format | 18 (`clang-format-18`) | `tools/ci/format.py`: `REQUIRED_MAJOR = 18`, refuses other majors (other versions format differently); `.clang-format` | pinned |
| clang-tidy | 18 (`clang-tidy-18`) | `tools/ci/tidy.py`: `REQUIRED_MAJOR = 18`, refuses other majors; `.clang-tidy` | pinned |
| llvm-profdata / llvm-cov | 18 (`llvm-18`) | `tools/ci/coverage.py` picks the tools matching the compiler's major version (`llvm-profdata-18`, `llvm-cov-18` for `linux-coverage`) | pinned (follows the compiler) |
| MSVC | Visual Studio 2022 (17.x), x64 | `windows-msvc` preset: generator `Visual Studio 17 2022`; CI runner `windows-2022` | validated (minor version follows the runner image) |
| MinGW-w64 | Ubuntu 24.04 `g++-mingw-w64-x86-64-posix` (`x86_64-w64-mingw32-g++-posix`) | `tools/ci/mingw_check.py --compiler ...` in the CI `mingw` job: syntax-only compile of the `_win32` / `_d3d11` paths | validated |
| Python | ≥ 3.10 | every script in `tools/ci/`, `tools/dev.py` (stdlib only); `numpy` and Pillow (`python3-numpy`, `python3-pil`) for `imgcmp.py`, `render_check.py` and the content generators | minimum |
| Mesa llvmpipe | Mesa 25.2.8 (`25.2.8-0ubuntu0.24.04.5`), LLVM 20.1.2, GL 4.5 core | the render reference profile `tests/golden/render/llvmpipe/profile.json`. `render_check.py` picks the profile from the renderer string the client logs and warns `renderer-mismatch` on another version; systematic differences get a separate profile, not looser tolerances ([tests/golden/render/README.md](../tests/golden/render/README.md)) | validated (the references were recorded with it) |
| sokol-shdc | **not pinned**: `master` of `floooh/sokol-tools-bin` | `tools/fetch_tools.py` (`SHDC_COMMIT = "master"`); only needed to regenerate `engine/render/shaders_gen/*.h` (committed). The CI `content` job runs `gen_shaders.py --check` with whatever `master` is, so an upstream release that changes the output fails it | open: pin a commit in `SHDC_COMMIT` |
| vcpkg | registry commit `4c3c2713…` (tool 2026-11-30) | `builtin-baseline` in `vcpkg.json`; `tools/fetch_tools.py --only vcpkg` checks it out into `tools/bin/vcpkg` and bootstraps the tool that commit pins | pinned |
| ericw-tools | v0.18.1 | `tools/fetch_tools.py` (`ERICW_VERSION`), release archives for Linux and win64; the bridge depends on its behaviour (empty `BRUSHLIST`, architecture.md §7) | pinned |
| Tracy profiler (GUI) | 0.12.2 | must match the client library (overlay port `tracy`, table above): the capture protocol changes between Tracy releases. Built with `GRIM_TRACY=ON` (`linux-profile`) | pinned by the client version |
