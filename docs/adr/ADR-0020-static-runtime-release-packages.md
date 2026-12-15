# ADR-0020: Link the C and C++ runtimes statically into release packages

| | |
|---|---|
| **Status** | Proposed |
| **Date** | 2026-12-15 |
| **Deciders** | Technical director, tools engineer, QA lead |
| **Supersedes** | — |
| **Related** | [MVP_PLAN §7.1–7.4](../MVP_PLAN.md#7-the-downloadable-playtest-build) (the playtest build, "M1 picks one and records why"); [packaging.md](../design/packaging.md); [ADR-0015](ADR-0015-vcpkg-dependencies.md) (vcpkg triplets); [ADR-0019](ADR-0019-offline-mvp.md) (the offline MVP and its download) |

## Context

The MVP's playtest build must start by double-click on a clean Windows 10 or
11 machine and on a stock Ubuntu 22.04, with "no installer, no administrator
rights, no other downloads (no Visual C++ redistributable, no runtime)"
(MVP_PLAN §1.1). Two runtimes stand in the way:

* **Windows:** the default MSVC build (`/MD`, triplet `x64-windows-static-md`)
  imports `vcruntime140.dll`, `vcruntime140_1.dll` and `msvcp140.dll`, which a
  clean Windows does not have. The Universal CRT is part of Windows 10, so it
  is not a problem by itself.
* **Linux:** the release build is made on Ubuntu 22.04 (glibc 2.35, the
  oldest supported system), but the project needs GCC 13 (quality.md), whose
  `libstdc++.so.6` is newer than the GCC 12 one that Ubuntu 22.04 ships. A
  dynamically linked binary would fail there with `GLIBCXX_3.4.32 not found`.

Every third-party library is already a static library (all vcpkg triplets use
`VCPKG_LIBRARY_LINKAGE static`), and the engine has no DLLs or shared objects
of its own, so the runtime is the only thing a package would still need from
the machine.

MVP_PLAN §7.3 offers two ways for Windows: app-local deployment of the MSVC
runtime DLLs next to the executable, or a static runtime.

## Decision

1. A CMake option **`GRIM_STATIC_RUNTIME`** (default `OFF`) links the runtime
   into every executable:
   * MSVC: `CMAKE_MSVC_RUNTIME_LIBRARY` = `MultiThreaded` (`/MT`;
     `MultiThreadedDebug` in Debug) and the built-in vcpkg triplet
     **`x64-windows-static`** (static libraries with the static CRT), chosen
     in `cmake/GrimVcpkg.cmake`.
   * GCC and Clang: `-static-libstdc++ -static-libgcc`. glibc stays shared
     (it cannot be linked statically in a useful way); building on Ubuntu
     22.04 sets the glibc floor at 2.35.
2. The release presets turn it on: `linux-release` and the new
   `windows-release` (which also links the client for the Windows GUI
   subsystem, `SPELLSTRIKE_GUI_SUBSYSTEM`). Development and CI presets keep
   the shared runtime (`/MD`, `x64-windows-static-md`).
3. The release workflow checks the result: `dumpbin /dependents` of both
   Windows executables must name no `vcruntime`, `msvcp`, `ucrtbase` or
   `api-ms-win-crt` DLL, and the Linux package is smoke-tested on an Ubuntu
   22.04 runner that has no build dependencies installed.

## Consequences

### Positive

* One executable per program and nothing to copy: `tools/package.py` does
  not need to find the Visual Studio redistributable folder on the build
  machine, and a player cannot end up with a missing or mismatched DLL.
* The same option solves the Linux `libstdc++` problem, so both platforms
  follow one rule.
* No redistributable licence terms to follow for the MSVC DLLs.

### Negative

* The Windows release build uses its own triplet, so its third-party
  libraries are built once more (about the cost of SDL3) and cached
  separately (`setup-vcpkg` key `windows-release`).
* The release build differs from the CI `windows-msvc` build in the runtime
  library. A bug that only shows with `/MT` would be found by the package
  smoke test, not by the unit tests. Mitigation: the release workflow builds
  with `/WX` and the no-warnings check, and smoke-tests the packaged
  executables.
* Executables are larger (about 0.5–1 MB each). A runtime security fix
  reaches players only with a new build; playtest builds are short-lived.

## Alternatives considered

| Option | Why not |
|---|---|
| App-local MSVC runtime DLLs next to `SPELLSTRIKE.exe` | Packaging must locate `Microsoft.VC143.CRT` in the build machine's Visual Studio and copy the right set (vcruntime140, vcruntime140_1, msvcp140 and any the STL pulls in); a missed DLL shows only on a clean machine. Static linking removes the step and its failure mode |
| Ship the Visual C++ redistributable installer | Needs administrator rights and an extra step, which MVP_PLAN §1.1 rules out |
| Build the Linux package with the system GCC 11 of Ubuntu 22.04 | The project requires GCC 13 (C++20 features, quality.md); GCC 11 is not a supported compiler |
| Build the Linux package on Ubuntu 24.04 | Raises the glibc floor to 2.39 and loses Ubuntu 22.04, a target of MVP_PLAN §7.1 |
| AppImage or Flatpak for Linux | A new tool and format before any need; a tarball with one executable already runs |

## Phase 0 evidence and validation

* Verified on the development container (Ubuntu 24.04, GCC 13):
  `linux-release` with `GRIM_STATIC_RUNTIME=ON` builds with 0 warnings;
  `ldd spellstrike` lists only `libOpenGL.so.0`, `libGLdispatch.so.0`,
  `libm`, `libc` and the loader; the packaged client and server pass
  `tools/ci/package_smoke.py`.
* Not verifiable here, verified by the release workflow: the MSVC
  `windows-release` build, its `dumpbin` check and the Windows smoke test;
  the Linux build on Ubuntu 22.04 with GCC 13.
* M1 exit (MVP_PLAN §6): the tagged build runs by double-click on clean
  Windows 10 and 11 machines and on Ubuntu 22.04 and 24.04.

## Revisit triggers

* The engine gains a DLL or shared-object plug-in boundary (each module would
  get its own CRT heap under `/MT`).
* A library we need is only available as a DLL.
* Store distribution (Phase 5) brings an installer or a platform runtime
  that provides the MSVC runtime anyway.
* The Linux floor moves past Ubuntu 22.04, or a clean 22.04 machine fails to
  start the package for a library outside libc, libm and libglvnd.

## References

* [MVP_PLAN §7](../MVP_PLAN.md#7-the-downloadable-playtest-build)
* [docs/design/packaging.md](../design/packaging.md)
* Microsoft Learn: "/MD, /MT, /LD (Use Run-Time Library)" and "Deployment in
  Visual C++" (central, app-local and static deployment).
* GCC manual: `-static-libstdc++`, `-static-libgcc`.
