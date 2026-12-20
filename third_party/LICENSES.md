# Third-party licenses

Every runtime dependency is permissively licensed; GPL and LGPL code is never
linked into Grimoire binaries (PROJECT_PLAN §22). The libraries come from vcpkg
(ADR-0015); each package installs its full license text as
`<build>/vcpkg_installed/<triplet>/share/<port>/copyright`, which is what the
in-game credits reproduce. Optional vcpkg features that would add other
licenses (for example LZ4's GPL `tools` feature, the `lz4` command-line
program) are never enabled.

| Library | License | vcpkg port (`share/<port>/copyright`) | Linked into |
|---|---|---|---|
| GameNetworkingSockets | BSD-3-Clause | `gamenetworkingsockets` | client and server |
| OpenSSL, Abseil | Apache-2.0 | `openssl`, `abseil` | client and server |
| Protobuf, utf8-range | BSD-3-Clause, MIT | `protobuf`, `utf8-range` | client and server |
| SDL3 | zlib | `sdl3` (overlay) | client |
| sokol_gfx / sokol_log | zlib | `sokol` (overlay) | client |
| miniaudio | public domain or MIT-0 | `miniaudio` | client |
| stb_* | public domain or MIT | `stb` (overlay) | client, tools |
| cgltf | MIT | `cgltf` | modelc |
| meshoptimizer | MIT | `meshoptimizer` | modelc |
| LZ4 | BSD-2-Clause | `lz4` | all |
| xxHash | BSD-2-Clause | `xxhash` | all |
| Recast & Detour | Zlib | `recastnavigation` | client, server (Detour: navmesh queries), grimc (Recast: the bake) |
| ENet | MIT | `enet` | client, server (prototype transport) |
| doctest | MIT | `doctest` | tests |
| Tracy | BSD-3-Clause | `tracy` (overlay) | dev builds with `GRIM_TRACY=ON` |
| rgbcx (bc7enc_rdo) | MIT or public domain | `rgbcx` (overlay) | texc |
| Press Start 2P font | SIL OFL 1.1 | `content/fonts/PressStart2P-OFL.txt` | content |
| Share Tech Mono font | SIL OFL 1.1 | `content/fonts/ShareTechMono-OFL.txt` | content |

Separate programs, never linked: **ericw-tools** (GPL-3, Phase 1 map compiler
bridge, run as child processes by `grimc`), **TrenchBroom** (GPL-3, editor),
**sokol-shdc** (zlib, build-time shader compiler), **vcpkg** (MIT, package
manager, `tools/bin/vcpkg`).
