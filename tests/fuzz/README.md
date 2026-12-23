# Fuzz targets (tests/fuzz)

Coverage-guided fuzzing of every parser and loader that reads untrusted bytes in
the engine, the game protocol and the content tools (QA principles section 5).

| Target | What it feeds | Code under test |
|---|---|---|
| `gdf` | GDF text | `engine/core/gdf` (+ every accessor, invariants on the tree) |
| `cmd` | command text + in-memory cfg files | `engine/core/cmd`: command buffer, tokenizer, aliases, `exec`, `wait`, `vstr`, cvar commands |
| `console` | scrollback text + line-editor operations | `engine/core/console` (`ConsoleBuffer`, `ConsoleInput`, tab completion) |
| `cmdline` | argv strings | `engine/core/cmdline` (+ round trip of `+command` text through `CmdArgs`) |
| `cvar` | cvar operations | `engine/core/cvar`: value parsing, ranges, flags/sources, user cvars, `cvar_write_archive` |
| `bitstream` | stream bytes + read operations | `engine/core/bitstream`: `BitReader`, `ByteReader`, `BitWriter` round trip |
| `string_util` | text pairs | `engine/core/string_util` parsers, comparisons, `Tokenizer`, `normalize_path` |
| `project` | `game.gdf` text | `engine/core/project`: manifest parser and validators (invariants on every accepted manifest), host check |
| `entity_schema` | schema text + optional `%%ENTITIES%%` entity lump | `engine/core/entity_schema`: schema parser (table and inheritance invariants), `entity_schema_validate` (counts match, deterministic) |
| `gpk` | .gpk image | `engine/fs/gpk_reader` (`open_memory`, lookup, LZ4 reads); optional hash fix-up |
| `gbsp` | .gbsp image | `engine/bsp/bsp_map` + queries (leaf, PVS, light grid), `entity_list`, `engine/collision` build + traces |
| `entities` | entity lump text | `engine/bsp/entity_list` |
| `gmdl` | flags byte + .gmdl image | `engine/anim/model` + the animation runtime (`engine/anim/anim`) |
| `net` | address text + packet/event operations | `engine/net/connection` (handshake, framing, acks) and `NetAddress::parse` |
| `netproto` | game payload, or a message description to encode + mutate | `game/shared/net_protocol`: begin, move (cmd packets), config strings, gamestate decoders; encode/decode round trips |
| `snapshot` | base description + snapshot, or an encoder input to encode + mutate | `game/shared/net_snapshot`: header/snapshot decoders against fuzzed base frames/baselines; `net_write_snapshot` -> `net_read_snapshot` reproduces the reported frame |
| `usercmd` | UserCmds + angles + delta bit stream | `game/shared/usercmd` (sanitize, set_angles, equality, hash), demo `usercmd_serialize`, UserCmd netfield deltas |
| `demo` | .gdem file (optional body-hash fix-up), or ops to write | `game/shared/demo`: `DemoReader` on hostile files, `DemoWriter` -> `DemoReader` round trips, truncation, rewrite |
| `itemdefs` | items.gdf text | `game/shared/items` and `spell_defs`: `ItemTable::load_gdf`, `SpellTable::load_gdf` with the MVP M2/M3 keys (draw, zoom, spread_zoomed, economy, objective slot); table invariants, deterministic reloads |
| `archetypedefs` | archetypes.gdf text | `game/shared/archetypes`: `ArchetypeTable::load_gdf` (archetypes, signatures, passives; MVP M8); table invariants, deterministic reloads |
| `sunder_hud` | the `kCsModeState` string, or bytes for a `SunderState`; the `kCsBuyMenu` and `kCsItems` strings, or bytes for a `BuyMenu` | `game/shared/sunder`: `sunder_hud_decode` on hostile config strings (ranges, Seal progress), encode -> decode round trips; `game/shared/buy_menu`: `buy_menu_decode` (limits, names resolved through `kCsItems`), write -> decode round trips |
| `gtex` (client) | .gtex image | `engine/render/texture_codec`: `gtex_parse`, BC decoding, mip generation |
| `image` (client) | PNG/TGA/BMP/... | `image_decode_rgba8` (our wrapper around stb_image) |
| `sound` (client) | WAV/FLAC/MP3/Ogg | `engine/audio` `sound_load_memory` (miniaudio decoders behind our validation) |
| `grimc_map` (tool) | .map text | `tools/grimc` map parser, writer round trip, `translate_for_ericw`, `build_collision` |
| `grimc_bsp2` (tool) | flags + .map text + BSP2 | `tools/grimc` BSP2 reader and `convert_bsp`; the output must load in `BspMap` |
| `modelc_gqc` (tool) | .gqc text | `tools/modelc` `.gqc` parser |
| `texc_info` (tool) | .gtex | `texc --info --png` (texc's own .gtex reader and BC decoders) |

Not fuzzed: third-party decoders on their own (stb_image, cgltf, miniaudio, lz4,
ENet) except through our wrappers above; `texture_load` (needs a GPU);
`sound_defs_load`/`material_defs`/`fx_defs` and the game client's own
definition loaders (`held.gdf`, `voices.gdf`, `maps.gdf`, the sounds of
`surfaces.gdf`; game/client is outside the fuzz layering) (GDF semantics: the
GDF parser is fuzzed, the definition loaders read local game data through the
VFS, and their unit tests feed them malformed text).

## Layout

```text
tests/fuzz/<name>_fuzz.cpp       one target: LLVMFuzzerInitialize + LLVMFuzzerTestOneInput
tests/fuzz/fuzz_common.h         input reader, log silencing
tests/fuzz/game_fuzz_common.h    game targets: netfield invariants, field edits, random states, seed writer
tests/fuzz/fuzz_main.cpp         portable replay driver (builds without libFuzzer)
tests/fuzz/corpus/<name>/        seed_* (make_seeds.py) + minimised corpus (fuzz.py --merge)
tests/fuzz/regressions/<name>/   every crasher found so far, minimised (never deleted)
tests/fuzz/dict/<name>.dict      libFuzzer dictionary
tests/fuzz/make_seeds.py         regenerates the seed_* files (needs a build with the tools; the
                                 game targets' own binaries write theirs: GRIM_FUZZ_WRITE_SEEDS=<dir>)
```

`CMakeLists.txt` builds `grim_fuzz_<name>` in **every** configuration and
registers a ctest `fuzz_replay_<name>` that runs the corpus and the
regressions once (libFuzzer artifacts of a failing replay go to the build
tree, never into `tests/fuzz`). Without `GRIM_FUZZ` the target links `fuzz_main.cpp`, so
GCC, MSVC, ASan/UBSan, TSan and coverage builds all replay every past
crasher. With `GRIM_FUZZ=ON` (linux-fuzz preset) the target links libFuzzer
(`grim_fuzz_link`) and the ctest passes `-runs=0`. Client targets need
`GRIM_BUILD_CLIENT`, tool targets `GRIM_BUILD_TOOLS`.

## Commands

```sh
# Replay corpus + regressions (any build): ctest or fuzz.py
ctest --test-dir build/dev -R fuzz_replay
python3 tools/ci/fuzz.py --build build/dev --replay

# Fuzz (Clang 18 + libFuzzer + ASan/UBSan):
cmake --preset linux-fuzz          # vcpkg builds the third-party libraries with the fuzz triplet
cmake --build build/linux-fuzz --target grim_fuzz_gdf grim_fuzz_gbsp ...   # or the whole tree
python3 tools/ci/fuzz.py --build build/linux-fuzz --seconds 60 --jobs 2           # every target
python3 tools/ci/fuzz.py --build build/linux-fuzz --targets gbsp,gmdl --seconds 600

# One target by hand (what fuzz.py runs; scratch corpus first so the repo is never written):
cd tests/fuzz && ../../build/linux-fuzz/bin/grim_fuzz_gdf -max_total_time=60 -max_len=32768 \
    -dict=dict/gdf.dict -artifact_prefix=/tmp/gdf- /tmp/gdf-work corpus/gdf regressions/gdf

# Reproduce / debug one input (either driver; GRIM_FUZZ_VERBOSE=1 shows engine logs;
# libFuzzer writes a crashing input to ./crash-* unless -artifact_prefix says otherwise):
GRIM_FUZZ_VERBOSE=1 build/linux-fuzz/bin/grim_fuzz_gdf -artifact_prefix=build/linux-fuzz/fuzz/ path/to/crash-xyz
build/dev/bin/grim_fuzz_gdf -v tests/fuzz/regressions/gdf

# Merge the scratch corpus into a minimal set and write it to tests/fuzz/corpus (explicit):
python3 tools/ci/fuzz.py --build build/linux-fuzz --seconds 0 --merge --update-corpus --targets gdf

# Regenerate the seeds (deterministic for a given tool build; gbsp/grimc_bsp2 need ericw-tools):
python3 tests/fuzz/make_seeds.py --build build/dev
```

## When a fuzzer finds something

1. `fuzz.py` saves the input under `<build>/fuzz/crashes/<target>/` and prints
   the repro command and the first engine/tools stack frame.
2. Minimise: `grim_fuzz_<t> -minimize_crash=1 -max_total_time=60 -artifact_prefix=min/ crash-xyz`.
3. Fix the code (never the target: a target may only change when it is wrong
   about the API contract, and that change is reviewed like a test change).
4. Copy the minimised input to `tests/fuzz/regressions/<t>/<what_it_was>` and,
   where it reads better, add a unit test in the module's tests.
5. Third-party bugs: report upstream, guard in our wrapper if possible, and
   record the input in regressions only once the wrapper rejects it.

## Writing a target

* One file `tests/fuzz/<name>_fuzz.cpp` defining both `LLVMFuzzerInitialize`
  (call `grim_fuzz::init_logging()`) and `LLVMFuzzerTestOneInput`; add one
  `grim_add_fuzz_target(<name> DEPS ...)` line, a `MAX_LEN` entry in
  `tools/ci/fuzz.py`, seeds in `make_seeds.py` and optionally a dictionary.
* Deterministic, no state carried between inputs (reset registries: aliases,
  user cvars, sound cache ...), no filesystem access outside a private temp
  directory, < 10 ms for typical inputs.
* Check properties, not just "no crash": a broken invariant calls
  `std::abort()` so libFuzzer records the input.
* Expected rejections are return values (engine) or the tool's own exception
  type (`grimc::Error`, `modelc::Error`); anything else must escape.
