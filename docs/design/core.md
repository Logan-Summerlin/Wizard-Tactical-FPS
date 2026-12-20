# engine/core — API guide

`engine/core` (target `grim_core`) is the foundation every other module links:
types and assertions, memory, containers, math, hashing, logging, cvars,
commands, the console model, the GDF parser, bitstreams, RNG, time, jobs,
profiling and the command line. It depends only on the C++ standard library,
xxHash (private) and Tracy (optional, header-only unless `GRIM_TRACY=ON`).

Include headers by repository path: `#include "engine/core/log.h"`. Everything
lives in namespace `grim`. Runtime rules from
[architecture.md §4](architecture.md#4-code-conventions-adr-0001) apply: no
exceptions, no RTTI, no allocating `std` containers in per-frame code.

| Header | Contents |
|---|---|
| `types.h` | `u8..u64, i8..i64, f32, f64, usize, isize`; `GRIM_ASSERT/ASSERTF/VERIFY/UNREACHABLE`, `GRIM_ARRAY_COUNT`, `GRIM_UNUSED`, `GRIM_FORCEINLINE`, `GRIM_PRINTF_FMT`, `GRIM_PLATFORM_*`; `kTickRate`, `kTickSeconds(F)`, `kKiB`, `kMiB` |
| `result.h` | `ErrorCode`, `Error`, `make_error`, `Result<T>`, `Status`, `GRIM_TRY` |
| `log.h` | `log_info/warn/error/debug/trace/fatal`, sinks, log file |
| `memory.h` | `MemTag`, tracked heap, `Allocator`, `Arena`, `FrameArena`, `BlockArena`, `ScratchScope`, process arenas |
| `containers.h` | `Array`, `FixedArray`, `Pool`, `Handle`/`HandleMap`, `HashMap`, `RingBuffer`, `BitArray`, `FixedString`, `Span` |
| `string_util.h` | buffer-safe string helpers, strict parsers, `TextBuilder`, `Tokenizer` |
| `string_id.h` | `StringId`, `"name"_sid`, debug name registry |
| `hash.h` | xxHash64 (`hash_bytes`, `hash_string`, `Hasher64`), `normalize_path`, `hash_path`, `fnv1a64`, `Hash<T>` |
| `math.h` | `math_scalar.h`, `math_vec.h`, `math_mat.h`, `math_angles.h`, `math_geom.h` |
| `cvar.h` | `Cvar`, `CvarFlags`, `CvarSource`, `cvar_find/cvar_set/...` |
| `cmd.h` | `ConCommand`, `CmdArgs`, command buffer, aliases, completion |
| `console.h` | `ConsoleBuffer` (scrollback), `ConsoleInput` (line editor) |
| `gdf.h` | GDF parser: `gdf_parse`, `GdfDocument`, `GdfNode` |
| `bitstream.h` | `BitWriter/BitReader`, `ByteWriter/ByteReader`, `ArrayByteWriter` |
| `rng.h` | `SplitMix64`, `Pcg32`, `Rng`, `rng_stream` |
| `time.h` | `time_seconds/nanoseconds`, `sleep_ms/sleep_precise`, `Stopwatch`, `FixedTimestep` |
| `jobs.h` | `jobs_init/shutdown/submit/wait/parallel_for`, `JobCounter` |
| `profile.h` | `GRIM_PROFILE_*` (Tracy), `ProfileCounter` |
| `cmdline.h` | `cmdline_init/has/value/int/plus_commands` |
| `os.h` | `process_resident_bytes`, `os_debugger_present` (small OS shims) |

## 1. Errors, assertions and logging

* **Asserts** are on in every build unless `GRIM_DISABLE_ASSERTS` is defined
  (shipping). A failure logs `Assertion failed: expr (message) at file:line`
  and calls the handler (default: flush log, break into a debugger, abort).
  Tests install a recording handler with `grim::set_assert_handler`; if a
  handler returns, execution continues. `GRIM_VERIFY(x)` always evaluates `x`
  and yields it: `if (!GRIM_VERIFY(ptr)) return;`.
* **Recoverable errors** are values. `Result<T>` holds a `T` or an `Error`
  (`ErrorCode` + 160-char message); `Status` is `Result<void>`.
  ```cpp
  grim::Result<Mesh> load_mesh(const char* path) {
      if (!found) return grim::make_error(grim::ErrorCode::NotFound, "no mesh '%s'", path);
      return mesh;                       // implicit success
  }
  grim::Status save() { GRIM_TRY(write_header()); return {}; }  // {} or Status::success()
  ```
  `value()` on an error asserts. `error_with_context(e, "loading x")` prefixes
  a message.
* **Logging** style is free functions with printf formats:
  `log_trace / log_debug / log_info / log_warn / log_error / log_fatal`.
  `log_fatal` flushes and aborts. Messages are formatted into a 4 KiB stack
  buffer (truncated with `...`), never allocate, and are thread-safe. Debug
  output appears when `developer >= 1` (or `log_set_min_level(Debug)`), trace
  output when `developer >= 2`. Sinks: built-in stdout/stderr (ANSI colours on
  terminals), `log_open_file(path)`, and `log_add_sink(fn, user)` (max 16; the
  console buffer is one). Sinks must not log.

## 2. Memory

### Tags and budgets

Every heap byte is attributed to a `MemTag`. Budgets come from
[PROJECT_PLAN §3.3](../PROJECT_PLAN.md#33-memory-budget-client-minimum-spec);
categories the plan does not list were carved from its "driver and misc"
(96 MB) and headroom rows.

| Tag | Name | Budget | Notes |
|---|---|---:|---|
| `Core` | core | 28 MB | engine core 32 MB minus the console share |
| `Console` | console | 4 MB | scrollback, history, command buffers |
| `Map` | map | 48 MB | BSP, PVS, collision, light grid (level arena) |
| `RenderTextures` | render.textures | 64 MB | GPU estimate via `mem_track_external` |
| `RenderLightmaps` | render.lightmaps | 32 MB | GPU estimate |
| `RenderBuffers` | render.buffers | 32 MB | vertex/index/uniform buffers (not in plan table) |
| `Models` | models | 64 MB | meshes, skeletons, LODs |
| `Effects` | effects | 24 MB | sprite atlases, particle and decal pools |
| `AudioSfx` | audio.sfx | 48 MB | audio 64 MB split |
| `AudioStream` | audio.stream | 16 MB | music/ambience streaming, VoIP |
| `UI` | ui | 16 MB | UI and fonts |
| `Network` | network | 4 MB | network + demo 8 MB split |
| `Demo` | demo | 4 MB | |
| `Game` | game | 16 MB | GDF data, rules state (from headroom) |
| `Tools` | tools | unbounded | offline tools |
| `Temp` | temp | unbounded | transient load buffers; must drain to ~0 |

Tagged budgets total 400 MB, leaving the 640 MB ceiling's remainder for the
executable, driver allocations and headroom. Override with `mem_set_budget` or
`MemoryConfig::budgets` (the dedicated server uses much smaller numbers).
Crossing a budget logs one warning per crossing; with `mem_assert_budgets 1`
it also asserts. `mem_report` (console command) prints the table plus the
process resident size.

### Heap, allocators, arenas

* `mem_alloc(size, align, tag)` / `mem_free` / `mem_realloc`; minimum
  alignment 16; a 16-byte header records size and tag. `mem_new<T>(tag, ...)`
  / `mem_delete`. GPU estimates: `mem_track_external(tag, ±bytes)`.
* `Allocator` (`alloc(size, align)`, `free(p)`) is the seam containers use;
  `heap_allocator(tag)` returns the tagged-heap allocator.
* `Arena`: one fixed block, bump allocation, `mark()`/`reset_to()`,
  `alloc<T>(n)`, `make<T>(args...)`. Exhaustion returns `nullptr` and logs
  once. Destructors are never run. Debug builds poison released memory (0xCD).
* `FrameArena`: double-buffered; memory from frame N survives frame N+1.
* `BlockArena`: growable chain of blocks for loaders of unknown size.
* `ScratchScope`: RAII mark/reset of the calling thread's scratch arena
  (1 MiB default, created on first use, `Temp` tag).
* `memory_init(MemoryConfig)` creates `permanent_arena()` (4 MiB, Core),
  `level_arena()` (32 MiB, Map) and `frame_arena()` (2 x 2 MiB). The heap
  works without it. Arena capacity counts fully against its tag.

### Zero steady-state allocation

After a map loads, call `mem_set_steady_state(true)`. Every `mem_alloc` then
logs a warning with its tag (asserts with `mem_strict 1`).
`mem_begin_frame()` (once per frame) resets `mem_frame_alloc_count()` and
flips the frame arena. Only allocations through `mem_alloc` (and therefore
all engine containers) are counted; `operator new` is not hooked.

## 3. Containers

All are move-aware, support non-trivial element types and never throw.
Bounds are checked with `GRIM_ASSERT`.

* `Array<T>`: growable, `Array<T> a(MemTag::Map)` or `Array<T> a(allocator)`;
  default `heap_allocator(MemTag::Core)`. **Move-only**: copy with
  `copy_from()`. `reserve/resize/push_back/emplace_back/insert/erase/
  erase_swap/append/clear/reset/span()`. Out of memory is fatal.
* `FixedArray<T, N>`: inline storage, `push_back` returns `false` and
  `emplace_back` returns `nullptr` when full (hard caps are explicit).
* `Pool<T>`: `init(capacity, tag)`, `alloc(args...) -> T*` (nullptr when
  full), `free(T*)`, `index_of`, `at(i)`, `for_each(fn)` over live objects.
* `Handle {index, generation}` (generation 0 = invalid) and `HandleMap<T>`:
  `add/emplace -> Handle`, `get/valid/remove`, FIFO slot reuse, generations
  wrap within 21 bits so handles with index < 2048 pack losslessly into 32 bits
  via `pack_handle32` / `unpack_handle32` (EntityHandle layout index:11,
  generation:21).
* `HashMap<K, V, H = Hash<K>>`: open addressing, linear probing,
  power-of-two capacity, tombstones, max load 3/4. `find -> V*`,
  `insert` (no overwrite, returns bool), `insert_or_assign`, `get_or_insert`,
  `remove`, `for (auto kv : map) kv.key / kv.value`. Keys: integers, enums,
  pointers, `StringId`, or anything with a `Hash<K>` specialisation.
* `RingBuffer<T, N>`, `BitArray`, `FixedString<N>` (truncating, `format()`).

## 4. Math conventions

* 1 unit = 1 inch. **+X forward, +Y left, +Z up.**
* `Angles {pitch, yaw, roll}` in degrees. Yaw 0 looks down +X, counter-
  clockwise positive. **Positive pitch looks down.**
  `angle_vectors(a, &forward, &right, &up)`: at zero angles forward (1,0,0),
  right (0,-1,0), up (0,0,1); any pointer may be null.
  `vec_to_angles(dir)` returns yaw in (-180, 180], pitch in [-90, 90].
* `Mat4`/`Mat3` are **column-major** (`m[col * 4 + row]`, `col(i)`), column
  vectors, `A * B` applies B first. `perspective(fovy, aspect, n, f,
  depth_zero_to_one)` (true for D3D11 [0,1], false for GL [-1,1]),
  `perspective_hfov`, `hor_plus_fov` (fov_desired at 4:3), `ortho`,
  `look_at`, `inverse` (general), `inverse_affine`.
* `view_matrix(eye, angles)` maps engine space to right-handed GL view space
  (+X right, +Y up, camera looks down -Z).
* `Quat` (Hamilton, `a * b` applies b first): `from_axis_angle`, `rotate`,
  `slerp`, `nlerp`, `to_mat3`, `from_mat3`, `angles_to_quat`.
* `Plane {normal, dist}`: on-plane when `dot(n, p) == dist` (same as .gbsp).
  `Bounds {mins, maxs}` (default-constructed = empty). `Frustum` from a
  view-projection matrix or camera parameters; `test_bounds`, `test_sphere`.
* **Deterministic math** for `game/shared`: `det_sin/cos/sincos/tan/atan/
  atan2/acos/asin/sqrt`. Computed in IEEE double with exact operations and
  explicit range reduction, so results are bit-identical across MSVC, GCC and
  Clang; measured max error 3e-8 (sin/cos) and 1.2e-7 (atan2) over the test
  sweep. `angle_vectors` and `vec_to_angles` use them.
* Quantisation: `angle_to_u16/u16_to_angle`, `quantize_fixed`,
  `quantize_range/dequantize_range` (endpoints exact), `round_to_i32`.

## 5. Cvars

CVAR_SECRET masks reads in the console, completion, find and cvarlist. Archive writing skips it and vstr refuses it. Credential commands skip input echo and history. Use neither USERINFO nor REPLICATED for secrets.

```cpp
static grim::Cvar r_dlights_max("r_dlights_max", "4", grim::CVAR_ARCHIVE,
                                "Dynamic lights per surface", 0.0f, 8.0f);
int n = r_dlights_max.i();           // also f(), b(), str()
```

* Declared as namespace-scope objects (static or `extern` + one definition);
  they self-register through an intrusive list and a fixed hash index, so
  registration is static-init-order safe and never allocates. Lookup is
  case-insensitive (`cvar_find`). Names: `[A-Za-z0-9_.+-]`, 1–63 chars.
* Values are text (255 chars). Each set parses once into cached `f/i/b`
  (atomics, readable from any thread). Numeric values clamp to the optional
  `[min, max]`; non-numeric text reads as 0 (`b()` also accepts true/yes/on).
* `set_on_change(fn)` runs after every change; `modified_count()` counts them.
* Code sets directly (`set`, `set_f`, `set_i`, `reset`). Text from players or
  the network goes through `cvar_set(name, value, CvarSource)`:

  | Flag | Rule in `cvar_set` |
  |---|---|
  | `READONLY` | only `CvarSource::Code` |
  | `CHEAT` | requires `cvar_set_cheats_allowed(true)` (sv_cheats) unless Code/Server; disabling cheats resets cheat cvars |
  | `REPLICATED` | the only kind `Server` may set; refused for local sources while `cvar_set_replicated_locked(true)` |
  | `ARCHIVE` | written by `cvar_write_archive` as `seta name "value"` when not at its baseline: the default, or the value recorded by `cvar_set_archive_baseline(true)` (the client records it after `default.cfg`, so config.cfg keeps every difference from that file too) |
  | `DEVELOPER` | hidden from lists/completion unless `developer >= 1` |
  | `USERINFO`, `SERVER`, `COMPETITIVE_LOCKED` | informational for the net/game layers |

  Unknown names set from Console/Config/CommandLine create user cvars
  (`CVAR_USER_CREATED`, pool of 256).
* `game/shared` never reads cvars: the server copies replicated values into a
  rules/MoveVars struct.

## 6. Commands, aliases and the command buffer

```cpp
static void cmd_map(const grim::CmdArgs& args) { load_map(args.argv(1)); }
static grim::ConCommand map_cmd("map", cmd_map, "Loads a map: map <name>");
grim::cmd_register("name", fn, "help", flags, user_ptr);  // dynamic (256), args.user()
```

* Syntax: `;` and newlines separate commands outside quotes; `//` starts a
  comment; double quotes group words (no escapes). `CmdArgs`: `argc()`,
  `argv(i)` (`""` out of range), `args_from(i)` (raw rest of line),
  `source()`.
* Resolution of `argv(0)`: **command → alias → cvar** (no args prints value
  and help, otherwise sets it via `cvar_set`) → `Unknown command` warning.
* Buffer: `cbuf_add_text` (append), `cbuf_insert_text` (front),
  `cbuf_execute()` once per frame (stops at `wait`), `cmd_execute_string`
  (runs now, including alias/exec text it produces). `wait [n]` defers the
  rest by n frames, so `alias +jumpthrow "+jump; wait; -attack"` works.
  Guards: exec nesting 16, 1024 alias expansions per execution, 65536
  commands per frame; a runaway loop clears the buffer with an error.
* `exec` reads files through `cmd_set_file_reader(fn, user)` (core does not
  depend on the VFS) and appends `.cfg` when the name has no extension.
  Exec'd text runs with `CmdSource::Config`.
* Server-sourced text runs only `CMD_SERVER_CAN_EXECUTE` commands, sets only
  `REPLICATED` cvars and never expands aliases. `CMD_CHEAT` commands need
  cheats unless the source is Code.
* Built-ins: `echo exec alias unalias aliaslist wait set seta toggle
  incrementvar reset cvarlist cmdlist find help vstr`, plus `mem_report` and
  `profile_counters`. `+name`/`-name` commands are ordinary commands.
* Completion: `cmd_complete(prefix, fn, user)` over commands, cvars and
  aliases; `cmd_complete_common_prefix(prefix, out, cap)`.
* The command system is main-thread only.

## 7. Console model

`ConsoleBuffer::init(1024)` + `attach_to_log()` keeps the last N lines with
levels (split at newlines, wrapped at 255 chars). Renderers read
`line_count()`, `line(i)` (0 = oldest), `level(i)`, `total_lines()`; hold
`lock()/unlock()` when reading on another thread than the writers.
`ConsoleInput` is the line editor: insert/backspace/delete, word jumps,
history (64, up = older, restores the draft), `submit()`, and `complete()`
(one match: fill + space; several: print them and extend to the common
prefix).

## 8. GDF (Grimoire Definition Format)

```text
item stormcaller_staff {                       // key + values + block
    display_name    "Stormcaller Staff"        // quoted strings
    falloff         0.98 per 500               // a line keeps all its tokens
    resource { type charges   charges 30   reserve 90 }   // single-line block
    on_hit          [ status shock 0.10   fx bolt_impact ] // list
}
```

Rules:

1. Tokens are whitespace-separated; `"quoted"` strings are one token (`\"`
   and `\\` escapes); `//` and `/* */` are comments.
2. A statement is a **key** (unquoted token) followed by values up to the end
   of its line. Keys are case-sensitive.
3. `{` after a statement's values opens its block; `}` closes it and ends the
   statement. A `{` at the start of the next line belongs to the previous
   statement (Allman style).
4. `[ ... ]` attaches a list of plain tokens to the statement; lists may span
   lines, may not nest, and a statement has at most one.
5. **Single-line block rule.** A statement whose key is on the same line as
   the `{` of its enclosing block ends before the next unquoted token that
   starts with a letter or `_`, *except the first token after the key, which
   is always a value*. Numbers and quoted strings are always values. Hence
   `resource { type charges   charges 30 }` gives `type=[charges]`,
   `charges=[30]` and `dlight { color 0.55 0.65 1.0  radius 180 }` gives
   `color=[0.55, 0.65, 1.0]`, `radius=[180]`. An inline statement therefore
   holds at most one identifier-like value; put such statements on their own
   line or quote the values.
6. Limits: nesting depth 64; 65536 values or list items per statement.

API: `gdf_parse(text, "items.gdf", doc)` returns a `Status` whose message is
`items.gdf:<line>: <what>`. `GdfDocument` owns all nodes and strings (strings
are NUL-terminated). `GdfNode`: `key`, `values`, `list`, `line`,
`has_block`, `has_list`, `children()`, `find(key)`, `find_next(after, key)`,
`count(key)`, `value(i)`, `value_f32/i32/bool(i, fallback)`,
`get_str/get_f32/get_i32/get_bool/get_vec3(key, fallback)`.

## 9. Bitstreams and binary files

Readers handle untrusted data (PROJECT_PLAN §4.1, §17): every read is bounds
checked, reading past the end sets a sticky error and returns zeros, writers
never write past their buffer and set a sticky overflow flag. Check
`has_error()` / `overflowed()` once per message.

* `BitWriter/BitReader`: LSB-first bit order. `write_bits(v, 1..32)`,
  `bool/u8/u16/u32/u64`, `i32` (two's complement), `signed(v, n)`
  (sign-extended), `var_u32` (7-bit groups, continuation bit), `var_i32`
  (zig-zag), `f32` (raw bits: validate!), `quantized(v, lo, hi, n)`,
  `angle16`, `bytes`, `string(s, max_len)` (var_u32 length + bytes; the
  reader validates against `max_len` and the output capacity), `align_to_byte`.
* `ByteReader/ByteWriter`: little-endian structured files. `read<T>()`,
  `read_bytes`, `skip`, `seek`, `read_array(Array<T>&, count, max_count)`
  (overflow-safe count validation), `view_array<T>(count, max)` (zero-copy when
  aligned), `read_cstring`. `ArrayByteWriter` grows an `Array<u8>` (tools) and
  can `patch` headers.

## 10. RNG, time, jobs, profiling, command line

* `Rng` (PCG32): `next_u32/u64/f32/f64/bool`, `range_f32(a, b)` (half-open),
  `range_i32(lo, hi)` (inclusive, unbiased). Simulation draws from
  `rng_stream(seed, key_a, key_b)` streams, e.g. `(match_seed, player,
  command_number)`. Integer-only, so identical everywhere.
* `time_seconds()`/`time_nanoseconds()` (steady clock since start),
  `sleep_ms`, `sleep_precise` (sleep + spin, for `fps_max`), `Stopwatch`,
  `FixedTimestep` (`accumulate(dt)` clamped to 0.25 s, `while (step())`,
  `alpha()`).
* Jobs: `jobs_init(n)` (0 = inline), `jobs_submit(fn, user, &counter)`,
  `jobs_wait(&counter)` (the waiter runs jobs), `jobs_parallel_for(count,
  batch, fn(begin, end, user), user)`. Workers have their own scratch arenas.
* Profiling: `GRIM_PROFILE_SCOPE("name")`, `GRIM_PROFILE_FUNCTION()`,
  `GRIM_PROFILE_FRAME_MARK()`, `GRIM_PROFILE_THREAD("name")` wrap Tracy when
  `GRIM_TRACY=ON` (one zone macro per C++ scope). Built-in `ProfileCounter`
  objects + `GRIM_PROFILE_COUNTER(counter)` feed r_speeds-style overlays;
  call `profile_counters_end_frame()` once per frame.
* Command line: `cmdline_init(argc, argv)`, `cmdline_has("-dev")`,
  `cmdline_value("-basedir")`, `cmdline_int`, `cmdline_plus_commands(text)`
  collects `+map x +set a b` into console text to run after the configs.

## 11. Threading summary

| Facility | Threads |
|---|---|
| tracked heap, stats, budgets | any (atomics) |
| log, sinks | any (mutex) |
| `Cvar::f/i/b` reads | any; everything else in cvar/cmd: main thread |
| `ConsoleBuffer` writes | any (lock); readers lock when off the writer thread |
| scratch arenas | per thread |
| `StringId` registry | any (mutex) |
| jobs | submit/wait from any thread |
| `ProfileCounterScope` | any; `end_frame` and readers on the main thread |

## 12. Testing notes

Unit tests live in `tests/unit/core/` (doctest). They cover the plan's GDF
examples verbatim, Quake angle conventions, projection depth ranges,
deterministic trig accuracy sweeps, bitstream round trips plus hostile
inputs, HashMap tombstones/rehash, HandleMap generations, cvar flag rules,
cbuf/alias/exec/wait semantics and console editing. They pass under
ASan/UBSan/LSan and TSan. Note for sanitizer builds: runtime code is built
with `-fno-rtti`, so UBSan's `vptr` check reports false positives on classes
with virtual functions (e.g. `Allocator`); add `-fno-sanitize=vptr`.
