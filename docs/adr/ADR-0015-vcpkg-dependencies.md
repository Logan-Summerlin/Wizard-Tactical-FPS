# ADR-0015: Third-party dependencies through vcpkg instead of vendoring

| | |
|---|---|
| **Status** | Accepted |
| **Date** | 2026-12-15 |
| **Deciders** | Technical director (requested the change), tools engineer |
| **Supersedes** | ADR-0012, the "all dependencies vendored" part of **Build** and the vcpkg row of *Alternatives considered* (the rest of ADR-0012 stands) |
| **Related** | [ADR-0012](ADR-0012-build-ci-testing.md); ADR-0003 (SDL3), ADR-0004 (sokol), ADR-0014 (quality gates); [third_party/VERSIONS.md](../../third_party/VERSIONS.md); [BUILDING.md](../../BUILDING.md) |

## Context

ADR-0012 vendored every dependency into `third_party/` so that builds needed no
package manager and no network. By the end of Phase 0 that tree held
**915,566 of the repository's 1,180,365 lines (78 %)**: SDL3 alone was 661,814
lines, miniaudio 97,002, Tracy 48,783, sokol 31,621 and stb 22,183. That code is
not ours to review, format, lint or patch (ADR-0012, ADR-0014). Yet it dominated
clones, diffs of version bumps, code search and every tool that walks the tree.
ADR-0012 rejected vcpkg because of "network access and version drift at build
time". Both concerns can be met: every version stays pinned exactly, and
vcpkg's binary cache serves built packages without recompiling them.

Facts checked before the switch (2026-12-15):

* Every vendored file except SDL3's `SDL_revision.h` is byte-identical to
  upstream at the pinned version. The vendored SDL3 came from SDL's release
  tarball, which bakes the revision string `release-3.2.26-0-gbadbf8da4` into
  that header. So nothing was locally patched.
* The vcpkg registry has the exact vendored versions of ENet 1.3.18, LZ4
  1.10.0, xxHash 0.8.3, meshoptimizer 0.24, doctest 2.4.12, cgltf 1.15 and
  miniaudio 0.11.26. It does not have Tracy 0.12.2, our sokol or stb commits, or
  rgbcx at all. Its SDL3 port builds every subsystem and a dbus port, unlike
  the ADR-0003 configuration.

## Decision

We will get all third-party libraries from **vcpkg in manifest mode**, pinned
exactly, and remove the vendored sources from the repository.

* **Manifest.** `vcpkg.json` lists the dependencies, with manifest features
  `client` (SDL3, sokol, miniaudio), `tools` (cgltf, meshoptimizer, rgbcx),
  `tests` (doctest) and `tracy` (Tracy). `cmake/GrimVcpkg.cmake` selects them
  from `GRIM_BUILD_CLIENT`, `GRIM_BUILD_TOOLS`, `GRIM_BUILD_TESTS` and
  `GRIM_TRACY`, so `linux-server` never builds SDL3.
* **Pins.** `builtin-baseline` pins the registry commit. An `overrides` entry
  pins the exact version of **every** registry port we use, so a baseline bump
  never upgrades a library silently.
* **Overlay ports** in `third_party/vcpkg/ports/` cover what the registry
  cannot provide:
  * `sdl3`: the 3.2.26 release with the ADR-0003 subsystem selection, and
    `SDL_REVISION` set to the release's revision string;
  * `sokol`, `stb`: our commits;
  * `tracy`: 0.12.2, matching the Tracy GUI;
  * `rgbcx`: from bc7enc_rdo, with a small CMakeLists.txt.

  Each overlay pins a commit or tag and the SHA512 of its archive.
* **Triplets.** Third-party code keeps the instrumentation of the build, as the
  in-tree build did. The overlay triplets in `third_party/vcpkg/triplets/` are
  chosen automatically from the build options:

  | Triplet | Build options | Third-party flags |
  |---|---|---|
  | `x64-linux-grim` | default | `-march=x86-64-v2` |
  | `x64-linux-grim-asan` | `GRIM_SANITIZE=address,undefined` | GCC, ASan + UBSan |
  | `x64-linux-grim-tsan` | `GRIM_SANITIZE=thread` | Clang 18, TSan |
  | `x64-linux-grim-fuzz` | `GRIM_FUZZ` | Clang 18, libFuzzer + ASan + UBSan; ENet's UB checks off, as before |
  | `x64-linux-grim-profile` | `GRIM_FRAME_POINTERS` | frame pointers |
  | `x64-windows-static-md` (built in) | Windows | static libraries, dynamic CRT |

  All Linux triplets link libraries statically.
* **Targets.** `third_party/CMakeLists.txt` keeps the `tp_*` / `grim_sdl3`
  targets. Compiled libraries are linked as imported vcpkg targets. Header-only
  libraries (stb, cgltf, miniaudio, sokol) are still compiled from our
  `grim_*_impl.c` units with `grim_third_party_flags()`, so their defines
  (`SOKOL_DEBUG`, the backend) and instrumentation are unchanged. Engine, tool
  and test CMake files do not change.
* **Getting vcpkg.** `python3 tools/fetch_tools.py --only vcpkg` clones
  microsoft/vcpkg into `tools/bin/vcpkg` (gitignored), checks out the
  `builtin-baseline` commit and bootstraps the tool. It needs full history,
  because overrides read older port versions. `cmake/GrimVcpkg.cmake` uses
  that clone, otherwise `$VCPKG_ROOT`, otherwise it stops with instructions.
  `-DGRIM_VCPKG=OFF` finds every dependency with `find_package` /
  `find_path` on `CMAKE_PREFIX_PATH` instead, with no version guarantees.
* **CI.** Every job that configures CMake runs `.github/actions/setup-vcpkg`,
  which fetches the pinned vcpkg and restores a per-job vcpkg binary cache
  (`VCPKG_DEFAULT_BINARY_CACHE`). The cache is keyed on the manifest, the
  overlays and the triplets.
* **QA tools.**
  * `check_arch.py` maps vcpkg include paths to their owning targets
    (`cmake.third_party_headers` in `arch_rules.json`), because the headers
    are no longer in the tree.
  * `mingw_check.py` takes its headers from a vcpkg install directory.
  * `check_suppressions.py` treats `third_party/vcpkg/` as first-party and
    skips `tools/bin/`.
  * The ENet UBSan suppression matches vcpkg's build path.

## Consequences

### Positive

* The repository shrinks by about 915,000 lines; first-party code is now most
  of the tree. Clones, search and every tree-walking tool get faster.
* A version bump is a one-line change (an override, or an overlay's REF and
  SHA512) instead of a tree replacement. `third_party/VERSIONS.md` and
  `vcpkg.json` stay the single place to read the pins.
* Instrumentation, configuration and versions of the third-party code are as
  before: the same sources, the same SDL3 subsystems, the same sanitizer and
  fuzzer flags.

### Negative

* **Network on first configure.** A fresh machine needs GitHub, for vcpkg
  itself and for the source archives, unless the binary cache has the
  packages. Mitigations:
  * the binary cache (local by default, restored by `actions/cache` in CI);
  * vcpkg's asset caching (`X_VCPKG_ASSET_SOURCES`) for a mirror if GitHub
    access is a problem;
  * `GRIM_VCPKG=OFF` for packagers.
* **First configure time.** The first configure of a triplet builds the
  libraries: about 1.3 minutes on 4 cores for `x64-linux-grim`, longer for
  the sanitizer triplets. After that, a new build directory restores them from
  the binary cache in seconds.
* **Overlay maintenance.** We maintain five overlay ports and five triplets.
  An overlay pins a SHA512, so an upstream archive that changes fails loudly
  instead of drifting.
* **Wider ENet fuzz exception.** The fuzz exception for ENet's UB idioms now
  covers the whole ENet library instead of `protocol.c` alone: triplets set
  flags per port, not per file.
* **Pinned compilers in sanitizer triplets.** These triplets name their
  compiler (GCC for ASan, Clang 18 for TSan and fuzzing), so that one sanitizer
  runtime is linked. `third_party/CMakeLists.txt` refuses a mismatching
  first-party compiler; `GRIM_VCPKG_TRIPLET` selects a triplet of your own.

## Alternatives considered

| Option | Why not |
|---|---|
| Keep vendoring (ADR-0012) | 78 % of the repository was code we neither own nor change. |
| Registry ports at their current versions | SDL3 3.4, Tracy 0.15, meshoptimizer 1.3 and others: upgrades with behaviour changes (render goldens, the Tracy GUI protocol, fuzz corpora), which would be mixed into a build-system change. Upgrades go one library per commit, with tests (ADR-0012). |
| The registry SDL3 port with per-port triplet options | It still builds a dbus port and turns on IBus; the overlay keeps the ADR-0003 configuration and builds nothing extra. |
| Git submodules | They keep the sources one step away, but every clone still downloads them, and every library still needs its own CMake glue and instrumentation handling. |
| Conan | Second toolchain language (Python recipes) and no advantage for 12 small C/C++ libraries that vcpkg already packages. |
| vcpkg as a git registry instead of the builtin one | The same pins, but the whole registry is fetched into vcpkg's cache on every machine anyway; a checked-out clone in `tools/bin/vcpkg` is simpler to inspect and to cache. |

## Phase 0 evidence and validation

* Every vendored file was compared with its upstream source at the pinned
  version (see Context). The archive hashes of all eight registry ports were
  reproduced locally (`git archive | gzip -n`), which also validates the
  method used to compute the overlay SHA512s.
* SDL3: the overlay build's CMake cache matches the vendored build's in all
  271 compared feature and option variables (X11, Wayland, dbus, udev,
  HIDAPI, ...).
* `linux-gcc`, `linux-clang`, `linux-asan`, `linux-server`, `linux-profile`,
  `linux-tsan` and `linux-fuzz` build with 0 warnings and pass their tests.
  The MinGW syntax check passes with the vcpkg headers (187 compiles).
  `check_arch` checks the same 138 third-party includes as before.
* Windows (`windows-msvc`, triplet `x64-windows-static-md`) is validated by the
  CI job; it could not be run on the Linux development VM.

## Revisit triggers

* A dependency we need is not packageable as a vcpkg port, or needs patches we
  would have to maintain.
* CI configure time with a warm binary cache exceeds 2 minutes for a preset.
* vcpkg changes its manifest, versioning or binary-cache model incompatibly.

## References

* vcpkg manifest mode, versioning (`builtin-baseline`, `overrides`), overlay
  ports and triplets, binary caching: https://learn.microsoft.com/vcpkg/
* [third_party/VERSIONS.md](../../third_party/VERSIONS.md),
  [third_party/LICENSES.md](../../third_party/LICENSES.md),
  [BUILDING.md](../../BUILDING.md), `cmake/GrimVcpkg.cmake`.
