# Third-party licenses

Every runtime dependency is permissively licensed; GPL and LGPL code is never
linked into Grimoire binaries (PROJECT_PLAN §22). Full license texts are in
each library's directory and are reproduced in the in-game credits.

| Library | License | File | Linked into |
|---|---|---|---|
| SDL3 | zlib | `SDL3/LICENSE.txt` | client |
| sokol_gfx / sokol_log | zlib | `sokol/LICENSE` | client |
| miniaudio | public domain or MIT-0 | `miniaudio/LICENSE` | client |
| stb_* | public domain or MIT | `stb/LICENSE` | client, tools |
| cgltf | MIT | `cgltf/LICENSE` | modelc |
| meshoptimizer | MIT | `meshoptimizer/LICENSE.md` | modelc |
| LZ4 | BSD-2-Clause | `lz4/LICENSE` | all |
| xxHash | BSD-2-Clause | `xxhash/LICENSE` | all |
| ENet | MIT | `enet/LICENSE` | client, server (prototype transport) |
| doctest | MIT | `doctest/LICENSE.txt` | tests |
| Tracy | BSD-3-Clause | `tracy/LICENSE` | dev builds with `GRIM_TRACY=ON` |
| rgbcx (bc7enc_rdo) | MIT or public domain | `rgbcx/LICENSE` | texc |
| Press Start 2P font | SIL OFL 1.1 | `content/fonts/PressStart2P-OFL.txt` | content |
| Share Tech Mono font | SIL OFL 1.1 | `content/fonts/ShareTechMono-OFL.txt` | content |

Separate programs, never linked: **ericw-tools** (GPL-3, Phase 1 map compiler
bridge, run as child processes by `grimc`), **TrenchBroom** (GPL-3, editor),
**sokol-shdc** (zlib, build-time shader compiler).
