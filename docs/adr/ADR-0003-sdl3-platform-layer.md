# ADR-0003: SDL3 as the platform layer

| | |
|---|---|
| **Status** | Accepted |
| **Date** | 2026-12-14 |
| **Deciders** | Technical director, rendering engineer, gameplay engineer |
| **Supersedes** | — |
| **Related** | [PROJECT_PLAN §4.4, §5.2, §5.5](../PROJECT_PLAN.md#44-third-party-libraries); [architecture.md §1–2](../design/architecture.md#2-dependency-rules); ADR-0004, ADR-0009, ADR-0012 |

## Context

The client needs a window and a graphics context or device (an OpenGL 4.1 core
context, or a native window handle for Direct3D 11), raw mouse input with
sub-pixel precision for 0.022°/count sensitivity conversion, keyboard and
gamepad input (including Steam Deck controls), clipboard, user directories,
high-resolution timers and threads, on Windows 10/11, Linux (X11 and Wayland)
and SteamOS, with macOS later. The dedicated server needs none of this and
must not link it. Writing and maintaining native Win32, X11, Wayland and
Cocoa layers is a large, low-value cost for a small team.

## Decision

We will use **SDL3** at **3.2.26** (vendored in `third_party/SDL3` until
[ADR-0015](ADR-0015-vcpkg-dependencies.md); now the vcpkg overlay port
`third_party/vcpkg/ports/sdl3`), built as a **static** library, for the
client's platform layer:

* Only `engine/platform` includes SDL headers. It exposes the window, the
  GL context or D3D11 device handle (for ADR-0004), input events, raw relative
  mouse motion, gamepads, clipboard, user paths, threads and timers to the rest
  of the client through Grimoire types.
* SDL subsystems we do not use are **disabled** in the build: **SDL_GPU,
  SDL_RENDER, SDL_AUDIO and SDL_CAMERA** (rendering is sokol_gfx, ADR-0004;
  audio is miniaudio, ADR-0009). This keeps the binary small and avoids two
  competing implementations of the same thing.
* `engine/platform` is built only when `GRIM_BUILD_CLIENT=ON`. The dedicated
  server and tools never link SDL3 (`linux-server` preset).
* Releases always use the pinned SDL3 source (since ADR-0015 through vcpkg,
  whose binary cache replaces the former prebuilt `/opt/sdl3` of the `dev`
  preset and the `GRIM_USE_SYSTEM_SDL3` option; `-DGRIM_VCPKG=OFF` builds
  against an installed SDL3).

## Consequences

### Positive

* Mature, widely shipped, zlib-licensed; handles the hard platform details
  (raw input, HiDPI, Wayland, controller databases, Steam Deck).
* One code path for Windows, Linux and SteamOS, with macOS possible later.
* Static linking removes DLL version issues on players' machines.

### Negative

* A large dependency to keep up to date; updates change the overlay port's
  release and SHA512 and `third_party/VERSIONS.md` in one commit (ADR-0015;
  before that, they replaced the vendored tree, ADR-0012).
* SDL3 is newer than SDL2, so less community material exists; the
  `engine/platform` wrapper keeps the rest of the engine insulated from API
  changes.
* Static SDL adds a few MB to the client executable (inside the 40 MB code budget).

## Alternatives considered

| Option | Why not |
|---|---|
| SDL2 | In maintenance mode; SDL3 is where new platform work (Wayland, input, HiDPI) lands. |
| GLFW | Window, context and input only: weaker gamepad support, no haptics; we would add other libraries for the rest. |
| sokol_app | Minimal and pairs well with sokol_gfx, but less mature input, gamepad and platform coverage than SDL. |
| Native platform layers | Several thousand lines per platform to write and maintain, for no player-visible benefit. |

## Phase 0 evidence and validation

* SDL3 3.2.26 (`third_party/VERSIONS.md`, `third_party/LICENSES.md`) builds
  as a static library in the `linux-gcc` preset with the unused subsystems
  disabled (since ADR-0015 in the vcpkg overlay port, with the same options).
* The `linux-server` preset builds without SDL3, proving the dependency rule.
* Spike A exercises the window, GL context and raw mouse input on the lab
  rigs; input latency and raw-input correctness are re-checked on every gate
  with the feel panel (Spike B).

## Revisit triggers

* Measurable input-latency or raw-input problems on lab rigs that SDL cannot fix.
* A console port, where the platform layer would be replaced by the console SDK.
* SDL3 dropping support for a target platform we still ship on.

## References

* PROJECT_PLAN §4.4, §5.2 (module map), §5.9 (`m_yaw` 0.022).
* `engine/CMakeLists.txt` (client-only modules), `third_party/VERSIONS.md`,
  `third_party/vcpkg/ports/sdl3/portfile.cmake`.
