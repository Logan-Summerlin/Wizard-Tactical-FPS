# Third-party versions

Libraries come from vcpkg and are pinned exactly: `vcpkg.json` names the registry commit (`builtin-baseline`) and a
version for every registry port, `vcpkg/ports/` holds our own ports with commit and checksum, `vcpkg/triplets/` says how
they are compiled.

**Updating a library:** one library per commit. Change its override, or REF and SHA512 of our port, then this table, and
run what it touches: render tests for sokol and SDL3, fuzz tests for stb and cgltf, replays for LZ4 and xxHash.

| Library | Version | Port |
|---|---|---|
| SDL3 | 3.2.26 | ours: without the GPU, render, camera, audio and dialog parts |
| sokol (gfx, log) | `6658226a` | ours: the registry's is too old |
| miniaudio | 0.11.26 | registry |
| stb | `21866938` | ours |
| cgltf | 1.15 | registry |
| meshoptimizer | 0.24 | registry |
| LZ4 | 1.10.0 | registry, library only (the program is GPL) |
| xxHash | 0.8.3 | registry |
| Recast and Detour | 1.6.0 | registry |
| GameNetworkingSockets | 1.6.1 | ours: without ICE, and with static protobuf on Windows |
| ENet | 1.3.18 | registry |
| doctest | 2.4.12 | registry |
| Tracy client | 0.12.2 | ours: the registry skips 0.12. The profiler program must have the same version |
| rgbcx (bc7enc_rdo) | `b9438627` | ours |

## Programs

| Program | Version | Set in |
|---|---|---|
| CMake | ≥ 3.24 | `CMakeLists.txt`, `CMakePresets.json` |
| GCC, Clang, MSVC | 13, 18, Visual Studio 2022 | `CMakePresets.json` |
| clang-format, clang-tidy, llvm-cov | 18; other versions give other results | `tools/dev.py`, `tools/ci/coverage.py` |
| Python | ≥ 3.10; numpy and Pillow for content and render tools | |
| vcpkg | `4c3c2713` | `builtin-baseline` in `vcpkg.json` |
| ericw-tools | v0.18.1; the map compiler depends on its behaviour | `tools/fetch_tools.py` |
| sokol-shdc | `4f5b2796` of sokol-tools-bin | `tools/fetch_tools.py` |
| Mesa llvmpipe | 25.2.8, for the render references | `tests/golden/render/llvmpipe/profile.json` |
