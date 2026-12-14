# Vendored dependency versions

All dependencies are vendored so builds need no package manager or network
access (PROJECT_PLAN §4.6, ADR-0012). Update by replacing the directory
contents and this table in one commit.

| Library | Version / commit | Source | Trimmed? |
|---|---|---|---|
| SDL3 | 3.2.26 | https://github.com/libsdl-org/SDL/releases/tag/release-3.2.26 | `test/`, `examples/`, IDE projects and docs removed |
| sokol (sokol_gfx.h, sokol_log.h) | `6658226af31cb10cc5857b188a10925a30409350` | https://github.com/floooh/sokol | headers only |
| sokol-shdc | latest `sokol-tools-bin` | https://github.com/floooh/sokol-tools-bin | **not vendored**: fetched by `tools/fetch_tools.py`; generated shader headers are committed |
| miniaudio | 0.11.26 | https://github.com/mackron/miniaudio | header only |
| stb (image, image_write, truetype, rect_pack, vorbis, dxt) | `21866938dc8288aec83f31bb02e655a0d3847cd7` | https://github.com/nothings/stb | selected headers |
| cgltf | 1.15 | https://github.com/jkuhlmann/cgltf | reader only |
| meshoptimizer | 0.24 (`7b2d4f4c`) | https://github.com/zeux/meshoptimizer | `src/` only |
| LZ4 | 1.10.0 | https://github.com/lz4/lz4 | `lz4.c/h`, `lz4hc.c/h` |
| xxHash | 0.8.3 | https://github.com/Cyan4973/xxHash | `xxhash.c/h` |
| ENet | 1.3.18 | https://github.com/lsalzman/enet | sources + include |
| doctest | 2.4.12 | https://github.com/doctest/doctest | single header |
| Tracy (client) | 0.12.2 | https://github.com/wolfpld/tracy | `public/` only |
| rgbcx (bc7enc_rdo) | `b9438627eef73a1157e84201b6fa6eb2ffd6d9f0` | https://github.com/richgel999/bc7enc_rdo | `rgbcx.*` only |

Deferred to later phases (PROJECT_PLAN §4.4): GameNetworkingSockets (Phase 2),
Opus (Phase 4), Recast/Detour (Phase 3), Embree (Phase 3, native `grimc`
lightmapper), zstd (Phase 5 patches), Dear ImGui (Spell Workbench), Clay (menus).

External programs (never linked, GPL): ericw-tools v0.18.1 (Phase 1 map
compile bridge), TrenchBroom (level editor). Both are fetched or installed
separately.
