// Internal operating-system layer of engine/fs (implemented in fs_os_posix.cpp
// and fs_os_win32.cpp). Not part of the public VFS API: other modules go
// through engine/fs/fs.h. Tools (pakc) and tests may use it for real-path
// work, but must keep to these few calls.
//
// Paths are UTF-8 with '/' (Windows also accepts '\'). Windows converts to
// UTF-16 internally and uses the wide APIs, so non-ASCII user directories
// work. Paths longer than kMaxRealPath-1 bytes are refused.
//
// Every function is safe to call from any thread (no shared state).
#pragma once

#include <cstdint>

#include "engine/core/types.h"

namespace grim::fs_os {

inline constexpr usize kMaxRealPath = 2048;

struct FileStat {
    u64 size = 0;
    i64 mtime_ns = 0;   // last modification time (ns since an OS epoch)
    bool is_file = false;
    bool is_dir = false;
};

// false when the path does not exist (or cannot be queried). Follows links.
bool stat(const char* path, FileStat* out);

// Calls fn for each entry of a directory ('.' and '..' excluded). fn returns
// false to stop early. `is_dir` follows symbolic links. Returns false if the
// directory cannot be opened.
using ListDirFn = bool (*)(const char* name, bool is_dir, void* user);
bool list_dir(const char* path, ListDirFn fn, void* user);

// Creates one directory level. True if it was created or already exists as a
// directory.
bool make_dir(const char* path);

// Renames `from` to `to`, atomically replacing `to` when it exists (POSIX
// rename; MoveFileExW with MOVEFILE_REPLACE_EXISTING on Windows).
bool rename_replace(const char* from, const char* to);

bool remove_file(const char* path);

// Plain file handles for whole-file reads and atomic writes.
struct File {
    intptr_t handle = -1;  // fd on POSIX, HANDLE on Windows; -1 = closed
    bool valid() const { return handle != -1; }
};

// Opens for reading and reports the current size. false if missing or a directory.
bool open_read(const char* path, File* out, u64* size);
// Reads exactly `size` bytes (looping over partial reads). false on error or EOF.
bool read_exact(File file, void* dst, usize size);
// Creates or truncates for writing.
bool open_write(const char* path, File* out);
bool write_all(File file, const void* data, usize size);
// Flushes OS buffers to the device (fsync / FlushFileBuffers).
bool sync(File file);
void close(File* file);

// Read-only memory mapping of a whole file. Mapping a zero-length file fails.
struct Mapping {
    const u8* data = nullptr;
    u64 size = 0;
    intptr_t os_handle = 0;  // platform bookkeeping (unused on POSIX)
};
bool map_file(const char* path, Mapping* out);
void unmap_file(Mapping* mapping);

// Absolute path of the running executable (UTF-8, '/' separators on every
// platform). false if unknown.
bool executable_path(char* out, usize cap);

// Small unique number for temporary file names (process id).
u32 process_id();

}  // namespace grim::fs_os
