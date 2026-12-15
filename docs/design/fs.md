# engine/fs — virtual filesystem, `.gpk` packs and `pakc`

`engine/fs` (target `grim_fs`) gives every loader one way to read content,
whether it sits loose in a directory or inside a `.gpk` pack, and one place to
write per-user files. It implements
[PROJECT_PLAN §5.8](../PROJECT_PLAN.md#58-filesystem-and-packages) and the
runtime-directory rules of [architecture.md §6](architecture.md#6-runtime-directories-and-content-flow).
The pack format itself is defined by [`engine/formats/gpk.h`](../../engine/formats/gpk.h)
and explained in [formats.md §3](formats.md#3-gpk-packs).

| Header | Contents |
|---|---|
| `engine/fs/fs.h` | the VFS: `fs_init`, mounts, `fs_read`, `fs_list`, `fs_write_user`, watches, `fs_pure_checksum`, cvars |
| `engine/fs/blob.h` | `Blob`: move-only owner of tagged heap bytes |
| `engine/fs/gpk_reader.h` | `GpkReader`: open/validate/look up/decompress one pack |
| `engine/fs/gpk_writer.h` | `GpkWriter`: build packs (used by `pakc` and tests) |
| `engine/fs/fs_os.h` | internal OS layer (`fs_os_posix.cpp`, `fs_os_win32.cpp`): stat, directory listing, atomic rename, memory mapping, executable path |
| `tools/pakc/pakc.h` | `pakc` command implementations (`pakc_lib`) |

`engine/fs` depends on `engine/core` only (plus LZ4 and xxHash privately). It
never calls SDL: the client's platform layer computes the user directory and
passes it in.

## 1. Quick start

```cpp
#include "engine/fs/fs.h"

grim::FsConfig config;
config.base_dir = grim::cmdline_value("-basedir");  // nullptr -> <exe_dir>/../base
config.user_dir = platform_user_dir();              // e.g. ~/.local/share/spellstrike
config.dev_mode = grim::cmdline_has("-dev");
if (grim::Status st = grim::fs_init(config); !st) grim::log_fatal("%s", st.error().message);
grim::fs_install_cmd_file_reader();                  // `exec` now reads through the VFS

grim::Result<grim::Blob> map = grim::fs_read("maps/gb_test.gbsp", grim::MemTag::Map);
if (!map) { grim::log_error("%s", map.error().message); return; }
parse_map(map->data(), map->size());                 // freed when the Blob dies

grim::Result<grim::Blob> text = grim::fs_read_text("defs/items.gdf", grim::MemTag::Game);
grim::gdf_parse(text->text(), "defs/items.gdf", doc); // NUL-terminated as well

grim::fs_write_user("config.cfg", cfg.c_str(), cfg.size());   // atomic
...
grim::fs_poll_watches();   // once per frame (dev hot reload; cheap otherwise)
...
grim::fs_shutdown();
```

## 2. Virtual paths

* Every path passed to the VFS goes through core's `normalize_path`: ASCII
  lower case, `\` becomes `/`, leading `/` and `./` removed, `//` and `/./`
  collapsed. Paths containing `..` segments, `:` (drive letters, URLs) or
  control characters are rejected with `ErrorCode::InvalidArgument`, so no
  virtual path can escape a mount. Maximum length: 1023 bytes (`kFsMaxPath`).
* Lookups are therefore **case-insensitive on every platform**.
  `fs_read("Textures\\GB_Floor.GTEX")` and `fs_read("textures/gb_floor.gtex")`
  are the same file.
* Pack entries store the normalised name. Loose files may have any case on
  disk; content tools emit lower-case names, so the fast path is an exact
  `stat` of the lower-cased path.
* On case-sensitive hosts (Linux, case-sensitive macOS volumes), when the
  exact path misses, the VFS walks the path segment by segment and matches
  directory entries ignoring case. Directory listings are cached per host
  directory (`DirCache`, under its own mutex). A segment that is not in the
  cache triggers a `stat` of the directory; if its mtime changed, the directory
  is rescanned, so files created after the first scan are found. A cached name
  that no longer exists (renamed with an unchanged directory mtime) clears the
  cache and retries once. When several real spellings match one virtual
  segment (`Textures/` and `textures/` side by side) every spelling is tried
  (up to 4 per segment, depth-first, smallest name first) and `fs_list` merges
  all of them. Windows filesystems are case-insensitive, so the exact probe
  is enough there.

## 3. Search path

Mounts belong to **game directories**. Lookups walk the search path from the
highest priority down and the first mount that has the file wins:

```text
1. user directory (loose files only)                   e.g. ~/.local/share/spellstrike
2. game directory N (most recently mounted)  loose files
                                             packs, last mounted first
   ...
3. game directory 0 (base)                   loose files              <basedir>/
                                             packs, last mounted first <basedir>/pak1.gpk, pak0.gpk
```

* **Later mounts override earlier ones** (Quake/Half-Life rule): a mod
  directory mounted after `base` overrides it; `pak1.gpk` overrides `pak0.gpk`.
* **Inside one game directory loose files override its packs**, so a
  developer can drop a modified texture next to the shipped packs and see it
  without rebuilding anything.
* **The user directory is always on top**, whatever is mounted after it (plan
  order: base → mod → user).
* `fs_init` mounts `base_dir` as game directory 0, then every `*.gpk`
  **directly** inside it, sorted by name (ASCII, case-insensitive; `pak0` <
  `pak1` < `pak10` < `pak2`, so keep single digits or zero-pad), then
  `user_dir` (created with its parents if missing). The user directory's own
  `*.gpk` files are **not** mounted.
* A pack that fails validation is logged (`fs: skipping pack: ...`) and
  skipped; `fs_init` still succeeds. A missing `base_dir` fails `fs_init` with
  `NotFound`.
* If the winning mount holds a damaged entry, `fs_read` returns that error
  (`Corrupt`); it never falls back to a lower-priority copy, which would hide
  corruption and confuse `sv_pure`.

Explicit mounts (main thread):

| Function | Effect |
|---|---|
| `fs_mount_dir(dir)` | starts a new game directory with the loose files of `dir` |
| `fs_mount_pack(path)` | adds a pack to the newest game directory (starts game dir 0 if nothing is mounted) |
| `fs_mount_game_dir(dir)` | `fs_mount_dir(dir)` + its `*.gpk` (what `fs_init` does for base) |
| `fs_mount_user_dir(dir)` | sets and mounts the user directory (replaces the previous one) |
| `fs_unmount_all()` | removes every mount, including the user-dir mount; `fs_user_dir()` keeps its value |

The table holds at most 64 mounts (`kFsMaxMounts`).

### Base and user directories

* `fs_default_base_dir(out, cap)`: the first existing directory of
  `kFsBaseDirCandidates` places, `<exe_dir>/base` (a shipped game: the
  executable next to `base/`, [packaging.md](packaging.md)) and then
  `<exe_dir>/../base` (build tree: `<build>/bin/spellstrike` +
  `<build>/base`); when neither exists, the last one, which `fs_init` reports
  as not found. `fs_find_base_dir(exe_dir, ...)` is the same for a given
  directory (unit tests), and `fs_base_dir_candidate(exe_dir, i, ...)` names
  candidate `i`, so a host's "no game data" message can list every folder it
  looked in. `..` is collapsed lexically. `fs_executable_dir` uses
  `/proc/self/exe`, `_NSGetExecutablePath` or `GetModuleFileNameW`.
* `-basedir <path>` (architecture.md §6) is read by the app and passed as
  `FsConfig::base_dir`.
* The user directory (`~/.local/share/spellstrike`, `%APPDATA%/Spellstrike`)
  comes from the platform layer (`SDL_GetPrefPath`); fs only receives the path.
* Real paths are UTF-8 with `/` separators; Windows converts them to UTF-16 and
  uses the wide APIs. Real paths are limited to 2047 bytes (`kFsMaxRealPath`).

## 4. Reading

| Function | Notes |
|---|---|
| `Result<Blob> fs_read(path, tag = Temp)` | whole file; errors `InvalidArgument`, `NotFound`, `Io`, `Corrupt`, `LimitExceeded` (> 2 GiB − 1), `OutOfMemory` |
| `Result<Blob> fs_read_text(path, tag = Temp)` | same, plus a NUL after the data (`c_str()`; `size()` excludes it) |
| `bool fs_exists(path)` | |
| `Result<u64> fs_size(path)` | uncompressed size of what `fs_read` would return |
| `Status fs_stat(path, FsFileInfo*)` | which mount serves it (`mount_index`, `source` real path, `in_pack`, `compressed`, sizes, content hash or mtime) |
| `usize fs_list(dir, ext, fn, user, flags = 0)` | see below |

`Blob` (`blob.h`) is a move-only RAII owner of bytes from `mem_alloc` with the
caller's `MemTag` (choose the tag of the long-lived data: `Map`, `Models`,
`AudioSfx`, ... or `Temp` for parse-and-discard buffers). `data()`, `size()`,
`span()`, `text()`, `c_str()`, `release()` (caller frees with `mem_free`),
`reset()`. An empty file gives a valid Blob with `size() == 0`.

`fs_list(dir, ext, fn, user, flags)` reports every file in virtual directory
`dir` (`""`, `"/"` or `"."` = root) whose extension equals `ext` (`"gtex"` or
`".gtex"`, case-insensitive, `""` = all), merged over all mounts **without
duplicates and sorted** (byte order of the normalised path). `fn` receives full
virtual paths (`"maps/gb_test.gbsp"`) after the mount lock is released, so it
may read files. `FS_LIST_RECURSIVE` includes subdirectories (depth limit 32).
Loose names starting with `.` are skipped; names the VFS cannot address (`:`,
control characters) are skipped. Loose `*.gpk` files are ordinary files of
their directory and are listed. Returns the number of files.

`fs_read` is a load-time API: it allocates the Blob and may touch the disk.
Never call it from a per-frame path; stream through a job instead.

## 5. Writing (user directory only)

* `fs_write_user(rel, data, size)`: normalises `rel`, creates the parent
  directories under the user directory, writes a hidden temporary sibling
  (`.<name>.tmp<pid>_<n>`), syncs it (`fdatasync` / `FlushFileBuffers`) and
  renames it over the target (`rename` / `MoveFileExW(REPLACE_EXISTING |
  WRITE_THROUGH)`). Readers see either the old or the new file, never a torn
  one. Errors: `NotFound` (no user directory), `InvalidArgument`, `Io`.
* `fs_user_path(rel, out, cap, create_dirs = false)`: the real path for code
  that writes with its own APIs (screenshots, demo recorders, `config.cfg`
  writers); with `create_dirs` the parents are created.
* Written names are normalised (lower case), so the file is found by the next
  lookup without the case-insensitive fallback, and immediately overrides any
  base copy (the user directory is on top).

## 6. Packs (`.gpk`)

### Reader (`GpkReader`)

`open(path)` memory-maps the pack (`mmap(PROT_READ, MAP_PRIVATE)` /
`CreateFileMappingW` + `MapViewOfFile`); if mapping fails the whole file is
read into `MemTag::Core` memory with a warning. `open_memory(data, size,
copy)` validates a buffer (tests, fuzzing, embedded packs).

**Validation never trusts a size or offset.** Any failure closes the reader and
returns `Corrupt` or `Unsupported`:

| Check | Rule |
|---|---|
| header | ≥ 48 bytes, magic `GPK1`, version 1, reserved flags 0, `file_count` ≤ 2^20 |
| TOC | `toc_offset` 8-aligned, ≥ 48, `toc_offset + 40·file_count` inside the file (overflow-safe) |
| manifest | xxh64 of the TOC bytes equals `manifest_checksum` |
| names block | inside the file; last byte is NUL (so every in-range name is terminated) |
| entry flags | only `kEntryLz4` |
| entry name | `name_offset` inside the block; non-empty; < 1024 bytes; already normalised; hashes to `path_hash` |
| order | `path_hash` non-decreasing; equal hashes only for distinct names |
| data range | `data_offset + stored_size` inside the file (overflow-safe) |
| sizes | stored: `stored_size == size`; LZ4: `0 < size ≤ LZ4_MAX_INPUT_SIZE`, `0 < stored_size ≤ LZ4_COMPRESSBOUND(size)`, `size ≤ 256·stored_size + 64` (no allocation bombs) |

Per-file content problems are reported by `read()` for that file only:
`LZ4_decompress_safe` errors, a decompressed size different from `size`, and
(when verifying) a `content_hash` mismatch. LZ4 never reads outside
`[data_offset, data_offset + stored_size)` nor writes past `size`. Content
verification is enabled for VFS reads with **`fs_verify_packs 1`** (default 0;
xxh64 runs at many GB/s, so turning it on costs little) and always by
`pakc verify/extract`.

Lookup: binary search of the TOC by `xxh64(normalised path)`, then the stored
name is compared over the run of equal hashes, so two paths with the same hash
are never confused.

After `open()` a reader is immutable and safe to use from any thread.
**A mapped pack must not be truncated or rewritten in place** (POSIX would
raise SIGBUS). `GpkWriter::write` and `pakc` always write a temporary file and
rename it over the target, which is safe on POSIX (the mapping keeps the old
inode alive). On Windows a mapped pack cannot be replaced at all, so rebuild
packs while the game has them unmounted.

### Writer (`GpkWriter`)

```cpp
grim::GpkWriter w;                       // MemTag::Tools by default
w.set_level(9);                          // LZ4-HC level 2..12 (default 9)
GRIM_TRY(w.add_file("textures/a.gtex", data, size));         // compressed if smaller
GRIM_TRY(w.add_file("sounds/x.ogg", ogg, n, /*compress=*/false));
GRIM_TRY(w.write("build/base/pak0.gpk", &stats));            // or build(Array<u8>&)
```

* `add_file` normalises the path and refuses duplicates, xxh64 path-hash
  collisions between different paths, invalid paths and files ≥ 4 GiB. It
  compresses immediately (one LZ4-HC block per file) and keeps the compressed
  form only when strictly smaller; empty files and files above
  `LZ4_MAX_INPUT_SIZE` are stored.
* Layout: header at 0, TOC at 48 sorted by path hash, names block in TOC
  order, then the data of each file 16-byte aligned **in path order** (a
  directory's files are contiguous for sequential loading), zero padding.
* Output is **deterministic**: the same set of files gives the same bytes in
  any add order, hence the same manifest checksum on every build machine.
* `write()` streams to `.<name>.tmp<pid>` in the target directory, syncs and
  renames; `build()` produces the image in memory.

### `sv_pure`

`fs_pure_checksum()` = xxh64 over the `manifest_checksum` (u64 little-endian)
of every mounted pack **in mount order**; 0 when no pack is mounted.
`fs_pack_count()` / `fs_pack_info(i)` expose each pack's path, manifest and
file count, so the server can advertise them individually in the gamestate
(PROJECT_PLAN §17). Because the manifest covers every TOC entry (including
each file's content hash), any modified, added or removed packed file changes
it. Loose files are not covered: a pure server must also refuse clients that
override pure content with loose files; that policy belongs to the game layer
(Phase 2+).

## 7. Configs: `exec` through the VFS

`fs_install_cmd_file_reader()` registers the reader core's `exec` uses
(`cmd_set_file_reader`). For `exec foo`: core appends `.cfg` when the last
segment has no extension; the reader does the same (for other callers), then
tries `foo.cfg`, then `cfg/foo.cfg`. Configs therefore work loose, packed, in
the user directory (`config.cfg` written there overrides the default) and in
either the base root or `cfg/`. Errors other than "not found" are logged.
`fs_shutdown` uninstalls the reader.

## 8. Hot reload (development)

```cpp
FsWatchId id = grim::fs_watch("textures/gb_floor.gtex", &on_texture_changed, renderer);
...
grim::fs_poll_watches();   // every frame
grim::fs_unwatch(id);
```

* Active only when `FsConfig::dev_mode` is set **and** `fs_hotreload` is 1
  (default 1). `fs_poll_watches()` returns immediately otherwise, and checks at
  most every 0.5 s (`fs_poll_watches(true)` forces a check, for tests/tools).
* A watch remembers a signature of whatever currently serves its path: mount
  serial, size and mtime (loose) or size and content hash (pack). The callback
  fires when that changes: the file is edited, appears, disappears, or a
  different mount starts serving it (a loose file dropped over a packed one,
  or a remount). Callbacks run on the main thread with no locks held; they may
  read files and add or remove watches.
* Polling stats watched files; the case-insensitive directory cache may
  allocate when a directory changed, which is acceptable in dev mode only.

## 9. Console commands and cvars

| Name | Kind | Meaning |
|---|---|---|
| `path` | command | search path (highest priority first) with each pack's file count and manifest, plus the pure checksum |
| `dir <dir> [ext]` | command | recursive listing of a virtual directory (`dir textures gtex`, `dir / cfg`) |
| `fs_stat <file>` | command | which mount serves a file, its size, stored size and compression |
| `fs_verify_packs` | cvar 0/1 | verify the content hash of every packed file read (default 0) |
| `fs_hotreload` | cvar 0/1 | poll watches in dev mode (default 1) |

## 10. Threading and memory

| Operation | Threads |
|---|---|
| `fs_read`, `fs_read_text`, `fs_exists`, `fs_size`, `fs_stat`, `fs_list`, `fs_write_user`, `fs_user_path`, `fs_pure_checksum`, `fs_pack_*` | any (mount table under a `std::shared_mutex`, shared) |
| `fs_init`, `fs_shutdown`, `fs_mount_*`, `fs_unmount_all` | main thread; take the lock exclusively, so they wait for in-flight reads |
| `fs_watch`, `fs_unwatch`, `fs_poll_watches`, `fs_install_cmd_file_reader`, console commands | main thread |

Lock order: mount table → directory cache. Mapped packs are read-only.
Memory: mount records and readers use `MemTag::Core`; read-into-memory pack
fallbacks also count against `Core` (and will warn on large packs); Blobs use
the caller's tag; listings use `Temp`; `GpkWriter` uses `Tools`.

## 11. `pakc`

```text
pakc build <src_dir> -o <out.gpk> [--store <ext,ext>] [--level N] [-q]
pakc list <pak>              path, size, stored size, ratio, flags (sorted by path)
pakc extract <pak> <out_dir> every file, content hashes verified
pakc verify <pak>            structural validation + re-hash of every entry
pakc manifest <pak>          prints the manifest checksum (16 hex digits)
```

* `build` packs every regular file under `src_dir`; the pack path is the path
  relative to `src_dir` (normalised, so `Textures/A.PNG` becomes
  `textures/a.png`). Files and directories whose name starts with `.` are
  skipped, as are `*.gpk` files and the output file itself. Two source names
  that normalise to the same path (`A.txt`, `a.txt`) are an error.
  `--store ogg,png` keeps those extensions uncompressed (already-compressed
  formats); `--level` selects the LZ4-HC level (2..12, default 9). The output
  directory is created and the pack written atomically.
* Exit codes: 0 success, 1 failure (I/O, corrupt pack, verification mismatch),
  2 bad command line (usage is printed).
* `tools/build_content.py --pack` stages the built content and runs
  `pakc build <stage> -o <build>/base/pak0.gpk`.
* The commands live in `pakc_lib` (`tools/pakc/pakc.h`) and are unit-tested
  through `pakc::run(argc, argv, out, err)`.

## 12. Limits

| Limit | Value |
|---|---|
| virtual path | 1023 bytes |
| real path | 2047 bytes |
| files per pack | 1,048,576 |
| file size | 2 GiB − 1 via `fs_read` (pack format: 4 GiB − 1 stored, ~2 GiB compressed) |
| mounts | 64 |
| case variants tried per segment | 4 (directory names ≤ 255 bytes, 64 segments) |
| `fs_list` recursion depth | 32 |

## 13. Tests

* `tests/unit/fs/gpk_test.cpp`: round trips (compressed, stored, empty, nested,
  text termination), determinism, writer refusals, disk + mmap, every
  truncation length, header corruption (magic, version, flags, counts, TOC and
  names out of range, misalignment, manifest), TOC corruption (unsorted,
  duplicate, name offsets, non-normalised names, flags, data ranges, lying
  stored/uncompressed sizes, allocation bombs, content hash), and 1000 seeded
  random multi-byte flips (half with a repaired manifest so deeper checks run)
  asserting no crash and that every verified read returns the original bytes.
* `tests/unit/fs/vfs_test.cpp`: search order (packs, loose over packs, mods,
  user on top), case-insensitive lookups including late-created and renamed
  files and duplicate case variants, listing merge/dedupe, `exec` through the
  VFS (root, `cfg/`, packed), atomic user writes, hot reload (edits, throttle,
  override/removal, cvar, non-dev), corrupt packs skipped at init and damaged
  entries not falling back, `sv_pure` checksum, console commands, and
  concurrent reads from four threads.
* `tests/unit/pakc/pakc_test.cpp`: all commands through `pakc::run`, skip rules,
  `--store`, determinism, corruption detection, argument errors.
* The fs tests pass under `linux-asan` (ASan + UBSan) and ThreadSanitizer.
