// Grimoire virtual filesystem (PROJECT_PLAN 5.8, architecture.md 6).
// Full guide: docs/design/fs.md.
//
// Virtual paths
//   Every path given to the VFS is normalised with core's normalize_path:
//   ASCII lower-case, '/' separators, no leading '/' or "./", no ".."
//   segments, no ':' (so "Textures\\GB_Floor.GTEX" and
//   "textures/gb_floor.gtex" are the same file). Lookups are therefore
//   case-insensitive everywhere; on case-sensitive host filesystems a loose
//   file whose real name differs in case is found by scanning its directories
//   (results cached per directory, refreshed when a directory's mtime changes).
//
// Search path (highest priority first; the first hit wins)
//   1. the user directory (loose files only), if one is mounted;
//   2. game directories from the most recently mounted to the first; inside
//      one game directory, its loose files override its packs, and later
//      packs override earlier ones.
//   fs_init(): base_dir (loose) + every *.gpk directly inside base_dir
//   (sorted by name, so pak1.gpk overrides pak0.gpk) as game directory 0,
//   then user_dir. A pack that fails validation is logged and skipped.
//   If the winning mount holds a damaged file, fs_read returns that error;
//   it never silently falls back to a lower-priority copy.
//
// Threading
//   fs_read / fs_read_text / fs_exists / fs_size / fs_stat / fs_list /
//   fs_write_user / fs_user_path may be called from any thread (the mount
//   table is guarded by a reader-writer lock; mapped packs are read-only).
//   fs_init / fs_shutdown / mount and unmount calls, watches and the console
//   commands are main-thread operations; mounting waits for in-flight reads.
//
// Memory: fs_read allocates the returned Blob with the caller's MemTag
// (default Temp). Load-time API: never call it from a per-frame path.
#pragma once

#include <string_view>

#include "engine/core/cvar.h"
#include "engine/core/memory.h"
#include "engine/core/result.h"
#include "engine/core/types.h"
#include "engine/fs/blob.h"
#include "engine/fs/fs_os.h"

namespace grim {

// Size of buffers holding a normalised virtual path (including the NUL).
inline constexpr usize kFsMaxPath = 1024;
// Size of buffers holding a real (host) path (including the NUL).
inline constexpr usize kFsMaxRealPath = fs_os::kMaxRealPath;
// Largest file fs_read accepts (loose files; pack entries are limited by the
// format to 4 GiB - 1 and by LZ4 to ~2 GiB when compressed).
inline constexpr u64 kFsMaxFileSize = 0x7FFFFFFFull;
// Mount table capacity (dirs + packs + user dir).
inline constexpr u32 kFsMaxMounts = 64;

// fs_verify_packs 0/1: check the xxh64 content hash of every file read from
// a pack (default 0). fs_hotreload 0/1: poll watched files (default 1; only
// effective when FsConfig::dev_mode is set).
extern Cvar fs_verify_packs;
extern Cvar fs_hotreload;

// ---------------------------------------------------------------------------
// Initialisation and mounts
// ---------------------------------------------------------------------------

struct FsConfig {
    // Real path of the base game directory. nullptr or "" uses
    // fs_default_base_dir(). Must exist.
    const char* base_dir = nullptr;
    // Real path of the per-user writable directory (computed by the platform
    // layer, e.g. ~/.local/share/<project>). Created if missing. nullptr or
    // "" means no user directory: fs_write_user then fails.
    const char* user_dir = nullptr;
    // Development mode: enables hot reload polling (fs_poll_watches).
    bool dev_mode = false;
};

// Mounts base_dir, its *.gpk packs and user_dir (see the search path above).
// Re-initialises if already initialised. Errors: base_dir missing
// (NotFound), mount table full (LimitExceeded).
Status fs_init(const FsConfig& config);
// Unmounts everything, drops watches and caches, uninstalls the exec reader.
void fs_shutdown();
bool fs_initialized();

// Configured directories ("" when unset). Valid until fs_shutdown.
const char* fs_base_dir();
const char* fs_user_dir();
bool fs_dev_mode();

// Directory of the running executable ("/opt/game/bin"). false if unknown.
bool fs_executable_dir(char* out, usize cap);
// Where the default base directory is looked for, in this order:
//   0: <exe_dir>/base     a shipped game (the executable next to base/)
//   1: <exe_dir>/../base  a build tree (<build>/bin/<exe> and <build>/base)
inline constexpr u32 kFsBaseDirCandidates = 2;
// Writes candidate `index` for an executable in `exe_dir`, ".." segments
// collapsed lexically. false when index >= kFsBaseDirCandidates or the path
// does not fit. Hosts list the candidates when no game data is found.
bool fs_base_dir_candidate(const char* exe_dir, u32 index, char* out, usize cap);
// The first candidate of `exe_dir` that is an existing directory, else the
// last candidate (fs_init then reports it as not found).
bool fs_find_base_dir(const char* exe_dir, char* out, usize cap);
// fs_find_base_dir for the directory of the running executable.
bool fs_default_base_dir(char* out, usize cap);

// Starts a new game directory with the loose files of `real_dir`. It
// overrides every earlier game directory (the user directory stays on top).
Status fs_mount_dir(const char* real_dir);
// Adds a pack to the newest game directory (starting one if none exists):
// below that directory's loose files, above its earlier packs.
Status fs_mount_pack(const char* real_path);
// fs_mount_dir(real_dir) plus every *.gpk directly inside it, sorted by name.
// Packs that fail validation are logged and skipped.
Status fs_mount_game_dir(const char* real_dir);
// Sets the user directory (created if missing, with parent directories) and
// mounts it on top of the search path, replacing a previous user directory.
Status fs_mount_user_dir(const char* real_dir);
// Removes every mount, including the user directory mount (fs_user_dir()
// keeps its value, so fs_write_user still works).
void fs_unmount_all();
u32 fs_mount_count();

// ---------------------------------------------------------------------------
// Reading
// ---------------------------------------------------------------------------

// Reads a whole file. Errors: InvalidArgument (bad path), NotFound, Io,
// Corrupt (damaged pack entry), LimitExceeded (> kFsMaxFileSize),
// OutOfMemory.
Result<Blob> fs_read(std::string_view path, MemTag tag = MemTag::Temp);
// Same, with a NUL terminator after the data (blob.c_str() is safe;
// blob.size() excludes the terminator).
Result<Blob> fs_read_text(std::string_view path, MemTag tag = MemTag::Temp);
bool fs_exists(std::string_view path);
// Uncompressed size of the file that fs_read would return.
Result<u64> fs_size(std::string_view path);

struct FsFileInfo {
    u64 size = 0;          // uncompressed bytes
    u64 stored_size = 0;   // bytes on disk (pack entries may be compressed)
    u64 content_hash = 0;  // xxh64 of the content (packs only; 0 for loose)
    i64 mtime_ns = 0;      // modification time (loose only)
    bool in_pack = false;
    bool compressed = false;
    u32 mount_index = 0;               // position in the search path (0 = highest priority)
    char source[kFsMaxRealPath] = {};  // real path of the loose file, or of the pack
};
// Describes which mount serves `path`. NotFound when no mount has it.
Status fs_stat(std::string_view path, FsFileInfo* out);

enum FsListFlags : u32 {
    FS_LIST_NONE = 0,
    FS_LIST_RECURSIVE = 1u << 0,  // include files in subdirectories
};
using FsListFn = void (*)(const char* path, void* user);
// Calls fn once per file in virtual directory `dir` ("" or "/" = root) whose
// extension matches `ext` ("gtex" or ".gtex", case-insensitive; "" = any),
// merged over every mount without duplicates and sorted by path (strcmp).
// Paths passed to fn are full normalised virtual paths ("maps/de_x.gbsp").
// Names starting with '.' are skipped in loose directories. Returns the
// number of files reported.
usize fs_list(std::string_view dir, std::string_view ext, FsListFn fn, void* user, u32 flags = FS_LIST_NONE);

// ---------------------------------------------------------------------------
// Writing (user directory only)
// ---------------------------------------------------------------------------

// Writes `size` bytes to <user_dir>/<normalised rel_path>, creating parent
// directories. The data goes to a temporary file in the same directory that
// is synced and then renamed over the target, so readers never see a partial
// file. Errors: no user directory (NotFound), bad path, I/O failure.
Status fs_write_user(std::string_view rel_path, const void* data, usize size);
// Real path <user_dir>/<normalised rel_path> for code that writes with its
// own APIs (screenshots, demos, config.cfg). With create_dirs the parent
// directories are created. false if there is no user directory, the path is
// invalid or it does not fit.
bool fs_user_path(std::string_view rel_path, char* out, usize cap, bool create_dirs = false);

// ---------------------------------------------------------------------------
// Packs and sv_pure
// ---------------------------------------------------------------------------

struct FsPackInfo {
    char path[kFsMaxRealPath] = {};
    u64 manifest_checksum = 0;
    u32 file_count = 0;
    bool mapped = false;
};
// Mounted packs in mount order.
u32 fs_pack_count();
bool fs_pack_info(u32 index, FsPackInfo* out);
// xxh64 over the manifest checksums (u64 little-endian) of every mounted pack
// in mount order; 0 when no pack is mounted. For sv_pure (PROJECT_PLAN 17).
u64 fs_pure_checksum();

// ---------------------------------------------------------------------------
// Console integration
// ---------------------------------------------------------------------------

// Installs the reader core's `exec` uses: tries the path as given, then
// "cfg/<path>"; appends ".cfg" when the last segment has no extension.
void fs_install_cmd_file_reader();

// Console commands (registered statically by engine/fs):
//   path                print the search path and the pure checksum
//   dir <dir> [ext]     list files under a virtual directory (recursive)
//   fs_stat <file>      which mount serves a file, its size, compression

// ---------------------------------------------------------------------------
// Hot reload (development)
// ---------------------------------------------------------------------------

using FsWatchFn = void (*)(const char* path, void* user);
using FsWatchId = u32;  // 0 = invalid

// Watches a virtual path. The callback runs from fs_poll_watches when the
// file that serves the path changes: its mtime or size changes, it appears,
// it disappears, or a different mount starts serving it (e.g. a loose file
// overriding a packed one). Main thread only. Returns 0 on a bad path.
FsWatchId fs_watch(std::string_view path, FsWatchFn fn, void* user);
void fs_unwatch(FsWatchId id);
// Call once per frame: when dev mode and fs_hotreload are on, checks the
// watches at most every 0.5 s (force: check now) and invokes callbacks.
// Callbacks may read files and add or remove watches.
void fs_poll_watches(bool force = false);
u32 fs_watch_count();

}  // namespace grim
