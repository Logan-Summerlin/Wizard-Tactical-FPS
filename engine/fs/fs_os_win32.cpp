// Windows implementation of the engine/fs OS layer. UTF-8 paths are
// converted to UTF-16 and passed to the wide (W) APIs.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstring>

#include "engine/core/string_util.h"
#include "engine/fs/fs_os.h"

namespace grim::fs_os {
namespace {

// UTF-8 -> UTF-16 into a fixed buffer; false if invalid or too long.
bool widen(const char* path, wchar_t* out, int cap) {
    if (!path || path[0] == '\0' || std::strlen(path) >= kMaxRealPath) return false;
    const int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, out, cap);
    return n > 0;
}

// UTF-16 -> UTF-8; false if it does not fit.
bool narrow(const wchar_t* in, char* out, usize cap) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, in, -1, out, static_cast<int>(cap), nullptr, nullptr);
    return n > 0;
}

i64 filetime_ns(const FILETIME& ft) {
    const u64 ticks = (static_cast<u64>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;  // 100 ns since 1601
    return static_cast<i64>(ticks) * 100;
}

HANDLE to_handle(File f) { return reinterpret_cast<HANDLE>(f.handle); }

}  // namespace

bool stat(const char* path, FileStat* out) {
    wchar_t wpath[kMaxRealPath];
    if (!widen(path, wpath, static_cast<int>(kMaxRealPath))) return false;
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!GetFileAttributesExW(wpath, GetFileExInfoStandard, &data)) return false;
    if (out) {
        const bool is_dir = (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        out->is_dir = is_dir;
        out->is_file = !is_dir && (data.dwFileAttributes & FILE_ATTRIBUTE_DEVICE) == 0;
        out->size = is_dir ? 0 : ((static_cast<u64>(data.nFileSizeHigh) << 32) | data.nFileSizeLow);
        out->mtime_ns = filetime_ns(data.ftLastWriteTime);
    }
    return true;
}

bool list_dir(const char* path, ListDirFn fn, void* user) {
    if (!fn) return false;
    char pattern[kMaxRealPath];
    if (str_format(pattern, sizeof(pattern), "%s/*", path ? path : "") >= sizeof(pattern) - 1) return false;
    wchar_t wpattern[kMaxRealPath];
    if (!widen(pattern, wpattern, static_cast<int>(kMaxRealPath))) return false;
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileExW(wpattern, FindExInfoBasic, &fd, FindExSearchNameMatch, nullptr, 0);
    if (h == INVALID_HANDLE_VALUE) {
        // An empty directory still yields "." and ".."; failure means no directory.
        return false;
    }
    char name[kMaxRealPath];
    do {
        if (!narrow(fd.cFileName, name, sizeof(name))) continue;
        if (name[0] == '.' && (name[1] == '\0' || (name[1] == '.' && name[2] == '\0'))) continue;
        const bool is_dir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        if (!fn(name, is_dir, user)) break;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return true;
}

bool make_dir(const char* path) {
    wchar_t wpath[kMaxRealPath];
    if (!widen(path, wpath, static_cast<int>(kMaxRealPath))) return false;
    if (CreateDirectoryW(wpath, nullptr)) return true;
    if (GetLastError() != ERROR_ALREADY_EXISTS) return false;
    const DWORD attr = GetFileAttributesW(wpath);
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

bool rename_replace(const char* from, const char* to) {
    wchar_t wfrom[kMaxRealPath];
    wchar_t wto[kMaxRealPath];
    if (!widen(from, wfrom, static_cast<int>(kMaxRealPath)) || !widen(to, wto, static_cast<int>(kMaxRealPath)))
        return false;
    return MoveFileExW(wfrom, wto, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
}

bool remove_file(const char* path) {
    wchar_t wpath[kMaxRealPath];
    if (!widen(path, wpath, static_cast<int>(kMaxRealPath))) return false;
    return DeleteFileW(wpath) != 0;
}

bool open_read(const char* path, File* out, u64* size) {
    if (!out) return false;
    out->handle = -1;
    wchar_t wpath[kMaxRealPath];
    if (!widen(path, wpath, static_cast<int>(kMaxRealPath))) return false;
    HANDLE h = CreateFileW(wpath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    BY_HANDLE_FILE_INFORMATION info{};
    if (!GetFileInformationByHandle(h, &info) || (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
        CloseHandle(h);
        return false;
    }
    out->handle = reinterpret_cast<intptr_t>(h);
    if (size) *size = (static_cast<u64>(info.nFileSizeHigh) << 32) | info.nFileSizeLow;
    return true;
}

bool read_exact(File file, void* dst, usize size) {
    if (!file.valid()) return false;
    u8* p = static_cast<u8*>(dst);
    while (size > 0) {
        const DWORD chunk = size > (1u << 30) ? (1u << 30) : static_cast<DWORD>(size);
        DWORD got = 0;
        if (!ReadFile(to_handle(file), p, chunk, &got, nullptr)) return false;
        if (got == 0) return false;
        p += got;
        size -= got;
    }
    return true;
}

bool open_write(const char* path, File* out) {
    if (!out) return false;
    out->handle = -1;
    wchar_t wpath[kMaxRealPath];
    if (!widen(path, wpath, static_cast<int>(kMaxRealPath))) return false;
    HANDLE h = CreateFileW(wpath, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    out->handle = reinterpret_cast<intptr_t>(h);
    return true;
}

bool write_all(File file, const void* data, usize size) {
    if (!file.valid()) return false;
    const u8* p = static_cast<const u8*>(data);
    while (size > 0) {
        const DWORD chunk = size > (1u << 30) ? (1u << 30) : static_cast<DWORD>(size);
        DWORD written = 0;
        if (!WriteFile(to_handle(file), p, chunk, &written, nullptr)) return false;
        if (written == 0) return false;
        p += written;
        size -= written;
    }
    return true;
}

bool sync(File file) {
    if (!file.valid()) return false;
    return FlushFileBuffers(to_handle(file)) != 0;
}

void close(File* file) {
    if (!file || !file->valid()) return;
    CloseHandle(to_handle(*file));
    file->handle = -1;
}

bool map_file(const char* path, Mapping* out) {
    if (!out) return false;
    *out = Mapping{};
    File f;
    u64 size = 0;
    if (!open_read(path, &f, &size)) return false;
    if (size == 0) {
        close(&f);
        return false;
    }
    HANDLE mapping = CreateFileMappingW(to_handle(f), nullptr, PAGE_READONLY, 0, 0, nullptr);
    close(&f);  // the mapping object keeps the file open
    if (!mapping) return false;
    void* view = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
    CloseHandle(mapping);  // the view keeps the mapping alive
    if (!view) return false;
    out->data = static_cast<const u8*>(view);
    out->size = size;
    return true;
}

void unmap_file(Mapping* mapping) {
    if (!mapping || !mapping->data) return;
    UnmapViewOfFile(mapping->data);
    *mapping = Mapping{};
}

bool executable_path(char* out, usize cap) {
    if (!out || cap == 0) return false;
    out[0] = '\0';
    wchar_t wpath[kMaxRealPath];
    const DWORD n = GetModuleFileNameW(nullptr, wpath, static_cast<DWORD>(kMaxRealPath));
    if (n == 0 || n >= kMaxRealPath) return false;
    if (!narrow(wpath, out, cap)) {
        out[0] = '\0';
        return false;
    }
    for (char* p = out; *p; ++p) {
        if (*p == '\\') *p = '/';
    }
    return true;
}

u32 process_id() { return static_cast<u32>(GetCurrentProcessId()); }

}  // namespace grim::fs_os
